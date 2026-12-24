/*
 * What the Ancient Cave changes while the game runs: where a new game starts,
 * and which parts of the story its scripts may still tell.
 */
#include "game/ancient_cave.h"
#include "game/display_text.h"
#include "game/game_state.h"
#include "game/inventory.h"
#include "game/overworld.h"
#include "include/constants.h"
#include <stdlib.h>
#include <string.h>

bool ancient_cave_active;
bool ancient_cave_won;

#define PARTY 4
#define SAME_PLACE 24 /* tiles. A hotel moves its guests from the bed to the desk */

void ancient_cave_begin(void) {
    memset(game_state.party_members, 0, sizeof(game_state.party_members));
    for (int i = 0; i < PARTY; i++) {
        game_state.party_members[i] = (uint8_t)(i + 1);
        for (uint16_t slot = 1; slot <= (uint16_t)sizeof(party_characters[i].items); slot++) {
            const ItemConfig *item = get_item_entry(party_characters[i].items[slot - 1]);
            if (item && check_item_usable_by((uint16_t)(i + 1), party_characters[i].items[slot - 1]))
                equip_item((uint16_t)(i + 1), slot);
        }
    }
    init_all_item_transformations();
    game_state.exit_mouse_x_coord = game_state.leader_x_coord;
    game_state.exit_mouse_y_coord = game_state.leader_y_coord;
    event_flag_set(EVENT_FLAG_PHONE_DAD); /* without his number nobody can save */
    event_flag_set(EVENT_FLAG_PHONE_MOM);
    event_flag_set(EVENT_FLAG_JEFF);
    event_flag_set(EVENT_FLAG_DISABLE_TELEPORT);
    event_flag_set(EVENT_FLAG_DIS_2H_PAPA);
    event_flag_set(EVENT_FLAG_DAYBREAK);
    event_flag_set(EVENT_FLAG_HOME_LIGHT);
    ow.show_npc_flag = 0;
    ancient_cave_won = false;
}

void ancient_cave_savestate_rebind(void) {
    ancient_cave_won = ancient_cave_active && event_flag_get(EVENT_FLAG_WIN_GIEGU);
}

CaveTeleport ancient_cave_teleport(unsigned dest_id) {
    if (!ancient_cave_active)
        return CAVE_GO;
    /* The first thing the story does once Giygas is beaten is to go home */
    if (event_flag_get(EVENT_FLAG_WIN_GIEGU))
        return CAVE_THE_END;
    const TeleportDestination *dest = get_teleport_dest((uint16_t)dest_id);
    const int x = dest->x_coord, y = dest->y_coord;
    return abs(x - game_state.leader_x_coord / 8) < SAME_PLACE && abs(y - game_state.leader_y_coord / 8) < SAME_PLACE
               ? CAVE_GO : CAVE_STAY;
}
