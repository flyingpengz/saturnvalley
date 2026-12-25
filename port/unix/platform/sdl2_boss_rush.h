#ifndef SDL2_BOSS_RUSH_H
#define SDL2_BOSS_RUSH_H

/* Boss rush (game/boss_rush.h) as the main menu starts it. Like a randomizer
 * adventure it restarts the program, with a route such as "rush-redux-survival-3" in
 * SATURNVALLEY_ACTIVE where the game's name goes. Nothing is saved during one, so
 * the player's saves can't change. The best times and medals of both games are
 * in boss-rush.txt in the folder they share. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "game/boss_rush.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BOSS_RUSH_ROUTE_SIZE 40

typedef struct {
    bool redux;
    int course, rules; /* as in game/boss_rush.h; course 0 is no rush */
} BossRushRun;

typedef struct {
    BossRushRecord course[BOSS_RUSH_RULES][BOSS_RUSH_COURSES];
    BossRushRecord one[BOSS_RUSH_BOSSES];
} BossRushRecords;

void boss_rush_route(const BossRushRun *run, char out[BOSS_RUSH_ROUTE_SIZE]);
bool boss_rush_parse(const char *route, BossRushRun *run);
/* The end of a route, as --boss-rush takes it: "3", "survival-3" or "one-17" */
bool boss_rush_parse_code(const char *code, BossRushRun *run);
/* Play it. After profile_init(). */
void boss_rush_begin(const BossRushRun *run);
void boss_rush_read_records(bool redux, BossRushRecords *out);

#ifdef __cplusplus
}
#endif

#endif
