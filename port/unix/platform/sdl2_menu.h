#ifndef SDL2_MENU_H
#define SDL2_MENU_H

/* In-game settings menu (port/unix/platform/sdl2_menu.cpp, Dear ImGui).
 *
 * Opened with F1 (or a controller's Guide button, or Back+Start; Esc also
 * closes it); the
 * game is paused while it is open (sdl2_input.c runs the menu's own loop). It
 * is drawn over the scaled game picture at the window's real resolution, so it
 * stays crisp in fullscreen. Not created in headless runs. */

#include <SDL.h>
#include <stdbool.h>
#include "game/variant.h"

#ifdef __cplusplus
extern "C" {
#endif

bool menu_init(SDL_Window *window, SDL_Renderer *renderer);
void menu_shutdown(void);
bool menu_choose_game(bool audio_ready, bool allow_redux, GameVariant *choice);
/* The randomizer adventure or boss rush picked there instead, as SATURNVALLEY_ACTIVE
 * takes it, or NULL */
const char *menu_route(void);

/* Feed every SDL event. Returns true if the event opened/closed the menu or
 * belongs to it (the game should ignore it). */
bool menu_handle_event(const SDL_Event *event);

bool menu_is_open(void);
/* The mouse is the menu's pointer now (not a pad): show the cursor */
bool menu_pointer_active(void);
/* Start-button pause: show or hide the Paused banner */
void menu_set_paused(bool paused);
bool menu_restart_requested(void);
/* Restart into the main menu. A headless run just ends. */
void menu_leave_game(void);
/* What came of save_pick_export() and save_pick_import() (sdl2_backups.h). The
 * menu shows it, and asks before it uses a picked save. */
void menu_save_exported(bool ok);
void menu_save_picked(const char *path);
/* Something else to say there. Keeps the pointer. */
void menu_save_note(const char *text);
void menu_set_open(bool open);
/* Load the autosave (sdl2_autosave.h) at the next root boundary */
void menu_load_autosave(void);

/* Draw the menu (or the first-launch hint) on the current render target,
 * after the game picture and before SDL_RenderPresent. */
void menu_render(void);
#ifdef __ANDROID__
/* Call one of Game.java's (boolean, String) methods. False if it failed. */
bool android_call(const char *method, bool flag, const char *text);
/* Answers the save windows of Game.java. Call every frame of the menu. */
void save_pick_update(void);
/* Update the second screen. Its shortcuts work only while playing. */
void companion_tick(bool playing);
uint16_t companion_take_aux(void);
void menu_companion_states(void);
#endif
void menu_allow_setup(bool allow);
void menu_root_boundary(void);

#ifdef __cplusplus
}
#endif

#endif
