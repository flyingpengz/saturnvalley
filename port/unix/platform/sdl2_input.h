#ifndef SDL2_INPUT_H
#define SDL2_INPUT_H

#include "sdl2_bindings.h"
#include <stdbool.h>
#include <SDL_events.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { INPUT_DEVICE_KEYBOARD, INPUT_DEVICE_PAD } InputDevice;

/* The device the player used last (a key or a pad button/stick), and the
 * family of the pad used last: for button prompts */
InputDevice input_last_device(void);
PadStyle input_last_pad_style(void);
bool input_pad_connected(void);
/* Name and button layout of the index-th open controller, or NULL */
const char *input_pad_description(int index);
int input_trigger_press(const SDL_ControllerAxisEvent *axis);
void input_handle_device_event(const SDL_Event *event);
/* The port's own buttons (fullscreen, screenshot). A pad input runs its
 * action; both return whether there is one. */
bool input_port_key(SDL_Scancode sc);
bool input_port_pad(int padin);
/* How far the left stick goes before menus listen to it */
int input_menu_deadzone(void);
/* Where the left stick of any pad points in a menu, one direction at a time */
StickDirection input_menu_stick(void);

/* Scripted playtests (headless): set the pointer for this frame, in
 * game-picture pixels. moved is implied; clicked sets the left-click edge. */
void platform_input_mouse_inject(int x, int y, bool clicked);
/* Scripted playtests: set the text typed this frame ('\b' = Backspace) */
void platform_input_text_inject(const char *s);
/* Scripted playtests: hold or release the Run action until changed */
void platform_input_run_inject(bool held);
/* Scripted playtests: hold (true) or release (false) the Rewind action. */
void platform_input_rewind_inject(bool held);

/* Scripted controller tests: attach a software pad of a kind (xbox, ps4,
 * ps5, switch, switch2, generic), set its buttons ("a", "dpup", "start" ...)
 * and axes ("leftx", "lefttrigger" ...), and read the pad the keyboard and
 * pads gave this frame (a script replaces the game's) */
bool input_vpad_add(const char *kind);
void input_vpad_remove(void);
bool input_vpad_set(const char *control, int value);
uint16_t input_live_pad(void);

#ifdef __cplusplus
}
#endif

#endif
