#ifndef SDL2_RANDOMIZER_H
#define SDL2_RANDOMIZER_H

/* Randomizer adventures (game/randomizer.h). An adventure is a code. Its saves
 * and quick saves live in random/CODE in that game's settings folder, away from
 * the normal ones, while settings and mods stay shared.
 *
 * The game's tables are read once at startup, so starting an adventure restarts
 * the program with the code in SATURNVALLEY_ACTIVE, where the game's name goes. */

#include <stdbool.h>
#include <stdio.h>
#include "game/ancient_cave.h"
#include "game/randomizer.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Point the profile's saves at the adventure. After profile_init(), which must
 * have set up the game the code is for. */
bool randomizer_begin(const char *code);
/* Shuffle the loaded pack. After the mods, so they can be part of it. */
bool randomizer_apply(void);
/* randomizer_apply() writes what it changed to spoilers.txt, beside the save */
void randomizer_spoilers(FILE *f, const RandomizerOptions *options, const RandomizerTables *before,
                         const RandomizerTables *after, const CavePlan *plan);
void randomizer_open_spoilers(void);
/* The adventure being played, or NULL. Its code too. */
const RandomizerOptions *randomizer_active(void);
const char *randomizer_active_code(void);

/* A code nobody has used here yet, for these options */
void randomizer_new_code(RandomizerOptions options, char out[RANDOMIZER_CODE_SIZE]);
/* Codes of the adventures on this computer, the last played first */
int randomizer_list(char (*codes)[RANDOMIZER_CODE_SIZE], int max);

#ifdef __cplusplus
}
#endif

#endif
