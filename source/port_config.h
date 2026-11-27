/* port_config.h -- Modern Combat 2: Black Pegasus for Switch (android32).
 *
 * MACROS ONLY: the runtime's exc32.S includes this header through
 * rt_settings.h, so nothing here may be C code (rt_boot.c's comment on
 * PORT_APK_ROLES notes that compound literals in the macro are fine -- they
 * only expand where a .c file uses it).
 *
 * The builds this port supports, both the same engine namespace
 * (Java_com_gameloft_android_GAND_GloftBPHP_ML_) and the same data layout:
 *
 *   1.0.0   com.gameloft.android.GAND.GloftBPHP.ML   libsandstorm2.so 6394280
 *           (the PS Vita port's build, SONAME libjni.so)
 *   1.0.5   com.gameloft.android.GAND.GloftBPHP.ML   libsandstorm2.so 7931887
 *           (the APK this port was developed against)
 *
 * The game's 1.2.7 installer packages are not supported: their engine library
 * is downloaded at first run from a Gameloft server that no longer exists, so
 * there is no library to run, and their data lives in a different place.
 * A 32-bit port of it would need that library and its own namespace.
 * MIT.
 */
#ifndef PORT_CONFIG_H
#define PORT_CONFIG_H

#define PORT_TITLE   "Modern Combat 2 Black Pegasus"
#define PORT_NAME    "mc2bp_nx"

/* The package both supported builds declare. The runtime's Android path
 * translation (/data/data/<pkg>/files, /data/app/<pkg>-1/base.apk) is built
 * around it. */
#define PORT_PACKAGE "com.gameloft.android.GAND.GloftBPHP.ML"

/* The engine library, as the APK's lib/armeabi-v7a entry is named. */
#define MC2_LIB          "libsandstorm2.so"
#define MC2_VERSION      "1.0.5"
#define MC2_LIB_SIZE_100 6394280UL
#define MC2_LIB_SIZE_127 6601880 /* 1.2.7 (ANMP.GloftBPHM.ML) */
#define MC2_LIB_SIZE_105 7931887UL

/* Both builds keep their data in <shared storage>/gameloft/games/GloftBPHP/;
 * the runtime maps that prefix into the game folder (dcr_path.c). */
#define RT_PATH_SD_SUBDIRS "gameloft"

/* The Java namespace both supported builds export their entry points under
 * (checked by mc2_main.c before anything is called). */
#define MC2_PFX "Java_com_gameloft_android_GAND_GloftBPHP_ML_"

/* The shared-storage folder the engine's Java side is handed (getPath /
 * getAbsolutePath); the data folder hangs under it. */
/* What the engine is told its external files directory is. Two layouts, one
 * per build: the 1.0.0/1.0.5 releases used the old shared folder, the store
 * build (GloftBPHM) asks for the scoped-storage one. */
#define MC2_SD_PATH      "/sdcard/gameloft/games/GloftBPHP/"
#define MC2_SD_PATH_BPHM "/sdcard/Android/data/com.gameloft.android.ANMP.GloftBPHM.ML/files/"

/* Any APK that carries the engine library is the game's, whatever it is
 * called (the runtime does not read its manifest for this port). */
#define PORT_APK_ROLES                                                                 \
  {.what = "the game",                                                                 \
   .name = "Modern Combat 2.apk",                                                      \
   .need = (const char *const[]){"lib/armeabi-v7a/libsandstorm2.so", NULL},            \
   .package = "com.gameloft.android.",                                                 \
   .flags = RT_APK_PACKAGE_PREFIX | RT_APK_PACKAGE_BONUS}

/* Audio is answered through the engine's own Java calls (GLMediaPlayer), not
 * through OpenSL ES, so the runtime's OpenSL layer is left out. */
#define RT_OPENSLES 0

#endif /* PORT_CONFIG_H */
