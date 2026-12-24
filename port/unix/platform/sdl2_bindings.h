#ifndef SDL2_BINDINGS_H
#define SDL2_BINDINGS_H

/* Input mapping: game actions (the SNES buttons and the port's own extras) to
 * keyboard keys and game-controller inputs, saved in settings.ini ([keys] and
 * [pad]), rebound in the settings menu's Controls tab.
 *
 * Pad inputs are named by the button's label in Xbox terms ("a" is the button
 * labelled A). SDL reports buttons by position (the bottom face button is
 * SDL_CONTROLLER_BUTTON_A on every pad); on Nintendo pads, whose A sits on the
 * right as on the SNES, bindings_pad_input_from_sdl() swaps the face buttons so
 * a binding means the same label everywhere. */

#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ACT_UP, ACT_DOWN, ACT_LEFT, ACT_RIGHT,
    ACT_A, ACT_B, ACT_X, ACT_Y, ACT_L, ACT_R, ACT_START, ACT_SELECT,
    ACT_FAST_FORWARD, /* held/tapped: Tab, toggles fast-forward */
    ACT_RUN,          /* held: walk faster when the Run button option is on */
    ACT_MENU,         /* the settings menu */
    ACT_FULLSCREEN,
    ACT_QUICK_SAVE,
    ACT_QUICK_LOAD,
    ACT_SCREENSHOT,
    ACT_REWIND,       /* held: run the game backward */
    ACT_COUNT
} InputAction;

#define BIND_KEYS 2          /* keyboard keys per action */

/* Pad inputs: SDL_GameControllerButton values (label space, see above), plus
 * the two analog triggers */
enum { PADIN_NONE = -1, PADIN_LEFT_TRIGGER = 64, PADIN_RIGHT_TRIGGER = 65 };

/* Controller families, for button names and glyphs */
typedef enum { PADSTYLE_XBOX, PADSTYLE_PLAYSTATION, PADSTYLE_NINTENDO, PADSTYLE_COUNT } PadStyle;

typedef struct {
    const char *key;   /* name in settings.ini */
    const char *label; /* shown in the Controls tab */
    uint16_t pad_bit;  /* PAD_* for SNES buttons, 0 for extras */
} ActionInfo;

const ActionInfo *bindings_action(InputAction a);

SDL_Scancode bindings_key(InputAction a, int slot);
int bindings_pad(InputAction a);
void bindings_set_key(InputAction a, int slot, SDL_Scancode sc); /* also clears sc from other actions */
void bindings_set_pad(InputAction a, int padin);                 /* also clears padin from other actions */
void bindings_reset(void);

/* Whether scancode sc is bound to action a */
bool bindings_key_is(InputAction a, SDL_Scancode sc);
/* Whether sc opens the settings menu (reserved: other actions cannot take it) */
bool bindings_key_reserved(SDL_Scancode sc);

/* The label-space pad input for SDL button `button` on a pad of `style` */
int bindings_pad_input_from_sdl(int button, PadStyle style);
PadStyle bindings_pad_style(SDL_GameController *pad);

/* Track the two analog triggers separately for each controller. */
/* Left stick in a menu: one direction at a time. held is what this gave last,
 * and stays until the stick comes well back, so a stick that rests near the
 * deadzone moves once. */
typedef enum { STICK_NONE, STICK_LEFT, STICK_RIGHT, STICK_UP, STICK_DOWN } StickDirection;
StickDirection bindings_menu_stick(StickDirection held, int x, int y, int deadzone);
/* Left stick as an 8-way d-pad: -1, 0 or 1 per axis (y negative is up) */
void bindings_stick_direction(int x, int y, int deadzone, int *dx, int *dy);
int bindings_trigger_press(uint8_t *held, Uint8 axis, Sint16 value);

/* Button names: "A", "Cross", "LB", "L1", "ZL"... for a pad style */
const char *bindings_pad_input_name(int padin, PadStyle style);
const char *bindings_key_name(SDL_Scancode sc);

/* settings.ini: called by sdl2_settings.c */
bool bindings_load_line(const char *section, const char *key, const char *value);
void bindings_load_done(void); /* after the last line */
void bindings_save(FILE *f);

#ifdef __cplusplus
}
#endif

#endif
