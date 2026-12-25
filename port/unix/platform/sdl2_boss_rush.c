#include "sdl2_boss_rush.h"
#include "sdl2_backups.h"
#include "sdl2_menu.h"
#include "sdl2_profile.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RECORDS_FILE "boss-rush.txt"
#define RECORDS_SIZE 32768 /* all of them take about 20 KB */

static const char *const games[2] = {"earthbound", "redux"};
/* The last one is a boss of its own, by number */
static const char *const kinds[BOSS_RUSH_RULES + 1] = {"normal", "survival", "hard", "shuffled", "one"};

static bool known(int kind, int number) {
    return number >= 1 && number <= (kind == BOSS_RUSH_RULES ? BOSS_RUSH_BOSSES : BOSS_RUSH_COURSES);
}

/* kind and number as a route and the file have them */
static int kind_of(const BossRushRun *run) { return run->course > BOSS_RUSH_COURSES ? BOSS_RUSH_RULES : run->rules; }

static int number_of(const BossRushRun *run) {
    return run->course > BOSS_RUSH_COURSES ? run->course - BOSS_RUSH_COURSES : run->course;
}

void boss_rush_route(const BossRushRun *run, char out[BOSS_RUSH_ROUTE_SIZE]) {
    SDL_snprintf(out, BOSS_RUSH_ROUTE_SIZE, "rush-%s-%s-%d", games[run->redux], kinds[kind_of(run)], number_of(run));
}

bool boss_rush_parse_code(const char *code, BossRushRun *run) {
    int kind = BOSS_RUSH_NORMAL;
    for (int i = 0; i <= BOSS_RUSH_RULES; i++) {
        const size_t length = strlen(kinds[i]);
        if (!strncmp(code, kinds[i], length) && code[length] == '-') {
            kind = i;
            code += length + 1;
            break;
        }
    }
    char *end;
    const long number = strtol(code, &end, 10);
    if (*code < '0' || *code > '9' || *end || number > BOSS_RUSH_ALL_COURSES || !known(kind, (int)number))
        return false;
    run->rules = kind == BOSS_RUSH_RULES ? BOSS_RUSH_NORMAL : kind;
    run->course = (int)number + (kind == BOSS_RUSH_RULES ? BOSS_RUSH_COURSES : 0);
    return true;
}

bool boss_rush_parse(const char *route, BossRushRun *run) {
    for (int game = 0; route && game < 2; game++) {
        char start[24];
        const int length = snprintf(start, sizeof(start), "rush-%s-", games[game]);
        if (!strncmp(route, start, (size_t)length) && boss_rush_parse_code(route + length, run)) {
            run->redux = game;
            return true;
        }
    }
    return false;
}

static BossRushRecord *record_of(BossRushRecords *records, int kind, int number) {
    return kind == BOSS_RUSH_RULES ? &records->one[number - 1] : &records->course[kind][number - 1];
}

/* A line each: game, kind, number, frames, medal, then boss:frames for the fights of the
 * fastest run */
static void read_records(BossRushRecords records[2]) {
    memset(records, 0, 2 * sizeof(*records));
    SDL_RWops *f = profile_shared_file(RECORDS_FILE, "rb");
    if (!f)
        return;
    char *text = malloc(RECORDS_SIZE);
    if (text)
        text[SDL_RWread(f, text, 1, RECORDS_SIZE - 1)] = '\0';
    SDL_RWclose(f);
    for (char *line = text; line && *line;) {
        char *next = strchr(line, '\n');
        if (next)
            *next++ = '\0';
        char game[16], kind[16];
        int number, medal, at = 0;
        unsigned frames;
        if (sscanf(line, "%15s %15s %d %u %d%n", game, kind, &number, &frames, &medal, &at) == 5 && medal >= MEDAL_NONE &&
            medal <= MEDAL_GOLD)
            for (int i = 0; i < 2 * (BOSS_RUSH_RULES + 1); i++) {
                const int k = i / 2;
                if (strcmp(game, games[i % 2]) || strcmp(kind, kinds[k]) || !known(k, number))
                    continue;
                BossRushRecord *record = record_of(&records[i % 2], k, number);
                record->frames = frames;
                record->medal = medal;
                unsigned boss, took;
                for (int used; sscanf(line + at, " %u:%u%n", &boss, &took, &used) == 2; at += used)
                    if (boss < BOSS_RUSH_BOSSES)
                        record->each[boss] = took;
            }
        line = next;
    }
    free(text);
}

void boss_rush_read_records(bool redux, BossRushRecords *out) {
    static BossRushRecords records[2];
    read_records(records);
    *out = records[redux];
}

static BossRushRun now;

static void keep_record(void) {
    static BossRushRecords records[2];
    char path[1024];
    size_t n = 0;
    read_records(records); /* again: the other game may have run since */
    *record_of(&records[now.redux], kind_of(&now), number_of(&now)) = boss_rush_record;
    char *text = malloc(RECORDS_SIZE);
    for (int game = 0; text && game < 2; game++)
        for (int kind = 0; kind <= BOSS_RUSH_RULES; kind++)
            for (int number = 1; known(kind, number); number++) {
                const BossRushRecord *record = record_of(&records[game], kind, number);
                if (!record->frames)
                    continue;
                n += (size_t)snprintf(text + n, RECORDS_SIZE - n, "%s %s %d %u %d", games[game], kinds[kind], number,
                                      (unsigned)record->frames, record->medal);
                for (int boss = 0; boss < BOSS_RUSH_BOSSES; boss++)
                    if (record->each[boss])
                        n += (size_t)snprintf(text + n, RECORDS_SIZE - n, " %d:%u", boss, (unsigned)record->each[boss]);
                n += (size_t)snprintf(text + n, RECORDS_SIZE - n, "\n");
            }
    if (!text || !profile_shared_path(RECORDS_FILE, path, sizeof(path)) || !save_replace_file(path, text, n))
        fprintf(stderr, "Could not keep the boss rush record\n");
    free(text);
}

void boss_rush_begin(const BossRushRun *run) {
    static BossRushRecords records;
    now = *run;
    now.redux = profile.variant == GAME_REDUX;
    boss_rush_active = run->course;
    boss_rush_rules = run->rules;
    boss_rush_seed = SDL_GetPerformanceCounter() ^ (uint64_t)SDL_GetTicks64() << 32;
    boss_rush_read_records(now.redux, &records);
    boss_rush_record = *record_of(&records, kind_of(run), number_of(run));
    boss_rush_finished = keep_record;
    boss_rush_leave = menu_leave_game;
    save_lock(); /* the game has nothing to save, and must not */
}
