/* Redux's party sprites in battle. See redux_battle_party.h. */
#include "game/redux_battle_party.h"

#include <string.h>

#include "core/viewport.h"
#include "data/assets.h"
#include "entity/entity.h"
#include "entity/sprite.h"
#include "game/battle.h"
#include "game/game_state.h"
#include "game/variant.h"
#include "game/window.h"
#include "include/binary.h"
#include "snes/ppu.h"

typedef struct {
    uint16_t group;     /* overworld sprite group, 0 = none */
    uint8_t  column;    /* 0-6, half an HP box each */
    uint8_t  phase;     /* ReduxPartyPhase */
    uint8_t  timer;
    uint8_t  y;
    uint8_t  flip;
    uint8_t  palette;
    uint8_t  block;     /* first 16x16 tile block */
} ReduxPartySprite;

/* Not in quick states, so EarthBound's stay loadable. Loading one in a battle
 * raises the acting member again (redux_battle_party_restore). */
static struct {
    ReduxPartySprite members[4];
    uint8_t raised;     /* bit per battler */
    uint8_t loaded;
} party;

typedef enum { PARTY_HIDDEN, PARTY_LOWERING, PARTY_RAISING, PARTY_UP } ReduxPartyPhase;

enum {
    MEMBERS = 4,
    PALETTE = 3,              /* the enemies use 0-2, and a fourth kind this one */
    BOTTOM_Y = 168,
    TOP_Y = 152,
    SPEED = 2,
    MOVE_FRAMES = 8,
    COMMITTED_FRAMES = 4,     /* a raise can't be called off before this */
    TILE_BASE = 0x2000,       /* OBJ tiles in battle, VRAM word address */
    GIYGAS_GROUP = 478,       /* its background fills the upper tiles */
};

static void lower(ReduxPartySprite *s) {
    s->phase = PARTY_LOWERING;
    s->timer = MOVE_FRAMES;
}

/* m3sbs_sprite_detect: robots in the past and against Giygas, and
 * another sprite for Ness in Magicant. */
static uint16_t member_group(uint16_t id) {
    static const uint16_t normal[MEMBERS] = { 1, 2, 3, 4 };
    static const uint16_t robot[MEMBERS] = { 5, 343, 355, 457 };
    if (id < 1 || id > MEMBERS)
        return 0;
    if (bt.giygas_phase != 0 || game_state.character_mode == 5)
        return robot[id - 1];
    if (id == 1 && game_state.character_mode == 4)
        return 6;
    return normal[id - 1];
}

/* Upload one 16x24 standing sprite into two 16x16 blocks whose top row is
 * blank. `block` counts 16x16 blocks, eight to a row. */
static bool load_member(ReduxPartySprite *s, unsigned block, int *palette_used) {
    uint32_t group;
    load_sprite_group_properties(s->group, &group);
    if (new_sprite_tile_height != 3 || new_sprite_tile_width != 2)
        return false;
    const uint8_t *header = sprite_grouping_data_buf + group;
    uint32_t frame = group + SPRITE_GROUPING_HEADER_SIZE + 2 * 4;  /* facing down */
    if (frame + 2 > sprite_grouping_data_size)
        return false;
    uint16_t pointer = read_u16_le(sprite_grouping_data_buf + frame);
    uint32_t size = 0;
    const uint8_t *bank = sprite_bank_data(header[8], &size);
    const uint32_t row_bytes = 64;
    uint32_t source = pointer & 0xFFF0;
    if (!bank || source + 3 * row_bytes > size)
        return false;

    for (unsigned row = 0; row < 4; row++) {
        unsigned at = block + row / 2;
        unsigned tile = (at / 8) * 0x20 + (at % 8) * 2 + (row & 1) * 0x10;
        uint8_t *dest = &ppu.vram[(TILE_BASE + tile * 16) * 2];
        if (row == 0)
            memset(dest, 0, row_bytes);
        else
            memcpy(dest, bank + source + (row - 1) * row_bytes, row_bytes);
    }
    s->flip = pointer & 1;

    /* One palette is free, so a member with another one falls back to 0. */
    int palette = (header[3] >> 1) & 7;
    if (*palette_used < 0) {
        const uint8_t *colors = ASSET_DATA(ASSET_SPRITE_GROUP_PALETTES_PAL);
        if (colors && ASSET_SIZE(ASSET_SPRITE_GROUP_PALETTES_PAL) >= (size_t)(palette + 1) * 32)
            memcpy(&ert.palettes[128 + PALETTE * 16], colors + palette * 32, 32);
        *palette_used = palette;
    }
    s->palette = palette == *palette_used ? PALETTE : 0;
    return true;
}

static void load_party(void) {
    memset(party.members, 0, sizeof party.members);
    int count = game_state.player_controlled_party_count & 0xFF;
    int column = count >= 1 && count <= 3 ? 4 - count : 0;
    unsigned block = bt.current_battle_group == GIYGAS_GROUP ? 64 : 128;
    int palette_used = -1;
    for (int i = 0; i < MEMBERS; i++) {
        ReduxPartySprite *s = &party.members[i];
        s->group = member_group(bt.battlers_table[i].id);
        if (!s->group)
            continue;
        block -= 2;
        if (!load_member(s, block, &palette_used))
            s->group = 0;
        s->block = (uint8_t)block;
        s->column = (uint8_t)column;
        column += 2;
        lower(s);
        s->y = BOTTOM_Y;
    }
    party.loaded = 1;
    /* The sprites wait below, unseen, before the first one can rise. */
}

/* The party can change mid-battle (Poo's return, a possession, the robots). */
static bool party_changed(void) {
    for (int i = 0; i < MEMBERS; i++)
        if (party.members[i].group != member_group(bt.battlers_table[i].id))
            return true;
    return false;
}

#ifdef EB_REWIND
StateBlock redux_battle_party_block(void) {
    return (StateBlock){&party, sizeof(party)};
}
#endif

void redux_battle_party_reset(void) {
    party.loaded = 0;
    party.raised = 0;
}

void redux_battle_party_raise(uint16_t slot) {
    if (game_variant != GAME_REDUX || !bt.battle_mode_flag || slot >= MEMBERS)
        return;
    if (!party.loaded || party_changed())
        load_party();
    party.raised = (uint8_t)(1u << slot);
}

void redux_battle_party_restore(void) {
    redux_battle_party_reset();
    if (win.battle_menu_current_character_id >= 0)
        redux_battle_party_raise((uint16_t)win.battle_menu_current_character_id);
}

void redux_battle_party_lower(void) {
    party.raised = 0;
}

void redux_battle_party_won(void) {
    if (game_variant != GAME_REDUX || !bt.battle_mode_flag)
        return;
    for (int i = 0; i < MEMBERS; i++) {
        uint8_t status = bt.battlers_table[i].afflictions[0];
        if (status != 1 && status != 2)  /* unconscious, diamondized */
            party.raised |= (uint8_t)(1u << i);
    }
}

static void step(ReduxPartySprite *s, bool raised) {
    switch (s->phase) {
    case PARTY_LOWERING:
        s->y += SPEED;
        if (--s->timer == 0)
            s->phase = PARTY_HIDDEN;
        break;
    case PARTY_HIDDEN:
        if (raised) {
            s->phase = PARTY_RAISING;
            s->timer = MOVE_FRAMES;
            s->y = BOTTOM_Y;
        }
        break;
    case PARTY_RAISING:
        s->y -= SPEED;
        s->timer--;
        if (s->timer <= MOVE_FRAMES - COMMITTED_FRAMES && !raised)
            lower(s);
        else if (s->timer == 0) {
            s->y = TOP_Y;
            s->phase = PARTY_UP;
        }
        break;
    default:
        if (!raised)
            lower(s);
        break;
    }
}

void redux_battle_party_render(void) {
    static const uint8_t column_x[7] = { 45, 78, 101, 133, 157, 189, 213 };
    if (game_variant != GAME_REDUX || !party.loaded)
        return;
    for (int i = 0; i < MEMBERS; i++) {
        ReduxPartySprite *s = &party.members[i];
        if (!s->group)
            continue;
        step(s, (party.raised >> i) & 1);
        if (s->phase == PARTY_HIDDEN || s->y >= BOTTOM_Y || s->column >= 7)
            continue;
        uint8_t map[10];
        for (int half = 0; half < 2; half++) {
            unsigned at = s->block + half;
            unsigned tile = (at / 8) * 0x20 + (at % 8) * 2;
            map[half * 5 + 0] = (uint8_t)(half ? -8 : -24);
            map[half * 5 + 1] = (uint8_t)tile;
            map[half * 5 + 2] = (uint8_t)(0x20 | (s->palette << 1) | (tile >> 8) | (s->flip ? 0x40 : 0));
            map[half * 5 + 3] = (uint8_t)-8;
            map[half * 5 + 4] = half ? 0x80 : 0;
        }
        write_spritemap_to_oam(map, (int16_t)(column_x[s->column] + EB_VIEWPORT_PAD_LEFT), s->y);
    }
}
