#ifndef SDL2_SETTINGS_H
#define SDL2_SETTINGS_H

#include <stdbool.h>

/* The Android options. A QA build can define SV_ANDROID_MENU to show them on a PC. */
#if defined(__ANDROID__) && !defined(SV_ANDROID_MENU)
#define SV_ANDROID_MENU
#endif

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
    SETTING_REDUCE_FLASHING, /* bool: soften sudden full-screen brightness changes (presentation only) */
    SETTING_EFFECT_SCREEN,   /* enum ScreenEffect (sdl2_effects.h; F1 > Video > Screen effects) */
    SETTING_EFFECT_STRENGTH, /* 0 light, 1 normal, 2 strong */
    SETTING_EFFECT_CURVE,    /* bool: a curved picture with round corners */
    SETTING_EFFECT_COLOURS,  /* enum ColourLook */
    SETTING_EFFECT_MINIATURE, /* bool: blur the top and bottom, like a photo of a model */
    SETTING_MASTER_VOLUME,   /* int 0..100 (%) */
    SETTING_MUTE_IN_BACKGROUND, /* bool: silence while another window has focus */
    SETTING_FAST_FORWARD_MUSIC, /* bool: sound plays on, at its own speed, in fast-forward */
    SETTING_STARTUP_JINGLE,
    SETTING_SELECTOR_SOUNDS,
    SETTING_STICK_SENSITIVITY, /* 1..9: how little of a push the left stick needs */
    SETTING_GLYPHS,          /* enum GlyphStyle: which buttons prompts show */
    SETTING_RUMBLE,          /* 0=off..3=strong: big hits and earthquakes */
    SETTING_RUN_BUTTON,      /* 0 off, 1 hold, 2 toggle */
    SETTING_REDUX_RUN,       /* Redux only: 0 hold, 1 toggle its own run */
    SETTING_RUN_SPEED,       /* 0 normal, then settings_run_percent() */
    SETTING_FAST_FORWARD_SPEED,  /* 0..3: 2x, 3x, 4x, 6x */
    SETTING_FAST_FORWARD_BUTTON, /* 0 toggle, 1 hold */
    SETTING_HARD_MODE,       /* bool: tougher enemies and less money (game/difficulty.h) */
    SETTING_ENDLESS_RUN,     /* bool QOL, Redux only: running uses no stamina */
    SETTING_FASTER_TEXT,     /* bool QOL: print dialogue text at once */
    SETTING_FINISH_TEXT,     /* bool QOL: a press prints the rest of the page at once */
    SETTING_CONTEXT_ACTION,
    SETTING_SKIP_REMINDER_CALLS,
    SETTING_NO_HOMESICKNESS, /* bool QOL: Ness never gets homesick */
    SETTING_START_PAUSE,     /* bool QOL: Start pauses and resumes play */
    SETTING_PAUSE_WHEN_AWAY, /* bool: pause while another window has focus */
    SETTING_FASTER_DOORS,    /* bool QOL: shorter fades between rooms */
    SETTING_HIDE_BARS,       /* bool QOL, Redux only: cutscenes without black bars */
    SETTING_ORIGINAL_TITLE,  /* bool QOL, Redux only: EarthBound's title screen */
    SETTING_REWIND,          /* bool: keep recent play in memory for the Rewind button */
    SETTING_AUTOSAVE,        /* bool: a save state of its own after each door or trip (sdl2_autosave.h) */
    SETTING_CHEAT_HP,        /* cheats (game/cheats.h), all off by default */
    SETTING_CHEAT_PP,
    SETTING_CHEAT_WALLS,
    SETTING_CHEAT_NO_ENEMIES,
    SETTING_CHEAT_WIN_ON_TOUCH,
    SETTING_CHEAT_EXP,       /* 0 normal, 1 2x, 2 4x, 3 8x */
    SETTING_CHEAT_DROPS,
    SETTING_REDUCE_SELECTOR_MOTION,
    SETTING_SELECTOR_CONTRAST,
    SETTING_SKIP_SELECTOR,
    SETTING_MENU_HINT_SHOWN, /* bool, not in the menu: the "Press F1" hint was seen */
#ifdef SV_ANDROID_MENU
    SETTING_DUAL_SCREEN,
    SETTING_SECOND_BRIGHTNESS, /* 0 full, 1 dim, 2 dimmer */
    SETTING_REFRESH,         /* 0 auto, 1 60 Hz */
    SETTING_OTHER_AUDIO,     /* 0 keep other apps' audio playing, 1 pause it */
    SETTING_AUDIO_BUFFER,    /* 0 normal, 1 large */
    SETTING_TOUCH_SIZE,      /* 0 small, 1 normal, 2 large */
    SETTING_TOUCH_OPACITY,   /* 0 faint, 1 normal, 2 solid */
#endif
    SETTING_COUNT
} SettingId;

typedef enum {
    SCALING_AUTO = -1,       /* integer when that nearly fills the screen, else sharp */
    SCALING_SHARP_BILINEAR,  /* whole-number nearest prescale + one linear pass (fills the screen) */
    SCALING_INTEGER,         /* whole-number nearest only (black borders) */
    SCALING_NEAREST,         /* nearest at any factor (uneven pixel sizes) */
    SCALING_COUNT
} ScalingMode;

typedef enum {
    SCREEN_PLAIN,
    SCREEN_OLD_TV,           /* soft lines and a glow */
    SCREEN_ARCADE,           /* sharp dark lines and colour stripes */
    SCREEN_HANDHELD,         /* a grid between pixels */
    SCREEN_COUNT
} ScreenEffect;

typedef enum {
    COLOURS_ORIGINAL,
    COLOURS_VIVID,
    COLOURS_WARM,
    COLOURS_MUTED,
    COLOURS_GREY,
    COLOURS_GREEN,
    COLOURS_COUNT
} ColourLook;

typedef enum {
    ASPECT_AUTO = -1,        /* the one below closest to the screen's shape */
    ASPECT_ORIGINAL,         /* 256x224: the SNES picture */
    ASPECT_4_3,              /* 320x240 */
    ASPECT_16_10,            /* 384x240 */
    ASPECT_16_9,             /* 400x224 */
    ASPECT_ULTRAWIDE,        /* 496x224: the widest the map window allows */
    ASPECT_WIDE_240,         /* 432x240: keep saved indices stable */
    ASPECT_COUNT
} AspectRatio;

/* The viewport size of an AspectRatio choice (Auto: platform_video_picture_size) */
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
    const char *tab;            /* menu tab: "Video", "Effects", "Audio"... */
    SettingType type;
    int def, min, max;          /* bool: 0..1; enum: 0..count-1 */
    const char *const *choices; /* enum labels (NULL otherwise) */
    const char *help;           /* one-line tooltip */
} SettingInfo;

/* Load settings.ini (unless headless). Call once, after argument parsing. */
void settings_init(void);

/* Redux with its own menus is running. Call after game_init(). */
void settings_set_redux(bool on);
/* False for an option this game or device has no use for: the menu leaves it
 * out and settings_get() returns its default. The saved value is kept. */
bool settings_used(SettingId id);

int settings_get(SettingId id);
/* Run speed as qol_run_speed has it */
int settings_run_percent(void);
/* Clamp, store, save the file (unless headless) and apply the change. */
void settings_set(SettingId id, int value);
/* Store without saving or applying (command-line overrides for one run). */
void settings_override(SettingId id, int value);
void settings_reset_defaults(void);
int settings_default(SettingId id);

const SettingInfo *settings_info(SettingId id);
/* Path of settings.ini, or "" when there is none (headless). */
const char *settings_path(void);

#endif
