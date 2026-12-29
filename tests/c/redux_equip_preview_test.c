/* Moving the cursor in Redux's equipment list redraws the Status and
 * Resistances windows. Every frame shown must hold either the old or the new
 * windows, never a mix. All game data here is made up, so no ROM is needed. */
#include "core/mode_stack.h"
#include "data/assets.h"
#include "game/display_text.h"
#include "game/game_state.h"
#include "game/inventory.h"
#include "game/overworld.h"
#include "game/text.h"
#include "game/variant.h"
#include "game/window.h"
#include "include/binary.h"
#include "snes/ppu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "line %d: %s\n", __LINE__, #expr); exit(1); } } while (0)

enum { REGION = 0xFA9000, REGION_SIZE = 0x6000, BASE = 16, TILE_BYTES = 16, MAP_TILES = 28 * 32 };

static uint8_t dialogue[BASE + REGION_SIZE + 8 + 28];
static uint8_t blank[0x4000], glyphs[128 * 32], widths[128], items[256 * sizeof(ItemConfig)];
static uint8_t menu_text[64] = {0x77};

static void put32(uint8_t *p, uint32_t v) {
    for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i));
}

static void asset(int id, uint8_t *data, unsigned int size) {
    static unsigned int sizes[ASSET_COUNT];
    sizes[id] = size;
    embedded_assets[id].data = data;
    embedded_assets[id].size_ptr = &sizes[id];
}

static void prepare(void) {
    static const char *const text[] = {"Offense:", "Defense:", "Speed:", "Guts:", "Luck:", "Fire:", "Freeze:",
        "Flash:", "Paralysis:", "Hypnosis:", "Brainshock:", "Status", "Resistances"};
    for (int i = 0; i < ASSET_COUNT; i++) asset(i, blank, sizeof(blank));
    uint8_t *label = dialogue + BASE + (0xFA9719 - REGION);
    for (size_t i = 0; i < sizeof(text) / sizeof(text[0]); i++) {
        for (const char *c = text[i]; *c; c++) *label++ = (uint8_t)(*c + 0x30);
        *label++ = 0;
    }
    uint8_t *alias = dialogue + BASE + REGION_SIZE, *trailer = alias + 8;
    put32(alias, 0x100000);
    put32(alias + 4, REGION);
    memcpy(trailer, "RDXT", 4);
    put32(trailer + 4, 2);
    put32(trailer + 8, BASE + REGION_SIZE);
    put32(trailer + 12, 1);
    put32(trailer + 16, BASE);
    put32(trailer + 20, REGION_SIZE);
    put32(trailer + 24, REGION);
    asset(ASSET_DIALOGUE_DIALOGUE_BIN, dialogue, sizeof(dialogue));
    asset(ASSET_US_DATA_COMMAND_WINDOW_TEXT_BIN, menu_text, sizeof(menu_text));

    /* Every glyph differs, so a reused tile always looks different. */
    for (size_t i = 0; i < sizeof(glyphs); i++) glyphs[i] = (uint8_t)(i / 32 * 37 + i % 32 * 11 + 1);
    memset(widths, 6, sizeof(widths));
    asset(ASSET_FONTS_MAIN_GFX, glyphs, sizeof(glyphs));
    asset(ASSET_FONTS_MAIN_BIN, widths, sizeof(widths));
    asset(ASSET_FONTS_TINY_GFX, glyphs, 128 * 8);
    asset(ASSET_FONTS_TINY_BIN, widths, sizeof(widths));

    ((ItemConfig *)items)[1].params[ITEM_PARAM_STRENGTH] = 20;
    ((ItemConfig *)items)[2].params[ITEM_PARAM_STRENGTH] = 12;
    asset(ASSET_DATA_ITEM_CONFIGURATION_TABLE_BIN, items, sizeof(items));

    game_variant = GAME_REDUX;
    CHECK(display_text_init());
    text_system_init();
    window_system_init();
    for (int i = 0; i < 4; i++) win.used_bg2_tile_map[i] = 0xFFFF;
    CHECK(redux_equip_labels());
    game_state.player_controlled_party_count = 1;
    game_state.party_members[0] = 1;
    party_characters[0].base_offense = 10;
    party_characters[0].base_defense = 15;
    party_characters[0].items[0] = 1;
    party_characters[0].items[1] = 2;
    party_characters[0].equipment[EQUIP_WEAPON] = 1;
}

/* What the text layer shows: each cell's attributes and its tile's pixels. */
typedef struct { uint8_t cell[MAP_TILES][TILE_BYTES + 1]; } Picture;

static void look(Picture *out) {
    for (int i = 0; i < MAP_TILES; i++) {
        uint16_t entry = read_u16_le(&ppu.vram[(VRAM_TEXT_LAYER_TILEMAP + i) * 2]);
        out->cell[i][0] = (uint8_t)(entry >> 10);
        memcpy(out->cell[i] + 1, &ppu.vram[VRAM_TEXT_LAYER_TILES * 2 + (entry & 0x3FF) * TILE_BYTES], TILE_BYTES);
    }
}

int main(void) {
    static Picture first, moved, final, again;
    prepare();
    /* Open the weapon list, which turns the comparison on. */
    static ModeState menu;
    menu.equip_menu.phase = EQ_ITEM_LIST;
    menu.equip_menu.equip_char = 1;
    menu.equip_menu.slot_type = 1;
    CHECK(create_window(WINDOW_EQUIP_MENU) && create_window(WINDOW_EQUIP_MENU_ITEMLIST));
    (void)mode_step_equip_menu(&menu);

    void (*preview)(uint16_t) = text_cursor_callback_from_id(CURSOR_CB_EQUIP_PREVIEW_WEAPON);

    for (int round = 0; round < 3; round++) {
        for (uint16_t slot = 1; slot <= 2; slot++) {
            clear_unpresented_ticks();
            preview(slot);
            look(&moved);                       /* the first frame after the move */
            uint16_t owed = take_unpresented_ticks();
            uint16_t waits = take_unpresented_vblank_share();
            window_layer_release();
            window_tick_without_instant_printing();
            look(&final);                       /* the finished windows */
            CHECK(!memcmp(&moved, &final, sizeof(final)));
            CHECK(owed <= 1 && waits == 0);     /* nothing shown in between */
            if (slot == 1 && round == 0) first = final;
            if (slot == 1) again = final;
        }
        CHECK(!memcmp(&first, &again, sizeof(first)));
        /* The other gun changes the offense row. */
        CHECK(memcmp(&first, &final, sizeof(first)));
    }
    puts("equipment preview: every shown frame is complete");
    return 0;
}
