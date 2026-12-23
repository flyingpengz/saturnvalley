/* Overworld sprite portraits read from the active game pack, including mod
 * overrides (the game selector shows Mr. Saturn with this). */
#include "sdl2_portrait.h"
#include "data/assets.h"
#include "entity/sprite.h"
#include "include/binary.h"

bool read_overworld_frame(uint16_t id, int facing, int step, OverworldPortrait *out) {
    if (!sprite_grouping_ptr_table || !sprite_grouping_data_buf || id >= sprite_grouping_ptr_count)
        return false;
    uint16_t address = read_u16_le(sprite_grouping_ptr_table + id * 4);
    if (address < 0x1A7F)
        return false;
    size_t offset = address - 0x1A7F;
    // Each group lists two frames for up, right, down and left first.
    size_t pose = SPRITE_GROUPING_HEADER_SIZE + (facing & 3) * 4 + (step & 1) * 2;
    if (offset + pose + 2 > sprite_grouping_data_size)
        return false;
    const uint8_t *group = sprite_grouping_data_buf + offset;
    int cols = group[1] >> 4, rows = group[0];
    uint32_t bank_size = 0;
    const uint8_t *bank = sprite_bank_data(group[8], &bank_size);
    if (!cols || cols * 8 > PORTRAIT_MAX_WIDTH || !rows || rows * 8 > PORTRAIT_MAX_HEIGHT || !bank)
        return false;
    uint16_t ptr = read_u16_le(group + pose);
    size_t start = ptr & 0xFFF0;
    if (start + rows * cols * 32 > bank_size)
        return false;
    int pal = (group[3] >> 1) & 7;
    const uint8_t *colors = ASSET_DATA(ASSET_OVERWORLD_SPRITES_PALETTES(pal));
    if (!colors || ASSET_SIZE(ASSET_OVERWORLD_SPRITES_PALETTES(pal)) < 32)
        return false;

    // SNES 4bpp tiles store planes 2 and 3 sixteen bytes after planes 0 and 1.
    for (int y = 0; y < rows * 8; ++y) {
        for (int u = 0; u < cols * 8; ++u) {
            const uint8_t *line = bank + start +
                ((y / 8) * cols + u / 8) * 32 + (y % 8) * 2;
            int bit = 7 - u % 8;
            int index = ((line[0] >> bit) & 1) | (((line[1] >> bit) & 1) << 1) |
                        (((line[16] >> bit) & 1) << 2) | (((line[17] >> bit) & 1) << 3);
            out->indices[y][(ptr & 1) ? cols * 8 - 1 - u : u] = (uint8_t)index;
        }
    }
    out->width = cols * 8;
    out->height = rows * 8;
    for (int i = 0; i < 16; ++i)
        out->palette[i] = read_u16_le(colors + i * 2);
    return true;
}

bool read_overworld_portrait(uint16_t id, OverworldPortrait *out) {
    return read_overworld_frame(id, 2, 0, out) && out->width <= 24 && out->height <= 24;
}
