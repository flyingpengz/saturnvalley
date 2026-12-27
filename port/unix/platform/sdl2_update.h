#ifndef SDL2_UPDATE_H
#define SDL2_UPDATE_H

/* Tells players about a new release (port/unix/platform/sdl2_update.c).
 *
 * A release asks GitHub for the latest version at most once a day, in the
 * background. It sends nothing about the player, downloads nothing else and
 * stays quiet when it gets no answer. Builds from the source and Android don't
 * ask, and neither does a game that RecompLauncher keeps up to date. */

#include <stdbool.h>

/* Load the shared state and ask if it is time to */
void update_start(void);
/* RecompLauncher started the game, and installs its updates */
bool update_managed(void);
/* This copy can check at all */
bool update_supported(void);
bool update_checks(void);
void update_set_checks(bool on);
/* The newer version, such as "0.7.0", or NULL */
const char *update_available(void);
/* Open its page in the browser */
void update_open_page(void);

/* Is `text`, a version such as "v0.10.2", newer than `than`? False unless both are versions. */
bool update_is_newer(const char *text, const char *than);

#endif
