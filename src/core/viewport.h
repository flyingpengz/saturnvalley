#ifndef CORE_VIEWPORT_H
#define CORE_VIEWPORT_H

#include "core/types.h"
#include <stdbool.h>

/* Runtime viewport size (EB_RUNTIME_VIEWPORT builds; see core/types.h).
 *
 * The size is a property of the whole frame (PPU line buffers, the map
 * streaming ring, entity spawn ranges, the camera), so it only changes between
 * frames, and the overworld must reload the map around the camera afterwards:
 * use the platform's request/apply path, not viewport_set() mid-frame. */

/* Whether (w, h) is a size the game supports: SNES_WIDTH..EB_VIEWPORT_MAX_WIDTH
 * wide and SNES_HEIGHT..EB_VIEWPORT_MAX_HEIGHT tall, each pad a multiple of 8 px
 * (the extra width and height multiples of 16). */
bool viewport_size_valid(int w, int h);

/* Set the size now. Only safe before the game starts (startup) or from
 * viewport_apply_pending(). Returns false (and changes nothing) for an invalid
 * size, or in a fixed-size build unless (w, h) is that size. */
bool viewport_set(int w, int h);

/* Ask for a new size while the game runs (the settings menu). It takes effect
 * at the next full map load (a door, loading a save, a teleport), where the
 * screen is blank and the camera, the map window and the spawn ranges are all
 * rebuilt from the leader's position. Returns false for an invalid size. */
bool viewport_request(int w, int h);

/* Called by load_map_at_position before it lays out the map: switch to a
 * requested size, if any. Returns true if the size changed. */
bool viewport_apply_pending(void);

/* The size asked for (the current size when nothing is pending) */
void viewport_requested(int *w, int *h);

#endif
