/* Composite the player's overworld graphics after the battle PPU pass.
 * This never allocates OBJ tiles or changes the battle palettes. */
#include "sdl2_battle_sprites.h"
#include "core/viewport.h"
#include "data/assets.h"
#include "entity/sprite.h"
#include "game/battle.h"
#include "game/game_state.h"
#include "game/overworld.h"
#include "game/position_buffer.h"
#include "game/window.h"
#include "include/constants.h"
#include "snes/ppu.h"

static uint16_t portrait_sprite(int who) {
    // Reading the normal movement routine would also update entity state.
    int status = party_characters[who].afflictions[0];
    bool small = game_state.character_mode == CHARACTER_MODE_SMALL;
    if (status == STATUS_0_DIAMONDIZED)
        return small ? 36 : 12;
    if (status == STATUS_0_UNCONSCIOUS)
        return lookup_playable_char_sprite(who, small ? 5 : 1);
    if (game_state.character_mode == CHARACTER_MODE_GHOST && !party_characters[who].unknown53)
        return 6;
    if (who == CHARACTER_NESS && ow.pajama_flag && !ow.disabled_transitions)
        return 437;
    if (game_state.character_mode == CHARACTER_MODE_ROBOT)
        return lookup_playable_char_sprite(who, 6);
    return lookup_playable_char_sprite(who, small ? 4 : 0);
}

// Battle submenus share this screen space. Keep the whole sprite behind
// a window instead of painting over its border or showing detached feet.
static bool covered(int x, int y, int width, int height) {
    for (int i = 0; i < MAX_WINDOWS; ++i) {
        const WindowInfo *w = &win.windows[i];
        if (!w->active) continue;
        int left = EB_VIEWPORT_PAD_LEFT + w->x * 8;
        int top = EB_VIEWPORT_PAD_TOP + w->y * 8;
        if (x < left + w->width * 8 && x + width > left &&
            y < top + w->height * 8 && y + height > top)
            return true;
    }
    return false;
}

bool read_overworld_portrait(uint16_t id, OverworldPortrait *out) {
    if (!sprite_grouping_ptr_table || !sprite_grouping_data_buf || id >= sprite_grouping_ptr_count)
        return false;
    uint16_t address = read_u16_le(sprite_grouping_ptr_table + id * 4);
    if (address < 0x1A7F)
        return false;
    size_t offset = address - 0x1A7F;
    // First down-facing frame of the overworld group.
    size_t pose = SPRITE_GROUPING_HEADER_SIZE + sprite_direction_mapping_8dir[4] * 4;
    if (offset + pose + 2 > sprite_grouping_data_size)
        return false;
    const uint8_t *group = sprite_grouping_data_buf + offset;
    int cols = group[1] >> 4, rows = group[0];
    int bank = (group[8] & 0x3F) - SPRITE_BANK_FIRST;
    if (!cols || cols > 3 || !rows || rows > 3 || bank < 0 || bank >= SPRITE_BANK_COUNT)
        return false;
    uint16_t ptr = read_u16_le(group + pose);
    size_t start = ptr & 0xFFF0;
    if (!sprite_banks[bank] || start + rows * cols * 32 > sprite_bank_sizes[bank])
        return false;
    int pal = (group[3] >> 1) & 7;
    const uint8_t *colors = ASSET_DATA(ASSET_OVERWORLD_SPRITES_PALETTES(pal));
    if (!colors || ASSET_SIZE(ASSET_OVERWORLD_SPRITES_PALETTES(pal)) < 32)
        return false;

    // SNES 4bpp tiles store planes 2 and 3 sixteen bytes after planes 0 and 1.
    for (int y = 0; y < rows * 8; ++y) {
        for (int u = 0; u < cols * 8; ++u) {
            const uint8_t *line = sprite_banks[bank] + start +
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

static void draw_member(pixel_t *frame, int stride, int x, int bottom, uint16_t id) {
    OverworldPortrait pose;
    if (!read_overworld_portrait(id, &pose) ||
        covered(x - pose.width / 2, bottom - pose.height, pose.width, pose.height))
        return;
    for (int y = 0; y < pose.height; ++y) {
        pixel_t *dst = frame + (bottom - pose.height + y) * stride + x - pose.width / 2;
        for (int u = 0; u < pose.width; ++u) {
            int index = pose.indices[y][u];
            if (index)
                dst[u] = bgr555_to_pixel(pose.palette[index]);
        }
    }
}

void draw_battle_sprites(pixel_t *frame, int stride) {
    if (!ow.battle_mode || !ow.render_hppp_windows || (ppu.inidisp & 0x8F) != 15)
        return;
    int count = game_state.player_controlled_party_count;
    if (count < 1 || count > HPPP_MAX_PARTY)
        return;
    int first = HPPP_CENTER_TILE - count * HPPP_WINDOW_WIDTH / 2;
    for (int i = 0; i < count; ++i) {
        int who = game_state.party_members[i] - 1;
        if (!(ow.currently_drawn_hppp_windows & (1 << i)) || who < 0 || who >= HPPP_MAX_PARTY)
            continue;
        int row = win.battle_menu_current_character_id == i ?
                  ACTIVE_HPPP_WINDOW_Y_OFFSET : NORMAL_HPPP_WINDOW_Y_OFFSET;
        int x = EB_VIEWPORT_PAD_LEFT + (first + i * HPPP_WINDOW_WIDTH) * 8 + HPPP_WINDOW_WIDTH * 4;
        if (count % 2 && i == count / 2)
            x += 18; // Leave the center clear for a lone enemy.
        draw_member(frame, stride, x, EB_VIEWPORT_PAD_TOP + row * 8, portrait_sprite(who));
    }
}
