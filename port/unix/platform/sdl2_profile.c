#include "sdl2_profile.h"
#include <SDL.h>
#ifdef EB_RUNTIME_ASSETS
#include "data/asset_pack.h"
#endif
#include "sdl2_fs.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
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
    /* EarthBound's stay in the working directory, except in a release or with --data
     * (profile_init). */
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

static const char *data_dir;

void profile_set_data_dir(const char *dir) {
    data_dir = dir;
}

const char *profile_data_dir(void) {
    static char given[1024]; /* SDL_getenv() may reuse its memory */
    if (!data_dir) {
#ifdef _WIN32
        /* The wide one, because a folder can have any letters in its name */
        const wchar_t *env = _wgetenv(L"RECOMPLAUNCHER_DATA");
        if (env && !WideCharToMultiByte(CP_UTF8, 0, env, -1, given, sizeof(given), NULL, NULL))
            given[0] = '\0';
#else
        const char *env = SDL_getenv("RECOMPLAUNCHER_DATA");
        SDL_strlcpy(given, env ? env : "", sizeof(given));
#endif
        data_dir = given;
    }
    return *data_dir ? data_dir : NULL;
}

/* The folder for one part of the game's files, made if it isn't there, with a
 * separator at the end. Free it with SDL_free(). */
static char *pref_dir(const char *app) {
    const char *data = profile_data_dir();
#if defined(SV_ISOLATED_TEST) && defined(_WIN32)
    /* Tests give each run its own XDG_DATA_HOME, which SDL only reads on Linux */
    const char *xdg = SDL_getenv("XDG_DATA_HOME");
    static char qa_dir[1024];
    if (!data && xdg && *xdg) {
        make_dir(xdg);
        SDL_snprintf(qa_dir, sizeof(qa_dir), "%s\\" PROFILE_ORG, xdg);
        data = qa_dir;
    }
#endif
    if (!data)
        return SDL_GetPrefPath(PROFILE_ORG, app);
#ifdef _WIN32
    const char *sep = "\\";
#else
    const char *sep = "/";
#endif
    char *dir = NULL;
    if (SDL_asprintf(&dir, "%s%s%s", data, strchr("/\\", data[strlen(data) - 1]) ? "" : sep, app) < 0)
        return NULL;
    make_dir(data);
    make_dir(dir);
    struct stat info;
    char *out = NULL;
    if (stat(dir, &info) != 0 || !S_ISDIR(info.st_mode) || SDL_asprintf(&out, "%s%s", dir, sep) < 0)
        out = NULL;
    SDL_free(dir);
    return out;
}

bool profile_locate(GameProfile *result, GameVariant variant) {
    const char *app = variant == GAME_REDUX ? "MaternalBoundRedux" : "SaturnValley";
    char *dir = pref_dir(app);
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

/* A release rather than a build from the source. A macOS app and an AppImage are
 * one read-only file that a desktop starts from any folder, and each Windows
 * release goes into a new folder, so saves can't stay in the working directory. */
bool profile_packaged(void) {
    bool packaged = false;
#ifdef _WIN32
    /* tools/package_windows.py names it SaturnValley.exe. Players may rename that. */
    wchar_t exe[4096];
    DWORD len = GetModuleFileNameW(NULL, exe, SDL_arraysize(exe));
    const wchar_t *name = len && len < SDL_arraysize(exe) ? wcsrchr(exe, L'\\') : NULL;
    packaged = name && _wcsicmp(name + 1, L"earthbound.exe") != 0;
#endif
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
    if (variant == GAME_EARTHBOUND && (profile_packaged() || profile_data_dir())) {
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

/* The launch destination and update checks are shared. Never open the other game's INI. */
bool profile_shared_path(const char *name, char *out, size_t size) {
    char *dir = pref_dir("Launcher");
    if (!dir) return false;
    int n = snprintf(out, size, "%s%s", dir, name);
    SDL_free(dir);
    return n > 0 && (size_t)n < size;
}

SDL_RWops *profile_shared_file(const char *name, const char *mode) {
    char path[1024];
    return profile_shared_path(name, path, sizeof(path)) ? SDL_RWFromFile(path, mode) : NULL;
}

static SDL_RWops *choice_file(const char *mode) {
    return profile_shared_file("startup.game", mode);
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
