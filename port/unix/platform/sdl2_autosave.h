#ifndef SDL2_AUTOSAVE_H
#define SDL2_AUTOSAVE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

/* F1 > Saves > Autosave: a save state of its own, kept each time the party has
 * come through a door or travelled somewhere and can walk again. It never
 * touches the in-game save, the quick save or the four slots. Off by default. */

#ifdef __cplusplus
extern "C" {
#endif

/* Call at the root boundary, once per frame. */
void autosave_frame(void);
/* Prefix of its two files, for platform_savestate_set_path(). False: too long. */
bool autosave_prefix(char *out, size_t size);
/* When it was made, or 0 without one */
time_t autosave_time(void);
/* How many this run made, for the notice */
uint32_t autosave_count(void);

#ifdef __cplusplus
}
#endif

#endif
