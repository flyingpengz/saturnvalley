#include "sdl2_randomizer.h"
#include "sdl2_backups.h"
#include "sdl2_fs.h"
#include "sdl2_profile.h"
#include "data/asset_pack.h"
#include "data/assets.h"
#include "platform/platform.h"
#include <SDL.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static RandomizerOptions active;
static char active_code[RANDOMIZER_CODE_SIZE];
static char spoilers[1024];

const RandomizerOptions *randomizer_active(void) { return active_code[0] ? &active : NULL; }
const char *randomizer_active_code(void) { return active_code; }

bool randomizer_begin(const char *code) {
    if (!randomizer_parse(code, &active) || active.redux != (profile.variant == GAME_REDUX))
        return false;
    char folder[sizeof(profile.save)];
    int n = snprintf(folder, sizeof(folder), "%srandom", profile.dir);
    if (n < 0 || (size_t)n + 64 > sizeof(folder)) /* leave room for the names below and quick-save slots */
        return false;
    make_dir(folder);
    randomizer_code(&active, active_code);
    snprintf(folder + n, sizeof(folder) - (size_t)n, "/%s", active_code);
    make_dir(folder);
    struct stat info;
    if (stat(folder, &info) != 0 || !S_ISDIR(info.st_mode)) {
        active_code[0] = '\0';
        return false;
    }
    snprintf(profile.save, sizeof(profile.save), "%.900s/%s", folder, active.redux ? "redux.srm" : "earthbound.srm");
    snprintf(profile.states, sizeof(profile.states), "%.900s/savestate.bin", folder);
    snprintf(profile.snapshots, sizeof(profile.snapshots), "%.900s/snaps", folder);
    snprintf(spoilers, sizeof(spoilers), "%.900s/spoilers.txt", folder);
    return true;
}

bool randomizer_apply(void) {
#ifdef EB_RUNTIME_ASSETS
    enum { TABLES = sizeof(RandomizerTables) / sizeof(RandomizerTable) };
    /* In the order of RandomizerTables */
    static const struct { int id; bool changes; } sources[] = {
        {ASSET_DATA_ITEM_CONFIGURATION_TABLE_BIN, true},
        {ASSET_DATA_NPC_CONFIG_TABLE_BIN, true},
        {ASSET_DATA_STORE_TABLE_BIN, true},
        {ASSET_DATA_ENEMY_CONFIGURATION_TABLE_BIN, true},
        {ASSET_DATA_BTL_ENTRY_PTR_TABLE_BIN, true},
        {ASSET_DATA_ENEMY_BATTLE_GROUPS_TABLE_BIN, false},
        {ASSET_DATA_ENEMY_PLACEMENT_GROUPS_PTR_TABLE_BIN, false},
        {ASSET_DATA_ENEMY_PLACEMENT_GROUPS_BIN, true},
        {ASSET_OVERWORLD_SPRITES_SPRITE_GROUPING_PTR_TABLE_BIN, true},
        {ASSET_OVERWORLD_SPRITES_SPRITE_GROUPING_DATA_BIN, true},
        {ASSET_DATA_INITIAL_STATS_BIN, true},
        {ASSET_DATA_STATS_GROWTH_VARS_BIN, true},
        {ASSET_DATA_PSI_ABILITY_TABLE_BIN, true},
        {ASSET_DATA_BTL_ENTRY_BG_TABLE_BIN, true},
        {ASSET_DATA_OVERWORLD_EVENT_MUSIC_TABLE_BIN, true},
    };
    _Static_assert(SDL_arraysize(sources) == TABLES, "one source for each table");
    typedef union {
        RandomizerTables named;
        RandomizerTable all[TABLES];
    } Tables;
    Tables before, t;
    bool ok = true;
    for (int i = 0; i < TABLES; i++) {
        const size_t size = ASSET_SIZE(sources[i].id);
        before.all[i] = t.all[i] = (RandomizerTable){(uint8_t *)ASSET_DATA(sources[i].id), size};
        if (!sources[i].changes)
            continue;
        t.all[i].data = malloc(size + RANDOMIZER_SPRITE_ROOM);
        if (t.all[i].data)
            memcpy(t.all[i].data, before.all[i].data, size);
        else
            ok = false;
    }
    ok = ok && randomizer_shuffle(&active, &t.named);
    FILE *f = ok ? fopen(spoilers, "w") : NULL;
    if (f) {
        randomizer_spoilers(f, &active, &before.named, &t.named);
        fclose(f);
    }
    for (int i = 0; i < TABLES; i++)
        if (sources[i].changes && (!ok || !asset_pack_override(sources[i].id, t.all[i].data, t.all[i].size)))
            free(t.all[i].data);
    return ok;
#else
    return false;
#endif
}

void randomizer_open_spoilers(void) { open_folder(spoilers); }

/* The folder of one game's adventures, or of one of them */
static bool adventure_path(char *out, size_t size, GameVariant variant, const char *code) {
    GameProfile p;
    if (!profile_locate(&p, variant))
        return false;
    int n = snprintf(out, size, "%srandom/%s", p.dir, code);
    return n > 0 && (size_t)n < size;
}

void randomizer_new_code(RandomizerOptions options, char out[RANDOMIZER_CODE_SIZE]) {
    static uint32_t last;
    char path[1200];
    struct stat info;
    do {
        const Uint64 clock = SDL_GetPerformanceCounter() ^ (Uint64)time(NULL) * 2654435761u;
        last = last * 69069u + (uint32_t)(clock ^ clock >> 28) + 1;
        options.seed = last % RANDOMIZER_SEEDS;
        randomizer_code(&options, out);
    } while (adventure_path(path, sizeof(path), options.redux ? GAME_REDUX : GAME_EARTHBOUND, out) &&
             stat(path, &info) == 0);
}

typedef struct {
    char code[RANDOMIZER_CODE_SIZE];
    time_t when;
} Adventure;

static int last_played_first(const void *a, const void *b) {
    const Adventure *x = a, *y = b;
    return x->when != y->when ? (x->when < y->when) - (x->when > y->when) : strcmp(x->code, y->code);
}

int randomizer_list(char (*codes)[RANDOMIZER_CODE_SIZE], int max) {
    static const GameVariant games[] = {GAME_EARTHBOUND, GAME_REDUX};
    Adventure *found = NULL;
    size_t count = 0, room = 0;
    for (size_t g = 0; g < SDL_arraysize(games); g++) {
        char path[1200];
        DIR *d = adventure_path(path, sizeof(path), games[g], "") ? opendir(path) : NULL;
        const struct dirent *e;
        while (d && (e = readdir(d)) != NULL) {
            RandomizerOptions o;
            Adventure a;
            if (strlen(e->d_name) != RANDOMIZER_CODE_SIZE - 1 || !randomizer_parse(e->d_name, &o) ||
                o.redux != (games[g] == GAME_REDUX))
                continue;
            memcpy(a.code, e->d_name, sizeof(a.code));
            /* Only once there is a save to go back to */
            char file[RANDOMIZER_CODE_SIZE + 32];
            snprintf(file, sizeof(file), "%s/%s", a.code, o.redux ? "redux.srm" : "earthbound.srm");
            struct stat info;
            if (!adventure_path(path, sizeof(path), games[g], file) || stat(path, &info) != 0)
                continue;
            a.when = info.st_mtime;
            if (count == room) {
                Adventure *grown = realloc(found, (room = room * 2 + 16) * sizeof(*found));
                if (!grown)
                    break;
                found = grown;
            }
            found[count++] = a;
        }
        if (d)
            closedir(d);
    }
    if (count)
        qsort(found, count, sizeof(*found), last_played_first);
    int n = 0;
    for (; n < max && (size_t)n < count; n++)
        memcpy(codes[n], found[n].code, RANDOMIZER_CODE_SIZE);
    free(found);
    return n;
}
