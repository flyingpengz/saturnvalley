/* gcc -Isrc -Isrc/include -Isrc/data/runtime tests/battle_rules.c src/game/qol.c -o .git/battle_rules.exe */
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

    qol_defender_guts = true;
    assert(survival_guts(&attacker, &target) == 90);
    assert(survival_guts(&target, &attacker) == 12);
    qol_enemy_crying = true;
    assert(enemy_miss_threshold(&attacker, 0) == 8);
    assert(enemy_miss_threshold(&attacker, 3) == 11);
    attacker.afflictions[STATUS_GROUP_TEMPORARY] = 0;
    assert(enemy_miss_threshold(&attacker, 3) == 3);

    qol_brain_stone = true;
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
