#ifndef GAME_QOL_H
#define GAME_QOL_H

#include <stdbool.h>

/* Quality-of-life options (port extras that change how the game plays).
 * Every one is off by default and the original game is what you get without
 * it. The desktop port sets these from its settings registry
 * (port/unix/platform/sdl2_settings.c); the game reads them where needed. */

/* Run button: the bound Run key or pad button is held this frame and the
 * option is on. Doubles the normal walking step, or see below. */
extern bool qol_run_held;

/* How fast running is, in percent of walking, for the run button and Redux's
 * own run. 0 is each one's own speed: 200 and 150. */
extern int qol_run_speed;

/* Faster text: print dialogue text at once instead of letter by letter. */
extern bool qol_faster_text;

/* A talks or checks nearby targets. Otherwise it opens the menu. Y always
 * opens the menu, X in Redux, where Y runs. */
extern bool qol_context_action;

/* Skip Dad's two-hour break reminder. Story calls and calls you make still work. */
extern bool qol_skip_reminder_calls;

/* A press while text types out prints the rest of the page at once. */
extern bool qol_finish_text;

/* Redux's own run: held on Y as in Redux, or switched on and off by each press.
 * Switched on, the party runs while the d-pad is held, so nobody stands around
 * in a running pose. */
typedef enum { REDUX_RUN_HOLD, REDUX_RUN_OFF, REDUX_RUN_ON } ReduxRun;
extern ReduxRun qol_redux_run;

/* Redux's Y button run uses no stamina. */
extern bool qol_endless_run;

/* Fast-forward: how many times normal speed, and whether it lasts only while
 * its button is held instead of being switched by each press. */
extern int qol_fast_forward_speed;
extern bool qol_fast_forward_hold;

/* Ness never gets homesick, and stops being homesick. */
extern bool qol_no_homesickness;
/* Once per frame */
void qol_frame(void);

/* Fades between rooms take half as long. */
extern bool qol_faster_doors;

/* Redux: cutscenes without black bars, and EarthBound's title screen. */
extern bool qol_hide_bars;
extern bool qol_original_title;

#endif
