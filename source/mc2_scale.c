/* mc2_scale.c -- lift the game's frame from its design size to the window.
 *
 * The engine lays everything out for a screen the size of its own design space
 * and scales that to whatever it is told the surface is. Told 1280x720 it puts
 * the crosshair at 1280/2 = 640 *inside* a 1024-wide design and the 1.25x
 * scale carries it to 800 -- 160 px right of centre -- and it renders the world
 * into a 1024x720 offscreen target, which stretches the picture horizontally
 * by 1.25x. (The PS Vita ran 960x544, design and screen equal, which is why the
 * engine never had to handle this.)
 *
 * So the game is told the design size (1024x600) and draws there; this file
 * takes that picture and puts it on the window:
 *
 *   glCopyTexSubImage2D  the design-sized corner of the framebuffer -> texture
 *   clear the window
 *   one textured quad over the whole window (linear, so it scales cleanly)
 *
 * Written the same way as the intro player (source/mc2_intro.c), whose GL path
 * is known to put pixels on the screen in this process: GLES 2 headers, direct
 * gl* calls, one program, one quad, client-side vertex arrays.
 *
 * MIT.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <switch.h>

#include <GLES2/gl2.h>

#include "mc2.h"
#include "util.h"

/* The design space the engine's content is authored in. */
#define SCALE_DESIGN_W 1024
#define SCALE_DESIGN_H 600

static GLuint s_prog, s_tex;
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
  /* Filled solid red for this test: if the screen is red the sampling works
   * and only the upload path is at fault; if it stays black, the texture never
   * reaches the shader at all. */
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, SCALE_DESIGN_W, SCALE_DESIGN_H, 0, GL_RGBA,
               GL_UNSIGNED_BYTE, NULL);
  s_ok = 1;
  debugPrintf("[scale] ready: %dx%d -> %dx%d\n", SCALE_DESIGN_W, SCALE_DESIGN_H, g_mc2_screen_w,
              g_mc2_screen_h);
}

void mc2_scale_suspend(int on) { s_suspended = on; }

/* Called from port_gl_before_swap, just before the buffer is handed over. */
void mc2_scale_present(void) {
  if (!s_ok || s_suspended)
    return;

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

  /* glCopyTexSubImage2D into the texture came back black on this driver even
   * though it raised no error, while glReadPixels from the same buffer does
   * return the frame. So the pixels are read back and uploaded explicitly. */
  static unsigned char *s_pixels;
  static int s_frame;
  if (!s_pixels)
    s_pixels = malloc((size_t)SCALE_DESIGN_W * SCALE_DESIGN_H * 4u);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, s_tex);
  s_frame++;
  if (s_pixels && s_frame <= 2) {
    glReadPixels(0, 0, SCALE_DESIGN_W, SCALE_DESIGN_H, GL_RGBA, GL_UNSIGNED_BYTE, s_pixels);
    /* The full re-upload, the same call that worked at init: glTexSubImage2D
     * left the texture black on this driver. */
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, SCALE_DESIGN_W, SCALE_DESIGN_H, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, s_pixels);
    static int upload_logged;
    if (!upload_logged) {
      upload_logged = 1;
      debugPrintf("[scale] readback first pixels %u %u %u %u\n", s_pixels[0], s_pixels[1],
                  s_pixels[2], s_pixels[3]);
    }
  }

  if (!s_logged_first) {
    s_logged_first = 1;
    debugPrintf("[scale] after copy: gl error 0x%x\n", (unsigned)glGetError());
    unsigned char px[4] = {0, 0, 0, 0};
    glReadPixels(SCALE_DESIGN_W / 2, SCALE_DESIGN_H / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    debugPrintf("[scale] first frame, centre pixel %u %u %u %u\n", px[0], px[1], px[2], px[3]);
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
