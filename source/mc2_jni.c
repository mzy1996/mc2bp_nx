/* mc2_jni.c -- the Java side of Modern Combat 2: Black Pegasus, answered in C.
 *
 * Ported from MC2BPegasus-Vita source/java.c (the FalsoJNI tables), which
 * answered the engine's Java calls by matching a method's NAME alone and
 * ignoring both the class it was looked up on and its signature. The same 87
 * answers are kept here, through the runtime's port_jni_invoke hook, which
 * sees every call before the handler tables. Matching by name keeps the Vita
 * port's coverage without needing to know which Java class declares what; the
 * return kind still comes from the signature (m->ret), so the runtime's own
 * fallbacks (an unhandled String getter answers "") keep working.
 *
 * Differences from the Vita port, on purpose:
 *   - objects are real runtime objects (one singleton per class), never the
 *     0x42424242 placeholder FalsoJNI handed out;
 *   - strings are immortal (see ret_str below -- the engine reads the chars
 *     after DeleteLocalRef, which frees a normal string's buffer);
 *   - the audio answers call the port's mixer through weak hooks, so this
 *     file links and behaves sensibly before audio.c exists;
 *   - two device getters the Vita port passed as nativeGetInfo() arguments
 *     (getDeviceModel, getAndroidRelease) are answered as methods too, for
 *     builds of the engine that ask for them that way.
 *
 * NOT answered here (no Java in this runtime and nothing in the Vita port
 * either): IMEI/IMSI, SharedPreferences, AudioTrack/AudioRecord (the engine's
 * audio is the GLMediaPlayer Java API below), Surface/EGL (the port owns the
 * context), and Gameloft's installer/DRM classes.
 *
 * MIT. FalsoJNI answers (C) the MC2BPegasus-Vita authors; this port (C) the
 * mc2bp_nx authors.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dcr_time.h"
#include "jni.h"
#include "mc2_jni_args.h"
#include "port_config.h"
#include "util.h"

/* mc2_main.c: the rendering size (config.ini [display] resolution), the same
 * numbers the engine is given and the touch coordinates are scaled into. */
extern int g_mc2_screen_w, g_mc2_screen_h;
/* mc2_config.c: what the Flash side is told the stage is (see h_width). */
extern int g_mc2_hud_w, g_mc2_hud_h;

/* The device the Vita port presented (main.c: nativeGetInfo arguments). */
#define MC2_DEVICE_MODEL "sony ericsson_R800i"
#define MC2_ANDROID_RELEASE "2.3.4"
#define MC2_BUILD_ID "GL_00"
#define MC2_COUNTRY "US"

/* ============================================================== strings
 * Strings handed to the game must outlive the call. The engine does
 *   chars = GetStringUTFChars(s); DeleteLocalRef(s); ... use chars ...
 * which is fine on Android (the chars are a copy that lives until
 * ReleaseStringUTFChars), but not here: the runtime's GetStringUTFChars
 * returns the string's own buffer, and DeleteLocalRef frees it at once.
 * Every answer this file gives is one of a handful of fixed strings, so
 * keeping each alive for good costs nothing. */
static volatile int g_str_lock;

static void lock_strs(void) {
  while (__atomic_exchange_n(&g_str_lock, 1, __ATOMIC_ACQUIRE)) {
  }
}

static void unlock_strs(void) { __atomic_store_n(&g_str_lock, 0, __ATOMIC_RELEASE); }

static jvalue ret_str(const char *s) {
  static struct {
    char *val;
    JObj *o;
  } cache[32];
  static int n;
  if (!s)
    return jv_l(NULL);
  lock_strs();
  for (int i = 0; i < n; i++)
    if (!strcmp(cache[i].val, s)) {
      JObj *o = cache[i].o;
      unlock_strs();
      return jv_l(o);
    }
  JObj *o = jni_str(s);
  if (o) {
    o->immortal = 1;
    if (n < (int)(sizeof cache / sizeof cache[0])) {
      char *copy = strdup(s);
      if (copy) {
        cache[n].val = copy;
        cache[n].o = o;
        n++;
      }
    }
  }
  unlock_strs();
  return jv_l(o);
}

/* ============================================================== arguments
 * The runtime marshals arguments by signature, so a handler that reads
 * a[3] of a two-argument call would read past the array. These helpers
 * count the signature's parameters first and answer a default when the
 * engine called the method with fewer arguments than the Vita port saw. */
static jint arg_i(const jvalue *a, const JMethod *m, int i, jint dflt) {
  if (!a || i < 0 || i >= sig_argc(m->sig))
    return dflt;
  char t = arg_type_at(m->sig, i);
  if (t != 'I' && t != 'S' && t != 'B' && t != 'Z' && t != 'C')
    return dflt;
  return a[i].i;
}

static jdouble arg_d(const jvalue *a, const JMethod *m, int i, jdouble dflt) {
  if (!a || i < 0 || i >= sig_argc(m->sig))
    return dflt;
  char t = arg_type_at(m->sig, i);
  if (t != 'F' && t != 'D')
    return dflt;
  return t == 'D' ? a[i].d : (jdouble)a[i].f;
}

static const char *arg_s(const jvalue *a, const JMethod *m, int i) {
  if (!a || i < 0 || i >= sig_argc(m->sig))
    return "";
  if (arg_type_at(m->sig, i) != 'L')
    return ""; /* not an object: never read the slot as a pointer */
  return jni_utf(a[i].l);
}

/* A placeholder object of the method's own return class, else of its class.
 * The engine treats every Java object as an opaque handle (it never calls a
 * method on one that matters here), so a per-class singleton is enough. */
static jvalue ret_obj_of(const JMethod *m, const char *fallback_cls) {
  const char *r = strchr(m->sig, ')');
  if (r && r[1] == 'L') {
    char cls[112];
    const char *b = r + 2, *e = strchr(b, ';');
    size_t n = e ? (size_t)(e - b) : strlen(b);
    if (n >= sizeof cls)
      n = sizeof cls - 1;
    memcpy(cls, b, n);
    cls[n] = 0;
    if (!strcmp(cls, "java/lang/String"))
      return ret_str("");
    if (!strcmp(cls, "java/lang/Object") && fallback_cls)
      return jv_l(jni_singleton(fallback_cls));
    return jv_l(jni_singleton(cls));
  }
  return jv_l(jni_singleton(fallback_cls ? fallback_cls : m->cls->name));
}

/* ============================================================== audio
 * The engine's audio is entirely the GLMediaPlayer/SoundManager Java API:
 * loadMusic/loadSound by (id, name), then play*, pause*, stop*, unload* by
 * id, with a double volume and the same answers the Vita port's mixer gave
 * (source/reimpl/audio.c). Those calls land here. The mixer itself is not
 * part of this file: it is a set of WEAK hooks, so this translation unit
 * links and runs alone, and audio.c plugs in by defining any of them with
 * the prototypes below (exactly the Vita port's mc2_audio_* API).
 *
 * Until it does, the answers stay coherent on their own: a small state table
 * remembers what was loaded/played/stopped, so isMusicPlaying(), isSoundLoaded()
 * and getSoundStatus() still tell the engine what it just did. get*Duration()
 * cannot be known without a decoder and answers 0. */
#define MC2_AUDIO_IDS 2048

extern void mc2_audio_load_music(int id, const char *name) __attribute__((weak));
extern void mc2_audio_load_sound(int id, const char *name) __attribute__((weak));
extern void mc2_audio_play_music(int id, int loop) __attribute__((weak));
extern void mc2_audio_play_sound(int id, int loop, const char *fallback_name,
                                 float volume) __attribute__((weak));
extern void mc2_audio_pause_music(int id) __attribute__((weak));
extern void mc2_audio_resume_music(int id) __attribute__((weak));
extern void mc2_audio_stop_music(int id) __attribute__((weak));
extern void mc2_audio_pause_sound(int id) __attribute__((weak));
extern void mc2_audio_resume_sound(int id) __attribute__((weak));
extern void mc2_audio_stop_sound(int id) __attribute__((weak));
extern void mc2_audio_pause_all(void) __attribute__((weak));
extern void mc2_audio_resume_all(void) __attribute__((weak));
extern void mc2_audio_stop_all(void) __attribute__((weak));
extern void mc2_audio_set_volume(int id, float volume) __attribute__((weak));
extern void mc2_audio_unload_music(int id) __attribute__((weak));
extern void mc2_audio_unload_sound(int id) __attribute__((weak));
extern void mc2_audio_reset_sound(int id) __attribute__((weak));
extern int mc2_audio_is_sound_loaded(int id) __attribute__((weak));
extern int mc2_audio_is_music_playing(int id) __attribute__((weak));
extern int mc2_audio_is_sound_playing(int id) __attribute__((weak));
extern int mc2_audio_get_music_duration(int id) __attribute__((weak));
extern int mc2_audio_get_sound_duration(int id) __attribute__((weak));

static uint8_t g_loaded[MC2_AUDIO_IDS / 8];      /* loadSound() ran for this id */
static uint8_t g_snd_playing[MC2_AUDIO_IDS / 8]; /* playSound() and no stop since */
static int g_music_id = -1;                      /* the id the last playMusic started */
static int g_music_playing;
static int g_music_paused;

static int id_ok(int id) { return id >= 0 && id < MC2_AUDIO_IDS; }

static int bit_get(const uint8_t *m, int id) { return (m[id >> 3] >> (id & 7)) & 1; }

static void bit_set(uint8_t *m, int id, int v) {
  if (v)
    m[id >> 3] |= (uint8_t)(1u << (id & 7));
  else
    m[id >> 3] &= (uint8_t)~(1u << (id & 7));
}

static int bits_any(const uint8_t *m) {
  for (unsigned i = 0; i < MC2_AUDIO_IDS / 8; i++)
    if (m[i])
      return 1;
  return 0;
}

static void bits_clear(uint8_t *m) { memset(m, 0, MC2_AUDIO_IDS / 8); }

/* An id outside the table means "any" in the Vita port (valid_id() fails and
 * the mixer loops over everything). */
static int music_playing(int id) {
  if (mc2_audio_is_music_playing && mc2_audio_is_music_playing(id))
    return 1;
  if (!g_music_playing || g_music_paused)
    return 0;
  return id_ok(id) ? g_music_id == id : 1;
}

static int sound_playing(int id) {
  if (mc2_audio_is_sound_playing && mc2_audio_is_sound_playing(id))
    return 1;
  return id_ok(id) ? bit_get(g_snd_playing, id) : bits_any(g_snd_playing);
}

static int sound_loaded(int id) {
  if (mc2_audio_is_sound_loaded && mc2_audio_is_sound_loaded(id))
    return 1;
  return id_ok(id) ? bit_get(g_loaded, id) : bits_any(g_loaded);
}

/* ============================================================== handlers
 * Every handler is a JNI_H_DECL, i.e. (JObj *self, const jvalue *a,
 * const JMethod *m). */

/* ---- strings ---------------------------------------------------------- */
static JNI_H_DECL(h_sd_path) { return ret_str(MC2_SD_PATH); }
static JNI_H_DECL(h_package) { return ret_str(PORT_PACKAGE); }
static JNI_H_DECL(h_country) { return ret_str(MC2_COUNTRY); }
static JNI_H_DECL(h_empty_str) { return ret_str(""); }
static JNI_H_DECL(h_device_model) { return ret_str(MC2_DEVICE_MODEL); }
static JNI_H_DECL(h_android_release) { return ret_str(MC2_ANDROID_RELEASE); }

/* ---- objects ---------------------------------------------------------- */
/* getContext/getResources/getDefault/getByName/getParent/getSource/
 * getInstance: the Vita port answered one dummy object for all of them. */
static JNI_H_DECL(h_object) { return ret_obj_of(m, NULL); }

/* ---- values ----------------------------------------------------------- */
/* The Flash HUD lays itself out from these, but the menu is rendered into a
 * 1024x512 stage (MenuManager::LoadSWF; 2048x1024 when the quality setting is
 * 5) and then scaled to the screen. Answering the screen size here pushed every
 * Flash element off centre by screenWidth/1024: the reticle landed at 800 on a
 * 1280x720 screen and at 1800 on 1920x1080, both exactly (screenWidth/2) *
 * (screenWidth/1024). Answering the stage size puts them where it expects. */
static JNI_H_DECL(h_width) { return jv_i(g_mc2_hud_w); }
static JNI_H_DECL(h_height) { return jv_i(g_mc2_hud_h); }
/* Game.getManufacture(): profile 4, the Sony/Xperia branch the Xperia Play
 * data set was built for (the value nativeInit() is also given). */
static JNI_H_DECL(h_manufacture) { return jv_i(4); }

/* Wall-clock for the engine: the Vita port answered the process's uptime in
 * milliseconds (sceKernelGetProcessTimeWide()/1000), which is what a Java
 * System.currentTimeMillis() stand-in has to look like to a game that only
 * measures intervals with it. The runtime's monotonic clock leaves out the
 * suspensions and freezes, so a timed sequence is not stretched by the HOME
 * menu. */
static JNI_H_DECL(h_current_time) { return jv_j((jlong)(dcr_monotonic_ns() / 1000000ULL)); }

/* ---- saving ----------------------------------------------------------- */
/* WriteFile: the Vita port answered true without writing anything (java.c
 * method mapping: MID_WRITE_FILE -> boolean_true). The engine's own saving
 * goes through the file system, not through this. */
static JNI_H_DECL(h_write_file) {
  if (g_jni_log)
    debugPrintf("[jni] WriteFile(\"%s\") -> true (not written)\n", arg_s(a, m, 0));
  return jv_z(1);
}

/* ---- the activity ----------------------------------------------------- */
/* Exit / sendAppToBackground: the Vita port logged the request and stayed
 * alive (java.c method_exit). Kept: the engine's shutdown is where ports
 * crash, and the caller here runs inside the engine's own frame. */
static JNI_H_DECL(h_exit) {
  debugPrintf("[jni] %s: the game asked to leave (kept running, as the Vita port)\n", m->name);
  return jv_none();
}

/* ---- audio: loading --------------------------------------------------- */
/* The first int and the first String argument of a method, by signature (the
 * parsing rules live in mc2_jni_args.h, which tools/test_jni_args.c covers). */
static int arg_first_i(const jvalue *a, const JMethod *m) {
  int i = arg_index_of(m->sig, 'I');
  return (a && i >= 0) ? (int)a[i].i : -1;
}

static const char *arg_first_s(const jvalue *a, const JMethod *m) {
  int i = arg_index_of(m->sig, 'L');
  return (a && i >= 0) ? jni_utf(a[i].l) : "";
}

static JNI_H_DECL(h_load_music) {
  const int id = arg_first_i(a, m);
  const char *name = arg_first_s(a, m);
  if (mc2_audio_load_music)
    mc2_audio_load_music(id, name);
  if (g_jni_log)
    debugPrintf("[jni] loadMusic(%d, \"%s\")\n", id, name);
  return jv_none();
}

static JNI_H_DECL(h_load_sound) {
  const int id = arg_first_i(a, m);
  const char *name = arg_first_s(a, m);
  if (mc2_audio_load_sound)
    mc2_audio_load_sound(id, name);
  if (id_ok(id))
    bit_set(g_loaded, id, 1);
  if (g_jni_log)
    debugPrintf("[jni] loadSound(%d, \"%s\")\n", id, name);
  return jv_none();
}

/* ---- audio: playing --------------------------------------------------- */
static JNI_H_DECL(h_play_music) {
  const int id = arg_i(a, m, 0, -1);
  const int loop = arg_i(a, m, 1, 0);
  if (mc2_audio_play_music)
    mc2_audio_play_music(id, loop);
  if (id_ok(id)) {
    g_music_id = id;
    g_music_playing = 1;
    g_music_paused = 0;
  }
  if (g_jni_log)
    debugPrintf("[jni] playMusic(%d, loop %d)\n", id, loop);
  return jv_none();
}

/* playSound(id, loop, name, volume): the name is the asset the engine wants
 * played (the Vita port's mixer decoded it by that name when the id had not
 * been loaded yet), the volume is a double in 0..1. */
static JNI_H_DECL(h_play_sound) {
  const int id = arg_i(a, m, 0, -1);
  const int loop = arg_i(a, m, 1, 0);
  const char *name = arg_s(a, m, 2);
  const jdouble vol = arg_d(a, m, 3, 1.0);
  if (mc2_audio_play_sound)
    mc2_audio_play_sound(id, loop, name, (float)vol);
  if (id_ok(id)) {
    bit_set(g_snd_playing, id, 1);
    if (name && name[0])
      bit_set(g_loaded, id, 1); /* the mixer loads on demand */
  }
  if (g_jni_log)
    debugPrintf("[jni] playSound(%d, loop %d, \"%s\", %.2f)\n", id, loop, name, vol);
  return jv_none();
}

/* ---- audio: transport ------------------------------------------------- */
static JNI_H_DECL(h_pause_music) {
  const int id = arg_i(a, m, 0, -1);
  if (mc2_audio_pause_music)
    mc2_audio_pause_music(id);
  g_music_paused = 1;
  return jv_none();
}

static JNI_H_DECL(h_resume_music) {
  const int id = arg_i(a, m, 0, -1);
  if (mc2_audio_resume_music)
    mc2_audio_resume_music(id);
  g_music_paused = 0;
  return jv_none();
}

static JNI_H_DECL(h_stop_music) {
  const int id = arg_i(a, m, 0, -1);
  if (mc2_audio_stop_music)
    mc2_audio_stop_music(id);
  if (id_ok(id) && g_music_id == id)
    g_music_playing = 0;
  else if (!id_ok(id)) {
    g_music_playing = 0;
    g_music_id = -1;
  }
  return jv_none();
}

static JNI_H_DECL(h_pause_sound) {
  const int id = arg_i(a, m, 0, -1);
  if (mc2_audio_pause_sound)
    mc2_audio_pause_sound(id);
  return jv_none();
}

static JNI_H_DECL(h_resume_sound) {
  const int id = arg_i(a, m, 0, -1);
  if (mc2_audio_resume_sound)
    mc2_audio_resume_sound(id);
  return jv_none();
}

static JNI_H_DECL(h_stop_sound) {
  const int id = arg_i(a, m, 0, -1);
  if (mc2_audio_stop_sound)
    mc2_audio_stop_sound(id);
  if (id_ok(id))
    bit_set(g_snd_playing, id, 0);
  else
    bits_clear(g_snd_playing);
  return jv_none();
}

static JNI_H_DECL(h_reset_sound) {
  const int id = arg_i(a, m, 0, -1);
  if (mc2_audio_reset_sound)
    mc2_audio_reset_sound(id);
  if (id_ok(id))
    bit_set(g_snd_playing, id, 0);
  else
    bits_clear(g_snd_playing);
  return jv_none();
}

/* stopAllSounds(int): the Vita port discarded the argument and stopped every
 * sound (mc2_audio_stop_sound(-1)). */
static JNI_H_DECL(h_stop_all_sounds) {
  (void)arg_i(a, m, 0, -1);
  if (mc2_audio_stop_sound)
    mc2_audio_stop_sound(-1);
  bits_clear(g_snd_playing);
  return jv_none();
}

/* Pause / PauseMusicBG / pauseAllMusic / pauseAllSound / pauseAllSounds */
static JNI_H_DECL(h_pause_all) {
  if (mc2_audio_pause_all)
    mc2_audio_pause_all();
  g_music_paused = 1;
  return jv_none();
}

/* PlayBGMusic / ResumeMusicBG / resumeAllSound */
static JNI_H_DECL(h_resume_all) {
  if (mc2_audio_resume_all)
    mc2_audio_resume_all();
  g_music_paused = 0;
  return jv_none();
}

/* StopMusicBG / stopAllMusic */
static JNI_H_DECL(h_stop_all) {
  if (mc2_audio_stop_all)
    mc2_audio_stop_all();
  g_music_playing = 0;
  g_music_id = -1;
  bits_clear(g_snd_playing);
  return jv_none();
}

static JNI_H_DECL(h_set_volume) {
  const int id = arg_i(a, m, 0, -1);
  const jdouble vol = arg_d(a, m, 1, 1.0);
  if (mc2_audio_set_volume)
    mc2_audio_set_volume(id, (float)vol);
  return jv_none();
}

static JNI_H_DECL(h_unload_music) {
  const int id = arg_i(a, m, 0, -1);
  if (mc2_audio_unload_music)
    mc2_audio_unload_music(id);
  if (id_ok(id) && g_music_id == id)
    g_music_playing = 0;
  return jv_none();
}

static JNI_H_DECL(h_unload_sound) {
  const int id = arg_i(a, m, 0, -1);
  if (mc2_audio_unload_sound)
    mc2_audio_unload_sound(id);
  if (id_ok(id)) {
    bit_set(g_loaded, id, 0);
    bit_set(g_snd_playing, id, 0);
  }
  return jv_none();
}

/* ---- audio: state ----------------------------------------------------- */
static JNI_H_DECL(h_is_sound_loaded) { return jv_i(sound_loaded(arg_i(a, m, 0, -1))); }
static JNI_H_DECL(h_is_music_playing) { return jv_i(music_playing(arg_i(a, m, 0, -1))); }
static JNI_H_DECL(h_is_sound_playing) { return jv_i(sound_playing(arg_i(a, m, 0, -1))); }

/* isMediaPlaying: the Vita port ORed the music and sound answers. */
static JNI_H_DECL(h_is_media_playing) {
  const int id = arg_i(a, m, 0, -1);
  return jv_i(music_playing(id) || sound_playing(id));
}

/* Durations are in milliseconds and come from the decoder, which only the
 * mixer knows; 0 (as the Vita port before a track was decoded). */
static JNI_H_DECL(h_music_duration) {
  const int id = arg_i(a, m, 0, -1);
  return jv_i(mc2_audio_get_music_duration ? mc2_audio_get_music_duration(id) : 0);
}

static JNI_H_DECL(h_sound_duration) {
  const int id = arg_i(a, m, 0, -1);
  return jv_i(mc2_audio_get_sound_duration ? mc2_audio_get_sound_duration(id) : 0);
}

/* GetCurrentTime's neighbour in the table: getSoundStatus == is it playing. */
static JNI_H_DECL(h_sound_status) { return jv_i(sound_playing(arg_i(a, m, 0, -1))); }

/* ============================================================== the table
 * name, the class it must be on (NULL: any -- FalsoJNI's name-only matching,
 * and no two of java.c's 87 answers share a name, so nothing needs scoping),
 * the handler. A method not here falls through to the runtime: its default
 * answer, logged once as unhandled ("[jni] unhandled ..." in debug.log),
 * which is how new ones show up.
 *
 * If a future build does use one name on two classes with different answers,
 * fill the cls column for both entries and the match below will split them. */
typedef struct {
  const char *name;
  const char *cls;
  JMethodFn fn;
} Mc2Method;

static const Mc2Method k_methods[] = {
    /* --- the data folder and the package (java.c: MID_GET_PATH /
     * MID_GET_PACKAGE_NAME / MID_GET_COUNTRY) --- */
    {"getPath", NULL, h_sd_path},
    {"getAbsolutePath", NULL, h_sd_path},
    /* The same folder under the names a later build may use for it (the
     * runtime maps the Android paths these stand for into the game folder,
     * so answering the shared-storage one keeps one layout). */
    {"getSDFolder", NULL, h_sd_path},
    {"getExternalStorageDirectory", NULL, h_sd_path},
    /* The engine's private dirs: answered with the same base, so whatever it
     * writes lands in one tree (its saves are not Android-shaped anyway). */
    {"getFilesDir", NULL, h_sd_path},
    {"getExternalFilesDir", NULL, h_sd_path},
    {"getCacheDir", NULL, h_sd_path},
    {"getPackageName", NULL, h_package},
    {"getCountry", NULL, h_country},

    /* --- context/resources handles: one opaque object each (MID_GET_CONTEXT
     * and MID_GET_INSTANCE all answered the same dummy) --- */
    {"getContext", NULL, h_object},
    {"getResources", NULL, h_object},
    {"getDefault", NULL, h_object},
    {"getByName", NULL, h_object},
    {"getParent", NULL, h_object},
    {"getSource", NULL, h_object},
    {"getInstance", NULL, h_object},

    /* --- strings the Vita port answered "" (MID_STRING_EMPTY, MID_READ_FILE,
     * MID_GET_PLAYLIST_NAME) --- */
    {"UserName", NULL, h_empty_str},
    {"Password", NULL, h_empty_str},
    {"getMessage", NULL, h_empty_str},
    {"getName", NULL, h_empty_str},
    {"getString", NULL, h_empty_str},
    {"getText", NULL, h_empty_str},
    {"getValue", NULL, h_empty_str},
    {"toString", NULL, h_empty_str},
    {"ReadFile", NULL, h_empty_str},
    {"GetPlayListName", NULL, h_empty_str},

    /* --- saving (MID_WRITE_FILE: true, nothing written) --- */
    {"WriteFile", NULL, h_write_file},

    /* --- capabilities (MID_BOOLEAN_FALSE / MID_BOOLEAN_TRUE) --- */
    {"IsWifiEnable", NULL, jni_h_false},
    {"exists", NULL, jni_h_false},
    {"isConnected", NULL, jni_h_false},
    {"isDirectory", NULL, jni_h_false},
    {"isEmpty", NULL, jni_h_false},
    {"ready", NULL, jni_h_true},

    /* --- the display and the device profile (MID_GET_WIDTH / MID_GET_HEIGHT /
     * MID_GET_MANUFACTURE) --- */
    {"getWidth", NULL, h_width},
    {"getHeight", NULL, h_height},
    {"getManufacture", NULL, h_manufacture},

    /* The two device facts the Vita port passed to nativeGetInfo() instead;
     * answered as methods for a build that asks for them this way. */
    {"getDeviceModel", NULL, h_device_model},
    {"getAndroidRelease", NULL, h_android_release},

    /* --- zero-answer integers (MID_INTEGER_ZERO) --- */
    {"GetPhoneLanguage", NULL, jni_h_zero},
    {"GetNumPlaylists", NULL, jni_h_zero},
    {"DisablePlaylist", NULL, jni_h_zero},
    {"isWifiEnabled", NULL, jni_h_zero},
    {"available", NULL, jni_h_zero},
    {"getCount", NULL, jni_h_zero},
    {"getId", NULL, jni_h_zero},
    {"length", NULL, jni_h_zero},

    /* --- time (MID_CURRENT_TIME) --- */
    {"GetCurrentTime", NULL, h_current_time},

    /* --- the activity (MID_EXIT: logged, the process stays) --- */
    {"Exit", NULL, h_exit},
    {"sendAppToBackground", NULL, h_exit},

    /* --- playlists, store, trophies, browser: nothing to reach --- */
    {"ChangeMusic", NULL, jni_h_void},
    {"SetPlaylist", NULL, jni_h_void},
    {"launchGLLive", NULL, jni_h_void},
    {"launchIGP", NULL, jni_h_void},
    {"notifyTrophy", NULL, jni_h_void},
    {"openBrowser", NULL, jni_h_void},
    /* A cached method id of the engine (mMethodnativeChangeStep); the Java
     * side never reaches this port, so a no-op is the whole answer. */
    {"nativeChangeStep", NULL, jni_h_void},

    /* --- generic object lifecycle: harmless no-ops --- */
    {"close", NULL, jni_h_void},
    {"connect", NULL, jni_h_void},
    {"disconnect", NULL, jni_h_void},
    {"flush", NULL, jni_h_void},
    {"release", NULL, jni_h_void},
    {"start", NULL, jni_h_void},
    {"stop", NULL, jni_h_void},

    /* --- audio: the mixer behind these is weak (see above) --- */
    {"loadMusic", NULL, h_load_music},
    {"loadSound", NULL, h_load_sound},
    {"loadSoundPool", NULL, h_load_sound},
    {"playMusic", NULL, h_play_music},
    {"playSound", NULL, h_play_sound},
    {"pauseMusic", NULL, h_pause_music},
    {"resumeMusic", NULL, h_resume_music},
    {"stopMusic", NULL, h_stop_music},
    {"pauseSound", NULL, h_pause_sound},
    {"resumeSound", NULL, h_resume_sound},
    {"stopSound", NULL, h_stop_sound},
    {"resetSound", NULL, h_reset_sound},
    {"unloadMusic", NULL, h_unload_music},
    {"unloadSound", NULL, h_unload_sound},
    {"setVolume", NULL, h_set_volume},
    {"Pause", NULL, h_pause_all},
    {"PauseMusicBG", NULL, h_pause_all},
    {"pauseAllMusic", NULL, h_pause_all},
    {"pauseAllSound", NULL, h_pause_all},
    {"pauseAllSounds", NULL, h_pause_all},
    {"PlayBGMusic", NULL, h_resume_all},
    {"ResumeMusicBG", NULL, h_resume_all},
    {"resumeAllSound", NULL, h_resume_all},
    {"StopMusicBG", NULL, h_stop_all},
    {"stopAllMusic", NULL, h_stop_all},
    /* The engine's own "stop everything" (its cached method id is stopAll,
     * next to stopAllMusic and stopAllSounds): it must stop both. */
    {"stopAll", NULL, h_stop_all},
    {"stopAllSounds", NULL, h_stop_all_sounds},

    /* --- audio: state --- */
    {"isSoundLoaded", NULL, h_is_sound_loaded},
    /* Not in java.c's table (the 1.0.0 build asked getSoundStatus instead);
     * the natural counterpart, answered from the same state, and harmless if
     * this build never calls it. */
    {"isSoundPlaying", NULL, h_is_sound_playing},
    {"isMusicPlaying", NULL, h_is_music_playing},
    {"isMediaPlaying", NULL, h_is_media_playing},
    {"getSoundStatus", NULL, h_sound_status},
    {"getMusicDuration", NULL, h_music_duration},
    {"getSoundDuration", NULL, h_sound_duration},
};

#define NMETHODS (sizeof k_methods / sizeof k_methods[0])

/* mc2.h: "1 while a menu wants the touch screen to itself". Nothing in the
 * Java surface the engine uses says so reliably (the Vita port had no such
 * flag and forwarded every touch to the engine), so this stays 0; a port that
 * finds the engine's own "in menu" state can set it from mc2_input.c. */
int g_mc2_in_menu;

static int is_class(const JMethod *m, const JObj *self, const char *cls) {
  if (!strcmp(m->cls->name, cls))
    return 1;
  return self && self->cls && jni_is(self, cls);
}

int port_jni_invoke(JObj *self, JMethod *m, const jvalue *args, jvalue *out) {
  if (!m || !m->cls)
    return 0;
  for (unsigned i = 0; i < NMETHODS; i++) {
    const Mc2Method *e = &k_methods[i];
    if (strcmp(e->name, m->name))
      continue;
    if (e->cls && !is_class(m, self, e->cls))
      continue;
    if (g_jni_log)
      debugPrintf("[jni] %s%s.%s%s (mc2)\n", m->is_static ? "static " : "", m->cls->name, m->name,
                  m->sig);
    *out = e->fn(self, args, m);
    return 1;
  }
  /* An unhandled String getter: the runtime would answer a fresh "" that the
   * engine's DeleteLocalRef frees under it (see ret_str); answer the immortal
   * one, and log it once, as the runtime would. */
  const char *r = strchr(m->sig, ')');
  if (r && !strcmp(r + 1, "Ljava/lang/String;")) {
    if (!m->warned) {
      ((JMethod *)m)->warned = 1;
      debugPrintf("[jni] unhandled %s%s.%s%s: \"\"\n", m->is_static ? "static " : "",
                  m->cls->name, m->name, m->sig);
    }
    *out = ret_str("");
    return 1;
  }
  /* An unhandled method that returns an object: hand back a real placeholder
   * rather than nothing. The engine stores these handles and dereferences them
   * later (Vehicle::StopSound -> SoundManagerVox::Stop crashed on a NULL sound
   * manager at +0xc1a0), and a placeholder just answers "" to everything,
   * which is what an absent Java object would do. */
  if (r && (r[1] == 76 /* 
'L'
 */ || r[1] == 91 /* 
'['
 */)) {
    if (!m->warned) {
      ((JMethod *)m)->warned = 1;
      debugPrintf("[jni] unhandled %s%s.%s%s: placeholder object\n",
                  m->is_static ? "static " : "", m->cls->name, m->name, m->sig);
    }
    *out = ret_obj_of(m, NULL);
    return 1;
  }
  return 0;
}

/* ============================================================== the tables
 * Everything is answered through port_jni_invoke above; these stay as the
 * runtime expects them (a NULL-first-row sentinel each). */
const JMethodDef jni_method_defs[] = {{NULL, NULL, NULL, NULL}};

/* Build.VERSION.SDK_INT: the Vita port said 10 (Android 2.3.3, the API level
 * Game.nativeGetInfo() is given as "2.3.4" belongs to), and
 * Context.WINDOW_SERVICE, which the Vita port registered as an int field id
 * holding the string "window". */
const JFieldDef jni_field_defs[] = {
    {"android/os/Build$VERSION", "SDK_INT", NULL, 10, NULL},
    {"android/os/Build", "SDK_INT", NULL, 10, NULL},
    {"android/content/Context", "WINDOW_SERVICE", NULL, 0, "window"},
    {NULL, NULL, NULL, 0, NULL},
};

/* The framework hierarchy the engine can be asked about by name (Activity is
 * a Context, the GLSurfaceView the port stands in for is a View). Only names
 * the engine's own classes and the framework classes it touches. */
const char *const jni_class_supers[][2] = {
    {"android/app/Activity", "android/content/Context"},
    {"android/app/Application", "android/content/Context"},
    {"android/content/ContextWrapper", "android/content/Context"},
    {"android/view/SurfaceView", "android/view/View"},
    {"android/opengl/GLSurfaceView", "android/view/SurfaceView"},
    {"com/gameloft/android/GAND/GloftBPHP/ML/GameGLSurfaceView", "android/opengl/GLSurfaceView"},
    {NULL, NULL},
};

/* Which classes do NOT exist. The Vita port's FindClass() always succeeded
 * (FalsoJNI returned a strdup of the name), so this stays empty: the engine
 * must see the same Java world it saw there. jni_class_exists() only consults
 * this list when the setup wrote no classes.txt; add e.g.
 * "com/gameloft/android/GAND/GloftBPHP/ML/GLive*" here to make a later build
 * skip a store/DLC path it would otherwise wait on. */
const char *const jni_missing_classes[] = {NULL};
