#include "sdl2_boss_rush.h"
#include "sdl2_backups.h"
#include "sdl2_menu.h"
#include "sdl2_profile.h"
#include "game/boss_rush.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>

#define TIMES_FILE "boss-rush.txt"

static const char *const games[2] = {"earthbound", "redux"};
typedef uint32_t Times[2][BOSS_RUSH_COURSES];

void boss_rush_route(bool redux, int course, char out[BOSS_RUSH_ROUTE_SIZE]) {
    SDL_snprintf(out, BOSS_RUSH_ROUTE_SIZE, "rush-%s-%d", games[redux], course);
}

int boss_rush_parse(const char *route, bool *redux) {
    char known[BOSS_RUSH_ROUTE_SIZE];
    for (int game = 0; route && game < 2; game++)
        for (int course = 1; course <= BOSS_RUSH_COURSES; course++) {
            boss_rush_route(game, course, known);
            if (!strcmp(route, known)) {
                *redux = game;
                return course;
            }
        }
    return 0;
}

/* One "game course frames" line for each time */
static void read_times(Times times) {
    char text[1024];
    memset(times, 0, sizeof(Times));
    SDL_RWops *f = profile_shared_file(TIMES_FILE, "rb");
    if (!f)
        return;
    text[SDL_RWread(f, text, 1, sizeof(text) - 1)] = '\0';
    SDL_RWclose(f);
    for (char *line = strtok(text, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        char name[16];
        int course;
        unsigned frames;
        if (sscanf(line, "%15s %d %u", name, &course, &frames) != 3 || course < 1 || course > BOSS_RUSH_COURSES)
            continue;
        for (int game = 0; game < 2; game++)
            if (!strcmp(name, games[game]))
                times[game][course - 1] = frames;
    }
}

uint32_t boss_rush_best_time(bool redux, int course) {
    Times times;
    read_times(times);
    return times[redux][course - 1];
}

static void keep_time(uint32_t frames) {
    Times times;
    char path[1024], text[1024];
    int n = 0;
    read_times(times); /* again: the other game may have run since */
    times[profile.variant == GAME_REDUX][boss_rush_active - 1] = frames;
    for (int game = 0; game < 2; game++)
        for (int i = 0; i < BOSS_RUSH_COURSES; i++)
            if (times[game][i])
                n += snprintf(text + n, sizeof(text) - (size_t)n, "%s %d %u\n", games[game], i + 1,
                              (unsigned)times[game][i]);
    if (!profile_shared_path(TIMES_FILE, path, sizeof(path)) || !save_replace_file(path, text, (size_t)n))
        fprintf(stderr, "Could not keep the boss rush time\n");
}

void boss_rush_begin(int course) {
    boss_rush_active = course;
    boss_rush_best = boss_rush_best_time(profile.variant == GAME_REDUX, course);
    boss_rush_finished = keep_time;
    boss_rush_leave = menu_leave_game;
    save_lock(); /* the game has nothing to save, and must not */
}
