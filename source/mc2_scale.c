/* mc2_scale.c -- the design-size frame lifted to the window.  NOT IN USE.
 *
 * What it does, and what it is for: the engine centres the crosshair at
 * screenWidth/2 and then scales its 1024-wide design to that width, so on a
 * 1280x720 screen the crosshair sits at 800 -- 160 px right of centre. Told the
 * design size instead (1024x600) and given this pass, the crosshair lands dead
 * centre. The pass works: the engine renders into an offscreen target (its
 * screen binds are redirected in mc2_gl_oes.c) and the result is drawn over the
 * window.
 *
 * Why it is off:
 *   - the engine menu layer lays out for a different stage size, so the menu
 *     comes out magnified past the edges;
 *   - it costs two thirds of the frame rate (60 -> 17.7 fps);
 *   - anything that updates a texture at swap time is invisible on this driver
 *     (tried glCopyTexSubImage2D, glReadPixels + glTexSubImage2D, and
 *     glReadPixels + glTexImage2D -- all black, no GL error, readback proved
 *     the pixels were there). The offscreen target is the only route that
 *     shows anything, and it is the one with the layout and speed cost.
 *
 * Turning it back on means solving the menu layout first: the stage the menu
 * expects has to be found (HUD data says 1024x600, the Flash stage has been
 * seen at 1600x900) and the target given that size, or the menu drawn at 1:1.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <switch.h>

#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>

#include "mc2.h"
#include "util.h"

/* The design space the engine's content is authored in. */
#define SCALE_DESIGN_W 1024   /* the HUD data design space and the Flash stage */
#define SCALE_DESIGN_H 600

static GLuint s_prog, s_tex, s_fbo;
static int s_ready, s_ok, s_suspended;
static int s_logged_first, s_logged_draw;

static const char *k_vs =
    "attribute vec2 a_pos;\n"
    "varying vec2 v_uv;\n"
    "void main() {\n"
    "  v_uv = a_pos * 0.5 + 0.5;\n"
    "  gl_Position = vec4(a_pos, 0.0, 1.0);\n"
    "}\n";

static const char *k_fs =
    "precision mediump float;\n"
    "varying vec2 v_uv;\n"
    "uniform sampler2D u_tex;\n"
    "void main() { gl_FragColor = texture2D(u_tex, v_uv); }\n";

static GLuint build_shader(GLenum type, const char *src) {
  GLuint sh = glCreateShader(type);
  if (!sh)
    return 0;
  glShaderSource(sh, 1, &src, NULL);
  glCompileShader(sh);
  GLint ok = 0;
  glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[256];
    log[0] = 0;
    glGetShaderInfoLog(sh, sizeof log, NULL, log);
    debugPrintf("[scale] shader %u failed: %s\n", (unsigned)type, log);
    glDeleteShader(sh);
    return 0;
  }
  return sh;
}

/* Called once, with the game's context already current. */
void mc2_scale_init(void) {
  if (s_ready)
    return;
  s_ready = 1;

  GLuint vs = build_shader(GL_VERTEX_SHADER, k_vs);
  GLuint fs = build_shader(GL_FRAGMENT_SHADER, k_fs);
  if (!vs || !fs) {
    debugPrintf("[scale] off: shader did not compile\n");
    return;
  }
  s_prog = glCreateProgram();
  glAttachShader(s_prog, vs);
  glAttachShader(s_prog, fs);
  glLinkProgram(s_prog);
  GLint ok = 0;
  glGetProgramiv(s_prog, GL_LINK_STATUS, &ok);
  if (!ok) {
    debugPrintf("[scale] off: program did not link\n");
    return;
  }

  glGenTextures(1, &s_tex);
  glBindTexture(GL_TEXTURE_2D, s_tex);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, SCALE_DESIGN_W, SCALE_DESIGN_H, 0, GL_RGBA,
               GL_UNSIGNED_BYTE, NULL);

  /* The engine is asked to render into this target (its screen binds are
   * redirected), so the texture holds a frame it drew itself -- no copying at
   * swap time, which is the thing this driver refuses to show. */
  glGenFramebuffers(1, &s_fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, s_fbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_tex, 0);
  GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  if (st != GL_FRAMEBUFFER_COMPLETE) {
    debugPrintf("[scale] off: framebuffer 0x%x\n", (unsigned)st);
    return;
  }
  s_ok = 1;
  debugPrintf("[scale] ready: %dx%d -> %dx%d (target %u)\n", SCALE_DESIGN_W, SCALE_DESIGN_H,
              g_mc2_screen_w, g_mc2_screen_h, (unsigned)s_fbo);
}

void mc2_scale_suspend(int on) { s_suspended = on; }

/* Non-zero once the offscreen target exists: the engine is asked to render into
 * it instead of the window, so the texture holds a frame it wrote itself. That
 * is the whole point -- updating a texture at swap time is what the driver
 * refuses to show. */
unsigned mc2_scale_target(void) { return s_ok ? s_fbo : 0; }

/* Called after the buffer has been swapped, never before: with an offscreen
 * target bound at swap time nothing reaches the screen (that is what made this
 * go black), so the engine gets its target back only once the frame is out. */
void mc2_scale_after_swap(void) {
  if (s_ok && !s_suspended)
    glBindFramebuffer(GL_FRAMEBUFFER, s_fbo);
}

/* Called from port_gl_before_swap, just before the buffer is handed over. */
void mc2_scale_present(void) {
  if (!s_ok || s_suspended)
    return;
  {
    static unsigned n, logged;
    n++;
    if (n % 120 == 0 && logged < 10) {
      logged++;
      GLint eng = -1;
      glGetIntegerv(0x8CA6 /* GL_FRAMEBUFFER_BINDING */, &eng);
      debugPrintf("[scale] present %u: engine left %d bound (suspended %d)\n", n, (int)eng,
                  s_suspended);
    }
  }

  /* Everything a draw needs, set here: the engine leaves colour writes and the
   * depth/stencil state wherever its last pass put them, and the first version
   * of this only set some of it. */
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glDepthMask(GL_TRUE);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_STENCIL_TEST);
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);
#ifdef GL_RASTERIZER_DISCARD
  /* Left on by the engine it would throw every fragment away. */
  glDisable(GL_RASTERIZER_DISCARD);
#endif

  if (!s_logged_first) {
    s_logged_first = 1;
    /* Read the frame out of the offscreen target itself: the engine drew it
     * there, so this says whether the redirect works before the quad does. */
    glBindFramebuffer(GL_FRAMEBUFFER, s_fbo);
    unsigned char px[4] = {0, 0, 0, 0};
    glReadPixels(SCALE_DESIGN_W / 2, SCALE_DESIGN_H / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    debugPrintf("[scale] first frame from target, centre pixel %u %u %u %u\n", px[0], px[1],
                px[2], px[3]);
  }
  /* Every couple of seconds, read the middle of the target: it says whether
   * the frame the engine drew is still there when the screen goes black. */
  {
    static unsigned probe;
    static unsigned frame;
    frame++;
    if (frame % 120 == 0 && probe < 12) {
      unsigned char px[4] = {0, 0, 0, 0};
      GLint bound = -1;
      glGetIntegerv(0x8CA6 /* GL_FRAMEBUFFER_BINDING */, &bound);
      glBindFramebuffer(GL_FRAMEBUFFER, s_fbo);
      glReadPixels(SCALE_DESIGN_W / 2, SCALE_DESIGN_H / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
      glBindFramebuffer(GL_FRAMEBUFFER, 0);
      probe++;
      debugPrintf("[scale] frame %u binding %d (target %u) centre %u %u %u %u\n", frame,
                  (int)bound, (unsigned)s_fbo, px[0], px[1], px[2], px[3]);
    }
  }

  glViewport(0, 0, g_mc2_screen_w, g_mc2_screen_h);
  glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);

  glUseProgram(s_prog);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, s_tex);
  glUniform1i(glGetUniformLocation(s_prog, "u_tex"), 0);

  /* Client-side vertices, no buffer object: one less piece of state to get
   * wrong in a context the engine also drives. */
  static const GLfloat quad[] = {-1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f};
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  GLint pos = glGetAttribLocation(s_prog, "a_pos");
  if (pos >= 0) {
    glEnableVertexAttribArray((GLuint)pos);
    glVertexAttribPointer((GLuint)pos, 2, GL_FLOAT, GL_FALSE, 0, quad);
  }
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);


  if (!s_logged_draw) {
    s_logged_draw = 1;
    debugPrintf("[scale] after draw: gl error 0x%x\n", (unsigned)glGetError());
    debugPrintf("[scale] first draw: program %u, a_pos %d, viewport %dx%d\n", s_prog, pos,
                g_mc2_screen_w, g_mc2_screen_h);
  }
}
