#ifndef GAME_BATTLE_RULES_H
#define GAME_BATTLE_RULES_H

#include "game/battle.h"
#include "game/difficulty.h"
#include "game/game_state.h"
#include "game/inventory.h"
#include "game/variant.h"
#include "data/text_refs.h"

/* Native Redux battle rules. EarthBound always keeps the original ones. */
static inline uint16_t random_food_stat_count(void) {
    return game_variant == GAME_REDUX ? 5 : 4;
}

/* offense_defense_psi_buff.ccs: one step is 1/8 instead of 1/16, and the limits are
 * wider: offense 75% to 212.5% of the base, defense 62.5% to 175%. */
static inline uint16_t stat_step(uint16_t stat) {
    uint16_t step = (uint16_t)(stat >> (game_variant == GAME_REDUX ? 3 : 4));
    return step ? step : 1;
}

static inline uint16_t offense_ceiling(uint8_t base) {
    return (uint16_t)(game_variant == GAME_REDUX ? base * 17 >> 3 : base * 5 >> 2);
}

static inline uint16_t defense_ceiling(uint8_t base) {
    return (uint16_t)(game_variant == GAME_REDUX ? base * 7 >> 2 : base * 5 >> 2);
}

static inline uint16_t defense_floor(uint8_t base) {
    return (uint16_t)(game_variant == GAME_REDUX ? (base * 5 >> 1) >> 2 : base * 3 >> 2);
}

static inline uint32_t cure_poison_message(Battler *target) {
    uint8_t *status = &target->afflictions[STATUS_GROUP_PERSISTENT_EASYHEAL];
    if (*status != STATUS_0_POISONED)
        return game_variant == GAME_REDUX ? MSG_BTL4_RESULT_HEAL_NO_EFFECT : 0;
    *status = 0;
    return MSG_BTL5_CURED_POISONED;
}

/* Only the lethal damage check uses this choice. Critical hits always use attacker Guts. */
static inline uint16_t survival_guts(const Battler *attacker, const Battler *target) {
    return game_variant == GAME_REDUX ? target->guts : attacker->guts;
}

/* The enemy and NPC path uses the configured rate. Players have separate weapon rules. */
static inline uint16_t enemy_miss_threshold(const Battler *attacker, uint16_t base) {
    if (game_variant == GAME_REDUX && attacker->afflictions[STATUS_GROUP_TEMPORARY] == STATUS_2_CRYING)
        return base + 8;
    return base;
}

/* EarthBound's stats wrap to 0 past 255, which a first time through never gets to. */
static inline bool stats_stop_at_limit(void) {
    return game_variant == GAME_REDUX || new_game_plus();
}

/* stats_limit_fix.ccs: these sums stop at 255 instead of wrapping to 0. */
static inline uint8_t add_stat(uint8_t value, uint8_t amount) {
    unsigned total = value + amount;
    return stats_stop_at_limit() && total > 255 ? 255 : (uint8_t)total;
}

/* equip_anything_fix.ccs: losing an item earlier in the turn (a teddy bear)
 * moves the rest up a slot, so check that the slot still holds the chosen item. */
static inline uint16_t battle_equip_slot(const uint8_t *items, uint16_t slot, uint8_t item) {
    if (game_variant == GAME_REDUX && slot >= 2 && items[slot - 1] != item && items[slot - 2] == item)
        return slot - 1;
    return slot;
}

static inline bool brain_stone_blocks_distraction(const Battler *target) {
    return game_variant == GAME_REDUX && !target->ally_or_enemy && !target->npc_id &&
           find_item_in_inventory(target->row + 1, ITEM_BRAIN_STONE);
}

#endif
