#ifndef SDL2_BATTLE_SPRITES_H
#define SDL2_BATTLE_SPRITES_H

#include "core/types.h"

/* Front-facing frame from the active game pack, including mod overrides. */
typedef struct {
    int width, height;
    uint8_t indices[24][24];
    uint16_t palette[16];
} OverworldPortrait;
bool read_overworld_portrait(uint16_t id, OverworldPortrait *out);

void draw_battle_sprites(pixel_t *frame, int stride);

#endif
