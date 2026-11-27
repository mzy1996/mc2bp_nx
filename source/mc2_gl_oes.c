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
/* The few GL constants and entry points the scale-up pass needs (the file has
 * no GL headers on purpose: it only wraps names). */
#define GL_FRAGMENT_SHADER 0x8B30u
#define GL_VERTEX_SHADER   0x8B31u
#define GL_COMPILE_STATUS  0x8B81u
#define GL_LINK_STATUS     0x8B82u
#define GL_ARRAY_BUFFER    0x8892u
#define GL_STATIC_DRAW     0x88E4u
#define GL_TEXTURE_2D      0x0DE1u
#define GL_TEXTURE_MIN_FILTER 0x2801u
#define GL_TEXTURE_MAG_FILTER 0x2800u
#define GL_TEXTURE_WRAP_S  0x2802u
#define GL_TEXTURE_WRAP_T  0x2803u
#define GL_LINEAR          0x2601u
#define GL_CLAMP_TO_EDGE   0x812Fu
#define GL_RGBA            0x1908u
#define GL_UNSIGNED_BYTE   0x1401u
#define GL_COLOR_BUFFER_BIT 0x4000u
#define GL_DEPTH_TEST      0x0B71u
#define GL_SCISSOR_TEST    0x0C11u
#define GL_BLEND           0x0BE2u
#define GL_TEXTURE0        0x84C0u
#define GL_TRIANGLE_STRIP  0x0005u
#define GL_FLOAT           0x1406u
#define GL_FALSE           0u

extern void glDeleteShader(unsigned);
extern void glBindBuffer(unsigned, unsigned);
extern unsigned glCreateShader(unsigned);
extern unsigned glCreateProgram(void);
extern void glShaderSource(unsigned, int, const char *const *, const int *);
extern void glCompileShader(unsigned);
extern void glUseProgram(unsigned);
extern int glGetAttribLocation(unsigned, const char *);
extern void glGenBuffers(int, unsigned *);
extern void glBufferData(unsigned, long, const void *, unsigned);
extern void glVertexAttribPointer(unsigned, int, unsigned, unsigned char, int, const void *);
extern void glEnableVertexAttribArray(unsigned);
extern void glDrawArrays(unsigned, int, int);
extern void glGenTextures(int, unsigned *);
extern void glBindTexture(unsigned, unsigned);
extern void glTexParameteri(unsigned, unsigned, int);
extern void glTexImage2D(unsigned, int, int, int, int, int, unsigned, unsigned, const void *);
extern void glGetProgramiv(unsigned, unsigned, int *);
extern void glGetShaderiv(unsigned, unsigned, int *);
extern void glTexSubImage2D(unsigned, int, int, int, int, int, unsigned, unsigned, const void *);
extern void glCopyTexSubImage2D(unsigned, int, int, int, int, int, int, int);
extern void glActiveTexture(unsigned);
extern void glUniform1i(int, int);
extern int glGetUniformLocation(unsigned, const char *);
extern void glClearColor(float, float, float, float);
extern void glClear(unsigned);
extern void glDisable(unsigned);
extern void glViewport(int, int, int, int);
extern void glAttachShader(unsigned, unsigned);
extern void glLinkProgram(unsigned);
extern void glDeleteProgram(unsigned);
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
  if (w == 2048 && h == 2048 && data && type == 0x1401 && level == 0)
    dump_hud_atlas(w, h, data);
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
 * The engine lays everything out for a screen the size of its design space and
 * scales to whatever it believes the surface is. Told 1280x720 it puts the
 * crosshair at 1280/2 inside a 1024-wide design and the 1.25x scale pushes it
 * to 800 -- 160 px right of centre -- and it renders the world into a
 * 1024x720 offscreen target, which stretches the picture.
 *
 * So the game is told the design size (1024x600) and draws there, and this
 * pass lifts that picture to the window: copy the design-sized corner of the
 * framebuffer into a texture, then draw it over the whole window. Design and
 * screen are then the same thing to the engine, which is the only situation it
 * was written for (the PS Vita ran at 960x544, its design size). */
static GLuint s_scale_prog, s_scale_tex, s_scale_vbo;
static int s_scale_ready, s_scale_ok = -1;
static int s_design_w = 1024, s_design_h = 600;

static const char *k_scale_vs =
    "attribute vec2 a_pos;\n"
    "varying vec2 v_uv;\n"
    "void main() { v_uv = a_pos * 0.5 + 0.5; gl_Position = vec4(a_pos, 0.0, 1.0); }\n";
static const char *k_scale_fs =
    "precision mediump float;\n"
    "varying vec2 v_uv;\n"
    "uniform sampler2D u_tex;\n"
    "void main() { gl_FragColor = texture2D(u_tex, v_uv); }\n";

static GLuint scale_shader(GLenum type, const char *src) {
  GLuint sh = glCreateShader(type);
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

static void scale_init(void) {
  s_scale_ready = 1;
  /* The upscale pass came out black on hardware: off until that is understood.
   * The design-size render and this pass are still here, just not used. */
  if (s_scale_ok <= 0)
    return;
  GLuint vs = scale_shader(GL_VERTEX_SHADER, k_scale_vs);
  GLuint fs = scale_shader(GL_FRAGMENT_SHADER, k_scale_fs);
  if (!vs || !fs)
    return;
  s_scale_prog = glCreateProgram();
  glAttachShader(s_scale_prog, vs);
  glAttachShader(s_scale_prog, fs);
  glLinkProgram(s_scale_prog);
  int ok = 0;
  glGetProgramiv(s_scale_prog, GL_LINK_STATUS, &ok);
  if (!ok)
    return;
}
