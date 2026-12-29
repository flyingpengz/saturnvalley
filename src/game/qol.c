#include "game/qol.h"

#include "core/types.h"
#include "game/battle.h"
#include "game/cheats.h"
#include "game/game_state.h"

bool qol_run_held;
int qol_run_speed;
bool qol_faster_text;
bool qol_finish_text;
ReduxRun qol_redux_run;
bool qol_endless_run;
bool qol_faster_doors;
bool qol_hide_bars;
bool qol_original_title;
bool qol_skip_reminder_calls;
bool qol_context_action;
int qol_fast_forward_speed = EB_FAST_FORWARD_MULTIPLIER;
bool qol_fast_forward_hold;
bool qol_no_homesickness;

void qol_frame(void) {
    if (!qol_no_homesickness || !game_in_play())
        return;
    party_characters[0].afflictions[STATUS_GROUP_HOMESICKNESS] = 0;
    if (!bt.battle_mode_flag)
        return;
    for (int i = 0; i < TOTAL_PARTY_COUNT; i++) {
        Battler *b = &bt.battlers_table[i];
        if (b->consciousness && !b->ally_or_enemy && !b->npc_id)
            b->afflictions[STATUS_GROUP_HOMESICKNESS] = 0;
    }
}
