#ifndef SDL2_MODS_H
#define SDL2_MODS_H

#include <stdbool.h>

typedef struct {
    char *folder;
    char name[128], author[96], version[48], description[384];
    char conflict[256];
    int applied, skipped, conflicts;
    bool enabled;
} DesktopMod;

int mods_count(void);
const DesktopMod *mods_get(int index);
bool mods_bypassed(void);
bool mods_toggle(int index);
bool mods_move(int index, int direction);

#endif
