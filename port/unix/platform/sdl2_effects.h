#ifndef SDL2_EFFECTS_H
#define SDL2_EFFECTS_H

/* Screen effects (port/unix/platform/sdl2_effects.c): the look of an old
 * screen, colour looks and a miniature look, all off by default (settings tab
 * "Effects"). They change only how the finished picture is drawn to the
 * window. The game, its framebuffer and the F1 menu never see them.
 *
 * Everything is drawn with SDL_Renderer calls and textures made on the CPU,
 * with no shaders, so it looks the same on Direct3D, Metal and OpenGL. */

#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>
#include "core/types.h"

/* Any effect is on: draw_game() must go through effects_draw() */
bool effects_active(void);

/* Once per rendered game frame: fades the miniature blur out under windows */
void effects_frame(void);

/* The table (65536 entries, pixel_t -> ARGB8888) to draw the picture with:
 * `base` itself while no effect changes colours. */
const uint32_t *effects_colours(const uint32_t *base);

typedef struct {
    SDL_Texture *picture;   /* the frame, already scaled up */
    SDL_Rect dst;           /* where it goes in the window */
    const pixel_t *frame;   /* the same frame, one entry per game pixel */
    const uint32_t *colours; /* from effects_colours() */
    float shift_x, shift_y; /* smooth camera: how far the scenery moved left and up, in game pixels */
    float veil;             /* reduce flashing: opacity and colour of its layer */
    uint8_t veil_colour[3];
} EffectsPicture;

void effects_draw(SDL_Renderer *r, const EffectsPicture *p);

/* Window position -> picture position, both 0..1 across the output rectangle.
 * False if a curved screen shows no picture there. */
bool effects_unbend(float *x, float *y);

/* Free the textures (before their renderer goes away) */
void effects_shutdown(void);

#endif
