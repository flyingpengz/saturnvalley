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
#define BOSS_RUSH_BOSSES 25
/* A course of its own for each single boss comes after the real ones */
#define BOSS_RUSH_ALL_COURSES (BOSS_RUSH_COURSES + BOSS_RUSH_BOSSES)

enum {
    BOSS_RUSH_NORMAL,
    BOSS_RUSH_SURVIVAL, /* no healing between fights, one set of items, and a loss ends it */
    BOSS_RUSH_HARD,     /* hard mode's enemies */
    BOSS_RUSH_SHUFFLED, /* a new order every time */
    BOSS_RUSH_RULES
};

enum { MEDAL_NONE, MEDAL_BRONZE, MEDAL_SILVER, MEDAL_GOLD };

typedef struct {
    const char *name;
    const char *about;
    int fights;
} BossRushCourse;

/* Course 1 to BOSS_RUSH_ALL_COURSES, or NULL */
const BossRushCourse *boss_rush_course(int course);
/* The enemy group of a boss, 0 to BOSS_RUSH_BOSSES - 1 in story order */
int boss_rush_group(int boss);
/* A gold medal takes this many frames at most, and no lost fight. Either of the two is
 * silver. 0: no medals here. */
uint32_t boss_rush_gold_time(int course, int rules);

/* The course this program run plays, 0 for a normal game, and its rules */
extern int boss_rush_active, boss_rush_rules;
extern uint64_t boss_rush_seed; /* for the shuffled order */

/* The best of a course with its rules. Times are in frames, 60 a second; 0 is no time yet. */
typedef struct {
    uint32_t frames;
    int medal;
    uint32_t each[BOSS_RUSH_BOSSES]; /* what each boss took in the fastest run */
} BossRushRecord;

/* Set by the platform */
extern BossRushRecord boss_rush_record;
extern void (*boss_rush_finished)(void); /* boss_rush_record is better now */
extern void (*boss_rush_leave)(void);    /* back to the main menu */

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
