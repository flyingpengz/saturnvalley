/* gcc -Isrc -Isrc/include -Isrc/data/runtime tests/battle_rules.c src/game/qol.c src/game/variant.c -o .git/battle_rules.exe */
#include "game/battle_rules.h"
#include <assert.h>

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

    game_variant = GAME_EARTHBOUND;
    assert(!qol_defender_guts && !qol_enemy_crying && !qol_brain_stone);
    qol_defender_guts = true;
    assert(survival_guts(&attacker, &target) == 90);
    assert(survival_guts(&target, &attacker) == 12);
    qol_enemy_crying = true;
    assert(enemy_miss_threshold(&attacker, 0) == 8);
    assert(enemy_miss_threshold(&attacker, 3) == 11);
    attacker.afflictions[STATUS_GROUP_TEMPORARY] = 0;
    assert(enemy_miss_threshold(&attacker, 3) == 3);

    qol_brain_stone = true;
    assert(random_food_stat_count() == 4);
    assert(cure_poison_message(&target) == 0);
    assert(brain_stone_blocks_distraction(&target));
    target.ally_or_enemy = 1;
    assert(!brain_stone_blocks_distraction(&target));
    target.ally_or_enemy = 0;
    target.npc_id = 1;
    assert(!brain_stone_blocks_distraction(&target));
    target.npc_id = 0;
    target.row = 0;
    assert(!brain_stone_blocks_distraction(&target));
    return 0;
}
