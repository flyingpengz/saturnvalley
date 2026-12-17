#ifndef GAME_BATTLE_RULES_H
#define GAME_BATTLE_RULES_H

#include "game/battle.h"
#include "game/game_state.h"
#include "game/inventory.h"
#include "game/qol.h"

/* Only the lethal damage check uses this choice. Critical hits always use attacker Guts. */
static inline uint16_t survival_guts(const Battler *attacker, const Battler *target) {
    return qol_defender_guts ? target->guts : attacker->guts;
}

/* The enemy and NPC path uses the configured rate. Players have separate weapon rules. */
static inline uint16_t enemy_miss_threshold(const Battler *attacker, uint16_t base) {
    if (qol_enemy_crying && attacker->afflictions[STATUS_GROUP_TEMPORARY] == STATUS_2_CRYING)
        return base + 8;
    return base;
}

static inline bool brain_stone_blocks_distraction(const Battler *target) {
    return qol_brain_stone && !target->ally_or_enemy && !target->npc_id &&
           find_item_in_inventory(target->row + 1, ITEM_BRAIN_STONE);
}

#endif
