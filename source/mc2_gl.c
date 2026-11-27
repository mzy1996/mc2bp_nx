/* mc2_gl.c -- the GL context the game's Java side would have made.
 *
 * On Android the activity's GLSurfaceView makes an EGL window surface and a
 * GLES context, then calls GameRenderer.nativeRender from its render thread;
 * libsandstorm2.so itself does not link libEGL (no egl* import at all). So the
 * port makes display/surface/context once, on the thread that then runs the
 * engine, before the first engine GL call.
 *
 * The engine imports both GLES 1 fixed-function and GLES 2 shader entry
 * points; the Xperia Play profile (texture profile 4) is the GLES 2 path, so
 * the context is GLES 2 and the GLES 1 names the engine may still touch are
 * served by Mesa's shared dispatch where it has them.
 *
 * Through the runtime's b_egl* entry points, so this file builds with either
 * renderer: gl_mesa.c (Mesa/nouveau, the real one) or gl_null.c. MIT.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <switch.h>

#include "dcr_boost.h"
#include "dcr_path.h"
#include "gl_layer.h"
#include "rt_window.h"
#include "util.h"

#include "mc2.h"

typedef int32_t EGLint;
typedef uint32_t EGLBoolean;
#define EGL_SUCCESS                0x3000
#define EGL_ALPHA_SIZE             0x3021
#define EGL_BLUE_SIZE              0x3022
#define EGL_GREEN_SIZE             0x3023
#define EGL_RED_SIZE               0x3024
#define EGL_DEPTH_SIZE             0x3025
#define EGL_STENCIL_SIZE           0x3026
#define EGL_SURFACE_TYPE           0x3033
#define EGL_NONE                   0x3038
#define EGL_RENDERABLE_TYPE        0x3040
#define EGL_CONTEXT_CLIENT_VERSION 0x3098
#define EGL_WINDOW_BIT             0x0004
#define EGL_OPENGL_ES2_BIT         0x0004

void *b_eglGetDisplay(void *native);
EGLBoolean b_eglInitialize(void *dpy, EGLint *major, EGLint *minor);
EGLint b_eglGetError(void);
EGLBoolean b_eglChooseConfig(void *dpy, const EGLint *attrs, void **configs, EGLint cap,
                             EGLint *num);
void *b_eglCreateWindowSurface(void *dpy, void *cfg, void *win, const EGLint *attrs);
void *b_eglCreateContext(void *dpy, void *cfg, void *share, const EGLint *attrs);
EGLBoolean b_eglMakeCurrent(void *dpy, void *draw, void *read, void *ctx);
EGLBoolean b_eglSwapInterval(void *dpy, EGLint interval);
EGLBoolean b_eglSwapBuffers(void *dpy, void *surface);

static void *s_dpy, *s_surf, *s_ctx;
static char s_err[96];

const char *mc2_gl_error(void) { return s_err[0] ? s_err : "unknown"; }

/* Mesa can cache what it compiled, so a level load does not re-run the GLSL
 * compiler over a hundred shaders on a 1 GHz core. The program-binary route is
 * out -- the driver reports no binary formats -- but Mesa own IR cache works
 * from an environment variable read when the screen is set up, which is why
 * this runs before the display is created. */
static void set_shader_cache_dir(void) {
  static char dir[192];
  snprintf(dir, sizeof dir, "%s/mesa_cache", dcr_game_root());
  mkdir(dir, 0777);
  setenv("MESA_GLSL_CACHE_DISABLE", "0", 1);
  setenv("MESA_GLSL_CACHE_DIR", dir, 1);
  debugPrintf("[egl] Mesa shader cache: %s\n", dir);
}

int mc2_gl_init(void) {
  set_shader_cache_dir();
  /* Before any context exists: what the engine's load-time binding saw. The
   * same three names are probed again below, once the context is current, so
   * the two lines together say whether Mesa's answers depend on it. */
  debugPrintf("[egl] probe before a context: glClear %p, glCreateShader %p, glMatrixMode %p\n",
              (void *)dcr_gl_lookup("glClear"), (void *)dcr_gl_lookup("glCreateShader"),
              (void *)dcr_gl_lookup("glMatrixMode"));

  s_dpy = b_eglGetDisplay(NULL);
  if (!s_dpy || !b_eglInitialize(s_dpy, NULL, NULL)) {
    snprintf(s_err, sizeof s_err, "no EGL display, error 0x%x", (unsigned)b_eglGetError());
    debugPrintf("[egl] %s\n", s_err);
    return -1;
  }

  /* The Xperia Play's Adreno gave the engine RGBA8888 + depth 24 + stencil 8;
   * the engine's frame buffer setup expects them. If the driver will not
   * offer that combination, fall back rather than fail: a smaller colour or
   * depth buffer still renders, a missing context does not. */
  static const EGLint cfg_full[] = {
      EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
      EGL_RED_SIZE,        8,                  EGL_GREEN_SIZE,    8,
      EGL_BLUE_SIZE,       8,                  EGL_ALPHA_SIZE,    8,
      EGL_DEPTH_SIZE,      24,                 EGL_STENCIL_SIZE,  8,
      EGL_NONE};
  static const EGLint cfg_depth16[] = {
      EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
      EGL_RED_SIZE,        8,                  EGL_GREEN_SIZE,   8,
      EGL_BLUE_SIZE,       8,                  EGL_DEPTH_SIZE,   16,
      EGL_NONE};
  static const EGLint cfg_any[] = {
      EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
      EGL_DEPTH_SIZE,      16,                 EGL_NONE};
  static const EGLint *const configs[] = {cfg_full, cfg_depth16, cfg_any};

  void *cfg = NULL;
  EGLint n = 0;
  for (unsigned i = 0; i < sizeof configs / sizeof configs[0] && !cfg; i++) {
    if (b_eglChooseConfig(s_dpy, configs[i], &cfg, 1, &n) && n >= 1) {
      static const char *const names[] = {"RGBA8888 D24S8", "RGB888 D16", "D16 only"};
      debugPrintf("[egl] config: %s\n", names[i]);
      break;
    }
    cfg = NULL;
    debugPrintf("[egl] no config for %s (0x%x)\n",
                i == 0 ? "RGBA8888 D24S8" : i == 1 ? "RGB888 D16" : "D16 only",
                (unsigned)b_eglGetError());
  }
  if (!cfg) {
    snprintf(s_err, sizeof s_err, "no usable window config (last error 0x%x)",
             (unsigned)b_eglGetError());
    debugPrintf("[egl] %s\n", s_err);
    return -1;
  }
  s_surf = b_eglCreateWindowSurface(s_dpy, cfg, nwindowGetDefault(), NULL);
  if (!s_surf) {
    snprintf(s_err, sizeof s_err, "no window surface, error 0x%x", (unsigned)b_eglGetError());
    debugPrintf("[egl] %s\n", s_err);
    return -1;
  }
  static const EGLint ctx_attrs[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
  s_ctx = b_eglCreateContext(s_dpy, cfg, NULL, ctx_attrs);
  if (!s_ctx || !b_eglMakeCurrent(s_dpy, s_surf, s_surf, s_ctx)) {
    snprintf(s_err, sizeof s_err, "no GLES 2 context, error 0x%x", (unsigned)b_eglGetError());
    debugPrintf("[egl] %s\n", s_err);
    return -1;
  }
  mc2_gl_set_interval(g_mc2_cfg.fps60 ? 1 : 2);

  /* What the driver says it is: the first thing to read when a frame comes
   * out black. glGetString goes through the GL layer, so this works with the
   * null renderer too. */
  {
    typedef const unsigned char *(*get_str_fn)(unsigned);
    get_str_fn get_str = (get_str_fn)dcr_gl_lookup("glGetString");
    if (get_str) {
      const char *vendor = (const char *)get_str(0x1F00);
      const char *renderer = (const char *)get_str(0x1F01);
      const char *version = (const char *)get_str(0x1F02);
      const char *ext = (const char *)get_str(0x1F03);
      debugPrintf("[egl] vendor: %s\n", vendor ? vendor : "?");
      debugPrintf("[egl] renderer: %s\n", renderer ? renderer : "?");
      debugPrintf("[egl] version: %s\n", version ? version : "?");
      debugPrintf("[egl] extensions (%u bytes): %.200s...\n", ext ? (unsigned)strlen(ext) : 0u,
                  ext ? ext : "?");
    }
  }

  /* What the layer hands out for three representative names. The engine's GL
   * imports were bound at load time, before this context existed, so this is
   * also the check that Mesa answers with callable wrappers then: glClear and
   * glCreateShader must be non-NULL, and glMatrixMode says whether the fixed
   * pipeline is reachable at all from an ES 2 context. */
  debugPrintf("[egl] probe: glClear %p, glCreateShader %p, glMatrixMode %p\n",
              (void *)dcr_gl_lookup("glClear"), (void *)dcr_gl_lookup("glCreateShader"),
              (void *)dcr_gl_lookup("glMatrixMode"));

  int w = 0, h = 0;
  dcr_window_size(&w, &h);
  debugPrintf("[egl] GLES 2 context, %dx%d, %d fps%s\n", w, h, g_mc2_cfg.fps60 ? 60 : 30,
              DCR_GL_MESA ? "" : " (null renderer: nothing is drawn)");
  return 0;
}

void mc2_gl_set_interval(int interval) {
  if (s_dpy)
    b_eglSwapInterval(s_dpy, interval);
}

/* A screenshot on demand (R+L+Plus): the runtime dumps the next presented
 * frame, which is how a black screen gets diagnosed without a capture card. */
void mc2_gl_present(void) {
  if (s_dpy && s_surf)
    b_eglSwapBuffers(s_dpy, s_surf);
}

void mc2_gl_capture(void) {
  dcr_gl_request_capture();
  debugPrintf("[gl] capture requested\n");
}

void mc2_gl_swap(void) {
  static int first = 1;
  if (first) {
    first = 0;
    dcr_boost_first_picture();
  }
  b_eglSwapBuffers(s_dpy, s_surf);
  dcr_boost_launch_tick();
}
