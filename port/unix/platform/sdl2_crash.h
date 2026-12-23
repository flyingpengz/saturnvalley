#ifndef SDL2_CRASH_H
#define SDL2_CRASH_H

/* Crash log (port/unix/platform/sdl2_crash.c): when the game crashes, it adds
 * what happened and where to crash-log.txt in the settings folder. Nothing is
 * sent anywhere. Call once, after profile_init(). Android keeps its own. */
void crash_log_init(void);

/* QA builds: crash on purpose ("abort", "loop" for a stack overflow, else a
 * bad pointer) */
void crash_log_test(const char *how);

#endif
