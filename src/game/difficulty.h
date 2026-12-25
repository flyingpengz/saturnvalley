/*
 * Hard mode and New Game Plus.
 *
 * Both change enemies through one copy of the enemy table: enemy_config_table
 * (battle.h) points at it, so battles, wild enemies running away and instant
 * wins all agree. The pack's own table never changes.
 *
 * Hard mode is a setting (F1 > Enhancements) and applies from the next battle.
 *
 * New Game Plus starts the story again in an empty save slot with the levels,
 * the items or both from a finished one. What it needs to know is kept in the
 * save itself, in the experience of the unused sixth character, which is 0 in
 * every other save. So saving, copying, save states and rewind carry it along.
 */
#ifndef GAME_DIFFICULTY_H
#define GAME_DIFFICULTY_H

#include <stdbool.h>
#include <stdint.h>

#include "game/battle.h"

extern bool hard_mode;

enum { PLUS_LEVELS = 1, PLUS_ITEMS = 2 };

/* Which time through this is for the loaded game: 0 the first, 1 New Game Plus... */
int new_game_plus(void);
/* The loaded game's story is over, so New Game Plus can start from it. */
bool story_finished(void);

/* The credits roll: remember it, also in the save being played. */
void story_finish(void);

/* Everything New Game Plus takes from the loaded game. */
typedef struct PlusParty PlusParty;
const PlusParty *plus_pack(unsigned kept);
/* Into a new game: names and settings first, the rest once its party is set up. */
void plus_names(const PlusParty *from);
void plus_unpack(const PlusParty *from);

/* Bring enemy_config_table up to date. Once a frame, and when a game starts. */
void difficulty_update(void);

/* One enemy as it would fight now. `ally`: it fights for the party. */
EnemyData difficulty_enemy(const EnemyData *original, bool ally, bool hard, uint32_t plus);

#endif
