/*
 * Redux battle rules that need no assets: the MOTHER 3 guard roller
 * (upstream redux/m3_defend_roller.ccs). A battler that starts its turn
 * guarding rolls its HP meter at half speed until the round ends; EarthBound
 * and out-of-battle rolling keep the original speed.
 *
 * Usage: redux_battle_test. Exit status 0 when every check passes.
 */
#include "game/battle.h"
#include "game/battle_internal.h"
#include "game/game_state.h"
#include "game/variant.h"

#include <stdio.h>

static int failures;

static void expect(const char *what, int32_t got, int32_t want) {
    if (got != want) {
        printf("FAIL %s: speed %ld, expected %ld\n", what, (long)got, (long)want);
        failures++;
    }
}

int main(void) {
    CharStruct *ness = &party_characters[0];
    Battler *slot = &bt.battlers_table[0];
    const int32_t normal = 0x00030000;
    bt.hp_meter_speed = normal;
    bt.half_hppp_meter_speed = 0;
    bt.battle_mode_flag = 1;
    ness->unknown53 = 0;  /* battler slot 0 */
    slot->id = 1;         /* Ness's battler id, not its slot */
    slot->guarding = 1;

    game_variant = GAME_EARTHBOUND;
    redux_roller_turn_start(slot);
    expect("EarthBound keeps the original speed", redux_hp_meter_speed(ness), normal);

    game_variant = GAME_REDUX;
    redux_clear_roller_flags();
    expect("Redux before Ness's turn", redux_hp_meter_speed(ness), normal);
    redux_roller_turn_start(slot);
    expect("Redux after Ness starts his turn guarding", redux_hp_meter_speed(ness), normal >> 1);
    bt.half_hppp_meter_speed = 1;
    expect("guarding on top of the half-speed meter", redux_hp_meter_speed(ness), normal >> 2);
    bt.half_hppp_meter_speed = 0;
    bt.battle_mode_flag = 0;
    expect("Redux out of battle", redux_hp_meter_speed(ness), normal);
    bt.battle_mode_flag = 1;
    redux_clear_roller_flags();
    expect("Redux after the round ends", redux_hp_meter_speed(ness), normal);

    /* The snapshot is taken at turn start: guarding later in the round does
     * not slow the roller, and a turn started without guarding clears it. */
    slot->guarding = 0;
    redux_roller_turn_start(slot);
    slot->guarding = 1;
    expect("guard set after the turn started", redux_hp_meter_speed(ness), normal);

    /* Upstream indexes by battler::id, so an enemy whose id is 1 guarding
     * slows Ness's roller as well. */
    Battler enemy = {0};
    enemy.id = 1;
    enemy.guarding = 1;
    redux_roller_turn_start(&enemy);
    expect("enemy id 1 guarding (upstream indexing)", redux_hp_meter_speed(ness), normal >> 1);

    if (failures)
        return 1;
    printf("redux battle checks passed\n");
    return 0;
}
