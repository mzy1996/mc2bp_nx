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
#include <switch.h>

#include "dcr_boost.h"
#include "dcr_path.h"
#include "dcr_setup.h"
#include "error.h"
#include "jni.h"
#include "port_config.h"
#include "rt_applet.h"
#include "rt_boot.h"
#include "rt_cfg.h"
#include "rt_window.h"
#include "so_util.h"
#include "util.h"

#include "mc2.h"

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

/* The one layout the two supported builds use. */
static const char *const k_data_dirs[] = {
    "gameloft/games/GloftBPHP/data",
};

const char *g_mc2_data_dir;
int g_mc2_screen_w = 1280, g_mc2_screen_h = 720;

static int has_file(const char *dir, const char *name) {
  char path[DCR_PATH_MAX];
  snprintf(path, sizeof path, "%s/%s/%s", dcr_game_root(), dir, name);
  return rt_file_size(path) > 0;
}

/* The data folder the engine reads: checked once before the library loads, so
 * a missing or misplaced copy is a named error instead of a crash later. */
static void pick_data_dir(void) {
  const char *dir = k_data_dirs[0];
  if (has_file(dir, "Constants.bin") && has_file(dir, "3d.pak") && has_file(dir, "2d.pak")) {
    g_mc2_data_dir = dir;
    debugPrintf("[mc2] data: %s\n", g_mc2_data_dir);
    return;
  }
  fatal_error("The game's data is missing or incomplete in\n  %s/%s/\n"
              "(it needs at least Constants.bin, 2d.pak and 3d.pak).\n\n%s",
              dcr_game_root(), dir, port_apk_help());
}

int port_load(const char *apk) {
  dcr_setup_from_apk(apk);

  char path[DCR_PATH_MAX];
  rt_root_path(path, sizeof path, MC2_LIB);
  if (so_load(&g_mc2_mod, path, NULL, PORT_SO_REGION_BYTES) != 0)
    fatal_error("Could not load %s.", path);
  so_relocate(&g_mc2_mod);
  so_resolve(&g_mc2_mod, NULL, 0, 1);
  so_fix_kuser_helpers(&g_mc2_mod);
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

/* ---------------------------------------------------------------- symbols */
typedef void (*fn_void)(void *, void *);
typedef void (*fn_int)(void *, void *, int);
typedef void (*fn_int2)(void *, void *, int, int);
typedef void (*fn_init6)(void *, void *, int, int, int, void *);
typedef void (*fn_info)(void *, void *, void *, void *, void *, void *);

static fn_void f_render, f_resume, f_pause, f_done, f_key_down, f_key_up;
static fn_int2 f_resize;

/* The engine's Java namespace: both supported builds export Game_nativeInit
 * under it, and finding it is also the check that this is a Modern Combat 2
 * engine library at all. */
static const char *s_pfx = MC2_PFX;

static char s_name[192];

static void *lookup(const char *prefix, const char *name) {
  snprintf(s_name, sizeof s_name, "%s%s", prefix, name);
  return (void *)so_try_find_addr_rx(&g_mc2_mod, s_name);
}

static void detect_prefix(void) {
  if (lookup(MC2_PFX, "Game_nativeInit")) {
    debugPrintf("[mc2] engine namespace %s\n", MC2_PFX);
    return;
  }
  fatal_error("%s has no Game_nativeInit under " MC2_PFX ":\n"
              "this is not a Modern Combat 2 1.0.0 / 1.0.5 engine build.",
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
static int g_ready_logged;

void port_run(void) {
  jni_init();

  /* The classes the natives belong to, as real JNI class objects: the engine
   * never calls FindClass (its library holds no class-name strings), so the
   * jclass handed to each native is what it caches method ids from. */
  g_game_cls = jni_class("com/gameloft/android/GAND/GloftBPHP/ML/Game")->obj;
  g_renderer_cls = jni_class("com/gameloft/android/GAND/GloftBPHP/ML/GameRenderer")->obj;
  g_view_cls = jni_class("com/gameloft/android/GAND/GloftBPHP/ML/GameGLSurfaceView")->obj;
  g_media_cls = jni_class("com/gameloft/android/GAND/GloftBPHP/ML/GLMediaPlayer")->obj;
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

  /* The rendering size the window is made at (config.ini [display]
   * resolution: 1280x720 or 1920x1080). It is what the engine is told, what
   * its Java side answers to getWidth/getHeight, and what the touch
   * coordinates are scaled into -- the same scheme mc3_nx uses. */
  dcr_window_size(&g_mc2_screen_w, &g_mc2_screen_h);
  /* The engine lays the HUD out in its design space (1024x600) and scales that
   * to the surface itself. Told the surface is 1280x720 it puts the crosshair
   * at 1280/2 = 640 inside the design space, and the 1.25x scale pushes it to
   * 800. Told the design size it puts it at 512, which the scale brings back to
   * exactly 640. The window stays 1280x720: what changes is the size the game
   * believes it draws into. */
  g_mc2_hud_w = 1024;
  g_mc2_hud_h = 600;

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
  fn_init6 renderer_init = (fn_init6)need("GameRenderer_nativeInit");
  fn_int media_init = (fn_int)need("GLMediaPlayer_nativeInit");
  fn_void engine_init = (fn_void)need("Game_nativeInit");
  f_resize = (fn_int2)need("GameRenderer_nativeResize");
  f_resume = (fn_void)need("GameGLSurfaceView_nativeResume");
  f_render = (fn_void)need("GameRenderer_nativeRender");
  f_pause = (fn_void)try("GameGLSurfaceView_nativePause");
  f_done = (fn_void)try("GameRenderer_nativeDone");
  f_key_down = (fn_void)try("Game_nativeOnKeyDown");
  f_key_up = (fn_void)try("Game_nativeOnKeyUp");

  get_info(g_jni_env, game_cls, jni_str("US"), jni_str("GL_00"),
           jni_str("sony ericsson_R800i"), jni_str("2.3.4"));
  debugPrintf("[mc2] nativeGetInfo done\n");
  debugPrintf("[mc2] texture profile %d, %dx%d\n", g_mc2_cfg.profile, g_mc2_screen_w,
              g_mc2_screen_h);
  renderer_init(g_jni_env, renderer_cls, g_mc2_cfg.profile, g_mc2_screen_w, g_mc2_screen_h,
                jni_str("1.0.0"));
  debugPrintf("[mc2] renderer nativeInit done (%dx%d)\n", g_mc2_screen_w, g_mc2_screen_h);
  media_init(g_jni_env, media_cls, 0);
  debugPrintf("[mc2] media nativeInit done\n");
  engine_init(g_jni_env, game_cls);
  debugPrintf("[mc2] engine nativeInit done\n");
  f_resize(g_jni_env, renderer_cls, g_mc2_screen_w, g_mc2_screen_h);
  f_resume(g_jni_env, view_cls);
  debugPrintf("[mc2] resumed, frame loop\n");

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
    /* Automatic captures at known moments, so a picture taken inside a
     * mission can be measured without asking the player to press a combo. */
    if (frame == 420 || frame == 900 || frame == 1800)
      mc2_gl_capture();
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
