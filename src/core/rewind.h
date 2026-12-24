#ifndef CORE_REWIND_H
#define CORE_REWIND_H

#include <stdbool.h>
#include <stdint.h>

/* Rewind: hold a button to run the game backward.
 *
 * While you play, the root loop keeps a memory image of the game (the savestate
 * sections, core/state_dump.h) every REWIND_INTERVAL frames. Only the newest image
 * is kept whole. Each older one is stored as the bytes that differ from the image
 * after it, so going back a step is one small copy. The oldest steps make room for
 * new ones. Compiled in only with EB_REWIND (the desktop and Android port). */

#define REWIND_INTERVAL 2   /* frames between two kept moments */

/* Turn it on or off. Off frees the memory. */
void rewind_set_enabled(bool on);
bool rewind_enabled(void);

/* Forget every kept moment. */
void rewind_clear(void);

/* One frame ended at the root boundary: keep it when its turn comes. Clears the
 * history when the player is not in a game, or the picture changed size. */
void rewind_frame(void);

/* Go back up to `steps` kept moments and load the one reached. Returns the number
 * of steps taken; at 0 the game is untouched. Root boundary only. */
int rewind_back(int steps);

/* Rewinding stopped here: put the right music back. */
void rewind_finish(void);

/* Kept moments left to go back to, and the bytes they use. */
uint32_t rewind_steps_left(void);
uint32_t rewind_bytes_used(void);

#endif /* CORE_REWIND_H */
