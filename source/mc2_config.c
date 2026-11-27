/* mc2_config.c -- config.ini for Modern Combat 2 (the runtime's INI engine,
 * rt_cfg.c, reads and writes it; this is the table). MIT. */
#include "rt_cfg.h"
#include "util.h"

#include "mc2.h"

int g_mc2_hud_w, g_mc2_hud_h;   /* what getWidth/getHeight answer: the screen */
Mc2Config g_mc2_cfg = {.fps60 = 1, .look_speed = 1.0f, .invert_y = 0, .touch = 1, .profile = 4, .hud_stage = 1};

static int g_boost = 1;
static int g_fps_choice = 0; /* index into "60,30" */
static int g_profile = 4;  /* the device profile told to the engine */

static const CfgOpt k_opts[] = {
    CFG_ROW_RESOLUTION("auto",
                       "Rendering resolution: auto (1080 if docked when the game starts, 720 in\n"
                       "# handheld), 1080 or 720."),
    {"display", "frame_rate", "60",
     "60 or 30 frames a second. The PS Vita port ran the game at 60; 30 runs\n"
     "# cooler in handheld.",
     CFG_CHOICE, "60,30", &g_fps_choice, 0, 0, 0, 0},
    {"controls", "look_speed", "1.0",
     "Right stick look speed (0.3 - 3.0).",
     CFG_FLOAT, NULL, &g_mc2_cfg.look_speed, 0.3f, 3.0f, 0, 0},
    {"controls", "invert_y", "false",
     "Invert the right stick's up/down.",
     CFG_BOOL, NULL, &g_mc2_cfg.invert_y, 0, 0, 0, 0},
    {"controls", "touch_screen", "true",
     "The touch screen works in handheld (the game's on-screen buttons, menus).",
     CFG_BOOL, NULL, &g_mc2_cfg.touch, 0, 0, 0, 0},
    /* Which device profile the engine is told it runs on: it picks the HUD
     * and texture set from it (4 = the Xperia Play the Vita port used). If the
     * Flash HUD draws unscaled, another profile may select a non-HD set. */
    {"display", "profile", "4",
     "Device profile told to the engine (1-5). 4 is the Xperia Play, whose HD "
     "HUD is drawn unscaled on a 720p screen; 1-3 select other asset sets.",
     CFG_INT, "1,2,3,4,5", &g_mc2_cfg.profile, 0, 0, 0, 0},
    CFG_ROW_BOOST("CPU at 1785 MHz while the game loads (frames over 50 ms), normal otherwise.",
                  &g_boost),
    CFG_ROW_GL_SELFTEST(NULL),
    /* On by default (the runtime's row has it off): during bring-up the log
     * on the console is the only way to see where a black screen stopped, and
     * it is only on screen until the game's first frame takes the window. */
    {"debug", "boot_log_on_screen", "true",
     "Show the start-up log on the screen until the game's first frame.",
     CFG_BOOL, NULL, NULL, 0, 0, 0, 0},
    CFG_ROW_LOG_JNI("Write every Java call the game makes to debug.log (slow; for bug reports).",
                    NULL),
};

static void apply(void) {
  g_mc2_cfg.fps60 = g_fps_choice == 0;
  debugPrintf("[config] resolution %s, %d fps, look speed %.2f%s, touch %s, boost %s\n",
              rt_config_get("display", "resolution"), g_mc2_cfg.fps60 ? 60 : 30,
              (double)g_mc2_cfg.look_speed, g_mc2_cfg.invert_y ? " (inverted)" : "",
              g_mc2_cfg.touch ? "on" : "off", g_boost ? "on" : "off");
}

static const CfgTable k_table = {
    .opts = k_opts,
    .nopts = CFG_COUNT(k_opts),
    .migrate = NULL,
    .nmigrate = 0,
    .version = 1,
    .apply = apply,
};

void dcr_config_load(void) { rt_config_load(&k_table); }
