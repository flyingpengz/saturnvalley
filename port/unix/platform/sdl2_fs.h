/*
 * Small filesystem helpers shared by the desktop port's debug/playtest code.
 *
 * MinGW and MSVC declare a one-argument mkdir() (no mode), so the POSIX
 * two-argument call does not compile on Windows.
 */
#ifndef SDL2_FS_H
#define SDL2_FS_H

#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

/* Create `path` if it does not exist; errors (including EEXIST) are ignored,
 * as callers only need the directory to be there for a following fopen(). */
static inline void make_dir(const char *path) {
#ifdef _WIN32
    (void)_mkdir(path);
#else
    (void)mkdir(path, 0755);
#endif
}

#endif /* SDL2_FS_H */
