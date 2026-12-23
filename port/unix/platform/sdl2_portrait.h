#ifndef SDL2_PORTRAIT_H
#define SDL2_PORTRAIT_H

#include "core/types.h"

/* The largest overworld sprite is 64x80. */
#define PORTRAIT_MAX_WIDTH 64
#define PORTRAIT_MAX_HEIGHT 80

/* One frame from the active game pack, including mod overrides. */
typedef struct {
    int width, height;
    uint8_t indices[PORTRAIT_MAX_HEIGHT][PORTRAIT_MAX_WIDTH];
    uint16_t palette[16];
} OverworldPortrait;
/* The first front-facing frame of a small sprite (up to 24x24) */
bool read_overworld_portrait(uint16_t id, OverworldPortrait *out);
/* Any sprite. facing: 0 up, 1 right, 2 down, 3 left. step: 0 or 1 */
bool read_overworld_frame(uint16_t id, int facing, int step, OverworldPortrait *out);

#endif
