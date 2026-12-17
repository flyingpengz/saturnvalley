#ifndef SDL2_SETTINGS_H
#define SDL2_SETTINGS_H

#include <stdbool.h>

/* Desktop settings (port/unix/platform/sdl2_settings.c).
 *
 * A fixed registry of named options, each with a type, a default and a range,
 * saved as settings.ini in the SDL pref path (%APPDATA%\SaturnValley\SaturnValley
 * on Windows). Every default is the game's normal behaviour, so a missing or
 * empty file changes nothing. The file is read once at startup and rewritten
 * whenever a value changes. Headless runs (scripted playtests) use the defaults
 * and never read or write the file, so tests don't depend on a player's setup. */

typedef enum {
    SETTING_FULLSCREEN,      /* bool: borderless fullscreen */
    SETTING_WINDOW_SCALE,    /* int 1..8: window size in multiples of the frame */
    SETTING_SCALING,         /* enum ScalingMode */
    SETTING_ASPECT,          /* enum AspectRatio: the game picture's shape (runtime-viewport builds) */
    SETTING_VSYNC,           /* bool */
    SETTING_SMOOTH_CAMERA,   /* bool: sub-pixel scenery scroll (presentation only) */
    SETTING_MASTER_VOLUME,   /* int 0..100 (%) */
    SETTING_STARTUP_JINGLE,
    SETTING_SELECTOR_SOUNDS,
    SETTING_GLYPHS,          /* enum GlyphStyle: which buttons prompts show */
    SETTING_RUN_BUTTON,      /* bool QOL: hold Run to walk faster on the overworld */
    SETTING_FASTER_TEXT,     /* bool QOL: print dialogue text at once */
    SETTING_CONTEXT_ACTION,
    SETTING_EQUIP_GOODS,
    SETTING_SKIP_REMINDER_CALLS,
    SETTING_EXPANDED_TRAVEL,
    SETTING_BATTLE_SPRITES,
    SETTING_SPEAKER_NAMES,
    SETTING_DEFENDER_GUTS,
    SETTING_ENEMY_CRYING,
    SETTING_BRAIN_STONE,
    SETTING_REDUCE_SELECTOR_MOTION,
    SETTING_SELECTOR_CONTRAST,
    SETTING_SKIP_SELECTOR,
    SETTING_MENU_HINT_SHOWN, /* bool, not in the menu: the "Press F1" hint was seen */
    SETTING_COUNT
} SettingId;

typedef enum {
    PRESET_ORIGINAL,
    PRESET_ENHANCED,
    PRESET_REDUX,
    PRESET_CUSTOM
} EnhancementPreset;

EnhancementPreset settings_preset(void);
void settings_apply_preset(EnhancementPreset preset);

typedef enum {
    SCALING_SHARP_BILINEAR,  /* whole-number nearest prescale + one linear pass (fills the screen) */
    SCALING_INTEGER,         /* whole-number nearest only (black borders) */
    SCALING_NEAREST,         /* nearest at any factor (uneven pixel sizes) */
    SCALING_COUNT
} ScalingMode;

typedef enum {
    ASPECT_ORIGINAL,         /* 256x224: the SNES picture */
    ASPECT_4_3,              /* 320x240 */
    ASPECT_16_10,            /* 384x240 */
    ASPECT_16_9,             /* 400x224 */
    ASPECT_ULTRAWIDE,        /* 496x224: the widest the map window allows */
    ASPECT_WIDE_240,         /* 432x240: keep saved indices stable */
    ASPECT_COUNT
} AspectRatio;

/* The viewport size of an AspectRatio choice */
void settings_aspect_size(int aspect, int *w, int *h);

typedef enum {
    GLYPHS_AUTO,             /* follow the last device used */
    GLYPHS_KEYBOARD,
    GLYPHS_XBOX,
    GLYPHS_PLAYSTATION,
    GLYPHS_NINTENDO,
    GLYPHS_COUNT
} GlyphStyle;

/* Save settings.ini now (after a key binding changed) */
void settings_save(void);

typedef enum { SETTING_BOOL, SETTING_INT, SETTING_ENUM } SettingType;

typedef struct {
    const char *key;            /* "section.name" in settings.ini */
    const char *label;          /* shown in the menu */
    const char *tab;            /* menu tab: "Video", "Audio", "Enhancements" */
    SettingType type;
    int def, min, max;          /* bool: 0..1; enum: 0..count-1 */
    const char *const *choices; /* enum labels (NULL otherwise) */
    const char *help;           /* one-line tooltip */
} SettingInfo;

/* Load settings.ini (unless headless). Call once, after argument parsing. */
void settings_init(void);

int settings_get(SettingId id);
/* Clamp, store, save the file (unless headless) and apply the change. */
void settings_set(SettingId id, int value);
/* Store without saving or applying (command-line overrides for one run). */
void settings_override(SettingId id, int value);
void settings_reset_defaults(void);

const SettingInfo *settings_info(SettingId id);
/* Path of settings.ini, or "" when there is none (headless). */
const char *settings_path(void);

#endif
