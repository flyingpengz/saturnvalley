#include "sdl2_settings.h"
#include "sdl2_video.h"
#include "sdl2_bindings.h"
#include "platform/platform.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h> /* MoveFileExA */
#endif

#include "sdl2_profile.h"

#ifdef SV_ANDROID_MENU
static const char *const brightness_choices[] = {"Full", "Dim", "Dimmer"};
static const char *const refresh_choices[] = {"Auto", "60 Hz (saves battery)"};
static const char *const other_audio_choices[] = {"Keep playing", "Pause"};
static const char *const buffer_choices[] = {"Normal", "Large (less crackle)"};
static const char *const touch_size_choices[] = {"Small", "Normal", "Large"};
static const char *const touch_opacity_choices[] = {"Faint", "Normal", "Solid"};
#endif
static const char *const fast_forward_choices[] = {"2x", "3x", "4x", "6x"};
static const char *const fast_forward_button_choices[] = {"Toggle", "Hold"};
static const char *const exp_choices[] = {"Normal", "2x", "4x", "8x"};
static const char *const rumble_choices[] = {"Off", "Light", "Medium", "Strong"};
static const char *const run_choices[] = {"Off", "Hold", "Toggle"};
static const char *const redux_run_choices[] = {"Hold", "Toggle"};
static const char *const run_speed_choices[] = {"Normal", "1.25x", "1.5x", "1.75x", "2x", "2.5x", "3x"};
/* Auto is -1, before the choices older settings files number from 0 */
static const char *const scaling_choices[] = {
    "Auto", "Sharp (fill screen)", "Integer only", "Nearest",
};

static const char *const screen_choices[SCREEN_COUNT] = {"Off", "Old TV", "Arcade", "Handheld"};
static const char *const strength_choices[] = {"Light", "Normal", "Strong"};
static const char *const colour_choices[COLOURS_COUNT] = {
    "Original", "Vivid", "Warm", "Muted", "Black and white", "Green",
};

static const char *const aspect_choices[] = {
    "Auto", "Original SNES", "Standard (4:3)", "Wide (16:10)", "Widescreen (16:9)",
    "Ultrawide (496x224)", "Wide (18:10)",
};
static const short aspect_sizes[ASPECT_COUNT][2] = {
    {256, 224}, {320, 240}, {384, 240}, {400, 224}, {496, 224}, {432, 240},
};

void settings_aspect_size(int aspect, int *w, int *h) {
    if (aspect < 0 || aspect >= ASPECT_COUNT)
        aspect = ASPECT_16_9;
    *w = aspect_sizes[aspect][0];
    *h = aspect_sizes[aspect][1];
}

/* Only a runtime-viewport build shows the option */
#ifdef EB_RUNTIME_VIEWPORT
#  define ASPECT_DEFAULT ASPECT_AUTO
#  define ASPECT_TAB "Video"
#else
#  define ASPECT_DEFAULT ASPECT_16_9
#  define ASPECT_TAB NULL
#endif

static const char *const glyph_choices[GLYPHS_COUNT] = {
    "Auto (last device used)", "Keyboard", "Xbox", "PlayStation", "Nintendo",
};

static const SettingInfo infos[SETTING_COUNT] = {
    [SETTING_FULLSCREEN] = {"video.fullscreen", "Fullscreen", "Video", SETTING_BOOL, 0, 0, 1, NULL,
                            "Borderless fullscreen on the current display (F11 or Alt+Enter)"},
    [SETTING_WINDOW_SCALE] = {"video.window_scale", "Window size", "Video", SETTING_INT, 3, 1, 8, NULL,
                              "Changes windowed size only. Fullscreen uses the display size"},
    [SETTING_SCALING] = {"video.scaling", "Scaling", "Video", SETTING_ENUM, SCALING_AUTO, SCALING_AUTO,
                         SCALING_COUNT - 1, scaling_choices + 1,
                         "Auto suits your screen. Sharp: even pixels, fills it. Integer: exact pixels, "
                         "black borders. Nearest: uneven pixels"},
    [SETTING_ASPECT] = {"video.aspect", "Aspect ratio", ASPECT_TAB, SETTING_ENUM, ASPECT_DEFAULT, ASPECT_AUTO,
                        ASPECT_COUNT - 1, aspect_choices + 1,
                        "How much of the world you see. Auto suits your screen, Original is the SNES. "
                        "Takes effect at the next door or map change"},
    [SETTING_VSYNC] = {"video.vsync", "VSync", "Video", SETTING_BOOL, 1, 0, 1, NULL,
                       "Wait for the display's refresh (prevents tearing)"},
    [SETTING_SMOOTH_CAMERA] = {"video.smooth_camera", "Smooth camera", "Video", SETTING_BOOL, 0, 0, 1, NULL,
                               "Scroll the scenery by sub-pixels while walking (the original judders)"},
    [SETTING_REDUCE_FLASHING] = {"video.reduce_flashing", "Reduce flashing", "Video", SETTING_BOOL, 0, 0, 1, NULL,
                                 "Soften sudden flashes from battles, PSI and cutscenes. The game itself is unchanged"},
    [SETTING_EFFECT_SCREEN] = {"effects.screen", "Screen", "Effects", SETTING_ENUM, SCREEN_PLAIN, 0, SCREEN_COUNT - 1,
                               screen_choices, "Old TV is soft and glows. Arcade has sharp lines. "
                               "Handheld has a fine grid. Best at 3x or larger."},
    [SETTING_EFFECT_STRENGTH] = {"effects.strength", "Strength", "Effects", SETTING_ENUM, 1, 0, 2, strength_choices,
                                 "How strongly the screen above shows."},
    [SETTING_EFFECT_CURVE] = {"effects.curve", "Curved glass", "Effects", SETTING_BOOL, 0, 0, 1, NULL,
                              "Bend the picture like the glass of an old TV."},
    [SETTING_EFFECT_COLOURS] = {"effects.colors", "Colors", "Effects", SETTING_ENUM, COLOURS_ORIGINAL, 0,
                                COLOURS_COUNT - 1, colour_choices, "Change the colors of the whole picture."},
    [SETTING_EFFECT_MINIATURE] = {"effects.miniature", "Miniature", "Effects", SETTING_BOOL, 0, 0, 1, NULL,
                                  "Blur near and far while you walk, so towns look like models. Text stays sharp."},
    [SETTING_MASTER_VOLUME] = {"audio.master_volume", "Master volume", "Audio", SETTING_INT, 100, 0, 100,
                               NULL, "Volume of music and sound effects together"},
    [SETTING_MUTE_IN_BACKGROUND] = {"audio.mute_in_background", "Mute in background", "Audio", SETTING_BOOL, 0, 0, 1,
                                    NULL, "Silence the game while you use another window. The game keeps running"},
    [SETTING_FAST_FORWARD_MUSIC] = {"audio.fast_forward_music", "Fast-forward music", "Audio", SETTING_BOOL, 0, 0, 1,
                                    NULL, "Keep the music playing at its normal speed during fast-forward"},
    [SETTING_STARTUP_JINGLE] = {"audio.startup_jingle", "Main menu music", "Audio", SETTING_BOOL, 1, 0, 1, NULL,
                                "Play the theme from Ness's house on the main menu"},
    [SETTING_SELECTOR_SOUNDS] = {"audio.selector_sounds", "Main menu sounds", "Audio", SETTING_BOOL, 1, 0, 1, NULL,
                                 "Play EarthBound sounds when moving or choosing a game"},
    [SETTING_STICK_SENSITIVITY] = {"controls.stick_sensitivity", "Stick sensitivity", "Controls", SETTING_INT, 5, 1, 9, NULL,
                                   "Lower it if the party walks by itself. Raise it if the left stick feels stiff."},
    [SETTING_GLYPHS] = {"controls.glyphs", "Button prompts", "Controls", SETTING_ENUM, GLYPHS_AUTO, 0,
                        GLYPHS_COUNT - 1, glyph_choices,
                        "Which buttons prompts show. Auto follows the keyboard or controller you used last"},
    [SETTING_RUMBLE] = {"controls.rumble_strength", "Rumble", "Controls", SETTING_ENUM, 3, 0, 3, rumble_choices,
                        "Feel big hits and earthquakes, on devices and controllers that can rumble."},
    [SETTING_RUN_BUTTON] = {"gameplay.run_button", "Run button", "Controls", SETTING_ENUM, 0, 0, 2, run_choices,
                            "Hold Run to move faster, or toggle running with each press."},
    [SETTING_REDUX_RUN] = {"gameplay.redux_run", "Run button", "Controls", SETTING_ENUM, 0, 0, 1, redux_run_choices,
                           "Hold Run to move faster, or toggle running with each press."},
    [SETTING_RUN_SPEED] = {"gameplay.run_speed", "Run speed", "Controls", SETTING_ENUM, 0, 0, 6, run_speed_choices,
                           "How fast running is next to walking. Normal is 2x in EarthBound and 1.5x in Redux."},
    [SETTING_FAST_FORWARD_SPEED] = {"controls.fast_forward_speed", "Fast-forward speed", "Controls", SETTING_ENUM, 1, 0, 3,
                                    fast_forward_choices, "How many times normal speed fast-forward runs."},
    [SETTING_FAST_FORWARD_BUTTON] = {"controls.fast_forward_button", "Fast-forward button", "Controls", SETTING_ENUM, 0, 0, 1,
                                     fast_forward_button_choices,
                                     "Toggle: each press turns it on or off. Hold: it lasts while you hold the button."},
    [SETTING_HARD_MODE] = {"gameplay.hard_mode", "Hard mode", "Enhancements", SETTING_BOOL, 0, 0, 1, NULL,
                           "Tougher, faster enemies that carry half the money. Starts with the next battle."},
    [SETTING_ENDLESS_RUN] = {"gameplay.endless_run", "Endless running", "Enhancements", SETTING_BOOL, 0, 0, 1, NULL,
                             "Run for as long as you like. The party never gets tired."},
    [SETTING_FASTER_TEXT] = {"gameplay.faster_text", "Faster text", "Enhancements", SETTING_BOOL, 0, 0, 1, NULL,
                              "Show dialogue text all at once instead of letter by letter"},
    [SETTING_FINISH_TEXT] = {"gameplay.finish_text", "Finish text", "Enhancements", SETTING_BOOL, 0, 0, 1, NULL,
                             "Press A or B while text is appearing to show the rest of it"},
    [SETTING_CONTEXT_ACTION] = {"gameplay.context_action", "Context action", "Controls", SETTING_BOOL,
                             0, 0, 1, NULL, "A talks or checks nearby targets. Otherwise it opens the menu. Y (X in Redux) always opens the menu."},
    [SETTING_SKIP_REMINDER_CALLS] = {"gameplay.skip_reminder_calls", "Skip reminder calls", "Enhancements", SETTING_BOOL,
                             0, 0, 1, NULL, "Skip Dad's two-hour break reminder. Story calls and calls you make still work."},
    [SETTING_NO_HOMESICKNESS] = {"gameplay.no_homesickness", "No homesickness", "Enhancements", SETTING_BOOL,
                                 0, 0, 1, NULL, "Ness never gets homesick, so he never loses a turn missing home."},
    [SETTING_START_PAUSE] = {"gameplay.start_pause", "Start pauses", "Controls", SETTING_BOOL,
                             1, 0, 1, NULL, "Start pauses the game and Start again resumes. The SNES game has no use for Start once you are playing."},
    [SETTING_PAUSE_WHEN_AWAY] = {"gameplay.pause_when_away", "Pause when away", "Enhancements", SETTING_BOOL,
                                 0, 0, 1, NULL, "Pause while you use another window. The game goes on when you come back."},
    [SETTING_FASTER_DOORS] = {"gameplay.faster_doors", "Faster doors", "Enhancements", SETTING_BOOL, 0, 0, 1, NULL,
                              "Go in and out of buildings with shorter fades"},
    [SETTING_HIDE_BARS] = {"gameplay.hide_bars", "Hide cutscene bars", "Enhancements", SETTING_BOOL, 0, 0, 1, NULL,
                           "Show the whole picture in cutscenes, without Redux's black bars"},
    [SETTING_ORIGINAL_TITLE] = {"gameplay.original_title", "Original title screen", "Enhancements", SETTING_BOOL, 0, 0, 1,
                                NULL, "Show EarthBound's title screen instead of Redux's, from the next time it appears"},
    [SETTING_REWIND] = {"gameplay.rewind", "Rewind", "Saves", SETTING_BOOL, 1, 0, 1, NULL,
                        "Hold the Rewind button (R, or press the right stick) to go back. Change it in Controls."},
    [SETTING_AUTOSAVE] = {"gameplay.autosave", "Autosave", "Saves", SETTING_BOOL, 0, 0, 1, NULL,
                          "Keep a save state when you enter a new place, at most every 30 seconds. Your own saves are not touched."},
    [SETTING_CHEAT_HP] = {"cheats.infinite_hp", "Infinite HP", "Cheats", SETTING_BOOL, 0, 0, 1, NULL,
                          "The party's HP stays full and nobody collapses. It does not wake someone who already has."},
    [SETTING_CHEAT_PP] = {"cheats.infinite_pp", "Infinite PP", "Cheats", SETTING_BOOL, 0, 0, 1, NULL,
                          "The party's PP stays full"},
    [SETTING_CHEAT_WALLS] = {"cheats.walk_through_walls", "Walk through walls", "Cheats", SETTING_BOOL, 0, 0, 1, NULL,
                             "Walk through walls and people. Save first: skipping ahead can break the story."},
    [SETTING_CHEAT_NO_ENEMIES] = {"cheats.no_enemies", "No wild enemies", "Cheats", SETTING_BOOL, 0, 0, 1, NULL,
                                  "Wild enemies stop appearing and can't touch you. Boss and story battles still happen."},
    [SETTING_CHEAT_WIN_ON_TOUCH] = {"cheats.win_on_touch", "Win on touch", "Cheats", SETTING_BOOL, 0, 0, 1, NULL,
                                    "Beat wild enemies by touching them. You still get EXP, money and items. Bosses still fight."},
    [SETTING_CHEAT_EXP] = {"cheats.battle_exp", "Battle EXP", "Cheats", SETTING_ENUM, 0, 0, 3, exp_choices,
                           "Multiply the EXP each battle gives"},
    [SETTING_CHEAT_DROPS] = {"cheats.always_drop", "Always drop items", "Cheats", SETTING_BOOL, 0, 0, 1, NULL,
                             "Each battle gives an item, if the enemy picked to drop one carries any"},
    [SETTING_REDUCE_SELECTOR_MOTION] = {"ui.selector_reduce_motion", "Reduced motion", NULL, SETTING_BOOL, 0, 0, 1, NULL, NULL},
    [SETTING_SELECTOR_CONTRAST] = {"ui.selector_contrast", "High contrast", NULL, SETTING_BOOL, 0, 0, 1, NULL, NULL},
    [SETTING_SKIP_SELECTOR] = {"ui.skip_selector", "Skip main menu", "More", SETTING_BOOL, 0, 0, 1, NULL,
                               "Start this game right away. Change game still opens the main menu."},
#ifdef SV_ANDROID_MENU
    [SETTING_DUAL_SCREEN] = {"video.dual_screen", "Dual screen", "Video", SETTING_BOOL, 0, 0, 1, NULL,
                             "Show party, town map and shortcuts on a second Android display."},
    [SETTING_SECOND_BRIGHTNESS] = {"video.second_brightness", "Second screen light", "Video", SETTING_ENUM, 0, 0, 2,
                                   brightness_choices, "Darken the second screen without changing the first"},
    [SETTING_REFRESH] = {"video.refresh", "Screen refresh", "Video", SETTING_ENUM, 0, 0, 1, refresh_choices,
                         "The game draws 60 frames a second, so a faster screen only uses more battery"},
    [SETTING_OTHER_AUDIO] = {"audio.other_apps", "Other apps' audio", "Audio", SETTING_ENUM, 0, 0, 1,
                             other_audio_choices, "Pause music or podcasts from other apps while you play"},
    [SETTING_AUDIO_BUFFER] = {"audio.buffer", "Sound buffer", "Audio", SETTING_ENUM, 0, 0, 1, buffer_choices,
                              "Large helps if sound crackles. Sounds play slightly later"},
    [SETTING_TOUCH_SIZE] = {"controls.touch_size", "Touch button size", "Controls", SETTING_ENUM, 1, 0, 2,
                            touch_size_choices, "Size of the on-screen buttons"},
    [SETTING_TOUCH_OPACITY] = {"controls.touch_opacity", "Touch button look", "Controls", SETTING_ENUM, 1, 0, 2,
                               touch_opacity_choices, "How strongly buttons show over the game"},
#endif
    [SETTING_MENU_HINT_SHOWN] = {"ui.menu_hint_shown", "Menu hint shown", NULL, SETTING_BOOL, 0, 0, 1,
                                 NULL, NULL},
};

static int values[SETTING_COUNT];
static char path[1024];

const SettingInfo *settings_info(SettingId id) {
    return (unsigned)id < SETTING_COUNT ? &infos[id] : NULL;
}

const char *settings_path(void) {
    return path;
}

static bool redux_native;

void settings_set_redux(bool on) {
    redux_native = on;
}

bool settings_used(SettingId id) {
    /* Redux has its own run, and A already talks and checks there. */
    if (redux_native && (id == SETTING_RUN_BUTTON || id == SETTING_CONTEXT_ACTION))
        return false;
    if (!redux_native && (id == SETTING_REDUX_RUN || id == SETTING_ENDLESS_RUN || id == SETTING_HIDE_BARS || id == SETTING_ORIGINAL_TITLE))
        return false;
#ifdef SV_ANDROID_MENU
    /* Android always waits for the display and pauses apps you leave itself. */
    if (id == SETTING_VSYNC || id == SETTING_PAUSE_WHEN_AWAY)
        return false;
#endif
    return true;
}

int settings_get(SettingId id) {
    if ((unsigned)id >= SETTING_COUNT)
        return 0;
    return settings_used(id) ? values[id] : infos[id].def;
}

int settings_run_percent(void) {
    static const int percent[] = {0, 125, 150, 175, 200, 250, 300};
    return percent[settings_get(SETTING_RUN_SPEED)];
}

static int clamp(SettingId id, int v) {
    if (v < infos[id].min) return infos[id].min;
    if (v > infos[id].max) return infos[id].max;
    return v;
}

static void save(void) {
    if (!path[0])
        return;
    char tmp[sizeof(path) + 8];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f)
        return;
    fprintf(f, "# SaturnValley settings. Delete this file to restore the defaults.\n");
    const char *section = "";
    size_t section_len = 0;
    for (int i = 0; i < SETTING_COUNT; i++) {
        const char *dot = strchr(infos[i].key, '.');
        size_t len = (size_t)(dot - infos[i].key);
        if (section_len != len || strncmp(section, infos[i].key, len) != 0) {
            fprintf(f, "\n[%.*s]\n", (int)len, infos[i].key);
            section = infos[i].key;
            section_len = len;
        }
        fprintf(f, "%s=%d\n", dot + 1, values[i]);
    }
    bindings_save(f);
    const bool failed = ferror(f) != 0;
    if (fclose(f) != 0 || failed) {
        remove(tmp);
        return;
    }
    /* In one step, so that a crash can't leave the player without settings */
#ifdef _WIN32
    MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING);
#else
    rename(tmp, path);
#endif
}

static void load(void) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return;
    char line[256], section[64] = "";
    while (fgets(line, sizeof(line), f)) {
        char *s = line;
        while (*s == ' ' || *s == '\t') s++;
        s[strcspn(s, "\r\n")] = 0;
        if (*s == '#' || *s == ';' || !*s)
            continue;
        if (*s == '[') {
            char *end = strchr(s, ']');
            if (end) {
                *end = 0;
                snprintf(section, sizeof(section), "%s", s + 1);
            }
            continue;
        }
        char *eq = strchr(s, '=');
        if (!eq)
            continue;
        *eq = 0;
        if (bindings_load_line(section, s, eq + 1))
            continue;
        char key[128];
        snprintf(key, sizeof(key), "%.63s.%.63s", section, s);
        /* On or Off, before it had a strength */
        if (strcmp(key, "controls.rumble") == 0 && !atoi(eq + 1))
            values[SETTING_RUMBLE] = 0;
        for (int i = 0; i < SETTING_COUNT; i++) {
            if (strcmp(key, infos[i].key) == 0) {
                values[i] = clamp((SettingId)i, atoi(eq + 1));
                break;
            }
        }
    }
    fclose(f);
    bindings_load_done();
}

void settings_save(void) {
    save();
}

int settings_default(SettingId id) {
#ifdef __ANDROID__
    /* On for handhelds built with two screens (Game.java) */
    if (id == SETTING_DUAL_SCREEN && SDL_getenv("SATURNVALLEY_TWO_SCREENS"))
        return 1;
#endif
    return infos[id].def;
}

void settings_reset_defaults(void) {
    for (int i = 0; i < SETTING_COUNT; i++)
        values[i] = settings_default((SettingId)i);
}

void settings_init(void) {
    settings_reset_defaults();
    if (platform_headless)
        return;
    snprintf(path, sizeof(path), "%s", profile.settings);
    load();
}

void settings_override(SettingId id, int value) {
    if ((unsigned)id < SETTING_COUNT)
        values[id] = clamp(id, value);
}

void settings_set(SettingId id, int value) {
    if ((unsigned)id >= SETTING_COUNT)
        return;
    value = clamp(id, value);
    if (values[id] == value)
        return;
    values[id] = value;
    save();
    platform_video_apply_setting(id);
}
