#include "battle_backdrop.h"
#include <string.h>
#include "core/mode_stack.h"
#include "game/battle.h"
#include "game/battle_bg.h"
#include "include/binary.h"
#include "snes/ppu.h"

/* Both layers' pictures, a color number for each pixel. A PSI animation takes
 * the place of layer 2's tiles, so they are read once, when the background is
 * new. */
static uint8_t pictures[2][256][256];

static void read_picture(uint8_t picture[256][256], const LoadedBGData *layer) {
    const int bg = layer->target_layer - 1;
    const uint32_t map = (ppu.bg_sc[bg] & 0xFCu) << 9;
    const uint32_t tiles = (ppu.bg_nba[bg / 2] >> (bg % 2 * 4) & 15u) * 0x2000u;
    const int planes = layer->bitdepth == 2 ? 2 : 4;
    for (int y = 0; y < 256; y++)
        for (int x = 0; x < 256; x++) {
            const uint16_t entry = read_u16_le(&ppu.vram[map + 2u * (uint32_t)(y / 8 * 32 + x / 8)]);
            const int row = (y & 7) ^ ((entry & 0x8000) ? 7 : 0);
            const int bit = 7 - ((x & 7) ^ ((entry & 0x4000) ? 7 : 0));
            const uint8_t *tile = &ppu.vram[(tiles + (entry & 1023u) * 8u * (uint32_t)planes) & (VRAM_SIZE - 1)];
            int color = 0;
            for (int plane = 0; plane < planes; plane++)
                color |= ((tile[plane / 2 * 16 + row * 2 + (plane & 1)] >> bit) & 1) << plane;
            if (color && planes == 2) /* four palettes of four colors */
                color |= (entry >> 10 & 3) << 2;
            picture[y][x] = (uint8_t)color;
        }
}

/* The layer's own colors at this point of their cycle (generate_battlebg_frame),
 * without what an attack does to them. */
static void read_colors(uint16_t colors[16], const LoadedBGData *layer) {
    memcpy(colors, layer->palette2, 16 * sizeof(colors[0]));
    const int style = layer->palette_shifting_style;
    const struct { int first, last, step; } cycles[2] = {
        {layer->palette_cycle_1_first, layer->palette_cycle_1_last, layer->palette_cycle_1_step},
        {layer->palette_cycle_2_first, layer->palette_cycle_2_last, layer->palette_cycle_2_step}};
    for (int k = 0; k < (style == 2 ? 2 : style ? 1 : 0); k++) {
        const int first = cycles[k].first, count = cycles[k].last - first + 1;
        if (count < 1 || first + count > 16)
            continue;
        /* The step is the next one */
        const int length = style == 3 ? 2 * count : count;
        const int step = (cycles[k].step + length - 1) % length;
        for (int i = 0; i < count; i++) {
            int from = (i + count - step % count) % count;
            if (style == 3) {
                from = (i + step) % length;
                if (from >= count)
                    from = 2 * count - 1 - from;
            }
            colors[first + i] = layer->palette2[first + from];
        }
    }
}

static uint32_t argb(unsigned r, unsigned g, unsigned b) {
    return 0xFF000000u | (r * 255 / 31) << 16 | (g * 255 / 31) << 8 | b * 255 / 31;
}

bool battle_backdrop(uint32_t out[BACKDROP_WIDTH * BACKDROP_HEIGHT]) {
    static struct { uint16_t colors[2][16]; uint8_t moves[2][8], targets[2]; } shown;
    const LoadedBGData *layers[2] = {&loaded_bg_data_layer1, &loaded_bg_data_layer2};
    bool battle = false;
    for (int i = 0; i < g_mode_stack.depth; i++)
        battle |= g_mode_stack.mode[i] == GAME_MODE_BATTLE;
    if (!battle || !bt.battle_mode_flag || layers[0]->target_layer < 1 || layers[0]->target_layer > 4)
        return false;

    /* A frozen layer 2 only bends layer 1 */
    const bool second = layers[1]->target_layer >= 1 && layers[1]->target_layer <= 4 &&
                        layers[1]->target_layer != layers[0]->target_layer;
    const int count = second ? 2 : 1;
    __typeof__(shown) now;
    memset(&now, 0, sizeof(now));
    for (int k = 0; k < count; k++) {
        memcpy(now.colors[k], layers[k]->palette2, sizeof(now.colors[k]));
        memcpy(now.moves[k], layers[k]->scrolling_movements, 4);
        memcpy(now.moves[k] + 4, layers[k]->distortion_styles, 4);
        now.targets[k] = layers[k]->target_layer;
    }
    if (memcmp(&now, &shown, sizeof(now)) != 0) {
        for (int k = 0; k < count; k++)
            read_picture(pictures[k], layers[k]);
        shown = now;
    }

    /* Of two layers, the front one shows whole where the other has nothing, and
     * else half of each does (color math 3 and 7). */
    const int front = second && layers[0]->bitdepth != 2;
    uint16_t colors[2][16];
    for (int k = 0; k < count; k++)
        read_colors(colors[k], layers[k]);
    for (int y = 0; y < BACKDROP_HEIGHT; y++) {
        const uint8_t *rows[2] = {NULL, NULL};
        int left[2] = {0, 0};
        for (int k = 0; k < count; k++) {
            int top = (layers[k]->vertical_position >> 8) & 255;
            left[k] = (layers[k]->horizontal_position >> 8) & 255;
            for (int i = 0; i < 2; i++) {
                if (bg_distortion[i].layer != layers[k]->target_layer)
                    continue;
                const int line = bg_distortion_line(&bg_distortion[i], y);
                if (bg_distortion[i].vofs)
                    top = line;
                else
                    left[k] = line - bt.screen_effect_horizontal_offset;
            }
            rows[k] = pictures[k][(y + top) & 255];
        }
        for (int x = 0; x < BACKDROP_WIDTH; x++) {
            const int a = rows[front][(x + left[front]) & 255];
            const int b = second ? rows[!front][(x + left[!front]) & 255] : 0;
            const uint16_t one = a ? colors[front][a] : 0;
            unsigned red = one & 31u, green = one >> 5 & 31u, blue = one >> 10 & 31u;
            if (b) {
                const uint16_t two = colors[!front][b];
                red = (red + (two & 31u)) / 2;
                green = (green + (two >> 5 & 31u)) / 2;
                blue = (blue + (two >> 10 & 31u)) / 2;
            }
            out[y * BACKDROP_WIDTH + x] = argb(red, green, blue);
        }
    }
    return true;
}
