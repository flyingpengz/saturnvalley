#include "sdl2_autosave.h"

#include "core/log.h"
#include "core/state_dump.h"
#include "game/boss_rush.h"
#include "game/cheats.h"
#include "game/game_state.h"
#include "game_main.h"
#include "sdl2_profile.h"
#include "sdl2_settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

/* sdl2_savestate.c */
void platform_savestate_set_path(const char *prefix);

/* Walking and riding move a few pixels a frame. Doors and teleports jump. */
#define JUMP 32
/* Running in and out of a house does not write a file each time. */
#define APART (30 * 60) /* frames */

static uint32_t made;

bool autosave_prefix(char *out, size_t size) {
    const int n = snprintf(out, size, "%s.auto", profile.states);
    return n > 0 && (size_t)n < size;
}

time_t autosave_time(void) {
    char prefix[1024], path[1030];
    time_t newest = 0;
    if (!autosave_prefix(prefix, sizeof(prefix)))
        return 0;
    for (int bank = 0; bank < 2; bank++) {
        struct stat info;
        snprintf(path, sizeof(path), "%s.%d", prefix, bank);
        if (stat(path, &info) == 0 && info.st_mtime > newest)
            newest = info.st_mtime;
    }
    return newest;
}

uint32_t autosave_count(void) {
    return made;
}

void autosave_frame(void) {
    static bool playing, due;
    static int x, y, since = APART;
    static uint32_t captures;

    const uint32_t finished = host_capture_finished();
    const bool loaded = finished != captures && host_capture_last_was_load();
    captures = finished;
    if (since < APART)
        since++;
    /* Loading a file or a state is no trip: the autosave may be what the player
     * is looking for, so it stays until they go somewhere. */
    if (!settings_get(SETTING_AUTOSAVE) || boss_rush_active || !game_in_play()) {
        playing = due = false;
        return;
    }
    const int now_x = game_state.leader_x_coord, now_y = game_state.leader_y_coord;
    if (!playing || loaded)
        due = false;
    else if (abs(now_x - x) > JUMP || abs(now_y - y) > JUMP)
        due = true;
    playing = true;
    x = now_x;
    y = now_y;
    if (!due || since < APART || !cheats_can_give() || host_capture_status() == HOST_CAPTURE_PENDING)
        return;

    char prefix[1024];
    if (!autosave_prefix(prefix, sizeof(prefix)))
        return;
    due = false;
    since = 0;
    platform_savestate_set_path(prefix);
    if (state_dump_save_slots())
        made++;
    else
        LOG_WARN("autosave: could not write %s\n", prefix);
    platform_savestate_set_path(NULL);
}
