#ifndef SDL2_BOSS_RUSH_H
#define SDL2_BOSS_RUSH_H

/* Boss rush (game/boss_rush.h) as the main menu starts it. Like a randomizer
 * adventure it restarts the program, with a route such as "rush-redux-3" in
 * SATURNVALLEY_ACTIVE where the game's name goes. Nothing is saved during one, so
 * the player's saves can't change. The best times of both games are in
 * boss-rush.txt in the folder they share. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BOSS_RUSH_ROUTE_SIZE 32

void boss_rush_route(bool redux, int course, char out[BOSS_RUSH_ROUTE_SIZE]);
/* The course of a route, or 0 */
int boss_rush_parse(const char *route, bool *redux);
/* Play this course. After profile_init(). */
void boss_rush_begin(int course);
/* The best time in frames, or 0 */
uint32_t boss_rush_best_time(bool redux, int course);

#ifdef __cplusplus
}
#endif

#endif
