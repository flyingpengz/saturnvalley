#include "game/cheats.h"

#include <string.h>

#include "core/mode_stack.h"
#include "entity/entity.h"
#include "game/battle.h"
#include "game/door.h"
#include "game/game_state.h"
#include "game/inventory.h"
#include "game/overworld.h"
#include "game/text.h"
#include "include/constants.h"

bool cheat_infinite_hp;
bool cheat_infinite_pp;
bool cheat_walk_walls;
bool cheat_no_enemies;
bool cheat_win_on_touch;
bool cheat_always_drop;
int cheat_exp_multiplier = 1;
bool cheat_used;

bool game_in_play(void) {
    return g_mode_stack.depth >= 1 && g_mode_stack.mode[0] == GAME_MODE_OVERWORLD &&
           g_mode_stack.state[0].overworld.phase < OWP_BOOT_SETUP;
}

void cheats_frame(void) {
    if (!cheat_infinite_hp && !cheat_infinite_pp)
        return;
    /* The meters spin on purpose in flipout mode, from backed-up values. */
    if (!game_in_play() || bt.hppp_meter_flipout_mode)
        return;
    /* With the meters hidden there is no roll to show. */
    const bool hidden = !bt.battle_mode_flag && !(ow.render_hppp_windows & 0xFF);
    for (int i = 0; i < TOTAL_PARTY_COUNT; i++) {
        uint8_t member = game_state.party_members[i];
        if (member < 1 || member > 4)
            continue;
        CharStruct *ch = &party_characters[member - 1];
        if (ch->afflictions[STATUS_GROUP_PERSISTENT_EASYHEAL] == STATUS_0_UNCONSCIOUS)
            continue;
        if (cheat_infinite_hp) {
            ch->current_hp_target = ch->max_hp;
            if (hidden)
                ch->current_hp = ch->max_hp;
        }
        if (cheat_infinite_pp) {
            ch->current_pp_target = ch->max_pp;
            if (hidden)
                ch->current_pp = ch->max_pp;
        }
    }
    if (!bt.battle_mode_flag)
        return;
    for (int i = 0; i < TOTAL_PARTY_COUNT; i++) {
        Battler *b = &bt.battlers_table[i];
        if (!b->consciousness || b->ally_or_enemy || b->npc_id ||
            b->afflictions[STATUS_GROUP_PERSISTENT_EASYHEAL] == STATUS_0_UNCONSCIOUS)
            continue;
        if (cheat_infinite_hp)
            b->hp_target = b->hp_max;
        if (cheat_infinite_pp)
            b->pp_target = b->pp_max;
    }
}

void cheats_add_money(uint32_t amount) {
    if (!game_in_play())
        return;
    cheat_used = true;
    increase_wallet_balance(amount);
}

uint32_t cheats_money(void) {
    return game_state.money_carried;
}

/* A fixed-width name in the game's text encoding. '`' marks a line break. */
static void plain_name(const uint8_t *text, size_t length, char *out, size_t size) {
    size_t n = 0;
    for (size_t i = 0; i < length && text[i] && n + 1 < size; i++) {
        char c = text[i] < 0xB0 ? eb_char_to_ascii(text[i]) : '?';
        out[n++] = c == '`' ? ' ' : c;
    }
    out[n] = '\0';
}

bool cheats_item(int id, char *name, size_t size, CheatItemGroup *group) {
    const ItemConfig *item = id >= 1 && id <= 253 ? get_item_entry((uint16_t)id) : NULL;
    if (!item || !item->name[0])
        return false;
    plain_name(item->name, ITEM_NAME_LEN, name, size);
    switch (item->type & ITEM_TYPE_MASK) {
    case ITEM_TYPE_WEAPON_BASH: *group = ITEMS_WEAPONS; break; /* and guns, in the low bits */
    case ITEM_TYPE_ARMOUR_BODY:
    case ITEM_TYPE_ARMOUR_ARM:
    case ITEM_TYPE_ARMOUR_OTHER: *group = ITEMS_ARMOR; break;
    case ITEM_TYPE_FOOD:
    case ITEM_TYPE_PARTY_FOOD: *group = ITEMS_FOOD; break;
    case ITEM_TYPE_DRINK:
    case ITEM_TYPE_CONDIMENT: *group = ITEMS_DRINKS; break;
    case ITEM_TYPE_HEALING: *group = ITEMS_HEALING; break;
    case ITEM_TYPE_BATTLE_OFFENSIVE: *group = ITEMS_BATTLE; break; /* and defensive */
    case ITEM_TYPE_KEY_ITEM:
    case 0: *group = ITEMS_KEY; break; /* 0 is the Franklin badge */
    default: *group = ITEMS_OTHER; break;
    }
    return true;
}

int cheats_member(int index) {
    if (index < 0 || index >= game_state.player_controlled_party_count || index >= 4)
        return 0;
    int member = game_state.party_members[index];
    return member >= 1 && member <= 4 ? member : 0;
}

void cheats_member_name(int member, char *name, size_t size) {
    uint8_t text[CHARACTER_NAME_SIZE + 1] = {0};
    character_name((uint16_t)(member - 1), text);
    plain_name(text, CHARACTER_NAME_SIZE, name, size);
}

int cheats_free_slots(int member) {
    int n = 0;
    for (int i = 0; i < ITEM_INVENTORY_SIZE; i++)
        n += party_characters[member - 1].items[i] == 0;
    return n;
}

bool cheats_can_give(void) {
    return game_in_play() && g_mode_stack.depth == 1 && !ow.battle_mode && !ow.battle_swirl_countdown &&
           !ow.enemy_has_been_touched && !ow.pending_interactions && !dr.using_door && !ow.demo_frames_left &&
           !(entities.tick_callback_hi[PARTY_LEADER_ENTITY_INDEX] & (OBJECT_TICK_DISABLED | OBJECT_MOVE_DISABLED));
}

bool cheats_give_item(int member, int id) {
    if (!cheats_can_give() || member < 1 || member > 4 || id < 1 || id > 253)
        return false;
    if (!give_item_to_specific_character((uint16_t)member, (uint16_t)id))
        return false;
    cheat_used = true;
    return true;
}

static void fill_bars(CharStruct *ch) {
    ch->current_hp = ch->current_hp_target = ch->max_hp;
    ch->current_pp = ch->current_pp_target = ch->max_pp;
}

bool cheats_heal_party(void) {
    if (!cheats_can_give())
        return false;
    for (int i = 0; i < 4; i++) {
        const int member = cheats_member(i);
        if (!member)
            break;
        CharStruct *ch = &party_characters[member - 1];
        memset(ch->afflictions, 0, sizeof(ch->afflictions));
        fill_bars(ch);
    }
    /* Whoever was down walks again, in their own place and looks */
    bt.party_members_alive_overworld = 1;
    update_party();
    refresh_party_entities();
    enable_all_entities();
    cheat_used = true;
    return true;
}

int cheats_level(int member) {
    return member >= 1 && member <= 4 ? party_characters[member - 1].level : 0;
}

bool cheats_set_level(int member, int level) {
    if (!cheats_can_give() || member < 1 || member > 4 || level < 1 || level > 99)
        return false;
    CharStruct *ch = &party_characters[member - 1];
    set_char_level((uint16_t)member, (uint16_t)level);
    fill_bars(ch);
    if (ch->afflictions[STATUS_GROUP_PERSISTENT_EASYHEAL] == STATUS_0_UNCONSCIOUS)
        ch->current_hp = ch->current_hp_target = 0;
    cheat_used = true;
    return true;
}

uint16_t cheats_surface(uint16_t flags) {
    return flags & 0x00C0 ? flags & 0x0003 : flags;
}
