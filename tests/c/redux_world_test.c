/* Run once per pack so the engine's cached asset pointers start fresh. */
#include "data/asset_pack.h"
#include "game/display_text.h"
#include "game/display_text_internal.h"
#include "game/door.h"
#include "include/binary.h"
#include "game/game_state.h"
#include "game/overworld.h"
#include "game/variant.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "line %d: %s\n", __LINE__, #expr); exit(1); } } while (0)

/* Scan through the native lookup so even an incorrect empty-sector
 * pointer or a duplicated placement changes the expected totals. */
static void check_doors(void) {
    unsigned placements = 0, transitions = 0, scripts = 0;
    ModeState init;
    for (uint16_t y = 0; y < 1280; y++) {
        for (uint16_t x = 0; x < 1024; x++) {
            uint8_t kind = find_door_at_position(x, y);
            if (kind == 0xFF) continue;
            placements++;
            CHECK(kind <= 6);
            if (kind == 1 || kind == 3 || kind == 4) continue;
            if (kind == 2) transitions++;
            const uint8_t *payload = get_door_data_entry(dr.door_found);
            CHECK(payload);
            uint32_t target = read_u32_le(payload + (kind == 0 ? 2 : 0));
            if (target) {
                CHECK(dt_make_child_init(&init, target));
                scripts++;
            }
        }
    }
    CHECK(placements == 2080 && transitions == 1072 && scripts == 622);
    puts("Redux door lookup and text targets passed");
}

int main(int argc, char **argv) {
    CHECK(argc == 3);
    bool doors = !strcmp(argv[1], "world7");
    bool updated = doors || !strcmp(argv[1], "redux") || !strcmp(argv[1], "world4");
    bool original = !strcmp(argv[1], "earthbound");
    CHECK(updated || original || !strcmp(argv[1], "preview"));
    game_variant = original ? GAME_EARTHBOUND : GAME_REDUX;
    char err[256];
    CHECK(asset_pack_load(argv[2], err, sizeof(err)) == ASSET_PACK_OK);

    /* Exiting requires crossing the edge. Entering requires moving strictly inside. */
    uint16_t bottom = (updated ? 526 : 521) * 8;
    game_state.leader_x_coord = 480 * 8;
    game_state.leader_y_coord = 520 * 8;
    activate_hotspot(1, 28, 0);
    CHECK(ow.active_hotspots[0].mode == 1);
    ow.active_hotspots[0].y2 = 0;
    reload_hotspots();
    CHECK(ow.active_hotspots[0].y2 == bottom);
    game_state.leader_y_coord = bottom;
    check_hotspot_exit(0);
    CHECK(ow.active_hotspots[0].mode == 1);
    game_state.leader_y_coord++;
    check_hotspot_exit(0);
    CHECK(!ow.active_hotspots[0].mode && !game_state.active_hotspot_modes[0]);
    activate_hotspot(1, 28, 0);
    game_state.leader_y_coord = bottom;
    check_hotspot_exit(0);
    CHECK(ow.active_hotspots[0].mode == 2);
    game_state.leader_y_coord--;
    check_hotspot_exit(0);
    CHECK(!ow.active_hotspots[0].mode);

    const TeleportDestination *first = get_teleport_dest(21);
    const TeleportDestination *last = get_teleport_dest(233);
    CHECK(first && first->x_coord == (updated ? 746 : 748));
    CHECK(last && last->x_coord == (updated ? 443 : 0) && last->y_coord == (updated ? 404 : 0));
    CHECK(!get_teleport_dest(234));
    if (doors || !strcmp(argv[1], "redux")) {
        CHECK(display_text_init());
        if (doors) check_doors();
        CHECK(redux_item_determiner(1) == 4);
        CHECK(redux_item_determiner(250) == 3);
        CHECK(redux_item_determiner(253) == 4);
        CHECK(redux_item_determiner(254) == 1);
        const DeliveryEntry *table = get_delivery_table();
        CHECK(table);
        ModeState init;
        for (int i = 0; i < DELIVERY_TABLE_COUNT; i++) {
            uint32_t success = ((uint32_t)table[i].success_bank << 16) | table[i].success_addr;
            uint32_t failure = ((uint32_t)table[i].failure_bank << 16) | table[i].failure_addr;
            CHECK(dt_make_child_init(&init, success));
            CHECK(dt_make_child_init(&init, failure));
            /* This short script has no complete jump at its US label. */
            if (i == 7) CHECK(failure == 0xF41777);
        }
        puts("All delivery success and failure targets resolve");
    }
    printf("%s hotspot and scripted travel checks passed\n", argv[1]);
    return 0;
}
