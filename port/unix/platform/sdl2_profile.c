#include "sdl2_profile.h"
#include <SDL.h>
#ifdef EB_RUNTIME_ASSETS
#include "data/asset_pack.h"
#endif
#include <stdio.h>
#include <string.h>
#ifdef __ANDROID__
#include <sys/stat.h>
#endif

GameProfile profile;

bool profile_paths(GameProfile *out, GameVariant variant, const char *pref_dir) {
    if (!pref_dir || !*pref_dir || (variant != GAME_EARTHBOUND && variant != GAME_REDUX))
        return false;
    /* SDL supplies a trailing separator. Leave room for filenames, temp
     * suffixes and numbered state slots, never accept a truncated root. */
    size_t len = strlen(pref_dir);
    if (len > sizeof(out->dir) - 128 || !strchr("/\\", pref_dir[len-1]))
        return false;
    bool redux = variant == GAME_REDUX;
    *out = (GameProfile){.variant = variant};
    memcpy(out->dir, pref_dir, len + 1);
    snprintf(out->settings, sizeof(out->settings), "%ssettings.ini", pref_dir);
    snprintf(out->pack, sizeof(out->pack), "%sassets.svpack", pref_dir);
    snprintf(out->mods, sizeof(out->mods), "%smods", pref_dir);
    /* Existing EarthBound installs keep working-directory saves and states. */
    snprintf(out->save, sizeof(out->save), "%s%s", redux ? pref_dir : "",
             redux ? "redux.srm" : "earthbound.srm");
    snprintf(out->states, sizeof(out->states), "%ssavestate.bin", redux ? pref_dir : "");
    snprintf(out->snapshots, sizeof(out->snapshots), "%ssnaps", redux ? pref_dir : "");
    return true;
}

#ifdef SV_ISOLATED_TEST
#define PROFILE_ORG "SaturnValleyQA37fccf"
#else
#define PROFILE_ORG "SaturnValley"
#endif

bool profile_locate(GameProfile *result, GameVariant variant) {
    const char *app = variant == GAME_REDUX ? "MaternalBoundRedux" : "SaturnValley";
    char *dir = SDL_GetPrefPath(PROFILE_ORG, app);
#ifdef __ANDROID__
    /* Every pref path is the app's private folder there. EarthBound has used
     * it directly since 0.3.0, so Redux gets a folder inside it. */
    if (dir && variant == GAME_REDUX) {
        char *sub = NULL;
        if (SDL_asprintf(&sub, "%sredux/", dir) < 0) sub = NULL;
        SDL_free(dir);
        dir = sub;
        if (dir) mkdir(dir, 0700);
    }
#endif
    bool ok = profile_paths(result, variant, dir);
    SDL_free(dir);
    return ok;
}

/* A macOS app or an AppImage: one read-only file that a desktop starts from
 * any folder, so saves can't stay in the working directory. */
static bool packaged_app(void) {
    bool packaged = false;
#if defined(__APPLE__) || (defined(__linux__) && !defined(__ANDROID__))
    char *base = SDL_GetBasePath();
#ifdef __APPLE__
    packaged = base && strstr(base, ".app/Contents/");
#else
    /* A program started from another AppImage inherits these variables */
    const char *image = SDL_getenv("APPIMAGE"), *dir = SDL_getenv("APPDIR");
    size_t len = dir ? strlen(dir) : 0;
    packaged = base && image && *image && len && !strncmp(base, dir, len) && strchr("/", base[len]);
#endif
    SDL_free(base);
#endif
    return packaged;
}

bool profile_init(GameVariant variant) {
    if (!profile_locate(&profile, variant))
        return false;
    if (variant == GAME_EARTHBOUND && packaged_app()) {
        /* profile_paths() left room for these names */
        size_t len = strlen(profile.dir);
        const struct { char *path; const char *name; } files[] = {
            {profile.save, "earthbound.srm"}, {profile.states, "savestate.bin"}, {profile.snapshots, "snaps"},
        };
        for (size_t i = 0; i < SDL_arraysize(files); i++) {
            memcpy(files[i].path, profile.dir, len);
            strcpy(files[i].path + len, files[i].name);
        }
    }
    return true;
}

bool profile_redux_ready(void) {
#ifdef EB_RUNTIME_ASSETS
    GameProfile redux;
    return profile_locate(&redux, GAME_REDUX) && asset_pack_probe(redux.pack, GAME_REDUX) == ASSET_PACK_OK;
#else
    return false;
#endif
}

bool profile_redux_native(void) {
#ifdef EB_RUNTIME_ASSETS
    GameProfile redux;
    return profile_locate(&redux, GAME_REDUX) && asset_pack_is_native_redux(redux.pack);
#else
    return false;
#endif
}

/* Only the launch destination is shared. Never open the other game's INI. */
static SDL_RWops *choice_file(const char *mode) {
    char *dir = SDL_GetPrefPath(PROFILE_ORG, "Launcher");
    if (!dir) return NULL;
    char path[1024];
    int n = snprintf(path, sizeof(path), "%sstartup.game", dir);
    SDL_free(dir);
    return n > 0 && (size_t)n < sizeof(path) ? SDL_RWFromFile(path, mode) : NULL;
}

StartupChoice profile_choice(void) {
    SDL_RWops *file = choice_file("rb");
    if (!file) return START_LEGACY;
    Uint8 choice = SDL_ReadU8(file);
    SDL_RWclose(file);
    return choice >= START_ASK && choice <= START_REDUX ? (StartupChoice)choice : START_ASK;
}

void profile_remember(GameVariant game, bool remember) {
    StartupChoice choice = remember ? (game == GAME_REDUX ? START_REDUX : START_EARTHBOUND) : START_ASK;
    StartupChoice previous = profile_choice();
    if (previous == choice) return;
    SDL_RWops *file = choice_file("wb");
    bool ok = file && SDL_WriteU8(file, (Uint8)choice) == 1;
    if (file && SDL_RWclose(file) != 0) ok = false;
    if (!ok) SDL_Log("Could not save startup choice: %s", SDL_GetError());
}
