/* mc2_launcher.c -- the launcher's pre-flight check for Modern Combat 2.
 *
 * The launcher (64-bit) runs before the game program is installed, so it is
 * the only place a player can read what is wrong before anything is written
 * to the SD card. It answers two hooks:
 *
 *   port_launcher_check    the game data is where the engine will look for
 *                          it (one of the layouts the releases use);
 *   port_launcher_apk_note which engine build the APK carries, by the size
 *                          of lib/armeabi-v7a/libsandstorm2.so.
 *
 * MIT.
 */
#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>

#include "launcher.h"
#include "port_config.h"
#include "rt_apkfind.h"

#define MC2_LIB_ENTRY "lib/armeabi-v7a/libsandstorm2.so"

static int in_game_dir(const char *rel, unsigned long *size) {
  char path[512];
  snprintf(path, sizeof path, "/switch/" PORT_NAME "/%s", rel);
  struct stat st;
  if (stat(path, &st) != 0 || st.st_size <= 0)
    return 0;
  if (size)
    *size = (unsigned long)st.st_size;
  return 1;
}

/* The one layout the two supported builds use (the same folder mc2_main.c
 * reads). */
#define MC2_DATA_DIR "gameloft/games/GloftBPHP/data"

/* Any installed override (a forwarder id folder with an exefs.nsp): its
 * presence is the one piece of evidence a failed start cannot fake -- the
 * 32-bit program writes debug.log, but the launcher does not, so before the
 * first successful install there is no log to look at anywhere. */
static int find_override(char *out, size_t cap) {
  DIR *d = opendir("/atmosphere/contents");
  if (!d)
    return 0;
  int n = 0;
  struct dirent *e;
  while ((e = readdir(d))) {
    if (strncmp(e->d_name, "05", 2))
      continue;
    char path[512];
    snprintf(path, sizeof path, "/atmosphere/contents/%s/exefs.nsp", e->d_name);
    struct stat st;
    if (stat(path, &st) == 0 && st.st_size > 0) {
      n++;
      if (out && cap)
        snprintf(out, cap, "%s", e->d_name);
    }
  }
  closedir(d);
  return n;
}

int port_launcher_check(char *status, size_t scap, char *help, size_t hcap) {
  char rel[256];
  snprintf(rel, sizeof rel, "%s/Constants.bin", MC2_DATA_DIR);
  int have = in_game_dir(rel, NULL);
  snprintf(rel, sizeof rel, "%s/3d.pak", MC2_DATA_DIR);
  have = have && in_game_dir(rel, NULL);
  snprintf(rel, sizeof rel, "%s/2d.pak", MC2_DATA_DIR);
  have = have && in_game_dir(rel, NULL);
  if (have) {
    char ov[256] = "";
    int n = find_override(ov, sizeof ov);
    if (n)
      snprintf(status, scap, "game data: %s | installed: %s", MC2_DATA_DIR, ov);
    else
      snprintf(status, scap, "game data: %s | installed: none yet", MC2_DATA_DIR);
    return 0;
  }
  snprintf(status, scap, "game data: MISSING");
  snprintf(help, hcap,
           "Copy the game's data folder to:\n"
           "  sdmc:/switch/" PORT_NAME "/" MC2_DATA_DIR "/\n"
           "    (Constants.bin, 2d.pak, 3d.pak, audio/, menus/, intro/, ...)");
  return -1;
}

static int find_lib_entry(const RtZipEntry *e, void *ctx) {
  if (!strcmp(e->name, MC2_LIB_ENTRY)) {
    *(unsigned long *)ctx = e->size;
    return 1; /* stop */
  }
  return 0;
}

void port_launcher_apk_note(const char *apk_path) {
  if (launcher_bar_on() || !apk_path || !apk_path[0])
    return;
  unsigned long size = 0;
  if (rt_zip_walk_path(apk_path, find_lib_entry, &size) != 0 || !size) {
    printf("  engine: no " MC2_LIB_ENTRY " in this APK\n");
    return;
  }
  const char *what = size == MC2_LIB_SIZE_100 ? "1.0.0 (the PS Vita build)"
                     : size == MC2_LIB_SIZE_105 ? "1.0.5"
                                                : "an unknown build";
  printf("  engine: " MC2_LIB " %lu bytes -- %s\n", size, what);
}

/* The stock text names one package ("com.gameloft.android.GAND.GloftBPHP.ML")
 * and reads as a requirement; this port takes any Modern Combat 2 APK that
 * carries the engine library. The launcher does not check packages at all
 * (rt_boot.c's find_apks with a NULL manifest reader), so say what is
 * actually true. */
void port_launcher_instructions(void) {
  printf("  1. put your Modern Combat 2 APK in /switch/" PORT_NAME "\n"
         "     (any file name; it just has to contain\n"
         "     lib/armeabi-v7a/libsandstorm2.so; if the screen above shows\n"
         "     an \"engine:\" line, this step is already done)\n");
}

void port_launcher_apk_help(void) {
  printf("\nNo APK with lib/armeabi-v7a/libsandstorm2.so in /switch/" PORT_NAME ".\n"
         "Copy your Modern Combat 2 APK there (any name), or wrap a bare\n"
         "libsandstorm2.so into one with tools/repack_apk.py.\n");
}
