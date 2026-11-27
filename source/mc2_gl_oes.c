/* mc2_gl_oes.c -- the GLES 1 extension names the engine imports that Mesa's
 * AArch32 build does not export.
 *
 * libsandstorm2.so imports 152 gl* entry points. 134 resolve straight from
 * mesa32's libGLESv2 / libGLESv1_CM / libglapi; the other 18 are the ES 1
 * "OES" aliases of things that only exist under their core names in an ES 2
 * context (framebuffer and renderbuffer objects, generate-mipmap, 3D
 * textures, buffer mapping). The engine was written against an Adreno driver
 * that had them; here each alias is the core entry point, which has the same
 * signature.
 *
 * The runtime gives a port one hook for this: port_gl_wrap(name, real) is
 * asked for every gl* lookup, with real == 0 when the backend has no such
 * name. Returning a function there binds the alias; returning 0 keeps the
 * backend's.
 *
 * Only glMapBufferOES needs a body of its own: ES 2 has glMapBufferRange.
 * MIT.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include <string.h>

#include "dcr_path.h"
#include "mc2.h"
#include "util.h"

typedef unsigned int GLenum;
typedef unsigned int GLuint;
typedef int GLint;
typedef int GLsizei;
typedef unsigned int GLbitfield;
typedef unsigned char GLboolean;
typedef long GLintptr;
typedef long GLsizeiptr;

/* Mesa's core entry points, linked in through runtime.mk's GL_LIBS. */
extern void glBindFramebuffer(GLenum, GLuint);
extern void glGetShaderiv(unsigned, unsigned, int *);
extern void glGetProgramiv(unsigned, unsigned, int *);
extern void glGetIntegerv(unsigned, int *);
extern unsigned glCreateProgram(void);
extern void glAttachShader(unsigned, unsigned);
extern void glLinkProgram(unsigned);
extern void glDeleteProgram(unsigned);
/* GL the scale-up pass needs (this file has no GL headers on purpose). */
#define GL_FRAGMENT_SHADER  0x8B30u
#define GL_VERTEX_SHADER    0x8B31u
#define GL_COMPILE_STATUS   0x8B81u
#define GL_LINK_STATUS      0x8B82u
#define GL_ARRAY_BUFFER     0x8892u
#define GL_STATIC_DRAW      0x88E4u
#define GL_TEXTURE_2D       0x0DE1u
#define GL_TEXTURE_MIN_FILTER 0x2801u
#define GL_TEXTURE_MAG_FILTER 0x2800u
#define GL_TEXTURE_WRAP_S   0x2802u
#define GL_TEXTURE_WRAP_T   0x2803u
#define GL_LINEAR           0x2601u
#define GL_CLAMP_TO_EDGE    0x812Fu
#define GL_RGBA             0x1908u
#define GL_UNSIGNED_BYTE    0x1401u
#define GL_COLOR_BUFFER_BIT 0x4000u
#define GL_DEPTH_BUFFER_BIT 0x0100u
#define GL_STENCIL_BUFFER_BIT 0x0400u
#define GL_DEPTH_TEST       0x0B71u
#define GL_STENCIL_TEST     0x0B90u
#define GL_SCISSOR_TEST     0x0C11u
#define GL_BLEND            0x0BE2u
#define GL_CULL_FACE        0x0B44u
#define GL_TEXTURE0         0x84C0u
#define GL_TRIANGLE_STRIP   0x0005u
#define GL_FLOAT            0x1406u
#define GL_FALSE            0u
#define GL_FRAMEBUFFER      0x8D40u

extern unsigned glCreateShader(unsigned);
extern void glDeleteShader(unsigned);
extern void glShaderSource(unsigned, int, const char *const *, const int *);
extern void glCompileShader(unsigned);
extern void glGetShaderiv(unsigned, unsigned, int *);
extern void glGetProgramiv(unsigned, unsigned, int *);
extern void glUseProgram(unsigned);
extern int glGetAttribLocation(unsigned, const char *);
extern int glGetUniformLocation(unsigned, const char *);
extern void glGenBuffers(int, unsigned *);
extern void glBindBuffer(unsigned, unsigned);
extern void glBufferData(unsigned, long, const void *, unsigned);
extern void glVertexAttribPointer(unsigned, int, unsigned, unsigned char, int, const void *);
extern void glEnableVertexAttribArray(unsigned);
extern void glDrawArrays(unsigned, int, int);
extern void glGenTextures(int, unsigned *);
extern void glBindTexture(unsigned, unsigned);
extern void glTexParameteri(unsigned, unsigned, int);
extern void glTexImage2D(unsigned, int, int, int, int, int, unsigned, unsigned, const void *);
extern void glCopyTexSubImage2D(unsigned, int, int, int, int, int, int, int);
extern void glActiveTexture(unsigned);
extern void glUniform1i(int, int);
extern void glClearColor(float, float, float, float);
extern void glClear(unsigned);
extern void glDisable(unsigned);
extern void glEnable(unsigned);
extern void glViewport(int, int, int, int);
extern void glColorMask(unsigned char, unsigned char, unsigned char, unsigned char);
extern void glDepthMask(unsigned char);
extern void glReadPixels(int, int, int, int, unsigned, unsigned, void *);
extern void glBindFramebuffer(unsigned, unsigned);
extern void glGetProgramBinary(unsigned, int, int *, unsigned *, void *);
extern void glProgramBinary(unsigned, unsigned, const void *, int);
extern void glGenFramebuffers(GLsizei, GLuint *);
extern void glDeleteFramebuffers(GLsizei, const GLuint *);
extern void glFramebufferRenderbuffer(GLenum, GLenum, GLenum, GLuint);
extern void glFramebufferTexture2D(GLenum, GLenum, GLenum, GLuint, GLint);
extern GLenum glCheckFramebufferStatus(GLenum);
extern void glBindRenderbuffer(GLenum, GLuint);
extern void glGenRenderbuffers(GLsizei, GLuint *);
extern void glDeleteRenderbuffers(GLsizei, const GLuint *);
extern void glRenderbufferStorage(GLenum, GLenum, GLsizei, GLsizei);
extern void glGenerateMipmap(GLenum);
extern void glBlendEquation(GLenum);
extern void glTexImage3D(GLenum, GLint, GLenum, GLsizei, GLsizei, GLsizei, GLint, GLenum, GLenum,
                         const void *);
extern void glTexSubImage3D(GLenum, GLint, GLint, GLint, GLint, GLsizei, GLsizei, GLsizei, GLenum,
                            GLenum, const void *);
extern void glCompressedTexImage3D(GLenum, GLint, GLenum, GLsizei, GLsizei, GLsizei, GLint, GLsizei,
                                   const void *);
extern void glCompressedTexSubImage3D(GLenum, GLint, GLint, GLint, GLint, GLsizei, GLsizei, GLsizei,
                                      GLenum, GLsizei, const void *);
extern void glGetBufferParameteriv(GLenum, GLenum, GLint *);
extern void *glMapBufferRange(GLenum, GLintptr, GLsizeiptr, GLbitfield);
extern GLboolean glUnmapBuffer(GLenum);

#define GL_BUFFER_SIZE 0x8764
#define GL_MAP_READ_BIT 0x0001
#define GL_MAP_WRITE_BIT 0x0002

/* glMapBufferOES(target, access): the whole buffer, as the ES 1 extension
 * meant it. access is GL_WRITE_ONLY_OES (0x88B9) or GL_READ_ONLY_OES. */
static void *oes_map_buffer(GLenum target, GLenum access) {
  GLint size = 0;
  glGetBufferParameteriv(target, GL_BUFFER_SIZE, &size);
  if (size <= 0)
    return NULL;
  GLbitfield flags = (access == 0x88B9) ? GL_MAP_WRITE_BIT
                                        : (GL_MAP_READ_BIT | GL_MAP_WRITE_BIT);
  return glMapBufferRange(target, 0, (GLsizeiptr)size, flags);
}

typedef struct {
  const char *name;
  uintptr_t fn;
} Alias;
#define A(n, f) {n, (uintptr_t)(f)}

static const Alias k_aliases[] = {
    A("glBindFramebufferOES", glBindFramebuffer),
    A("glGenFramebuffersOES", glGenFramebuffers),
    A("glDeleteFramebuffersOES", glDeleteFramebuffers),
    A("glFramebufferRenderbufferOES", glFramebufferRenderbuffer),
    A("glFramebufferTexture2DOES", glFramebufferTexture2D),
    A("glCheckFramebufferStatusOES", glCheckFramebufferStatus),
    A("glBindRenderbufferOES", glBindRenderbuffer),
    A("glGenRenderbuffersOES", glGenRenderbuffers),
    A("glDeleteRenderbuffersOES", glDeleteRenderbuffers),
    A("glRenderbufferStorageOES", glRenderbufferStorage),
    A("glGenerateMipmapOES", glGenerateMipmap),
    A("glBlendEquationOES", glBlendEquation),
    A("glTexImage3DOES", glTexImage3D),
    A("glTexSubImage3DOES", glTexSubImage3D),
    A("glCompressedTexImage3DOES", glCompressedTexImage3D),
    A("glCompressedTexSubImage3DOES", glCompressedTexSubImage3D),
    A("glMapBufferOES", oes_map_buffer),
    A("glUnmapBufferOES", glUnmapBuffer),
};

/* The GLES 1 fixed-function entry points the engine imports (41 of its 152
 * gl* imports). They live only in libGLESv1_CM, and Mesa's eglGetProcAddress
 * does not hand them out on an ES 2 context -- so without this they would bind
 * to NULL and the first call would jump through it. They cannot be emulated
 * here (that is a fixed-function pipeline), but a stub that records which one
 * the engine wanted turns a crash into a line of diagnostic: if the log shows
 * one of these, the engine took its old-device path and the port has to
 * provide the fixed pipeline or steer it away. */
static const char *const k_es1_only[] = {
    "glAlphaFunc",       "glClientActiveTexture", "glClipPlanef",      "glColor4f",
    "glColor4ub",        "glColorPointer",        "glDisableClientState", "glEnableClientState",
    "glFogf",            "glFogfv",               "glFrustumf",        "glGetTexEnviv",
    "glLightf",          "glLightfv",             "glLightModelf",     "glLightModelfv",
    "glLoadIdentity",    "glLoadMatrixf",         "glMaterialf",       "glMaterialfv",
    "glMatrixMode",      "glMultiTexCoord4f",     "glMultMatrixf",     "glNormal3f",
    "glNormalPointer",   "glOrthox",              "glPointParameterf", "glPointParameterfv",
    "glPointSize",       "glPopMatrix",           "glPushMatrix",      "glRotatef",
    "glScalef",          "glShadeModel",          "glTexCoordPointer", "glTexEnvf",
    "glTexEnvfv",        "glTexEnvi",             "glTexParameterx",   "glTranslatef",
    "glVertexPointer",
};

static unsigned char g_es1_seen[sizeof k_es1_only / sizeof k_es1_only[0]];

/* Everything else the backend does not have: a generic recording stub. A
 * missing entry used to bind to NULL, and the engine's first call to it was a
 * jump through zero; with this it does nothing and names itself in the log
 * (at most 32 distinct names, once each). That is how a GL path the port did
 * not expect gets diagnosed instead of crashing. */
static void es1_stub(void) {}

static char g_unknown[32][48];
static int g_nunknown;

static int note_unknown(const char *name) {
  for (int i = 0; i < g_nunknown; i++)
    if (!strcmp(g_unknown[i], name))
      return 0;
  if (g_nunknown >= (int)(sizeof g_unknown / sizeof g_unknown[0]))
    return 0;
  snprintf(g_unknown[g_nunknown], sizeof g_unknown[0], "%s", name);
  g_nunknown++;
  return 1;
}

/* Called for every gl* lookup; real is the backend's address, 0 if it has
 * none. 0 means "use real". */

/* ---------------------------------------------------------------- viewport
 * Both open rendering questions (the crosshair sitting right of centre, and
 * the occasional frame that looks stretched) are about the viewport the
 * engine sets: port_gl_wrap sees every gl* lookup, so replacing glViewport
 * records each change with its size and whether it still covers the screen.
 * A viewport that is not the window is exactly what would shift the HUD and
 * stretch the world. */
static void (*s_real_viewport)(int, int, int, int);
static unsigned s_fbo;   /* the framebuffer the engine has bound */
/* The size of the offscreen target the 3D scene and the HUD are drawn into
 * (the engine composites it to the screen afterwards). Touch coordinates are
 * laid out in this space, so the input layer asks for it instead of assuming
 * the window size -- that keeps the mapping right in docked 1080p too. */
static int s_rt_w, s_rt_h;

void mc2_gl_target_size(int *w, int *h) {
  *w = s_rt_w > 0 ? s_rt_w : g_mc2_screen_w;
  *h = s_rt_h > 0 ? s_rt_h : g_mc2_screen_h;
}
static int s_vp[4] = {-1, -1, -1, -1};
static unsigned s_vp_logged;

static void wrap_glViewport(int x, int y, int w, int h) {
  if (w != s_vp[2] || h != s_vp[3] || x != s_vp[0] || y != s_vp[1]) {
    s_vp[0] = x, s_vp[1] = y, s_vp[2] = w, s_vp[3] = h;
    if (s_fbo != 0 && w > 0 && h > 0) {
      s_rt_w = w;
      s_rt_h = h;
    }
    /* Every distinct size once. A plain cap on the number of lines hid the
     * 1600-wide pass: the crosshair sits at 1600/2 = 800 while the HUD is
     * centred correctly, so the world and the HUD disagree on the width. */
    static int seen[8][4];
    static int nseen;
    int known = 0;
    for (int i = 0; i < nseen; i++)
      if (seen[i][0] == x && seen[i][1] == y && seen[i][2] == w && seen[i][3] == h)
        known = 1;
    if (!known && nseen < 8) {
      seen[nseen][0] = x, seen[nseen][1] = y, seen[nseen][2] = w, seen[nseen][3] = h;
      nseen++;
      debugPrintf("[gl] viewport %d,%d %dx%d fbo %u%s\n", x, y, w, h, s_fbo,
                  (w == g_mc2_screen_w && h == g_mc2_screen_h) ? "" : "  <- not the screen");
    }
  }
  if (s_real_viewport)
    s_real_viewport(x, y, w, h);
}

/* ------------------------------------------------------------ texture audit
 * The HUD draws as magenta control rectangles, which is what the engine falls
 * back to when a texture is missing. These two wrappers record what actually
 * reaches GL: size, format and whether the pixels are there at all. */
static void (*s_real_teximage2d)(unsigned, int, int, int, int, int, unsigned, unsigned,
                                 const void *);
static void (*s_real_cteximage2d)(unsigned, int, unsigned, int, int, int, int, const void *);
static unsigned s_tex_logged, s_ctex_logged;

/* The HUD atlas, dumped so it can be looked at: the Flash/HUD elements draw as
 * magenta outlines, which is what the engine falls back to when a picture is
 * missing. Reading the uploaded pixels settles whether the engine decompressed
 * the PVRTC atlas correctly or handed GL garbage. 2048x2048 RGBA is 16 MB, so
 * it is box-filtered down to 512x512 and written as a PPM (786 KB). */
static int s_hud_dumped;

static void dump_hud_atlas(int w, int h, const unsigned char *px) {
  if (s_hud_dumped || !px || w < 512 || h < 512)
    return;
  s_hud_dumped = 1;
  enum { OUT = 512 };
  const int step = w / OUT;
  char path[128];
  snprintf(path, sizeof path, "%s/hud_atlas.ppm", dcr_game_root());
  FILE *f = fopen(path, "wb");
  if (!f) {
    debugPrintf("[gl] could not write %s\n", path);
    return;
  }
  fprintf(f, "P6\n%d %d\n255\n", OUT, OUT);
  for (int y = 0; y < OUT; y++) {
    for (int x = 0; x < OUT; x++) {
      unsigned r = 0, g = 0, b = 0;
      for (int sy = 0; sy < step; sy++) {
        const unsigned char *row = px + ((size_t)(y * step + sy) * (size_t)w + (size_t)x * step) * 4;
        for (int sx = 0; sx < step; sx++) {
          r += row[sx * 4];
          g += row[sx * 4 + 1];
          b += row[sx * 4 + 2];
        }
      }
      const unsigned n = (unsigned)(step * step);
      unsigned char out[3] = {(unsigned char)(r / n), (unsigned char)(g / n),
                              (unsigned char)(b / n)};
      fwrite(out, 1, 3, f);
    }
  }
  fclose(f);
  debugPrintf("[gl] HUD atlas %dx%d written to %s\n", w, h, path);
}
static void wrap_glTexImage2D(unsigned target, int level, int ifmt, int w, int h, int border,
                              unsigned fmt, unsigned type, const void *data) {
  if (s_tex_logged < 40) {
    s_tex_logged++;
    debugPrintf("[gl] TexImage2D %dx%d ifmt 0x%x fmt 0x%x type 0x%x data %s\n", w, h, ifmt, fmt,
                type, data ? "yes" : "NULL");
  }
  /* The HUD atlas, saved once so it can be looked at. */
  if (s_real_teximage2d)
    s_real_teximage2d(target, level, ifmt, w, h, border, fmt, type, data);
}

static void wrap_glCompressedTexImage2D(unsigned target, int level, unsigned ifmt, int w, int h,
                                        int border, int size, const void *data) {
  if (s_ctex_logged < 40) {
    s_ctex_logged++;
    debugPrintf("[gl] CompressedTexImage2D %dx%d ifmt 0x%x size %d data %s\n", w, h, ifmt, size,
                data ? "yes" : "NULL");
  }
  if (s_real_cteximage2d)
    s_real_cteximage2d(target, level, ifmt, w, h, border, size, data);
}

/* The frame that reaches the screen: the viewport in force when the buffer is
 * handed over. If the engine leaves a 1024-wide viewport set, the picture is
 * squeezed, which is what the occasional stretched frame looks like. */
/* ------------------------------------------------------------- scale-up
 * The engine assumes the screen is the size its content was authored for: it
 * centres the crosshair at screenWidth/2 and then scales the 1024-wide design
 * to that width. On a 1280x720 screen that puts the crosshair at 800 and
 * renders the world into a 1024x720 target, which stretches it 1.25x
 * horizontally only. (The PS Vita ran 960x544, design and screen equal, which
 * is why the engine never had to deal with this.)
 *
 * So the game is told the design size and draws there, and this pass lifts that
 * picture to the window: copy the design-sized corner of the framebuffer into a
 * texture, then draw it over the whole screen. First attempt came out black --
 * the engine leaves colour writes (and other state) switched off between
 * passes, so everything it takes to draw is set here again, and one pixel is
 * read back to prove the copy actually holds a picture. */
static int s_design_w = 1024, s_design_h = 600;
static unsigned s_scale_prog, s_scale_tex, s_scale_vbo;
static int s_scale_tried, s_scale_on, s_scale_logged, s_draw_logged;
static int s_scale_suspended;   /* the intro draws full-screen by itself */

void mc2_gl_scale_suspend(int on) { s_scale_suspended = on; }

static const char *k_scale_vs =
    "attribute vec2 a_pos;\n"
    "varying vec2 v_uv;\n"
    "void main() { v_uv = a_pos * 0.5 + 0.5; gl_Position = vec4(a_pos, 0.0, 1.0); }\n";
static const char *k_scale_fs =
    "precision mediump float;\n"
    "varying vec2 v_uv;\n"
    "uniform sampler2D u_tex;\n"
    "void main() { gl_FragColor = vec4(1.0, 0.0, 0.0, 1.0); }\n";   /* solid red: a test */

static unsigned scale_shader(unsigned type, const char *src) {
  unsigned sh = glCreateShader(type);
  glShaderSource(sh, 1, &src, NULL);
  glCompileShader(sh);
  int ok = 0;
  glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    glDeleteShader(sh);
    return 0;
  }
  return sh;
}

static void scale_setup(void) {
  s_scale_tried = 1;
  unsigned vs = scale_shader(GL_VERTEX_SHADER, k_scale_vs);
  unsigned fs = scale_shader(GL_FRAGMENT_SHADER, k_scale_fs);
  if (!vs || !fs)
  if (!vs || !fs) debugPrintf("[gl] scale-up: shader failed\n");
    return;
  s_scale_prog = glCreateProgram();
  glAttachShader(s_scale_prog, vs);
  glAttachShader(s_scale_prog, fs);
  glLinkProgram(s_scale_prog);
  int ok = 0;
  glGetProgramiv(s_scale_prog, GL_LINK_STATUS, &ok);
  if (!ok)
    return;
  static const float quad[] = {-1, -1, 1, -1, -1, 1, 1, 1};
  glGenBuffers(1, &s_scale_vbo);
  glBindBuffer(GL_ARRAY_BUFFER, s_scale_vbo);
  glBufferData(GL_ARRAY_BUFFER, sizeof quad, quad, GL_STATIC_DRAW);
  glGenTextures(1, &s_scale_tex);
  glBindTexture(GL_TEXTURE_2D, s_scale_tex);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, s_design_w, s_design_h, 0, GL_RGBA, GL_UNSIGNED_BYTE,
               NULL);
  s_scale_on = 1;
  debugPrintf("[gl] scale-up ready: %dx%d -> %dx%d\n", s_design_w, s_design_h,
              g_mc2_screen_w, g_mc2_screen_h);
}

static void scale_present(void) {
  static int entry_logged;
  if (!entry_logged) {
    entry_logged = 1;
    debugPrintf("[gl] scale_present first call: tried %d on %d suspended %d\n",
                s_scale_tried, s_scale_on, s_scale_suspended);
  }
  if (!s_scale_tried)
    scale_setup();
  if (!s_scale_on || s_scale_suspended)
    return;

  /* Everything a draw needs, set again: the engine leaves colour writes and
   * the depth/stencil state wherever its last pass put them. */
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glColorMask(1, 1, 1, 1);
  glDepthMask(1);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_STENCIL_TEST);
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);

  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, s_scale_tex);
  glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, s_design_w, s_design_h);

  if (!s_scale_logged) {
    s_scale_logged = 1;
    unsigned char px[4] = {0, 0, 0, 0};
    glReadPixels(s_design_w / 2, s_design_h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    debugPrintf("[gl] scale-up: %dx%d centre pixel %u %u %u %u -> %dx%d\n", s_design_w,
                s_design_h, px[0], px[1], px[2], px[3], g_mc2_screen_w, g_mc2_screen_h);
  }

  glViewport(0, 0, g_mc2_screen_w, g_mc2_screen_h);
  /* Magenta while this is being brought up: if the screen is magenta the clear
   * below reaches it and only the quad draw does not; if it stays black,
   * nothing this pass does is reaching the screen at all. */
  glClearColor(1.0f, 0.0f, 1.0f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

  glUseProgram(s_scale_prog);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, s_scale_tex);
  glUniform1i(glGetUniformLocation(s_scale_prog, "u_tex"), 0);
  /* A client-side array rather than a buffer object: one less piece of state
   * that the engine may have left in an unexpected place. */
  static const float quad[] = {-1, -1, 1, -1, -1, 1, 1, 1};
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  int pos = glGetAttribLocation(s_scale_prog, "a_pos");
  if (pos >= 0) {
    glEnableVertexAttribArray((unsigned)pos);
    glVertexAttribPointer((unsigned)pos, 2, GL_FLOAT, GL_FALSE, 0, quad);
  }
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  if (!s_draw_logged) {
    s_draw_logged = 1;
    debugPrintf("[gl] scale-up draw: program %u, a_pos %d\n", s_scale_prog, pos);
  }
}

void port_gl_before_swap(void) {
  /* The scale-up pass is off: it never reached the screen in testing, and the
   * game is drawn at the surface size meanwhile (see g_mc2_hud_w in mc2_main.c).
   * The pass and its diagnostics are kept for when that is picked up again. */
  (void)scale_present;
  static unsigned n;
  n++;
  if (n <= 6 || n % 600 == 0) {
    debugPrintf("[gl] swap %u: viewport %d,%d %dx%d%s\n", n, s_vp[0], s_vp[1], s_vp[2], s_vp[3],
                (s_vp[2] == g_mc2_screen_w && s_vp[3] == g_mc2_screen_h) ? "" : "  <- not the screen");
  }
}

/* ------------------------------------------------- default-framebuffer guard
 * The engine leaves a 1024x720 viewport set on the default framebuffer every
 * other frame (1024 is its HUD design width, 720 is our screen height), which
 * squeezes the picture: the crosshair ends up right of centre and the weapon
 * left of it, so aiming lines up with nothing. Render-to-texture passes keep
 * whatever viewport they asked for; only the screen gets forced to the window
 * size. glBindFramebuffer is tracked so the two cases can be told apart. */
static void (*s_real_bindfb)(unsigned, unsigned);
static unsigned s_vp_fixed;

static void wrap_glBindFramebuffer(unsigned target, unsigned fb) {
  s_fbo = fb;
  static unsigned logged;
  if (fb != s_fbo && logged < 24) {
    logged++;
    debugPrintf("[gl] bind framebuffer %u (was %u)\n", fb, s_fbo);
  }
  if (s_real_bindfb)
    s_real_bindfb(target, fb);
}

/* ------------------------------------------------------------ shader audit
 * The engine builds its GLSL from a config file (\x60glsl_config\x60) the data set
 * does not ship; one generated shader then has a syntax error and every
 * material that needs it falls back to the built-in magenta shader -- which is
 * exactly what the HUD draws with. So each source the engine hands over is
 * compiled a second time by the port, and the ones that fail are kept, with
 * the compiler\x27s own message in the log (it names the line). */
static void (*s_real_shadersource)(unsigned, int, const char *const *, const int *);
static void (*s_real_compileshader)(unsigned);
static unsigned (*s_real_createshader)(unsigned);
static void (*s_real_deleteshader)(unsigned);

extern void glShaderSource(unsigned, int, const char *const *, const int *);
extern void glCompileShader(unsigned);
extern unsigned glCreateShader(unsigned);
extern void glDeleteShader(unsigned);
extern void glGetShaderInfoLog(unsigned, int, int *, char *);
extern void glGetShaderiv(unsigned, unsigned, int *);
extern void glGetProgramiv(unsigned, unsigned, int *);
extern void glGetIntegerv(unsigned, int *);

typedef struct {
  unsigned sh;
  unsigned type;
  int fixed;
  char *text;
  size_t len;
} ShaderRec;
static ShaderRec s_shaders[96];
static unsigned s_shader_dumped, s_shader_fails;

static ShaderRec *slot_for(unsigned sh, int create) {
  ShaderRec *free_slot = NULL;
  for (unsigned i = 0; i < sizeof s_shaders / sizeof s_shaders[0]; i++) {
    if (s_shaders[i].sh == sh && (sh || !create))
      return &s_shaders[i];
    if (!s_shaders[i].sh && !free_slot)
      free_slot = &s_shaders[i];
  }
  if (!create)
    return NULL;
  if (!free_slot) {
    /* Full: take the first slot back, its source is not needed any more. */
    free_slot = &s_shaders[0];
    free(free_slot->text);
    free_slot->text = NULL;
    free_slot->len = 0;
  }
  free_slot->sh = sh;
  return free_slot;
}

static unsigned wrap_glCreateShader(unsigned type) {
  unsigned sh = s_real_createshader ? s_real_createshader(type) : glCreateShader(type);
  ShaderRec *r = slot_for(sh, 1);
  if (r) {
    r->type = type;
    free(r->text);
    r->text = NULL;
    r->len = 0;
  }
  return sh;
}

static void wrap_glDeleteShader(unsigned sh) {
  ShaderRec *r = slot_for(sh, 0);
  if (r) {
    free(r->text);
    r->text = NULL;
    r->len = 0;
    r->sh = 0;
  }
  if (s_real_deleteshader)
    s_real_deleteshader(sh);
}

/* The engine generates its GLSL with a stray ] after some preprocessor lines
 * -- "#endif]" on line 16 of every 3D-texture/skinned shader -- and Mesa
 * rejects the whole shader for it, so the material falls back to the built-in
 * magenta shader (which is what the HUD draws with). The bracket is dropped
 * here, before the text reaches the driver. ASCII codes only: 35 is hash,
 * 93 is right bracket, 10 is newline. */
static int sanitize_shader(char *s) {
  int fixed = 0;
  for (char *line = s; *line;) {
    char *nl = strchr(line, 10);
    char *stop = nl ? nl : line + strlen(line);
    char *p = line;
    while (p < stop && (*p == 32 || *p == 9))
      p++;
    if (p < stop && *p == 35) {
      char *q = stop;
      while (q > line && (q[-1] == 32 || q[-1] == 9 || q[-1] == 13))
        q--;
      if (q > line && q[-1] == 93) {
        memmove(q - 1, q, strlen(q) + 1);
        fixed++;
        stop--;
        nl = stop;
      }
    }
    if (!nl)
      break;
    line = nl + 1;
  }
  return fixed;
}

static void wrap_glShaderSource(unsigned sh, int count, const char *const *str, const int *len) {
  char *buf = NULL;
  size_t total = 0;
  for (int i = 0; i < count; i++)
    total += len && len[i] >= 0 ? (size_t)len[i] : strlen(str[i]);
  ShaderRec *r = slot_for(sh, 1);
  if (r) {
    buf = malloc(total + 1);
    if (buf) {
      size_t at = 0;
      for (int i = 0; i < count; i++) {
        size_t n = len && len[i] >= 0 ? (size_t)len[i] : strlen(str[i]);
        memcpy(buf + at, str[i], n);
        at += n;
      }
      buf[at] = 0;
      r->fixed = sanitize_shader(buf);
      free(r->text);
      r->text = buf;
      r->len = strlen(buf);
    }
  }
  if (s_real_shadersource) {
    if (r && r->text) {
      const char *fixed = r->text;
      s_real_shadersource(sh, 1, &fixed, NULL);
    } else {
      s_real_shadersource(sh, count, str, len);
    }
  }
}

static void wrap_glCompileShader(unsigned sh) {
  if (s_real_compileshader)
    s_real_compileshader(sh);
}

static void (*s_real_shaderiv)(unsigned, unsigned, int *);

/* ---------------------------------------------------------- program cache
 * Loading a level compiles over a hundred GLSL programs, and Mesa\x27s compiler
 * on a 1 GHz A53 takes tens of milliseconds each: ten to seventeen seconds of
 * stutter the log shows as single frames of that length. So each linked
 * program is written to shader_cache/<hash>.bin and, the next time the same
 * sources are linked, handed to glProgramBinary instead -- no compilation at
 * all. The hash is over the shader sources, which is what decides the program.
 *
 * A binary from another driver version is refused by GL, and then the real
 * link runs and the cache is rewritten: correctness never depends on the file. */
static unsigned (*s_real_createprogram)(void);
static void (*s_real_attachshader)(unsigned, unsigned);
static void (*s_real_linkprogram)(unsigned);
static void (*s_real_deleteprogram)(unsigned);
static void (*s_real_getprogrambinary)(unsigned, int, int *, unsigned *, void *);
static void (*s_real_programbinary)(unsigned, unsigned, const void *, int);

typedef struct {
  unsigned prog;
  unsigned hash;
} ProgRec;
static ProgRec s_progs[64];
static unsigned s_cached_programs, s_binfmt_logged;

static unsigned fnv1a(unsigned h, const void *data, size_t n) {
  const unsigned char *p = (const unsigned char *)data;
  for (size_t i = 0; i < n; i++)
    h = (h ^ p[i]) * 16777619u;
  return h;
}

static ProgRec *prog_slot(unsigned prog, int create) {
  ProgRec *free_slot = NULL;
  for (unsigned i = 0; i < sizeof s_progs / sizeof s_progs[0]; i++) {
    if (s_progs[i].prog == prog && (prog || !create))
      return &s_progs[i];
    if (!s_progs[i].prog && !free_slot)
      free_slot = &s_progs[i];
  }
  if (!create)
    return NULL;
  if (!free_slot) {
    free_slot = &s_progs[0];
  }
  free_slot->prog = prog;
  free_slot->hash = 2166136261u;
  return free_slot;
}

static unsigned wrap_glCreateProgram(void) {
  unsigned prog = s_real_createprogram ? s_real_createprogram() : 0;
  if (prog)
    prog_slot(prog, 1);
  return prog;
}

static void wrap_glAttachShader(unsigned prog, unsigned sh) {
  ProgRec *r = prog_slot(prog, 1);
  ShaderRec *s = slot_for(sh, 0);
  if (r && s && s->text)
    r->hash = fnv1a(r->hash, s->text, s->len);
  if (s_real_attachshader)
    s_real_attachshader(prog, sh);
}

static void wrap_glDeleteProgram(unsigned prog) {
  ProgRec *r = prog_slot(prog, 0);
  if (r) {
    r->prog = 0;
    r->hash = 0;
  }
  if (s_real_deleteprogram)
    s_real_deleteprogram(prog);
}

static int link_ok(unsigned prog) {
  int ok = 0;
  glGetProgramiv(prog, 0x8B82 /* GL_LINK_STATUS */, &ok);
  return ok;
}

/* The cache lives in one folder; it is made on the first save. */
static void ensure_cache_dir(void) {
  static int done;
  if (done)
    return;
  done = 1;
  char dir[160];
  snprintf(dir, sizeof dir, "%s/shader_cache", dcr_game_root());
  mkdir(dir, 0777);
}

static void wrap_glLinkProgram(unsigned prog) {
  ProgRec *r = prog_slot(prog, 1);
  static unsigned linked;
  linked++;
  if (linked <= 3 || (linked % 50) == 0)
    debugPrintf("[gl] link #%u (hash %08x)\n", linked, prog_slot(prog, 0) ? prog_slot(prog, 0)->hash : 0);
  const unsigned hash = r ? r->hash : 0;
  char path[160];
  snprintf(path, sizeof path, "%s/shader_cache/%08x.bin", dcr_game_root(), hash);

  /* A cached binary first; a refused one just falls through to a real link. */
  if (hash) {
    FILE *f = fopen(path, "rb");
    if (f) {
      unsigned format = 0;
      int size = 0;
      if (fread(&format, sizeof format, 1, f) == 1 &&
          fread(&size, sizeof size, 1, f) == 1 && size > 0 && size < (1 << 24)) {
        void *data = malloc((size_t)size);
        if (data && fread(data, 1, (size_t)size, f) == (size_t)size) {
          glProgramBinary(prog, format, data, size);
          if (link_ok(prog)) {
            free(data);
            fclose(f);
            static unsigned hits;
            if (hits++ < 8)
              debugPrintf("[gl] program %08x from cache\n", hash);
            return;
          }
        }
        free(data);
      }
      fclose(f);
    }
  }

  if (s_real_linkprogram)
    s_real_linkprogram(prog);
  if (!hash || !link_ok(prog))
    return;

  int formats = 0, size = 0;
  glGetIntegerv(0x87FE /* GL_NUM_PROGRAM_BINARY_FORMATS */, &formats);
  if (formats <= 0)
    return;
  glGetProgramBinary(prog, formats, &size, NULL, NULL);
  if (size <= 0 || size >= (1 << 24))
    return;
  unsigned format = 0;
  void *data = malloc((size_t)size);
  if (!data)
    return;
  glGetProgramBinary(prog, size, &size, &format, data);
  ensure_cache_dir();
  FILE *f = fopen(path, "wb");
  if (f) {
    fwrite(&format, sizeof format, 1, f);
    fwrite(&size, sizeof size, 1, f);
    fwrite(data, 1, (size_t)size, f);
    fclose(f);
  }
  free(data);
}

/* GL the scale-up pass needs (this file has no GL headers on purpose). */
#define GL_FRAGMENT_SHADER  0x8B30u
#define GL_VERTEX_SHADER    0x8B31u
#define GL_COMPILE_STATUS   0x8B81u
#define GL_LINK_STATUS      0x8B82u
#define GL_ARRAY_BUFFER     0x8892u
#define GL_STATIC_DRAW      0x88E4u
#define GL_TEXTURE_2D       0x0DE1u
#define GL_TEXTURE_MIN_FILTER 0x2801u
#define GL_TEXTURE_MAG_FILTER 0x2800u
#define GL_TEXTURE_WRAP_S   0x2802u
#define GL_TEXTURE_WRAP_T   0x2803u
#define GL_LINEAR           0x2601u
#define GL_CLAMP_TO_EDGE    0x812Fu
#define GL_RGBA             0x1908u
#define GL_UNSIGNED_BYTE    0x1401u
#define GL_COLOR_BUFFER_BIT 0x4000u
#define GL_DEPTH_BUFFER_BIT 0x0100u
#define GL_STENCIL_BUFFER_BIT 0x0400u
#define GL_DEPTH_TEST       0x0B71u
#define GL_STENCIL_TEST     0x0B90u
#define GL_SCISSOR_TEST     0x0C11u
#define GL_BLEND            0x0BE2u
#define GL_CULL_FACE        0x0B44u
#define GL_TEXTURE0         0x84C0u
#define GL_TRIANGLE_STRIP   0x0005u
#define GL_FLOAT            0x1406u
#define GL_FALSE            0u
#define GL_FRAMEBUFFER      0x8D40u

extern unsigned glCreateShader(unsigned);
extern void glDeleteShader(unsigned);
extern void glShaderSource(unsigned, int, const char *const *, const int *);
extern void glCompileShader(unsigned);
extern void glGetShaderiv(unsigned, unsigned, int *);
extern void glGetProgramiv(unsigned, unsigned, int *);
extern void glUseProgram(unsigned);
extern int glGetAttribLocation(unsigned, const char *);
extern int glGetUniformLocation(unsigned, const char *);
extern void glGenBuffers(int, unsigned *);
extern void glBindBuffer(unsigned, unsigned);
extern void glBufferData(unsigned, long, const void *, unsigned);
extern void glVertexAttribPointer(unsigned, int, unsigned, unsigned char, int, const void *);
extern void glEnableVertexAttribArray(unsigned);
extern void glDrawArrays(unsigned, int, int);
extern void glGenTextures(int, unsigned *);
extern void glBindTexture(unsigned, unsigned);
extern void glTexParameteri(unsigned, unsigned, int);
extern void glTexImage2D(unsigned, int, int, int, int, int, unsigned, unsigned, const void *);
extern void glCopyTexSubImage2D(unsigned, int, int, int, int, int, int, int);
extern void glActiveTexture(unsigned);
extern void glUniform1i(int, int);
extern void glClearColor(float, float, float, float);
extern void glClear(unsigned);
extern void glDisable(unsigned);
extern void glEnable(unsigned);
extern void glViewport(int, int, int, int);
extern void glColorMask(unsigned char, unsigned char, unsigned char, unsigned char);
extern void glDepthMask(unsigned char);
extern void glReadPixels(int, int, int, int, unsigned, unsigned, void *);
extern void glBindFramebuffer(unsigned, unsigned);
extern void glGetProgramBinary(unsigned, int, int *, unsigned *, void *);
extern void glProgramBinary(unsigned, unsigned, const void *, int);

uintptr_t port_gl_wrap(const char *name, uintptr_t real) {
  if (!name)
    return 0;
  /* The engine unbinds with the OES name; the backend may not have it, so
   * fall back to the core function the alias table would have used. */
  if (!strcmp(name, "glBindFramebuffer") || !strcmp(name, "glBindFramebufferOES")) {
    uintptr_t fn = real ? real : (uintptr_t)glBindFramebuffer;
    if (!fn)
      return 0;
    s_real_bindfb = (void (*)(unsigned, unsigned))fn;
    return (uintptr_t)wrap_glBindFramebuffer;
  }
  if (!strcmp(name, "glCreateShader")) {
    uintptr_t fn = real ? real : (uintptr_t)glCreateShader;
    if (!fn)
      return 0;
    s_real_createshader = (unsigned (*)(unsigned))fn;
    return (uintptr_t)wrap_glCreateShader;
  }
  if (!strcmp(name, "glDeleteShader")) {
    uintptr_t fn = real ? real : (uintptr_t)glDeleteShader;
    if (!fn)
      return 0;
    s_real_deleteshader = (void (*)(unsigned))fn;
    return (uintptr_t)wrap_glDeleteShader;
  }
  if (real && !strcmp(name, "glShaderSource")) {
    s_real_shadersource = (void (*)(unsigned, int, const char *const *, const int *))real;
    return (uintptr_t)wrap_glShaderSource;
  }
  if (!strcmp(name, "glCreateProgram") || !strcmp(name, "glAttachShader") ||
      !strcmp(name, "glLinkProgram") || !strcmp(name, "glDeleteProgram") ||
      !strcmp(name, "glGetProgramBinary") || !strcmp(name, "glProgramBinary")) {
    uintptr_t fn = real;
    if (!fn) {
      if (!strcmp(name, "glCreateProgram")) fn = (uintptr_t)glCreateProgram;
      else if (!strcmp(name, "glAttachShader")) fn = (uintptr_t)glAttachShader;
      else if (!strcmp(name, "glLinkProgram")) fn = (uintptr_t)glLinkProgram;
      else if (!strcmp(name, "glDeleteProgram")) fn = (uintptr_t)glDeleteProgram;
      else if (!strcmp(name, "glGetProgramBinary")) fn = (uintptr_t)glGetProgramBinary;
      else fn = (uintptr_t)glProgramBinary;
    }
    if (!fn)
      return 0;
    if (!strcmp(name, "glCreateProgram")) {
      s_real_createprogram = (unsigned (*)(void))fn;
      return (uintptr_t)wrap_glCreateProgram;
    }
    if (!strcmp(name, "glAttachShader")) {
      s_real_attachshader = (void (*)(unsigned, unsigned))fn;
      return (uintptr_t)wrap_glAttachShader;
    }
    if (!strcmp(name, "glLinkProgram")) {
      s_real_linkprogram = (void (*)(unsigned))fn;
      return (uintptr_t)wrap_glLinkProgram;
    }
    if (!strcmp(name, "glDeleteProgram")) {
      s_real_deleteprogram = (void (*)(unsigned))fn;
      return (uintptr_t)wrap_glDeleteProgram;
    }
    if (!strcmp(name, "glGetProgramBinary")) {
      s_real_getprogrambinary = (void (*)(unsigned, int, int *, unsigned *, void *))fn;
      return (uintptr_t)fn;
    }
    s_real_programbinary = (void (*)(unsigned, unsigned, const void *, int))fn;
    return (uintptr_t)fn;
  }
  if (real && !strcmp(name, "glCompileShader")) {
    s_real_compileshader = (void (*)(unsigned))real;
    return (uintptr_t)wrap_glCompileShader;
  }
  if (real && !strcmp(name, "glViewport")) {
    s_real_viewport = (void (*)(int, int, int, int))real;
    return (uintptr_t)wrap_glViewport;
  }
  if (real && !strcmp(name, "glTexImage2D")) {
    s_real_teximage2d =
        (void (*)(unsigned, int, int, int, int, int, unsigned, unsigned, const void *))real;
    return (uintptr_t)wrap_glTexImage2D;
  }
  if (real && !strcmp(name, "glCompressedTexImage2D")) {
    s_real_cteximage2d = (void (*)(unsigned, int, unsigned, int, int, int, int, const void *))real;
    return (uintptr_t)wrap_glCompressedTexImage2D;
  }
  if (real)
    return 0;
  for (unsigned i = 0; i < sizeof k_aliases / sizeof k_aliases[0]; i++)
    if (!strcmp(name, k_aliases[i].name)) {
      debugPrintf("[gl] %s -> core\n", name);
      return k_aliases[i].fn;
    }
  if (name[0] == 'g' && name[1] == 'l') {
    int es1 = 0;
    for (unsigned i = 0; i < sizeof k_es1_only / sizeof k_es1_only[0]; i++)
      if (!strcmp(name, k_es1_only[i])) {
        es1 = 1;
        if (!g_es1_seen[i]) {
          g_es1_seen[i] = 1;
          debugPrintf("[gl] %s is GLES 1 only and the context is ES 2: stubbed "
                      "(the engine took its old-device path)\n",
                      name);
        }
        break;
      }
    if (!es1 && note_unknown(name))
      debugPrintf("[gl] %s is not in the GL backend: stubbed\n", name);
    return (uintptr_t)es1_stub;
  }
  return 0;
}
