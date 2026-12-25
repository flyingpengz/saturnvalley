/* gcc -Isrc -Isrc/include -Isrc/data/runtime tests/battle_rules.c src/game/variant.c -o .git/battle_rules.exe */
#include "game/battle_rules.h"
#include <assert.h>

static int round_played;
int new_game_plus(void) { return round_played; }

/* Only the second party member carries the stone. */
uint16_t find_item_in_inventory(uint16_t character, uint16_t item) {
    assert(item == ITEM_BRAIN_STONE);
    return character == 2 ? character : 0;
}

int main(void) {
    Battler attacker = {0}, target = {0};
    attacker.guts = 12;
    target.guts = 90;
    target.row = 1;
    attacker.afflictions[STATUS_GROUP_TEMPORARY] = STATUS_2_CRYING;
    assert(survival_guts(&attacker, &target) == 12);
    assert(enemy_miss_threshold(&attacker, 0) == 0);
    assert(!brain_stone_blocks_distraction(&target));

    assert(game_variant == GAME_EARTHBOUND);
    assert(random_food_stat_count() == 4);
    assert(cure_poison_message(&target) == 0);
    uint8_t *status = &target.afflictions[STATUS_GROUP_PERSISTENT_EASYHEAL];
    *status = STATUS_0_POISONED;
    assert(cure_poison_message(&target) == MSG_BTL5_CURED_POISONED && !*status);

    game_variant = GAME_REDUX;
    assert(random_food_stat_count() == 5);
    assert(survival_guts(&attacker, &target) == 90);
    assert(enemy_miss_threshold(&attacker, 0) == 8);
    assert(brain_stone_blocks_distraction(&target));
    assert(cure_poison_message(&target) == MSG_BTL4_RESULT_HEAL_NO_EFFECT);
    *status = STATUS_0_COLD;
    assert(cure_poison_message(&target) == MSG_BTL4_RESULT_HEAL_NO_EFFECT);
    assert(*status == STATUS_0_COLD);
    *status = STATUS_0_POISONED;
    assert(cure_poison_message(&target) == MSG_BTL5_CURED_POISONED && !*status);

    /* Stats stop at 255, and a chosen item that moved up a slot is found again. */
    const uint8_t items[] = {5, 9, 7, 0};
    assert(add_stat(250, 10) == 255 && add_stat(250, 5) == 255 && add_stat(1, 2) == 3);
    assert(battle_equip_slot(items, 2, 9) == 2);
    assert(battle_equip_slot(items, 3, 9) == 2);
    assert(battle_equip_slot(items, 1, 9) == 1);
    assert(battle_equip_slot(items, 3, 8) == 3);

    /* offense_defense_psi_buff.ccs */
    assert(stat_step(84) == 10 && stat_step(7) == 1);
    assert(offense_ceiling(40) == 85 && defense_ceiling(40) == 70 && defense_floor(40) == 25);

    /* EarthBound always keeps the original rules. */
    game_variant = GAME_EARTHBOUND;
    assert(add_stat(250, 10) == 4);
    round_played = 1;
    assert(add_stat(250, 10) == 255);
    round_played = 0;
    assert(stat_step(84) == 5 && stat_step(7) == 1);
    assert(offense_ceiling(40) == 50 && defense_ceiling(40) == 50 && defense_floor(40) == 30);
    assert(battle_equip_slot(items, 3, 9) == 3);
    assert(survival_guts(&attacker, &target) == 12);
    assert(enemy_miss_threshold(&attacker, 3) == 3);
    assert(!brain_stone_blocks_distraction(&target));
    return 0;
}
