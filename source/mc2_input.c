/* mc2_input.c -- controllers and the touch screen into the engine.
 *
 * The engine is a phone game: it takes Android key codes through
 * Game.nativeOnKeyDown/nativeOnKeyUp, and touch through its own event queue
 * (Application::onEvent, a 24-byte glitch::SEvent: type 1, touch type 0 down /
 * 6 move / 3 up, coordinates in the rendering size).
 *
 * The scheme is mc3_nx's (source/mc3_input.c): one table of
 * {Switch button, in-game key, menu key}, keys fed through a reference count
 * so two buttons may share a key code without a double release, a radial
 * deadzone on both sticks (0.16, rescaled) as the Vita ports tuned it, and the
 * left stick walking the d-pad. MC2BP's UI is Flash-driven and the port does
 * not read the HUD, so the two columns are the same for now: menus are driven
 * by the touch screen, which is what the game expects on a phone.
 *
 * The right stick is the finger on the look area: a synthetic touch that
 * starts at the screen's centre and accumulates 7 px / 6 px per unit (the
 * Vita port's tuning, in 960x544 space, scaled to the rendering size). MIT.
 */
#include <math.h>
#include <string.h>
#include <switch.h>

#include "rt_pad.h"
#include "util.h"

#include "mc2_keys.h"
#include "mc2.h"

#define AK_BACK          4
#define AK_DPAD_UP       19
#define AK_DPAD_DOWN     20
#define AK_DPAD_LEFT     21
#define AK_DPAD_RIGHT    22
#define AK_DPAD_CENTER   23
#define AK_BUTTON_X      99
#define AK_BUTTON_Y      100
#define AK_BUTTON_L1     102
#define AK_BUTTON_R1     103
#define AK_BUTTON_START  108
#define AK_BUTTON_SELECT 109

#define DEADZONE 0.16f

/* The engine's touch event (glitch::SEvent for a touch), 24 bytes. */
typedef struct {
  int type;       /* 1: touch */
  int pointer_id;
  int x, y;       /* rendering space */
  int reserved;
  int touch_type; /* 0 down, 6 move, 3 up */
} Mc2TouchEvent;

typedef struct {
  u64 button;
  int game, menu;
} KeyMap;

/* The key-code path (what a 1.0.0 build answers to) and the touch path (what
 * 1.0.5 answers to) carry the same actions:
 *   ZR fire  ZL aim  A crouch  Y reload  L switch weapon  R grenade
 *   Plus pause  Minus select  D-pad directions. */
static const KeyMap k_map[] = {
    {HidNpadButton_ZR, AK_BUTTON_R1, AK_BUTTON_R1},
    {HidNpadButton_ZL, AK_BUTTON_L1, AK_BUTTON_L1},
    /* The player's mapping: A crouch, Y reload (the Vita port's square key
     * code), ZL aim, ZR fire, L weapon, R grenade, + pause. */
    {HidNpadButton_A, AK_DPAD_CENTER, AK_DPAD_CENTER},
    {HidNpadButton_X, AK_BUTTON_Y, AK_BUTTON_Y},
    {HidNpadButton_Y, AK_BUTTON_X, AK_BUTTON_X},   /* Vita SQUARE: reload */
    {HidNpadButton_Plus, AK_BACK, AK_BACK},
    {HidNpadButton_Up, AK_DPAD_UP, AK_DPAD_UP},
    {HidNpadButton_Down, AK_DPAD_DOWN, AK_DPAD_DOWN},
    {HidNpadButton_Left, AK_DPAD_LEFT, AK_DPAD_LEFT},
    {HidNpadButton_Right, AK_DPAD_RIGHT, AK_DPAD_RIGHT},
    {HidNpadButton_Minus, AK_BUTTON_SELECT, AK_BUTTON_SELECT},
};
#define NKEYS (sizeof k_map / sizeof k_map[0])

static PadState s_pad;
static Mc2Engine *s_eng;
static int s_started;
static KeyRefs s_keys;
static int s_dx_key, s_dy_key;

/* ---------------------------------------------------------------- keys */
static int g_key_logged;
static void key_send(int code, int down) {
  if (!s_eng || !s_eng->obj)
    return;
  if (g_key_logged < 12) {
    g_key_logged++;
    debugPrintf("[input] key %d %s\n", code, down ? "down" : "up");
  }
  void (*fn)(void *, void *, int) = down ? s_eng->key_down : s_eng->key_up;
  if (fn)
    fn(s_eng->env, s_eng->obj, code);
}

/* Reference counted: two buttons may hold the same code (the bookkeeping is
 * mc2_keys.h, tested on the PC). */
static void key_hold(int code, int on) {
  switch (key_ref_update(&s_keys, code, on)) {
  case KEY_ACT_DOWN: key_send(code, 1); break;
  case KEY_ACT_UP: key_send(code, 0); break;
  default: break;
  }
}

/* A stick's d-pad direction: the new key down before the old one up. */
static void axis_key(float v, int neg, int pos, int *state) {
  int want = v < -0.35f ? neg : (v > 0.35f ? pos : 0);
  if (want == *state)
    return;
  if (*state)
    key_hold(*state, 0);
  if (want)
    key_hold(want, 1);
  *state = want;
}

/* mc3_nx's radial deadzone: below it 0, above it rescaled to 0..1. */
static void deadzone(float *x, float *y) {
  float mag = sqrtf(*x * *x + *y * *y);
  if (mag < DEADZONE) {
    *x = *y = 0.0f;
    return;
  }
  float k = (mag > 1.0f ? 1.0f : (mag - DEADZONE) / (1.0f - DEADZONE)) / mag;
  *x *= k;
  *y *= k;
}

/* ---------------------------------------------------------------- touch */
static int g_touch_logged, g_no_app;
static void touch_send(int id, int x, int y, int type) {
  if (!s_eng || !s_eng->app || !s_eng->on_event) {
    if (g_no_app < 3) {
      g_no_app++;
      debugPrintf("[input] touch dropped: app %p, onEvent %p\n",
                  s_eng ? (void *)s_eng->app : NULL, s_eng ? (void *)s_eng->on_event : NULL);
    }
    return;
  }
  if (g_touch_logged < 80) {
    g_touch_logged++;
    debugPrintf("[input] touch id %d at %d,%d type %d -> app %p\n", id, x, y, type,
                (void *)s_eng->app);
    /* One line per source, so a source that never fires is obvious. */
    {
      static unsigned seen;
      if (id >= 0 && id < 32 && !(seen & (1u << id))) {
        seen |= 1u << id;
        debugPrintf("[input] first touch from source %d (%s)\n", id,
                    id == 0 ? "panel" : id == 1 ? "look stick" : id == 2 ? "move stick"
                                                            : "button");
      }
    }
  }
  if (s_eng->touch_enabled)
    *s_eng->touch_enabled = 1;
  Mc2TouchEvent ev = {
      .type = 1, .pointer_id = id, .x = x, .y = y, .reserved = 0, .touch_type = type};
  s_eng->on_event(s_eng->app, &ev);
}

/* The right stick as a finger on the look area: a touch that starts at three
 * quarters across (the Vita port's 720 of 960) and half way down, moves by the
 * stick each frame, and restarts when it would leave the area. */
#define LOOK_ID 1

static int look_active;
static int look_idle;
static float look_x, look_y;

static void look_touch(float rx, float ry) {
  const float w = (float)g_mc2_screen_w, h = (float)g_mc2_screen_h;
  const float start_x = w * 0.75f, start_y = h * 0.5f;
  const float min_x = w * 0.52f, max_x = w * 0.979f;
  const float min_y = h * 0.044f, max_y = h * 0.956f;

  float sp = g_mc2_cfg.look_speed > 0.0f ? g_mc2_cfg.look_speed : 1.0f;
  float dx = rx * 7.0f * sp * (w / 960.0f);
  float dy = (g_mc2_cfg.invert_y ? -ry : ry) * 6.0f * sp * (h / 544.0f);

  /* A finger that stops moving is lifted after a few frames: the engine's
   * touch screen only sees movement inside its area, and a touch that stays
   * down for ever would be a finger held on the screen. */
  if (dx == 0.0f && dy == 0.0f) {
    if (look_active && ++look_idle >= 3) {
      touch_send(LOOK_ID, (int)look_x, (int)look_y, 3);
      look_active = 0;
      look_idle = 0;
    }
    return;
  }
  look_idle = 0;

  if (!look_active) {
    look_x = start_x;
    look_y = start_y;
    touch_send(LOOK_ID, (int)look_x, (int)look_y, 0);
    look_active = 1;
  }

  look_x += dx;
  look_y += dy;
  if (look_x < min_x || look_x > max_x || look_y < min_y || look_y > max_y) {
    touch_send(LOOK_ID, (int)look_x, (int)look_y, 3);
    look_x = start_x;
    look_y = start_y;
    touch_send(LOOK_ID, (int)look_x, (int)look_y, 0);
    return;
  }
  touch_send(LOOK_ID, (int)look_x, (int)look_y, 6);
}

/* The handheld's own panel (1280x720 in either mode) -> rendering space. */
static int s_touch_down, s_last_x, s_last_y;

static void touch_screen(void) {
  HidTouchScreenState st;
  memset(&st, 0, sizeof st);
  /* hidGetTouchScreenStates returns the number of states it wrote (0 = the
   * panel reports nothing, 1 = a state), not a Result: testing it with
   * R_FAILED treated a real touch as an error and returned before reading it.
   * That is why touching the panel did nothing. */
  size_t got = hidGetTouchScreenStates(&st, 1);
  if (got == 0 || !g_mc2_cfg.touch)
    st.count = 0;
  if (st.count > 0) {
    static int seen;
    if (!seen++) debugPrintf("[input] panel touch seen (%d contact(s))\n", (int)st.count);
    int x = (int)st.touches[0].x * g_mc2_screen_w / 1280;
    int y = (int)st.touches[0].y * g_mc2_screen_h / 720;
    s_last_x = x;
    s_last_y = y;
    touch_send(0, x, y, s_touch_down ? 6 : 0);
    s_touch_down = 1;
  } else if (s_touch_down) {
    /* The lift goes where the finger was. The engine resolves a tap on
     * touchEnded(x, y) (TouchScreenIPhone reads x and y in the type-3 branch
     * too), so a lift at (0, 0) lands in the top-left corner and no button
     * ever activates -- which is exactly what "the menus do not respond"
     * looked like. */
    touch_send(0, s_last_x, s_last_y, 3);
    s_touch_down = 0;
  }
}


/* ------------------------------------------------------- virtual thumbstick
 * The 1.0.5 build stubs key-down (appOnKeyDown is `bx lr`), so walking cannot
 * come from Android key codes: its movement control is the on-screen
 * thumbstick, which the HUD drives from touches (HUDEngine::CollideCursor).
 * So the left stick becomes a finger that holds the stick's centre and
 * drags it by the stick's deflection -- the same trick the right stick
 * already plays on the look area.
 *
 * The centre and radius are the design-space values (960x544), scaled to the
 * rendering size. They are a guess until a frame capture shows where the HUD
 * draws the stick; MC2_STICK_* is the one place to correct them. */
/* The space the HUD controls live in: the screen, but never more than the HD
 * stage (1600x900). At 720p the engine lays them out over the 1280-wide screen
 * (measured: the grenade box centres on 647,365); on the HD branch it keeps
 * them in the 1600x900 stage, so at 1080p a screen-scaled touch misses by 20%. */
static float hud_space_w(void) { return (float)g_mc2_screen_w; }
static float hud_space_h(void) { return (float)g_mc2_screen_h; }

#define MC2_STICK_ID     2
#ifndef MC2_STICK_CX
/* Measured from a frame capture (capture-001.bmp): the thumbstick's control
 * box is x 60..260, y 480..660 at 1280x720, i.e. a centre of (128, 475) in the
 * 1024x600 design space. The first guess put the centre on the box's top edge,
 * so pushing up left the control and the engine read the drag as camera. */
#define MC2_STICK_CX     128.0f
#define MC2_STICK_CY     475.0f
#define MC2_STICK_RADIUS 88.0f
#endif

static int vs_active;
static int vs_idle;
static float vs_x, vs_y;

static void virtual_stick(float lx, float ly) {
  const float w = (float)g_mc2_screen_w, h = (float)g_mc2_screen_h;
  const float cx = MC2_STICK_CX * w / 1024.0f, cy = MC2_STICK_CY * h / 600.0f;
  const float r = MC2_STICK_RADIUS * h / 600.0f;

  if (lx * lx + ly * ly > 0.04f) {
    vs_idle = 0;
    if (!vs_active) {
      vs_x = cx;
      vs_y = cy;
      touch_send(MC2_STICK_ID, (int)vs_x, (int)vs_y, 0);
      vs_active = 1;
    }
    float tx = cx + lx * r, ty = cy - ly * r; /* screen y grows downwards */
    vs_x = tx;
    vs_y = ty;
    touch_send(MC2_STICK_ID, (int)tx, (int)ty, 6);
    return;
  }
  /* Lifting waits a few frames: a dip between two samples used to release and
   * press the pointer again, and the engine ignores a pointer that goes down
   * again at once -- which is why the stick only worked for a moment. */
  if (vs_active && ++vs_idle >= 6) {
    touch_send(MC2_STICK_ID, (int)vs_x, (int)vs_y, 3);
    vs_active = 0;
  }
}

/* ------------------------------------------------------ touch buttons
 * The 1.0.5 build has no keyboard: its actions are HUD controls drawn on the
 * screen (crouch, iron_sight, grenadeThrow, weapon_selector ... in the HUD
 * data) and driven by touches through HUDEngine::CollideCursor. So a pad
 * button becomes a tap on that control: down on press, up on release, at the
 * same point -- the same shape as the thumbstick above.
 *
 * Coordinates are design-space (960x544) and are the one thing to correct:
 * they come from where the HUD draws each control. */
typedef struct {
  u64 button;
  int id;   /* touch pointer id: one per control */
  float x, y;
  const char *name;
} TouchButton;

/* The positions come from the HUD data (menus/HUDs/HUD1.array: every button
 * control record ends with its x and y in the 1024x600 design space):
 *   iron_sight (990,566)  Fire (944,480)  crouch (33,572)
 *   Weapon0/1 (762,489)  GrenadeThrowback (762,528)  skip_hints (512,543)
 *   grenadeThrow drags from (512, 300). */
static const TouchButton k_touch_buttons[] = {
    {HidNpadButton_ZR, 11, 944.0f, 480.0f, "Fire"},
    {HidNpadButton_ZL, 12, 990.0f, 566.0f, "iron_sight"},
    {HidNpadButton_A, 16, 33.0f, 572.0f, "crouch"},
    {HidNpadButton_L, 14, 762.0f, 489.0f, "Weapon0"},
    {HidNpadButton_R, 15, 762.0f, 528.0f, "GrenadeThrowback"},
    {HidNpadButton_B, 17, 762.0f, 489.0f, "Weapon1"},
};
#define NTOUCHBTN (sizeof k_touch_buttons / sizeof k_touch_buttons[0])

/* ------------------------------------------------------------- gestures
 * The weapon widget in the top-right corner is touched, not tapped: a short
 * press reloads and a horizontal swipe switches weapon. So a button can need
 * a touch that moves before it lifts, which is what these are for -- a swipe
 * goes down at the icon, slides sideways over a few frames, and lifts at the
 * end; a tap is the same thing with no travel.
 *
 * Coordinates are design space (1024x600), like k_touch_buttons. */
typedef struct {
  int id;        /* touch pointer id */
  int active;
  float x0, y0;  /* where the finger goes down */
  float x1, y1;  /* where it lifts */
  int frames;    /* how long the whole gesture takes */
  int frame;
} Gesture;

#define NGESTURES 3
static Gesture s_gest[NGESTURES];

static void gesture_start(int slot, int id, float x0, float y0, float x1, float y1, int frames) {
  if (slot < 0 || slot >= NGESTURES)
    return;
  Gesture *g = &s_gest[slot];
  g->id = id;
  g->x0 = x0 * hud_space_w() / 1024.0f;
  g->y0 = y0 * hud_space_h() / 600.0f;
  g->x1 = x1 * hud_space_w() / 1024.0f;
  g->y1 = y1 * hud_space_h() / 600.0f;
  g->frames = frames < 3 ? 3 : frames;
  g->frame = 0;
  g->active = 1;
}

/* One step of every running gesture; called once a frame from the poll. */
static void gesture_tick(void) {
  for (int i = 0; i < NGESTURES; i++) {
    Gesture *g = &s_gest[i];
    if (!g->active)
      continue;
    const float t = (float)g->frame / (float)g->frames;
    const int x = (int)(g->x0 + (g->x1 - g->x0) * t);
    const int y = (int)(g->y0 + (g->y1 - g->y0) * t);
    if (g->frame == 0)
      touch_send(g->id, x, y, 0);           /* down */
    else if (g->frame < g->frames)
      touch_send(g->id, x, y, 6);           /* move */
    else {
      touch_send(g->id, x, y, 3);           /* lift */
      g->active = 0;
      continue;
    }
    g->frame++;
  }
}

/* The weapon widget in the top-right corner (measured at design 944, 22):
 * a short press on the rifle icon reloads, and dragging the icon sideways
 * switches weapon -- which is how the phone build does both, so the pad sends
 * the same gestures instead of inventing key codes for them. */
#define MC2_WEAPON_X 944.0f
#define MC2_WEAPON_Y 22.0f
#define MC2_WEAPON_SWIPE 60.0f

static const struct {
  u64 button;
  int slot;
  int id;
  float dx;      /* how far the finger travels */
  int frames;
} k_weapon_gestures[] = {
    {HidNpadButton_Y, 0, 18, 0.0f, 3},                    /* tap: reload */
    {HidNpadButton_Left, 1, 19, -MC2_WEAPON_SWIPE, 6},    /* swipe: previous */
    {HidNpadButton_Right, 2, 20, MC2_WEAPON_SWIPE, 6},    /* swipe: next */
};
#define NWEAPON (sizeof k_weapon_gestures / sizeof k_weapon_gestures[0])

static void touch_button(int i, int down) {
  const TouchButton *b = &k_touch_buttons[i];
  int x = (int)(b->x * hud_space_w() / 1024.0f);
  int y = (int)(b->y * hud_space_h() / 600.0f);
  touch_send(b->id, x, y, down ? 0 : 3);
}
/* ---------------------------------------------------------------- API */
void mc2_input_init(void) {
  /* Eight player slots plus the console's own Joy-Cons: which slot a
   * controller lands in is hid's business (a Pro Controller docked is player
   * 1, the attached Joy-Cons are the handheld slot, a lone Joy-Con is a
   * player slot of its own), and this is a single-player game, so every
   * source is read as one. A PadState made for player 1 alone reads nothing
   * in handheld -- that is what made every button come back 0 while the touch
   * screen (a separate LIFO) worked. */
  Result rc = rt_pad_setup(8, 1);
  debugPrintf("[input] rt_pad_setup -> 0x%x\n", rc);
  u64 mask = BITL(HidNpadIdType_Handheld);
  for (int i = 0; i < 8; i++)
    mask |= BITL((u32)i);
  padInitializeWithMask(&s_pad, mask);
  hidInitializeTouchScreen();
  s_started = 1;
}

void mc2_input_poll(Mc2Engine *eng) {
  if (!s_started)
    return;
  s_eng = eng;

  /* For the first ten seconds, what the controllers and the panel actually
   * report, once a second: this is what separates "the player did not touch
   * anything" from "hid never reports a touch". */
  {
    static unsigned ticks;
    static HidTouchScreenState probe;
    ticks++;
    if (ticks % 60 == 0 && ticks <= 600) {
      memset(&probe, 0, sizeof probe);
      size_t got = hidGetTouchScreenStates(&probe, 1);
      int n = got ? (int)probe.count : 0;
      float px[4] = {0, 0, 0, 0};
      padUpdate(&s_pad);
      u64 held = rt_pad_read(&s_pad, px);
      debugPrintf("[input] poll: touches %d, buttons 0x%llx, sticks %.2f %.2f %.2f %.2f\n", n,
                  (unsigned long long)held, (double)px[0], (double)px[1], (double)px[2],
                  (double)px[3]);
    }
  }

  /* The renderer may clear the flag every frame (the PS Vita port found it
   * did), so it is set again before each one: without it the engine drops
   * every touch -- including the right stick's look. */
  if (eng && eng->touch_enabled && g_mc2_cfg.touch)
    *eng->touch_enabled = 1;
  /* The engine is an Xperia Play game: "slide up" means the gamepad is out and
   * the touch HUD takes over. Keeping it at 0 keeps the physical-key path --
   * the one where key-down is implemented -- and hides the on-screen stick and
   * fire button, which is what the Vita port does. */
  if (eng->slide)
    *eng->slide = 0;
  padUpdate(&s_pad);
  float sticks[4] = {0, 0, 0, 0};
  u64 held = rt_pad_read(&s_pad, sticks);
  static u64 prev;

  /* The first time the pad reports anything, whenever that is: the ten-second
   * sampling above only covers the menus' arrival. */
  {
    static int first;
    if (!first && (held || fabsf(sticks[0]) > 0.3f || fabsf(sticks[1]) > 0.3f ||
                   fabsf(sticks[2]) > 0.3f || fabsf(sticks[3]) > 0.3f)) {
      first = 1;
      debugPrintf("[input] first pad input: buttons 0x%llx sticks %.2f %.2f %.2f %.2f (%s)\n",
                  (unsigned long long)held, (double)sticks[0], (double)sticks[1],
                  (double)sticks[2], (double)sticks[3], rt_pad_style_name(padGetStyleSet(&s_pad)));
    }
  }

  /* Menus are touch-driven in this game, so one column serves both. */
  for (unsigned i = 0; i < NKEYS; i++) {
    int code = k_map[i].game;
    int was = (prev & k_map[i].button) != 0, now = (held & k_map[i].button) != 0;
    if (now != was)
      key_hold(code, now);
  }
  /* The same buttons as taps on the on-screen controls: the 1.0.5 build has
   * no keyboard, so this is the path that works there (the key codes above
   * are what a 1.0.0 build uses). */
  static int btn_logged;
  for (unsigned i = 0; i < NTOUCHBTN; i++) {
    int was = (prev & k_touch_buttons[i].button) != 0;
    int now = (held & k_touch_buttons[i].button) != 0;
    if (now == was)
      continue;
    touch_button((int)i, now);
    if (btn_logged < 14) {
      btn_logged++;
      debugPrintf("[input] button %s %s -> touch at %.0f,%.0f\n", k_touch_buttons[i].name,
                  now ? "down" : "up", (double)k_touch_buttons[i].x,
                  (double)k_touch_buttons[i].y);
    }
  }
  /* The weapon widget: press to reload, drag sideways to switch. */
  for (unsigned i = 0; i < NWEAPON; i++) {
    const u64 button = k_weapon_gestures[i].button;
    if (((prev & button) != 0) || ((held & button) == 0))
      continue;
    gesture_start(k_weapon_gestures[i].slot, k_weapon_gestures[i].id, MC2_WEAPON_X,
                  MC2_WEAPON_Y, MC2_WEAPON_X + k_weapon_gestures[i].dx, MC2_WEAPON_Y,
                  k_weapon_gestures[i].frames);
  }
  prev = held;

  deadzone(&sticks[0], &sticks[1]);
  deadzone(&sticks[2], &sticks[3]);
  axis_key(sticks[0], AK_DPAD_LEFT, AK_DPAD_RIGHT, &s_dx_key);
  axis_key(sticks[1], AK_DPAD_DOWN, AK_DPAD_UP, &s_dy_key);
  /* The left stick walks: as key codes on a build that implements key-down
   * (1.0.0), and as a finger on the on-screen thumbstick on one that stubs it
   * (1.0.5). Both are sent; each build uses the path it has. */
  gesture_tick();
  virtual_stick(sticks[0], sticks[1]);
  look_touch(sticks[2], sticks[3]);
  touch_screen();

  /* R + L + Plus: save the next frame as capture-NNN.bmp in the game folder,
   * so a black screen can be looked at without a capture card. */
  static int combo;
  const u64 capture_combo = HidNpadButton_R | HidNpadButton_L | HidNpadButton_Minus;
  int now = (held & capture_combo) == capture_combo;
  if (now && !combo)
    mc2_gl_capture();
  combo = now;
}
