#ifndef SDL2_SCREENSHOT_H
#define SDL2_SCREENSHOT_H

/* The Screenshot button (port/unix/platform/sdl2_screenshot.c). Saves the game
 * picture as the window shows it, with screen effects and without menus or
 * notices, to "screenshots" in the running game's settings folder. */

#include <SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Keep the next picture */
void screenshot_request(void);
/* sdl2_video.c: the game picture was just drawn at `area` */
void screenshot_capture(SDL_Renderer *renderer, const SDL_Rect *area);
/* 1 or -1 once after a picture was saved or could not be, otherwise 0 */
int screenshot_result(void);
/* Wait for the last one before quitting */
void screenshot_finish(void);
void screenshot_open_folder(void);

#ifdef __cplusplus
}
#endif

#endif
