#ifndef SDL2_VIDEO_H
#define SDL2_VIDEO_H

#include <stdbool.h>

/* Desktop-only video controls (port/unix/platform/sdl2_video.c). */

bool platform_video_capture_active(void);

/* Switch between a window and borderless fullscreen on the current display
 * (F11 or Alt+Enter); saved as the Fullscreen setting. */
void platform_video_toggle_fullscreen(void);

/* Apply a changed setting (a SettingId from sdl2_settings.h) to the window,
 * renderer or presentation. */
void platform_video_apply_setting(int id);

/* Present the last frame again, with the menu on top (the game is paused). */
void platform_video_present_again(void);

/* Window pixel (wx, wy) -> game-picture pixel (gx, gy), the viewport's
 * coordinates. False if the window pixel is outside the picture. */
bool platform_video_pointer_to_game(int wx, int wy, int *gx, int *gy);

#endif
