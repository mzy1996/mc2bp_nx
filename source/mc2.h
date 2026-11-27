/* mc2.h -- what the port's files share. MIT. */
#ifndef MC2_H
#define MC2_H
#include <stdint.h>

#include "so_util.h"

extern so_module g_mc2_mod;

/* mc2_main.c: the data folder that goes with the engine build it found,
 * relative to the game root ("gameloft/games/GloftBPHP/data", ...). NULL
 * before port_run picks it. mc2_audio.c resolves file names against it. */
extern const char *g_mc2_data_dir;

/* mc2_main.c: the rendering size the window was made at (config.ini's
 * [display] resolution; 720 or 1080 tall). The engine is told this, its Java
 * side answers it, and the touch coordinates are scaled into it. */
extern int g_mc2_screen_w, g_mc2_screen_h;

/* The engine's own entry points, resolved from the module (mc2_main.c) and
 * used by the input layer. Pointers may be NULL (the engine's private data
 * symbols are not exported by every build): every use checks. */
typedef struct Mc2Engine {
  void *app;                 /* Application* (.bss `app`) */
  int (*on_event)(void *app, const void *event);      /* Application::onEvent */
  void (*touch_began)(void *ts, const float *pt, long id);
  void (*touch_moved)(void *ts, const float *pt, long id);
  void (*touch_ended)(void *ts, const float *pt, long id);
  volatile int *touch_enabled;   /* isEnableTouch */
  volatile int *slide;           /* m_isSlideUp: 0 = physical keys (slide closed) */
  void (*key_down)(void *env, void *obj, int code);
  void (*key_up)(void *env, void *obj, int code);
  void *env;                 /* JNIEnv* and the Java object the calls take */
  void *obj;
} Mc2Engine;

/* The Application's touch screen member, in the 1.0.0 build (the PS Vita
 * port's offset; 0 when unknown). */
#define MC2_APP_TOUCHSCREEN 0x50

/* mc2_gl.c: the EGL window + GL context the game's GLSurfaceView would make
 * (libsandstorm2.so does not link libEGL). */
int mc2_gl_init(void);
void mc2_gl_swap(void);
/* The intro player draws its own frames and hands them over with this. */
void mc2_gl_present(void);
/* The size of the offscreen target the game draws into (the window size until
 * one is seen): the space touch coordinates live in. */
void mc2_gl_target_size(int *w, int *h);
/* The intro draws the whole window itself, so the scale-up pass steps aside
 * while it runs. */
void mc2_gl_scale_suspend(int on);

/* mc2_scale.c: the design-size frame lifted to the window. */
void mc2_scale_init(void);
void mc2_scale_present(void);
void mc2_scale_suspend(int on);
/* Non-zero once the offscreen target exists; the GL layer sends the engine's
 * screen binds there so the upscale has a frame the engine wrote itself. */
unsigned mc2_scale_target(void);
void mc2_scale_after_swap(void);
void mc2_gl_set_interval(int interval);
/* Save the next presented frame as capture-NNN.bmp in the game folder (the
 * runtime's capture; R+L+Plus asks for one). */
void mc2_gl_capture(void);
/* The reason the last mc2_gl_init() failed, for the dialog it ends in. */
const char *mc2_gl_error(void);

/* mc2_intro.c: the intro video (logo.mjpeg), played before the engine starts. */
int mc2_intro_play(void);

/* mc2_input.c: controllers, the touch screen and the sticks -> the engine. */
void mc2_input_init(void);
void mc2_input_poll(Mc2Engine *eng);

/* mc2_config.c: config.ini. */
typedef struct {
  int fps60;          /* 1: 60 fps, 0: 30 */
  float look_speed;   /* right stick multiplier */
  int invert_y;       /* right stick Y inverted */
  int touch;          /* touch screen passed to the game */
  int profile;        /* device profile told to the engine (4 = Xperia Play) */
  int hud_stage;      /* answer the Flash stage size, not the screen size */
} Mc2Config;
extern Mc2Config g_mc2_cfg;
extern int g_mc2_hud_w, g_mc2_hud_h;

void mc2_audio_stats(void);

#endif /* MC2_H */
