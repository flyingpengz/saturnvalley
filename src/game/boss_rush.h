#ifndef GAME_BOSS_RUSH_H
#define GAME_BOSS_RUSH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Boss rush: the story's bosses one after another, each with a party of the level
 * and equipment a player has at that point. The program runs it instead of the
 * title screen and the story. Nothing of it is saved except the best time, which
 * the platform keeps.
 *
 * It runs in the root mode's boot phase (mode_step_overworld), so it needs no mode
 * of its own and old quick saves still fit. */

#define BOSS_RUSH_COURSES 5

typedef struct {
    const char *name;
    const char *about;
    int fights;
} BossRushCourse;

/* Course 1 to BOSS_RUSH_COURSES */
const BossRushCourse *boss_rush_course(int course);

/* The course this program run plays, 0 for a normal game */
extern int boss_rush_active;

/* Set by the platform. Times are in frames, 60 a second; 0 is no time yet. */
extern uint32_t boss_rush_best;
extern void (*boss_rush_finished)(uint32_t frames); /* a new best time */
extern void (*boss_rush_leave)(void);               /* back to the main menu */

/* "12:34.5" */
void boss_rush_time(uint32_t frames, char *out, size_t size);

#ifdef __cplusplus
}
#else
#include "core/mode_stack.h"
/* The root mode's step while a rush runs */
StepResult boss_rush_step(void);
#endif

#endif
