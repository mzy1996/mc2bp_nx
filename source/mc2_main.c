/* mc2_main.c -- Modern Combat 2: Black Pegasus on android32: from the player's
 * APK to the engine's frame loop, for any of the known Android builds.
 *
 * What the Java activity does on a phone, in the order the PS Vita port
 * (MC2BPegasus-Vita source/main.c) found to work -- the engine has no
 * JNI_OnLoad and no android_main, so the sequence is ours:
 *
 *   Game.nativeGetInfo(country, build, device, androidRelease)
 *   GameRenderer.nativeInit(textureProfile, width, height, "1.0.0")
 *   GLMediaPlayer.nativeInit(0)
 *   Game.nativeInit()                     <- the engine's main init
 *   GameRenderer.nativeResize(width, height)
 *   GameGLSurfaceView.nativeResume()
 *   then one GameRenderer.nativeRender() per frame.
 *
 * The 1.0.x builds export those under
 * Java_com_gameloft_android_GAND_GloftBPHP_ML_ in both supported builds; the
 * port looks for it before anything else, which also tells a wrong library
 * apart. MIT.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <switch.h>

#include "dcr_boost.h"
#include "dcr_path.h"
#include "dcr_setup.h"
#include "error.h"
#include "jni.h"
#include "port_config.h"
#include "rt_applet.h"
#include "rt_boot.h"
#include "rt_apkfind.h"
#include "rt_pad.h"
#include "rt_cfg.h"
#include "rt_window.h"
#include "so_util.h"
#include "util.h"

#include "mc2.h"

/* The crosshair is several controls -- a centre dot and the arms -- each with its
 * own AnimObject. Every one of them is written from HUDControl::DisplaceRelative
 * ToAnchor, so that caller is the signal: whatever it writes is a crosshair
 * piece, and remembering those objects lets their drawing be shifted by identity
 * from then on, including while auto-aim drags the crosshair onto a target. */
static void *g_reticle_anims[24];
static unsigned g_reticle_count;

so_module g_mc2_mod;
static unsigned long g_lib_size; /* which engine build: 6394280 = 1.0.0, 7931887 = 1.0.5 */

/* ---------------------------------------------------------------- setup */
static const char *const k_libs[] = {MC2_LIB};

const RtSetupPlan port_setup_plan = {
    .libs = k_libs,
    .nlibs = 1,
    .apk_requirement = "Modern Combat 2: Black Pegasus for armeabi-v7a",
    .libs_p0 = 0,
    .libs_p1 = 150,
    .steps = NULL,
    .nsteps = 0,
};

const char *port_apk_help(void) {
  return "Copy an APK of your own Modern Combat 2 to /switch/" PORT_NAME "/\n"
         "(any name; it must contain lib/armeabi-v7a/" MC2_LIB "), and the game's data to\n"
         "/switch/" PORT_NAME "/gameloft/games/GloftBPHP/data/\n"
         "(2d/3d.pak and .header, Constants.bin, Res.array, audio/, menus/, intro/).";
}

/* The builds this port runs, keyed by the Java namespace each exports.
 * 1.0.0 and 1.0.5 share GAND.GloftBPHP.ML; 1.2.7 is ANMP.GloftBPHM.ML and has
 * its own data folder. Which one is present is decided from the library, so
 * one NRO serves every build and the data folders can sit side by side. */
typedef struct {
  const char *pfx;   /* symbol prefix, trailing underscore included */
  const char *pkg;   /* Java package, slashes, no trailing slash */
  const char *data;  /* data folder under the game root */
  const char *label;
} Mc2Build;

static const Mc2Build k_builds[] = {
    {"Java_com_gameloft_android_GAND_GloftBPHP_ML_",
     "com/gameloft/android/GAND/GloftBPHP/ML", "gameloft/games/GloftBPHP/data",
     "1.0.0 / 1.0.5"},
    {"Java_com_gameloft_android_ANMP_GloftBPHM_ML_",
     "com/gameloft/android/ANMP/GloftBPHM/ML",
     "Android/data/com.gameloft.android.ANMP.GloftBPHM.ML/files", "1.2.7"},
};
#define NBUILDS (sizeof k_builds / sizeof k_builds[0])
static const Mc2Build *s_build;
/* What the engine is told its external files directory is (mc2_jni.c). */
const char *g_mc2_sd_path = "/sdcard/gameloft/games/GloftBPHP/";

const char *g_mc2_data_dir;
int g_mc2_screen_w = 1280, g_mc2_screen_h = 720;

static int has_file(const char *dir, const char *name) {
  char path[DCR_PATH_MAX];
  snprintf(path, sizeof path, "%s/%s/%s", dcr_game_root(), dir, name);
  return rt_file_size(path) > 0;
}

/* The data folder the engine reads: checked once before the library loads, so
 * a missing or misplaced copy is a named error instead of a crash later. */
static int dir_complete(const char *dir) {
  /* The store layout puts the game data straight in the files folder; the
   * older one has a data/ below it. Both are accepted. */
  return (has_file(dir, "Constants.bin") && has_file(dir, "3d.pak") && has_file(dir, "2d.pak")) ||
         (has_file(dir, "data/Constants.bin") && has_file(dir, "data/3d.pak") &&
          has_file(dir, "data/2d.pak"));
}

static void pick_data_dir(void) {
  /* The folder of the library that was found, then any other that is complete:
   * a 1.0.5 library with only 1.2.7 data still boots, and says which it used. */
  if (s_build && dir_complete(s_build->data))
    g_mc2_data_dir = s_build->data;
  /* The store build's data is also accepted where the older releases kept it,
   * so a folder copied from an APK's assets works either way. */
  if (!g_mc2_data_dir && s_build && s_build == &k_builds[1] && dir_complete("gameloft/games/GloftBPHM/data"))
    g_mc2_data_dir = "gameloft/games/GloftBPHM/data";
  for (unsigned i = 0; i < NBUILDS && !g_mc2_data_dir; i++)
    if (dir_complete(k_builds[i].data))
      g_mc2_data_dir = k_builds[i].data;
  if (g_mc2_data_dir) {
    debugPrintf("[mc2] data: %s\n", g_mc2_data_dir);
    return;
  }
  fatal_error("The game's data is missing or incomplete. It needs at least\n"
              "Constants.bin, 2d.pak and 3d.pak in one of:\n"
              "  %s/%s/\n  %s/%s/\n\n%s",
              dcr_game_root(), k_builds[0].data, dcr_game_root(), k_builds[1].data,
              port_apk_help());
}

/* The APK is whichever the runtime finds first (the port's role table prefers
 * "Modern Combat 2.apk"); there is no query at boot any more. */
int port_after_apk_find(void) { return 0; }

/* ------------------------------------------------------------ engine patch
 * Applied between so_map_writable() and so_finalize(): the image is writable at
 * its final addresses there, and read-only afterwards.
 *
 * (a) The HUD rectangle constants: the engine keeps the HUD rectangle wider than
 *     the screen, and the crosshair is placed at screenWidth/2 inside it, which
 *     is what pushes it right.
 * (b) The reticle's own ratios, forced to 1.0 as a second line of defence.
 * (c) A logging hook on HUDControl::SetAbsolutePosition, to see which control is
 *     handed the screen centre and what value it is given.
 */
/* Fix the HUD rectangle itself, at the moment it is being used.
 *
 * The offset comes from Hud::GetAbsPixelsPositionForReticle multiplying the
 * design position by (HUD rectangle / screen). That function is inlined at every
 * call site, so hooking the symbol does nothing. Its inputs, though, are data:
 * the rectangle is 1600x900 on a 1280x720 screen -- screen * 1.25 -- and it is
 * computed at run time, which is why scanning for the constants at load found
 * nothing. The rectangle lives in the module's writable data, so the first time
 * the crosshair is written (the rectangle certainly exists by then) it is
 * searched for and brought down to the screen size. After that the ratio is
 * 1.0, and the stored value, the draw and the aiming code all agree at 640.
 */
/* Shots always leave from the middle of the screen; the engine draws the
 * crosshair from a position it displaces by a fixed 160 px. Shifting the value
 * handed to the draw -- and only that value -- puts the crosshair where the
 * bullets actually go, and keying on the AnimObject keeps it working while
 * auto-aim moves the crosshair around. */
static float g_reticle_ref_x, g_reticle_ref_y; /* where the engine puts the dot */
static int g_reticle_ref_valid;

static void mc2_set_position(void *obj, float x, float y, float z) {
  int in_list = 0;
  for (unsigned i = 0; i < g_reticle_count; i++)
    if (g_reticle_anims[i] == obj)
      in_list = 1;

  if (in_list && g_mc2_screen_w > 0) {
    g_reticle_ref_x = x;
    g_reticle_ref_y = y;
    g_reticle_ref_valid = 1;
    x -= (float)g_mc2_screen_w / 8.0f;
  } else if (g_reticle_ref_valid && g_mc2_screen_w > 0) {
    const float dx = x - g_reticle_ref_x;
    const float dy = y - g_reticle_ref_y;
    if (dx > -90.0f && dx < 90.0f && dy > -80.0f && dy < 80.0f) {
      /* A crosshair arm: shift it now and take it into the table, so from the
       * next frame on the write-side correction handles it and the drawing side
       * stops touching it. */
      /* Five is what the crosshair is made of: the dot and four arms. Anything
       * beyond that is another HUD element that happened to be drawn nearby, and
       * registering it drags it along (the grenade counter's digits were). */
      if (g_reticle_count < 6) {
        g_reticle_anims[g_reticle_count++] = obj;
        debugPrintf("[aim] crosshair piece %u registered from the draw side\n", g_reticle_count);
      }
      x -= (float)g_mc2_screen_w / 8.0f;
    }
  }
  *(float *)((char *)obj + 4) = x;
  *(float *)((char *)obj + 8) = y;
  *(float *)((char *)obj + 12) = z;
}

static void *final_addr(void *p) {
  uintptr_t a = (uintptr_t)p & ~(uintptr_t)1;
  const uintptr_t lb = (uintptr_t)g_mc2_mod.load_base;
  const uintptr_t lv = (uintptr_t)g_mc2_mod.load_virtbase;
  const uintptr_t n = g_mc2_mod.load_size;
  if (!a)
    return NULL;
  if (a >= lv && a < lv + n)
    return (void *)a;
  if (a >= lb && a < lb + n)
    a = lv + (a - lb);
  return (void *)a;
}

static int plausible(const void *p) {
  const uintptr_t a = (uintptr_t)p;
  return a > 0x1000 && !(a & 3) && a < 0x80000000u;
}

/* The HUD rectangle, reached the way the engine reaches it.
 *
 * glitch::video::CCommonGLDriverBase::set2DProjection builds the HUD's
 * projection from a rectangle object: width = [obj+0x1C] - [obj+0x14], height =
 * [obj+0x20] - [obj+0x18]. That object is 1600x900 on a 1280x720 screen, which
 * is why the HUD is laid out on a basis 1.25 times wider than the screen -- the
 * crosshair ends up at 800 instead of 640 while the shots follow the layout
 * value. Setting the rectangle to the screen size makes every consumer agree:
 * the layout ratio becomes 1.0, the 2D projection becomes 1:1, and the drawn
 * crosshair, the stored position and the bullet path are all 640.
 *
 * Three chains are tried because the driver can be reached from more than one
 * place; the one whose rectangle actually reads 1600x900 is the right one. */
static void patch_hud_rect(void *unused) {
  /* The HUD is laid out before the Application pointer is published, so the
   * first few attempts see NULL there. The crosshair is written every frame,
   * so keep trying until it appears (with a ceiling so a failure is not silent
   * forever). */
  static int done, tries;
  if (done)
    return;
  if (++tries > 900) {
    done = 1;
    debugPrintf("[aim] giving up on the rectangle after %d tries\n", tries);
    return;
  }
  (void)unused;

  void **slot = (void **)final_addr((void *)so_try_find_addr_rx(&g_mc2_mod, "app"));
  void *app = (slot && plausible(slot) && plausible(*slot)) ? *slot : NULL;
  if (!plausible(app))
    return; /* not published yet: try again next frame */
  debugPrintf("[aim] app %p (try %d)\n", app, tries);

  void *cand[3] = {NULL, NULL, NULL};
  if (plausible(app)) {
    /* Application -> VideoDriver -> ... (the chain GetAbsPixelsPosition uses) */
    void *p1 = *(void **)((char *)app + 72);
    if (plausible(p1)) {
      void *p2 = *(void **)((char *)p1 + 16);
      if (plausible(p2)) {
        void *p3 = *(void **)((char *)p2 + 204);
        if (plausible(p3))
          cand[0] = *(void **)((char *)p3 - 4);
      }
      /* Application -> driver -> [0xCC] -> [-4] (what set2DProjection does) */
      void *p3 = *(void **)((char *)p1 + 204);
      if (plausible(p3))
        cand[1] = *(void **)((char *)p3 - 4);
    }
  }

  for (int i = 0; i < 2; i++) {
    if (!plausible(cand[i]))
      continue;
    /* The rectangle holds ints: set2DProjection subtracts them as integers and
     * only then converts to float (vcvt.f32.s32), which is why reading the
     * fields as floats printed 0.0. */
    const int x0 = *(int *)((char *)cand[i] + 0x14);
    const int y0 = *(int *)((char *)cand[i] + 0x18);
    const int x1 = *(int *)((char *)cand[i] + 0x1C);
    const int y1 = *(int *)((char *)cand[i] + 0x20);
    const int w = x1 - x0;
    const int h = y1 - y0;
    debugPrintf("[aim] chain %d -> %p  rect %dx%d (%d,%d)-(%d,%d)\n", i, cand[i], w, h, x0, y0, x1,
                y1);
    if (w > 50 && w < 8000 && h > 50 && h < 8000) {
      *(int *)((char *)cand[i] + 0x1C) = x0 + g_mc2_screen_w;
      *(int *)((char *)cand[i] + 0x20) = y0 + g_mc2_screen_h;
      debugPrintf("[aim] rect set to %dx%d\n", g_mc2_screen_w, g_mc2_screen_h);
      done = 1;
      return;
    }
  }
  debugPrintf("[aim] no usable rectangle found\n");
}

/* HUDControl::SetAbsolutePosition, reimplemented: store pos - offset. The write
 * is what says the HUD is live, so the rectangle is patched from here. */
static unsigned g_caller_r5, g_caller_r6, g_caller_s18;

static void mc2_set_absolute(void *self, const float *pos) {
  /* DisplaceRelativeToAnchor keeps the anchor in r5, its int argument in r6 and
   * its float argument in s18; those are still live when it calls us. Capture
   * them before anything else clobbers the registers. */
  {
    unsigned r5v, r6v, s18v;
    __asm__ volatile("mov %0, r5" : "=r"(r5v));
    __asm__ volatile("mov %0, r6" : "=r"(r6v));
    __asm__ volatile("vmov %0, s18" : "=r"(s18v));
    g_caller_r5 = r5v;
    g_caller_r6 = r6v;
    g_caller_s18 = s18v;
  }
  {
    const uintptr_t lr = (uintptr_t)__builtin_return_address(0);
    const unsigned off = (unsigned)(lr - (uintptr_t)g_mc2_mod.load_virtbase);
    const float wd = (float)g_mc2_screen_w;
    const float hd = (float)g_mc2_screen_h;
    /* DisplaceRelativeToAnchor moves several controls, not only the crosshair --
     * a left-hand HUD element at x = 86 goes through it too. So the caller is
     * necessary but not sufficient: the control also has to sit in the middle of
     * the screen, which the crosshair always does (auto-aim moves it by tens of
     * pixels at most) and that left element never does. */
    const int central = wd > 0.0f && pos[0] > wd * 0.35f && pos[0] < wd * 0.75f &&
                        pos[1] > hd * 0.25f && pos[1] < hd * 0.75f;
    /* The crosshair reaches this function either directly from
     * DisplaceRelativeToAnchor (0x251a6d) or through the vector2d overload it
     * calls (0x252277). Both are needed; the central-position test keeps the
     * left-hand HUD element, which also comes through them, out. */
    const int from_displace = off == 0x251a6du || off == 0x252277u;
    if (from_displace && central) {
      void *anim = *(void **)((char *)self + 24);
      if (anim) {
        unsigned i = 0;
        for (; i < g_reticle_count; i++)
          if (g_reticle_anims[i] == anim)
            break;
        if (i == g_reticle_count && g_reticle_count < 24) {
          g_reticle_anims[g_reticle_count++] = anim;
          debugPrintf("[aim] crosshair piece %u: anim %p (caller +0x%x)\n", g_reticle_count, anim,
                      off);
        }
      }
    }
  }
  const float off_x = *(const float *)((const char *)self + 0xFC);
  const float off_y = *(const float *)((const char *)self + 0x100);
  const float w = (float)g_mc2_screen_w;
  const float h = (float)g_mc2_screen_h;
  if (w > 0.0f && pos[1] == h / 2.0f && pos[0] == (w * w) / 2048.0f) {
    /* The caller is what decides the 800; its address says where in the engine
     * to look. Logged once. */
    static int who;
    if (who < 4) {
      who++;
      const uintptr_t lr = (uintptr_t)__builtin_return_address(0);
      const float s18f = *(const float *)&g_caller_s18;
      float ax = 0.0f, ay = 0.0f;
      if (g_caller_r5 > 0x1000 && !(g_caller_r5 & 3)) {
        ax = *(const float *)(g_caller_r5 + 0xDC) + *(const float *)(g_caller_r5 + 0xFC);
        ay = *(const float *)(g_caller_r5 + 0xE0) + *(const float *)(g_caller_r5 + 0x100);
      }
      debugPrintf("[aim] written by +0x%x  anchor %p at (%.1f, %.1f)  int %u  float %.3f\n",
                  (unsigned)(lr - (uintptr_t)g_mc2_mod.load_virtbase), (void *)(uintptr_t)g_caller_r5,
                  ax, ay, g_caller_r6, s18f);
    }
    patch_hud_rect(self);
  }
  const float cx = pos[0];
  *(float *)((char *)self + 0xDC) = cx - off_x;
  *(float *)((char *)self + 0xE0) = pos[1] - off_y;
}

static void install_render_hook(void) {
  void *setabs = final_addr(
      (void *)so_try_find_addr_rx(&g_mc2_mod, "_ZN10HUDControl19SetAbsolutePositionEN6glitch4core10position2dIfEE"));
  if (!setabs) {
    debugPrintf("[aim] SetAbsolutePosition not found\n");
    return;
  }
  void *setpos =
      final_addr((void *)so_try_find_addr_rx(&g_mc2_mod, "_ZN10AnimObject11SetPositionEfff"));
  if (setpos) {
    uint16_t *stub2 = (uint16_t *)setpos;
    stub2[0] = 0xF8DF;
    stub2[1] = 0xF000;
    *(uint32_t *)(stub2 + 2) = (uint32_t)(uintptr_t)mc2_set_position;
    debugPrintf("[draw] SetPosition hooked at %p\n", setpos);
  }
  uint16_t *stub = (uint16_t *)setabs;
  stub[0] = 0xF8DF;
  stub[1] = 0xF000;
  *(uint32_t *)(stub + 2) = (uint32_t)(uintptr_t)mc2_set_absolute;
  debugPrintf("[aim] HUD rectangle fix armed at %p\n", setabs);
}

static void patch_reticle_scale(void) {
  unsigned char *mem = (unsigned char *)g_mc2_mod.load_virtbase;
  const size_t size = (size_t)g_mc2_mod.load_size;
  unsigned nfix = 0;
  for (size_t i = 0; i + 4 <= size; i += 4) {
    float *f = (float *)(mem + i);
    int *v = (int *)(mem + i);
    if (*f == 1600.0f) {
      *f = 1280.0f;
      nfix++;
    } else if (*f == 900.0f) {
      *f = 720.0f;
      nfix++;
    } else if (*v == 1600) {
      *v = 1280;
      nfix++;
    } else if (*v == 900) {
      *v = 720;
      nfix++;
    }
  }

  void *fn = (void *)so_try_find_addr_rx(&g_mc2_mod, "_ZNK3Hud30GetAbsPixelsPositionForReticleEv");
  if (fn) {
    unsigned char *base = (unsigned char *)((uintptr_t)fn & ~(uintptr_t)1);
    const uintptr_t lb = (uintptr_t)g_mc2_mod.load_base;
    if ((uintptr_t)base >= lb && (uintptr_t)base < lb + g_mc2_mod.load_size)
      base = (unsigned char *)((uintptr_t)g_mc2_mod.load_virtbase +
                               ((uintptr_t)base - lb));
    base[0x48 + 2] = 0x07;
    base[0x5C + 2] = 0x07;
  }

  install_render_hook();
  debugPrintf("[patch] writable-phase patches: %u constants, reticle %s\n", nfix,
              fn ? "ok" : "missing");
}

int port_load(const char *apk) {
  /* Whatever library an earlier run took out of a different APK goes first:
   * the setup below extracts the chosen APK's own copy, and a stale one would
   * be what gets loaded. */
  dcr_setup_from_apk(apk);

  char path[DCR_PATH_MAX];
  rt_root_path(path, sizeof path, MC2_LIB);
  if (so_load(&g_mc2_mod, path, NULL, PORT_SO_REGION_BYTES) != 0)
    fatal_error("Could not load %s.", path);
  so_relocate(&g_mc2_mod);
  so_resolve(&g_mc2_mod, NULL, 0, 1);
  so_fix_kuser_helpers(&g_mc2_mod);
  /* The image is writable at its final addresses between these two calls; after
   * so_finalize the text and .rodata are read-only and every patch faults. */
  so_map_writable(&g_mc2_mod);
  patch_reticle_scale();
  so_finalize(&g_mc2_mod);

  unsigned long size = (unsigned long)rt_file_size(path);
  g_lib_size = size;
  debugPrintf("[mc2] %s (%lu bytes) mapped at %p\n", MC2_LIB, size, g_mc2_mod.load_virtbase);
  if (size == MC2_LIB_SIZE_105)
    debugPrintf("[mc2] note: this is the 1.0.5 build. Its appOnKeyDown is a stub, so physical "
                "buttons only act on release and the left stick cannot walk: the on-screen "
                "thumbstick is the movement control. The 1.0.0 library implements all three "
                "input entry points.\n");
  return 0;
}

/* ---------------------------------------------------------- reticle patch
 * Where the crosshair lands: Hud::GetAbsPixelsPositionForReticle turns the
 * control's design position into pixels with two divisions,
 *     x = elementWidth / screenWidth * designX
 *     y = elementHeight / screenHeight * designY
 * and that first ratio is what pushes it right: the engine keeps its HUD
 * rectangle at 1600x900 while the screen is 1280x720, so the ratio is 1.25 and
 * the crosshair (placed at screenWidth/2 = 640) is drawn at 800.
 *
 * Forcing each ratio to 1.0 -- dividing the element size by itself -- leaves
 * the design position untouched, so the crosshair lands at the centre. Two
 * halfwords, inside one function that nothing else uses.
 */
/* ---------------------------------------------------------------- symbols */
typedef void (*fn_void)(void *, void *);
typedef void (*fn_int)(void *, void *, int);
typedef void (*fn_int2)(void *, void *, int, int);
typedef void (*fn_init6)(void *, void *, int, int, int, void *);
typedef void (*fn_info)(void *, void *, void *, void *, void *, void *);

static fn_void f_render, f_resume, f_pause, f_done, f_key_down, f_key_up;

/* The store (DRM) generation of the engine takes the standard Android
 * GLSurfaceView lifecycle instead of GameRenderer.nativeRender: one call to
 * bring the surface up, one per frame to draw. Which model the loaded library
 * wants is decided by the symbols it exports (port_run). */
static int s_lifecycle;
static fn_void f_on_create, f_on_resume, f_on_pause, f_on_stop, f_on_destroy;
static fn_void f_surface_created, f_surface_changed;
static fn_void f_draw_frame;
static fn_void f_context_create, f_context_destroy;
static fn_int2 f_resize;

/* The engine's Java namespace: both supported builds export Game_nativeInit
 * under it, and finding it is also the check that this is a Modern Combat 2
 * engine library at all. */
static const char *s_pfx = MC2_PFX;
static const char *s_pkg = "com/gameloft/android/GAND/GloftBPHP/ML";

static char s_name[192];

static void *lookup(const char *prefix, const char *name) {
  snprintf(s_name, sizeof s_name, "%s%s", prefix, name);
  return (void *)so_try_find_addr_rx(&g_mc2_mod, s_name);
}

static void detect_prefix(void) {
  for (unsigned i = 0; i < NBUILDS; i++) {
    if (lookup(k_builds[i].pfx, "Game_nativeInit")) {
      s_build = &k_builds[i];
      s_pfx = k_builds[i].pfx;
      s_pkg = k_builds[i].pkg;
      g_mc2_sd_path = i == 0 ? "/sdcard/gameloft/games/GloftBPHP/"
                             : "/sdcard/Android/data/com.gameloft.android.ANMP.GloftBPHM.ML/files/";
      debugPrintf("[mc2] engine namespace %s (%s)\n", s_pfx, k_builds[i].label);
      return;
    }
  }
  fatal_error("%s has no Game_nativeInit under either namespace this port knows:\n"
              "  GloftBPHP (1.0.0 / 1.0.5)\n  GloftBPHM (1.2.7)\n"
              "It is not a Modern Combat 2 build this port can run.",
              MC2_LIB);
}

static void *need(const char *name) {
  void *p = lookup(s_pfx, name);
  if (!p)
    fatal_error("%s has no %s%s: not a Modern Combat 2 build?", MC2_LIB, s_pfx, name);
  return p;
}

static void *try(const char *name) {
  void *p = lookup(s_pfx, name);
  if (!p)
    debugPrintf("[mc2] no %s%s (optional)\n", s_pfx, name);
  return p;
}

/* The engine's own globals, by name. Both known builds export them as 4-byte
 * data objects, so no build-specific address is needed:
 *   Application::s_instance   the Application* the touch events are sent to
 *   isEnableTouch             the flag that lets the engine take touch input
 *   initialized               the engine's "ready" flag (for the log)
 * The PS Vita port hard-coded addresses for these; the symbol lookup makes
 * the port work with any build that keeps exporting them, and touch simply
 * stays off (with a log line) if one is missing. */
static void **s_app_slot;
static int *s_touch_enabled;
static int *s_slide;  /* m_isSlideUp: "slide closed" = physical keys */
static int *s_engine_ready;

/* ------------------------------------------------------- gameswf viewport
 * The Flash menu is drawn by gameswf through render_handler_glitch, whose
 * begin_display() takes a viewport rect and divides it by the stage rect to
 * get the scale. Nothing in the port ever told gameswf what the window is, so
 * the viewport stayed at the movie's own size and the scale came out 1.0: the
 * HUD (authored for a 1600x900 stage) was drawn 1:1 into a 1280x720 screen --
 * the crosshair at 1600/2 = 800, the ammo counter off the right edge.
 *
 * RenderFX::SetViewport() is the engine's own way in: it forwards to
 * gameswf::root::set_display_viewport(). The menu object is
 * MenuManager::s_instance + 0x10 (that is where MenuManager::LoadSWF stores
 * the MenuFX it creates). */
typedef void (*renderfx_setviewport_fn)(void *, int, int, int, int);
static void **s_menu_manager;
static renderfx_setviewport_fn s_set_viewport;
static int s_vp_set_logged;

static void set_gameswf_viewport(void) {
  if (!s_menu_manager || !s_set_viewport || !*s_menu_manager)
    return;
  void *menufx = *(void **)((char *)*s_menu_manager + 0x10);
  if (!menufx)
    return;
  s_set_viewport(menufx, 0, 0, g_mc2_screen_w, g_mc2_screen_h);
  if (!s_vp_set_logged) {
    s_vp_set_logged = 1;
    debugPrintf("[mc2] gameswf viewport set to %dx%d\n", g_mc2_screen_w, g_mc2_screen_h);
  }
}
static void resolve_engine_globals(void) {
  s_app_slot = (void **)so_try_find_addr_rx(&g_mc2_mod, "_ZN11Application10s_instanceE");
  s_touch_enabled = (int *)so_try_find_addr_rx(&g_mc2_mod, "isEnableTouch");
  s_slide = (int *)so_try_find_addr_rx(&g_mc2_mod, "m_isSlideUp");
  s_menu_manager = (void **)so_try_find_addr_rx(&g_mc2_mod, "_ZN11MenuManager10s_instanceE");
  s_set_viewport =
      (renderfx_setviewport_fn)so_try_find_addr_rx(&g_mc2_mod, "_ZN8RenderFX11SetViewportEiiii");
  s_engine_ready = (int *)so_try_find_addr_rx(&g_mc2_mod, "initialized");
  debugPrintf("[mc2] globals: s_instance %s, isEnableTouch %s, initialized %s\n",
              s_app_slot ? "by name" : "MISSING", s_touch_enabled ? "by name" : "MISSING",
              s_engine_ready ? "by name" : "MISSING");
}

/* ---------------------------------------------------------------- run */
static Mc2Engine g_eng;
/* The four classes the engine's natives belong to (see port_run). */
static JObj *g_game_cls, *g_renderer_cls, *g_view_cls, *g_media_cls;
/* A JNI class under the package the detected build uses. */
static JClass *jni_class_path(const char *pkg, const char *cls) {
  char name[192];
  snprintf(name, sizeof name, "%s/%s", pkg, cls);
  return jni_class(name);
}

static int g_ready_logged;

void port_run(void) {
  jni_init();

  /* The classes the natives belong to, as real JNI class objects: the engine
   * never calls FindClass (its library holds no class-name strings), so the
   * jclass handed to each native is what it caches method ids from. */
  g_game_cls = jni_class_path(s_pkg, "Game")->obj;
  g_renderer_cls = jni_class_path(s_pkg, "GameRenderer")->obj;
  g_view_cls = jni_class_path(s_pkg, "GameGLSurfaceView")->obj;
  g_media_cls = jni_class_path(s_pkg, "GLMediaPlayer")->obj;
  if (!g_game_cls || !g_renderer_cls || !g_view_cls || !g_media_cls)
    fatal_error("The JNI classes for this game could not be created.");
  debugPrintf("[mc2] JNI classes ready\n");

  /* The engine's constructors run before any context exists, exactly as on
   * Android: libsandstorm2.so is loaded by System.loadLibrary, long before
   * the GLSurfaceView has an EGL context, so nothing in them may need GL.
   * (The PS Vita port happened to call vglInit first; the order there is not
   * a requirement of the engine.) */
  debugPrintf("[mc2] running the engine's constructors\n");
  so_execute_init_array(&g_mc2_mod);
  debugPrintf("[mc2] constructors done\n");

  resolve_engine_globals();
  detect_prefix();
  pick_data_dir();

  /* The classes the natives belong to, as real JNI class objects. The engine
   * never calls FindClass (its library holds no class-name strings): it takes
   * the jclass it is handed and caches method ids from it. Handing it a dummy
   * pointer -- what the PS Vita port could do, because FalsoJNI ignored the
   * argument -- makes GetObjectClass/GetMethodID return NULL there, and every
   * Java call the engine makes afterwards is a no-op (the log fills with
   * "call through a bad method ID"). */
  JObj *game_cls = g_game_cls;
  JObj *renderer_cls = g_renderer_cls;
  JObj *view_cls = g_view_cls;
  JObj *media_cls = g_media_cls;

  /* The surface size, not the design size: told 1024x600 the engine draws the
   * whole game into the bottom-left 1024x600 of the window (there is no
   * automatic upscale), which is what made the picture small. The design-size
   * route needs the scale-up pass in mc2_gl_oes.c to work first, and that one
   * still comes out black. */
  /* The surface size: the engine draws straight to the window, which is the
   * layout its menu layer is happiest with. */
  /* The design stage (960x540), not the window: the engine centres the
   * crosshair at stageWidth/2 and scales the stage itself, so only a stage
   * that matches the content puts it in the middle. mc2_scale.c lifts the
   * result to the window. */
  g_mc2_hud_w = g_mc2_screen_w;
  g_mc2_hud_h = g_mc2_screen_h;

  if (mc2_gl_init() != 0)
    fatal_error("The graphics could not start:\n%s\n\n(debug.log has the EGL details.)",
                mc2_gl_error());

  /* The Gameloft logo, played by the port itself: the engine has no video
   * decoder (on Android the platform MediaPlayer played it), so logo.mjpeg
   * built by tools/make_intro.py stands in for data/intro/logo.mp4. Skipped
   * when the file is not there, and skipped by any button. */
  mc2_intro_play();
  mc2_gl_set_interval(1);

  /* The profile the Vita port used is the Xperia Play's (Adreno: ATC textures,
   * GLES 2), the profile the Xperia Play data set was built for. */
  fn_info get_info = (fn_info)need("Game_nativeGetInfo");
  f_key_down = (fn_void)try("Game_nativeOnKeyDown");
  f_key_up = (fn_void)try("Game_nativeOnKeyUp");

  /* Two generations of the engine, told apart by what they export:
   *   1.0.0 / 1.0.5             GameRenderer.nativeRender every frame
   *   the store (DRM) build       GLSurfaceView lifecycle + nativeOnDrawFrame
   * The rest of the boot differs accordingly. */
  s_lifecycle = lookup(s_pfx, "GameRenderer_nativeRender") == NULL &&
                lookup(s_pfx, "GameRenderer_nativeOnDrawFrame") != NULL;
  debugPrintf("[mc2] engine model: %s\n", s_lifecycle ? "lifecycle (store build)" : "nativeRender");

  if (!s_lifecycle) {
  fn_init6 renderer_init = (fn_init6)need("GameRenderer_nativeInit");
  fn_int media_init = (fn_int)need("GLMediaPlayer_nativeInit");
  fn_void engine_init = (fn_void)need("Game_nativeInit");
  f_resize = (fn_int2)need("GameRenderer_nativeResize");
  f_resume = (fn_void)need("GameGLSurfaceView_nativeResume");
  f_render = (fn_void)need("GameRenderer_nativeRender");
  f_pause = (fn_void)try("GameGLSurfaceView_nativePause");
  f_done = (fn_void)try("GameRenderer_nativeDone");

  get_info(g_jni_env, game_cls, jni_str("US"), jni_str("GL_00"),
           jni_str("sony ericsson_R800i"), jni_str("2.3.4"));
  debugPrintf("[mc2] nativeGetInfo done\n");
  debugPrintf("[mc2] texture profile %d, %dx%d\n", g_mc2_cfg.profile, g_mc2_screen_w,
              g_mc2_screen_h);
  renderer_init(g_jni_env, renderer_cls, g_mc2_cfg.profile, g_mc2_hud_w, g_mc2_hud_h,
                jni_str("1.0.0"));
  debugPrintf("[mc2] renderer nativeInit done (%dx%d)\n", g_mc2_screen_w, g_mc2_screen_h);
  media_init(g_jni_env, media_cls, 0);
  debugPrintf("[mc2] media nativeInit done\n");
  engine_init(g_jni_env, game_cls);
  debugPrintf("[mc2] engine nativeInit done\n");
  f_resize(g_jni_env, renderer_cls, g_mc2_hud_w, g_mc2_hud_h);
  f_resume(g_jni_env, view_cls);
  debugPrintf("[mc2] resumed, frame loop\n");
  } else {
    /* The store build: the game creates its own GL context through
     * ContextFactory (the APK's Java side is patched, so the DRM and installer
     * calls answer themselves), then the renderer is driven by the surface
     * callbacks. Each step is logged: the first one that fails says where this
     * generation and our context disagree. */
    fn_void engine_init = (fn_void)need("Game_nativeInit");
    /* Java calls are logged from here on: this generation asks its host for
     * objects (assets, context, package name) during onCreate, and a NULL in
     * the answer is what it writes through. The first call that returns
     * nothing is the one to look at. */
    extern int g_jni_log;
    g_jni_log = 1;
    f_on_create = (fn_void)need("Game_nativeOnCreate");
    f_on_resume = (fn_void)try("Game_nativeOnResume");
    f_on_pause = (fn_void)try("Game_nativeOnPause");
    f_on_stop = (fn_void)try("Game_nativeOnStop");
    f_on_destroy = (fn_void)try("Game_nativeOnDestroy");
    f_surface_created = (fn_void)need("GameRenderer_nativeOnSurfaceCreated");
    f_surface_changed = (fn_void)need("GameRenderer_nativeOnSurfaceChanged");
    f_draw_frame = (fn_void)need("GameRenderer_nativeOnDrawFrame");
    f_context_create = (fn_void)try("ContextFactory_nativeCreateContext");
    f_context_destroy = (fn_void)try("ContextFactory_nativeDestroyContext");

    /* nativeInit first: on Android it runs from the Java constructor, before
     * onCreate, and it is what leaves the globals onCreate later writes
     * through. Called last (as an earlier version did) those stay NULL. */
    debugPrintf("[mc2] engine nativeInit (before onCreate)\n");
    engine_init(g_jni_env, game_cls);

    long ctx = 0;
    if (f_context_create) {
      debugPrintf("[mc2] ContextFactory.createContext\n");
      ctx = ((long (*)(void *, void *))(void *)f_context_create)(g_jni_env, game_cls);
      debugPrintf("[mc2] ContextFactory returned 0x%lx\n", ctx);
    }
    debugPrintf("[mc2] Game.onCreate (ctx 0x%lx)\n", ctx);
    ((void (*)(void *, void *, long))(void *)f_on_create)(g_jni_env, game_cls, ctx);
    debugPrintf("[mc2] Game.onResume\n");
    if (f_on_resume)
      f_on_resume(g_jni_env, game_cls);
    debugPrintf("[mc2] renderer onSurfaceCreated\n");
    f_surface_created(g_jni_env, renderer_cls);
    debugPrintf("[mc2] renderer onSurfaceChanged %dx%d\n", g_mc2_screen_w, g_mc2_screen_h);
    f_surface_changed(g_jni_env, renderer_cls);
    f_render = f_draw_frame;
    debugPrintf("[mc2] lifecycle boot done, frame loop\n");
  }

  g_eng.env = g_jni_env;
  g_eng.obj = game_cls;
  g_eng.on_event = (int (*)(void *, const void *))(void *)so_try_find_addr_rx(
      &g_mc2_mod, "_ZN11Application7onEventERKN6glitch6SEventE");
  g_eng.touch_began = (void (*)(void *, const float *, long))(void *)so_try_find_addr_rx(
      &g_mc2_mod, "_ZN15TouchScreenBase10touchBeganERKN6glitch4core8vector2dIfEEl");
  g_eng.touch_moved = (void (*)(void *, const float *, long))(void *)so_try_find_addr_rx(
      &g_mc2_mod, "_ZN15TouchScreenBase10touchMovedERKN6glitch4core8vector2dIfEEl");
  g_eng.touch_ended = (void (*)(void *, const float *, long))(void *)so_try_find_addr_rx(
      &g_mc2_mod, "_ZN15TouchScreenBase10touchEndedERKN6glitch4core8vector2dIfEEl");
  g_eng.key_down = (void (*)(void *, void *, int))f_key_down;
  g_eng.key_up = (void (*)(void *, void *, int))f_key_up;
  g_eng.touch_enabled = s_touch_enabled;
  g_eng.slide = s_slide;
  mc2_input_init();

  uint64_t frame = 0;
  while (!rt_exit_requested() && appletMainLoop()) {
    rt_applet_poll();
    if (!rt_focused()) {
      svcSleepThread(50000000LL);
      continue;
    }
    dcr_boost_frame_begin();
    g_eng.app = s_app_slot ? *s_app_slot : NULL;
    mc2_input_poll(&g_eng);
    u64 t0 = armGetSystemTick();
    f_render(g_jni_env, renderer_cls);
    u64 dt_us = armTicksToNs(armGetSystemTick() - t0) / 1000ull;
    mc2_gl_swap();
    dcr_boost_frame_end(++frame);
    /* Where a start-up stall is: the first frames, and any frame over 2 s. */
    if (frame <= 5 || dt_us > 2000000ull)
      debugPrintf("[mc2] frame %llu: render %llu us\n", (unsigned long long)frame,
                  (unsigned long long)dt_us);
    /* A heartbeat every 10 s of wall time (not every N frames: a game running
     * at 2 fps is exactly the case where it is wanted). It carries an fps
     * figure and whether the engine says it is up, so a log that stops
     * getting these is frozen and one that keeps getting them is merely slow
     * -- the two look the same on screen. */
    static u64 hb_last;
    static u64 hb_frames;
    u64 now_ticks = armGetSystemTick();
    if (!hb_last) {
      hb_last = now_ticks;
      hb_frames = frame;
    } else if (armTicksToNs(now_ticks - hb_last) >= 10000000000ull) {
      double secs = (double)armTicksToNs(now_ticks - hb_last) / 1e9;
      u64 done = frame - hb_frames;
      debugPrintf("[mc2] %llu frames, %.1f fps, engine %s\n", (unsigned long long)frame,
                  secs > 0.0 ? (double)done / secs : 0.0,
                  (s_engine_ready && *s_engine_ready) ? "ready" : "not ready yet");
      mc2_audio_stats();
      hb_last = now_ticks;
      hb_frames = frame;
    }
    if (s_engine_ready && *s_engine_ready && !g_ready_logged) {
      g_ready_logged = 1;
      debugPrintf("[mc2] the engine reports initialized at frame %llu\n",
                  (unsigned long long)frame);
    }
    if (frame == 1)
      debugPrintf("[mc2] first frame presented\n");
    /* The gameswf viewport is left to the engine: overriding it here scaled
     * the Flash layer on top of the engine own scaling, which put the
     * crosshair at screenWidth/2 * (screenWidth/1024), not at the centre. */
  }
  rt_applet_stop();
  debugPrintf("[mc2] exit after %llu frames\n", (unsigned long long)frame);
  log_flush_ring();
}


/* ---------------------------------------------------------------- focus */
void port_focus_lost(void) {
  if (f_pause && g_view_cls)
    f_pause(g_jni_env, g_view_cls);
}

void port_focus_gained(void) {
  if (f_resume && g_view_cls)
    f_resume(g_jni_env, g_view_cls);
}
