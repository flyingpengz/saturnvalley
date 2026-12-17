/* Run with the path to the verified Redux QA pack. Only memory is modified. */
#include "data/asset_pack.h"
#include "game/display_text_internal.h"
#include "game/game_state.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "line %d: %s\n", __LINE__, #expr); exit(1); } } while (0)

static uint8_t *script;

/* Use a synthetic flat area, a four-byte label and a single valid alias. */
static void prepare(void) {
    const uint8_t tail[] = {
        'D'+48, 'r'+48, ' '+48, 0,
        0,0,16,0, 0,0,0xf1,0,
        'R','D','X','T', 1,0,0,0, 20,0,0,0, 1,0,0,0, 16,0,0,0, 4,0,0,0
    };
    script = calloc(1, 16 + sizeof(tail));
    CHECK(script);
    memcpy(script + 16, tail, sizeof(tail));
    CHECK(asset_pack_override(asset_pack_find("dialogue/dialogue.bin"), script, 16 + sizeof(tail)));
    CHECK(display_text_init());
    window_system_init();
    CHECK(create_window(WINDOW_TEXT_STANDARD));
    win.current_focus_window = WINDOW_TEXT_STANDARD;
}

static void run(const uint8_t *bytes, size_t size, bool title) {
    CHECK(size <= 16);
    memcpy(script, bytes, size);
    ScriptReader r = {.source = TEXT_SRC_DIALOGUE, .end_off = (uint32_t)size, .prefix_off = -1};
    if (title)
        CHECK(!cc_18_dispatch(&r, NULL, NULL, NULL, NULL));
    else
        CHECK(!cc_1a_dispatch(&r, NULL, NULL, NULL, NULL, NULL, NULL));
    CHECK(r.ptr_off == size);
}

#define RUN(title, ...) run((const uint8_t[]){__VA_ARGS__}, sizeof((uint8_t[]){__VA_ARGS__}), title)

int main(int argc, char **argv) {
    char err[256];
    CHECK(argc == 2);
    game_variant = GAME_REDUX;
    CHECK(asset_pack_load(argv[1], err, sizeof(err)) == ASSET_PACK_OK);
    prepare();
    const char *title = get_window(WINDOW_TEXT_STANDARD)->title;
    party_characters[1].name[0] = 'A'+48;
    party_characters[1].name[1] = 'B'+48;
    party_characters[1].name[2] = 0;
    RUN(true, 0x0F, 0, 2, 6, 0, 0, 0xf1, 0);
    CHECK(!strcmp(title, "Dr AB"));
    RUN(true, 0x0E, 1, 2, 1, 0, 0, 0xf1, 0);
    CHECK(!strcmp(title, "ADr "));
    RUN(true, 0x0E, 1, 99, 5, 0, 0, 0xf1, 0);
    RUN(true, 0x0C, 1, 4, 0, 0xf1, 0);
    RUN(true, 0x0B, 1, 1);
    CHECK(!strcmp(title, "ADr "));

    game_state.party_order[0] = 2;
    game_state.party_order[1] = 1;
    game_state.party_order[2] = 16;
    party_characters[1].items[13] = 7;
    party_characters[0].items[0] = 7;
    party_characters[2].items[0] = 7;
    RUN(false, 0x10, 7);
    CHECK(get_working_memory() == 2);
    set_argument_memory(16);
    RUN(false, 0x11, 0);
    CHECK(get_working_memory() == 3);
    RUN(false, 0x11, 3);
    CHECK(get_working_memory() == 0);

    game_state.money_carried = 99996;
    RUN(false, 0x19, 5, 0, 0, 0);
    CHECK(get_working_memory() == 2 && game_state.money_carried == 99996);
    RUN(false, 0x18, 7, 0, 0, 0);
    CHECK(get_working_memory() == 4 && game_state.money_carried == 99996);
    RUN(false, 0x18, 1, 0);
    CHECK(game_state.money_carried == 99996);
    set_argument_memory(3);
    RUN(false, 0x18, 0, 0, 0, 0);
    CHECK(!get_working_memory() && game_state.money_carried == 99999);
    game_state.bank_balance = 9999998;
    RUN(false, 0x1A, 3, 0, 0, 0);
    CHECK(get_working_memory() == 2 && game_state.bank_balance == 9999998);
    set_argument_memory(0x1002a);
    set_working_memory(0x2a);
    RUN(false, 0x21);
    CHECK(!get_working_memory() && get_argument_memory() == 0x1002a);
    set_working_memory(0x1002a);
    RUN(false, 0x21);
    CHECK(get_working_memory() == 1);
    RUN(false, 0x12);
    RUN(false, 0x20);
    CHECK(get_working_memory() == 1);
    puts("Redux title, inventory, party, wallet and comparison commands passed");
    return 0;
}
