#ifndef SDL2_VIDEO_H
#define SDL2_VIDEO_H

#include <SDL_render.h>
#include <stdbool.h>

/* Desktop-only video controls (port/unix/platform/sdl2_video.c). */

bool platform_video_capture_active(void);

/* Switch between a window and borderless fullscreen on the current display
 * (F11 or Alt+Enter); saved as the Fullscreen setting. */
void platform_video_toggle_fullscreen(void);

/* Apply a changed setting (a SettingId from sdl2_settings.h) to the window,
 * renderer or presentation. */
void platform_video_apply_setting(int id);
/* The size of the game picture the Aspect ratio setting asks for */
void platform_video_picture_size(int *w, int *h);
/* The window has moved or changed size: Auto follows a new screen shape */
void platform_video_screen_changed(void);

/* SDL_SetTextureScaleMode, safe between frames. SDL's OpenGL renderers bind the
 * texture there without noting it, and then draw the next one with it. */
void platform_video_scale_mode(SDL_Texture *texture, SDL_ScaleMode mode);

/* Present the last frame again, with the menu on top (the game is paused). */
void platform_video_present_again(void);
/* Scripted tests: save the next presented window (game and F1 menu) as a BMP */
void platform_video_request_window_shot(const char *path);

/* Window pixel (wx, wy) -> game-picture pixel (gx, gy), the viewport's
 * coordinates. False if the window pixel is outside the picture. */
bool platform_video_pointer_to_game(int wx, int wy, int *gx, int *gy);

/* Window and taskbar icon: Mr. Saturn, read from the player's asset pack
 * (the exe itself carries no game art). Call once the pack is loaded.
 * Returns false and keeps the default icon if the sprite can't be read. */
bool platform_video_set_icon(void);

#endif
