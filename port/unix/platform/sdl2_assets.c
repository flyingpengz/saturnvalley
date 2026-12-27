/*
 * First-launch asset setup for EB_RUNTIME_ASSETS builds (src/data/asset_pack.h).
 *
 * The game embeds no assets. At startup it loads assets.svpack from the SDL
 * preferences directory. If that is missing or was built for a different
 * asset set, interactive launches ask for a ROM in a setup window
 * (win_setup.inl on Windows, sdl2_setup.cpp on Linux and macOS).
 * Otherwise it looks for the player's ROM (*.sfc / *.smc next to the
 * executable, then in the preferences directory, then earthbound.sfc in the
 * working directory for development checkouts), runs the bundled setup tool
 * (saturnvalley-setup, a frozen `ebtools build-pack`; falls back to `ebtools`
 * on PATH for development checkouts) to build the pack, and loads it.
 *
 * After the pack loads, mods are applied: every folder in the mods folder
 * (pref_dir/mods, or --mods DIR) is one mod, holding asset files under their
 * paths from src/data/runtime/asset_list.txt. Mods apply in saved order
 * (later overrides earlier).
 */
#ifdef EB_RUNTIME_ASSETS

#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "data/asset_pack.h"
#include "embedded_assets.h"
#include "sdl2_mods.h"
#include "platform/platform.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <cderr.h>
#define PATH_SEP "\\"
#define SETUP_EXE "saturnvalley-setup.exe"
#else
#include <dirent.h>
#include <spawn.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#define PATH_SEP "/"
#define SETUP_EXE "saturnvalley-setup"
extern char **environ;
#endif

#include "sdl2_fs.h"
#include "sdl2_profile.h"

static bool preparing; /* --prepare: no window, and progress on stdout */

static void report(bool error, const char *title, const char *msg) {
    fprintf(stderr, "%s: %s\n", title, msg);
    if (!platform_headless)
        SDL_ShowSimpleMessageBox(error ? SDL_MESSAGEBOX_ERROR : SDL_MESSAGEBOX_INFORMATION, title, msg, NULL);
}

#ifdef _WIN32
static bool choose_rom(HWND owner, char *rom, int capacity) {
    WCHAR path[1024] = {0};
    OPENFILENAMEW dialog = {0};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrTitle = L"SaturnValley - Select your EarthBound (USA) ROM";
    dialog.lpstrFilter = L"SNES ROMs (*.sfc, *.smc, *.zip)\0*.sfc;*.smc;*.zip\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = SDL_arraysize(path);
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    if (!GetOpenFileNameW(&dialog)) {
        DWORD error = CommDlgExtendedError();
        if (error == FNERR_BUFFERTOOSMALL)
            report(true, "SaturnValley", "The ROM path is too long. Choose a shorter path.");
        else if (error)
            report(true, "SaturnValley", "Could not open the ROM browser. Try starting with --rom FILE.");
        return false; /* Cancel exits without an error dialog. */
    }
    if (!WideCharToMultiByte(CP_UTF8, 0, path, -1, rom, capacity, NULL, NULL)) {
        report(true, "SaturnValley", "The ROM path is too long. Choose a shorter path.");
        return false;
    }
    return true;
}
#endif

static bool file_exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return false;
    fclose(f);
    return true;
}

/* First *.sfc / *.smc in dir (a directory path ending in a separator). */
static bool find_rom_in(const char *dir, char *out, size_t out_size) {
    if (!dir)
        return false;
#ifdef _WIN32
    static const char *const patterns[] = {"*.sfc", "*.smc"};
    for (size_t i = 0; i < sizeof(patterns) / sizeof(patterns[0]); i++) {
        char pattern[1024];
        snprintf(pattern, sizeof(pattern), "%s%s", dir, patterns[i]);
        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA(pattern, &fd);
        if (h == INVALID_HANDLE_VALUE)
            continue;
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                snprintf(out, out_size, "%s%s", dir, fd.cFileName);
                FindClose(h);
                return true;
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    return false;
#else
    DIR *d = opendir(dir);
    if (!d)
        return false;
    struct dirent *e;
    bool found = false;
    while (!found && (e = readdir(d)) != NULL) {
        size_t n = strlen(e->d_name);
        if (n > 4 && (strcasecmp(e->d_name + n - 4, ".sfc") == 0 || strcasecmp(e->d_name + n - 4, ".smc") == 0)) {
            snprintf(out, out_size, "%s%s", dir, e->d_name);
            struct stat st;
            found = stat(out, &st) == 0 && S_ISREG(st.st_mode);
        }
    }
    closedir(d);
    return found;
#endif
}

/* Run a tool with a NULL-terminated argument list; returns exit status (-1 if it could not start). */
static int run_tool(char *const args[], bool search_path) {
#ifdef _WIN32
    /* Quote every argument; paths here never contain '"'. */
    char cmd[4096];
    size_t len = 0;
    for (int i = 0; args[i]; i++) {
        int n = snprintf(cmd + len, sizeof(cmd) - len, "%s\"%s\"", i ? " " : "", args[i]);
        if (n < 0 || (size_t)n >= sizeof(cmd) - len)
            return -1;
        len += (size_t)n;
    }
    WCHAR command[4096], program[1024];
    if (!MultiByteToWideChar(CP_UTF8, 0, cmd, -1, command, SDL_arraysize(command)) ||
        !MultiByteToWideChar(CP_UTF8, 0, args[0], -1, program, SDL_arraysize(program)))
        return -1;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));
    DWORD flags = 0;
    if (preparing) {
        /* No console window. What the tool prints goes where our own output does. */
        const DWORD ids[] = {STD_INPUT_HANDLE, STD_OUTPUT_HANDLE, STD_ERROR_HANDLE};
        HANDLE *const handles[] = {&si.hStdInput, &si.hStdOutput, &si.hStdError};
        for (int i = 0; i < 3; i++) {
            *handles[i] = GetStdHandle(ids[i]);
            if (*handles[i] && *handles[i] != INVALID_HANDLE_VALUE)
                SetHandleInformation(*handles[i], HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
        }
        si.dwFlags = STARTF_USESTDHANDLES;
        flags = CREATE_NO_WINDOW;
    }
    if (!CreateProcessW(search_path ? NULL : program, command, NULL, NULL, preparing, flags, NULL, NULL, &si, &pi))
        return -1;
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return (int)code;
#else
    pid_t pid;
    int rc = search_path ? posix_spawnp(&pid, args[0], NULL, NULL, args, environ)
                         : posix_spawn(&pid, args[0], NULL, NULL, args, environ);
    if (rc != 0)
        return -1;
    int status = 0;
    if (waitpid(pid, &status, 0) < 0)
        return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

/* Build both packs with the bundled setup tool, or `ebtools build-pack` from PATH. */
static bool build_pack(const char *base_dir, const char *rom, const char *pack, const char *redux_out, bool repair) {
    if (!preparing)
        fprintf(stderr, "Building game data from %s (first launch; this takes a minute)...\n", rom);
    int rc = -1;
    char *args[11];
    int n = 0;
    if (base_dir) {
        char setup[1024];
        snprintf(setup, sizeof(setup), "%s%s", base_dir, SETUP_EXE);
        if (file_exists(setup)) {
            args[n++] = setup;
            args[n++] = (char *)rom;
            args[n++] = (char *)pack;
            if (redux_out && *redux_out)
                args[n++] = (char *)redux_out;
            if (repair) args[n++] = (char *)"--redux-only";
            if (redux_out && *redux_out) args[n++] = (char *)"--native-redux";
            if (preparing) args[n++] = (char *)"--progress";
            args[n] = NULL;
            rc = run_tool(args, false);
        }
    }
    if (rc == -1) {
        n = 0;
        args[n++] = (char *)"ebtools";
        args[n++] = (char *)"build-pack";
        if (repair) args[n++] = (char *)"--redux-only";
        if (redux_out && *redux_out) {
            args[n++] = (char *)"--native-redux";
            args[n++] = (char *)"--redux-out";
            args[n++] = (char *)redux_out;
        }
        if (preparing) args[n++] = (char *)"--progress";
        args[n++] = (char *)rom;
        args[n++] = (char *)pack;
        args[n] = NULL;
        rc = run_tool(args, true);
    }
    if (rc != 0 && (!preparing || rc == -1)) /* the tool's own reason comes last */
        fprintf(stderr, "Asset setup %s (status %d)\n", rc == -1 ? "tool not found" : "failed", rc);
    return rc == 0;
}

#ifdef _WIN32
#include "win_setup.inl"
#elif !defined(__ANDROID__)
#include "sdl2_setup.h"

typedef struct {
    const char *base, *pack, *redux;
    bool redux_only;
} SetupBuild;

static bool setup_build(const void *arg, const char *rom) {
    const SetupBuild *b = arg;
    return build_pack(b->base, rom, b->pack, b->redux, b->redux_only);
}
#endif

/* ---- Mods: mods/<mod name>/<asset path> files replace pack assets ---- */

static DesktopMod *inventory;
static int mod_count;
static bool bypassed;
static char order_path[2048];
static DesktopMod *owners[ASSET_COUNT];

int mods_count(void) { return mod_count; }
bool mods_bypassed(void) { return bypassed; }
const DesktopMod *mods_get(int i) { return i >= 0 && i < mod_count ? &inventory[i] : NULL; }

static void read_manifest(DesktopMod *mod, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *value = strchr(line, '=');
        if (!value)
            continue;
        *value++ = 0;
        if (!strcmp(line, "name"))
            SDL_strlcpy(mod->name, value, sizeof(mod->name));
        else if (!strcmp(line, "author"))
            SDL_strlcpy(mod->author, value, sizeof(mod->author));
        else if (!strcmp(line, "version"))
            SDL_strlcpy(mod->version, value, sizeof(mod->version));
        else if (!strcmp(line, "description"))
            SDL_strlcpy(mod->description, value, sizeof(mod->description));
    }
    fclose(f);
}

/* Check command boundaries and the terminator without decoding into game memory. */
static bool complete_lzhal(const uint8_t *data, size_t size) {
    size_t pos = 0;
    while (pos < size) {
        unsigned cmd = data[pos++];
        if (cmd == 255)
            return pos > 1;
        unsigned op = cmd >> 5, length = (cmd & 31) + 1;
        if (op == 7) {
            if (pos == size)
                return false;
            op = (cmd >> 2) & 7;
            length = ((cmd & 3) << 8) + data[pos++] + 1;
        }
        pos += op == 0 ? length : (op == 1 || op == 3) ? 1 : 2;
    }
    return false;
}

static const char *check_asset(int id, const char *rel, const uint8_t *data, size_t size) {
    const char *ext = strrchr(rel, '.');
    size_t expected = *embedded_assets[id].size_ptr;
    if (!size && expected)
        return "empty replacement";
    if (ext && !SDL_strcasecmp(ext, ".lzhal"))
        return complete_lzhal(data, size) ? NULL : "incomplete LZHAL stream";
    /* Fixed layouts are indexed directly. Dialogue and menu strings can vary. */
    if (ext && (!SDL_strcasecmp(ext, ".pal") || !SDL_strcasecmp(ext, ".raw") ||
                !SDL_strcasecmp(ext, ".gfx") || !SDL_strncasecmp(rel, "US/fonts/", 9) ||
                !SDL_strncasecmp(rel, "data/", 5)) && size != expected)
        return "wrong size for fixed layout";
    return NULL;
}

static bool apply_mod_file(DesktopMod *entry, const char *rel, const char *full) {
    const char *mod = entry->folder;
    if (!SDL_strcasecmp(rel, "mod.ini"))
        return false;
    entry->skipped++;
    int id = asset_pack_find(rel);
    if (id < 0) {
        fprintf(stderr, "Mod %s: %s is not an asset path (file skipped)\n", mod, rel);
        return false;
    }
    FILE *f = fopen(full, "rb");
    if (!f) {
        fprintf(stderr, "Mod %s: cannot open %s (file skipped)\n", mod, rel);
        return false;
    }
    uint8_t *buf = NULL;
    size_t size = 0;
    if (fseek(f, 0, SEEK_END) == 0) {
        long end = ftell(f);
        if (end >= 0 && fseek(f, 0, SEEK_SET) == 0) {
            size = (size_t)end;
            buf = malloc(size ? size : 1);
            if (buf && size && fread(buf, 1, size, f) != size) {
                free(buf);
                buf = NULL;
            }
        }
    }
    fclose(f);
    if (!buf) {
        fprintf(stderr, "Mod %s: cannot read %s (file skipped)\n", mod, rel);
        return false;
    }
    const char *issue = check_asset(id, rel, buf, size);
    if (issue) {
        fprintf(stderr, "Mod %s: %s: %s (file skipped)\n", mod, rel, issue);
        free(buf);
        return false;
    }
    if (!asset_pack_override(id, buf, size)) {
        free(buf);
        return false;
    }
    if (owners[id]) {
        DesktopMod *prev = owners[id];
        fprintf(stderr, "Mod conflict: %s overrides %s: %s\n", mod, prev->folder, rel);
        entry->conflicts++;
        prev->conflicts++;
        snprintf(entry->conflict, sizeof(entry->conflict), "Overrides %s. See log for files.", prev->folder);
        snprintf(prev->conflict, sizeof(prev->conflict), "Replaced by %s. See log for files.", mod);
    }
    owners[id] = entry;
    entry->skipped--;
    return true;
}

/* Walk one mod folder; returns the number of files applied. */
static int walk_mod(DesktopMod *mod, const char *dir, const char *rel) {
    int applied = 0;
#ifdef _WIN32
    char pattern[2048];
    snprintf(pattern, sizeof(pattern), "%s\\*", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    do {
        if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0)
            continue;
        char full[2048], sub[1024];
        snprintf(full, sizeof(full), "%s\\%s", dir, fd.cFileName);
        if (rel[0])
            snprintf(sub, sizeof(sub), "%s/%s", rel, fd.cFileName);
        else
            snprintf(sub, sizeof(sub), "%s", fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            applied += walk_mod(mod, full, sub);
        else if (apply_mod_file(mod, sub, full))
            applied++;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(dir);
    if (!d)
        return 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0)
            continue;
        char full[2048], sub[1024];
        snprintf(full, sizeof(full), "%s/%s", dir, e->d_name);
        if (rel[0])
            snprintf(sub, sizeof(sub), "%s/%s", rel, e->d_name);
        else
            snprintf(sub, sizeof(sub), "%s", e->d_name);
        struct stat st;
        if (stat(full, &st) != 0)
            continue;
        if (S_ISDIR(st.st_mode))
            applied += walk_mod(mod, full, sub);
        else if (S_ISREG(st.st_mode) && apply_mod_file(mod, sub, full))
            applied++;
    }
    closedir(d);
#endif
    return applied;
}

static int cmp_names(const void *a, const void *b) {
    const char *x = *(char *const *)a, *y = *(char *const *)b;
    int cmp = SDL_strcasecmp(x, y);
    return cmp ? cmp : strcmp(x, y);
}

/* Add one mod folder name to the list (grows the list as needed). */
static void add_mod_name(char ***mods, size_t *count, size_t *cap, const char *name) {
    if (*count == *cap) {
        size_t ncap = *cap ? *cap * 2 : 8;
        char **grown = realloc(*mods, ncap * sizeof(**mods));
        if (!grown)
            return;
        *mods = grown;
        *cap = ncap;
    }
    char *copy = strdup(name);
    if (copy)
        (*mods)[(*count)++] = copy;
}

/* Edits describe the next launch. Never swap assets referenced by a running game. */
static bool save_order(void) {
    char tmp[sizeof(order_path) + 8];
    snprintf(tmp, sizeof(tmp), "%s.tmp", order_path);
    FILE *f = fopen(tmp, "wb");
    if (!f)
        return false;
    for (int i = 0; i < mod_count; ++i)
        fprintf(f, "%c%s\n", inventory[i].enabled ? '+' : '-', inventory[i].folder);
    bool failed = ferror(f) != 0;
    if (fclose(f) != 0 || failed)
        return false;
#ifdef _WIN32
    return MoveFileExA(tmp, order_path, MOVEFILE_REPLACE_EXISTING) != 0;
#else
    return rename(tmp, order_path) == 0;
#endif
}

bool mods_toggle(int index) {
    if (!mods_get(index))
        return false;
    inventory[index].enabled = !inventory[index].enabled;
    if (save_order())
        return true;
    inventory[index].enabled = !inventory[index].enabled;
    return false;
}

bool mods_move(int index, int direction) {
    if (!mods_get(index) || (direction != -1 && direction != 1) || !mods_get(index + direction))
        return false;
    DesktopMod *a = &inventory[index], *b = &inventory[index + direction];
    DesktopMod tmp = *a;
    *a = *b;
    *b = tmp;
    if (save_order())
        return true;
    *b = *a;
    *a = tmp;
    return false;
}

/* Saved order first, then new folders in case-insensitive name order. */
static void apply_mods(const char *mods_dir) {
    if (!*mods_dir) {
        bypassed = true;
        return;
    }
    char **mods = NULL;
    size_t count = 0, cap = 0;
#ifdef _WIN32
    char pattern[2048];
    snprintf(pattern, sizeof(pattern), "%s\\*", mods_dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            continue;
        if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0)
            continue;
        add_mod_name(&mods, &count, &cap, fd.cFileName);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(mods_dir);
    if (!d)
        return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0)
            continue;
        char full[2048];
        snprintf(full, sizeof(full), "%s/%s", mods_dir, e->d_name);
        struct stat st;
        if (stat(full, &st) != 0 || !S_ISDIR(st.st_mode))
            continue;
        add_mod_name(&mods, &count, &cap, e->d_name);
    }
    closedir(d);
#endif
    if (count == 0) {
        free(mods);
        return;
    }
    qsort(mods, count, sizeof(*mods), cmp_names);
    inventory = calloc(count, sizeof(*inventory));
    if (!inventory) {
        for (size_t i = 0; i < count; ++i)
            free(mods[i]);
        free(mods);
        return;
    }
    snprintf(order_path, sizeof(order_path), "%s" PATH_SEP "saturnvalley.order", mods_dir);
    FILE *order = fopen(order_path, "rb");
    if (order) {
        char line[1024];
        while (fgets(line, sizeof(line), order)) {
            line[strcspn(line, "\r\n")] = 0;
            if (*line != '+' && *line != '-')
                continue;
            for (size_t i = 0; i < count; ++i) {
                if (mods[i] && !strcmp(mods[i], line + 1)) {
                    inventory[mod_count++] = (DesktopMod){.folder = mods[i], .enabled = *line == '+'};
                    mods[i] = NULL;
                    break;
                }
            }
        }
        fclose(order);
    }
    for (size_t i = 0; i < count; ++i)
        if (mods[i])
            inventory[mod_count++] = (DesktopMod){.folder = mods[i], .enabled = true};
    for (int i = 0; i < mod_count; ++i) {
        DesktopMod *mod = &inventory[i];
        char dir[2048], manifest[2080];
        snprintf(dir, sizeof(dir), "%s" PATH_SEP "%s", mods_dir, mod->folder);
        snprintf(manifest, sizeof(manifest), "%s" PATH_SEP "mod.ini", dir);
        read_manifest(mod, manifest);
        if (!mod->enabled)
            continue;
        mod->applied = walk_mod(mod, dir, "");
        fprintf(stderr, "Mod %s: %d asset file(s) overridden, %d skipped\n",
                mod->folder, mod->applied, mod->skipped);
    }
    free(mods);
}

/* A copy of the player's ROM beside the data made from it, so a later version can
 * build the data again when the original is gone. Named so that it is never
 * mistaken for a ROM the player put there. */
static void keep_rom(const char *rom, const char *kept) {
    char tmp[1200];
    snprintf(tmp, sizeof(tmp), "%s.tmp", kept);
    size_t size = 0;
    void *data = SDL_LoadFile(rom, &size);
    FILE *f = data ? fopen(tmp, "wb") : NULL;
    bool ok = f && fwrite(data, 1, size, f) == size;
    if (f && fclose(f) != 0)
        ok = false;
    SDL_free(data);
#ifdef _WIN32
    ok = ok && MoveFileExA(tmp, kept, MOVEFILE_REPLACE_EXISTING);
#else
    ok = ok && rename(tmp, kept) == 0;
#endif
    if (!ok) {
        remove(tmp);
        fprintf(stderr, "Could not keep a copy of the ROM. A later version may ask for it again.\n");
    }
}

bool platform_assets_prepare(const char *rom) {
    GameProfile eb, redux;
    preparing = true;
    if (!profile_locate(&eb, GAME_EARTHBOUND) || !profile_locate(&redux, GAME_REDUX)) {
        fprintf(stderr, "SaturnValley could not create its settings and save folder.\n");
        return false;
    }
    make_dir(eb.mods);
    make_dir(redux.mods);
    AssetPackStatus eb_status = asset_pack_probe(eb.pack, GAME_EARTHBOUND);
    AssetPackStatus redux_status = asset_pack_probe(redux.pack, GAME_REDUX);
    if (eb_status == ASSET_PACK_WRONG_GAME || redux_status == ASSET_PACK_WRONG_GAME) {
        fprintf(stderr, "The game data in %s belongs to another game. Its files were left untouched.\n",
                eb_status == ASSET_PACK_WRONG_GAME ? eb.dir : redux.dir);
        return false;
    }
    bool need_eb = eb_status != ASSET_PACK_OK;
    bool need_redux = redux_status != ASSET_PACK_OK || !asset_pack_is_native_redux(redux.pack);
    if (!need_eb && !need_redux) {
        printf("progress 1 Already built\n");
        return true;
    }
    char kept[1100];
    snprintf(kept, sizeof(kept), "%srom.bin", eb.dir);
    if (!rom && !file_exists(kept)) {
        fprintf(stderr, "Choose your EarthBound (USA) ROM to set up the game.\n");
        return false;
    }
    printf("progress 0.02 Checking your ROM\n");
    fflush(stdout); /* before the tool prints */
    char *base_dir = SDL_GetBasePath();
    bool ok = build_pack(base_dir, rom ? rom : kept, eb.pack, need_redux ? redux.pack : NULL, !need_eb);
    SDL_free(base_dir);
    if (!ok)
        return false;
    if (rom)
        keep_rom(rom, kept);
    printf("progress 1 Ready to play\n");
    return true;
}

bool platform_assets_init(const char *pack_override, const char *rom_override, const char *mods_override, bool interactive) {
    const char *pref_dir = profile.dir;
    char *base_dir = SDL_GetBasePath();
    const char *pack = pack_override ? pack_override : profile.pack;
    char rom[1024];
    char redux_pack[1024] = "";

    char err[256] = "";
    char msg[2048];
    bool ok = false;

    /* A foreign pack is never an invitation to overwrite it with a new one. */
    AssetPackStatus probe = asset_pack_probe(pack, profile.variant);
    if (probe == ASSET_PACK_WRONG_GAME) {
        report(true, "SaturnValley", "This pack does not belong to this game. Its files were left untouched.");
        goto done;
    }
    if (profile.variant == GAME_REDUX && probe != ASSET_PACK_OK) {
        report(true, "SaturnValley", "Redux is not set up. Start SaturnValley normally and select your ROM to prepare both games.");
        goto done;
    }
    bool manual = false;
#ifndef __ANDROID__
    const char *once = SDL_getenv("SATURNVALLEY_SETUP_ONCE");
    manual = !platform_headless && !pack_override && !rom_override && once && !strcmp(once,"1");
    if (manual) SDL_setenv("SATURNVALLEY_SETUP_ONCE", "0", 1);
#endif
    bool need_eb = probe != ASSET_PACK_OK;
    bool need_redux = false;
    AssetPackStatus redux_probe = ASSET_PACK_MISSING;
    GameProfile rp;
    if (profile.variant == GAME_EARTHBOUND && !pack_override &&
        (interactive || manual || rom_override) && profile_locate(&rp, GAME_REDUX)) {
        redux_probe = asset_pack_probe(rp.pack, GAME_REDUX);
        if (redux_probe == ASSET_PACK_WRONG_GAME) {
            fprintf(stderr, "Foreign Redux profile data left untouched.\n");
        } else if (redux_probe != ASSET_PACK_OK || manual) {
            need_redux = true;
            snprintf(redux_pack, sizeof(redux_pack), "%s", rp.pack);
        }
    }
    if (need_eb || need_redux || manual) {
        bool have_rom = false;
#ifdef _WIN32
        if (!platform_headless && !rom_override && (need_eb || interactive || manual)) {
            SetupWindow loader = {
                .base = base_dir, .pack = pack, .redux = need_redux ? redux_pack : NULL,
                .redux_only = !need_eb && !manual, .optional = !need_eb,
                .manual = manual,
                .repair = probe != ASSET_PACK_MISSING || redux_probe == ASSET_PACK_INVALID ||
                          redux_probe == ASSET_PACK_STALE
            };
            if (!setup_window(&loader) && need_eb) goto done;
            goto load_existing;
        }
#endif
        if (rom_override) {
            snprintf(rom, sizeof(rom), "%s", rom_override);
            have_rom = file_exists(rom);
        }
        if (!have_rom)
            have_rom = find_rom_in(base_dir, rom, sizeof(rom)) || find_rom_in(pref_dir, rom, sizeof(rom));
        if (!have_rom) {
            /* Development checkouts keep the ROM in the repo root as earthbound.sfc
             * and run the game from there (README, playtest harness). */
            snprintf(rom, sizeof(rom), "earthbound.sfc");
            have_rom = file_exists(rom);
        }
#if !defined(_WIN32) && !defined(__ANDROID__)
        /* A ROM found beside the game is used without asking, except when the
         * player opened Setup & Repair to choose one. */
        if (!platform_headless && !rom_override && (need_eb || interactive || manual)) {
            SetupBuild build = {
                .base = base_dir, .pack = pack, .redux = need_redux ? redux_pack : NULL,
                .redux_only = !need_eb && !manual,
            };
            SetupRequest request = {
                .build = setup_build, .arg = &build,
                .rom = have_rom && !manual ? rom : NULL,
                .optional = !need_eb,
                .repair = manual || probe != ASSET_PACK_MISSING,
            };
            SetupResult result = setup_screen(&request);
            if (result == SETUP_CLOSED && need_eb) goto done;
            if (result != SETUP_UNAVAILABLE) goto load_existing;
        }
#endif
        if (!have_rom) {
            if (need_eb) {
                snprintf(msg, sizeof(msg),
                         "SaturnValley builds its game data from your own EarthBound (USA) ROM "
                         "the first time it starts, and no ROM was found.\n\n"
                         "Copy your .sfc (or .smc) file into this folder:\n\n%s\n\n"
                         "or into:\n\n%s\n\nthen start the game again.",
                         base_dir ? base_dir : "(the game's folder)", pref_dir ? pref_dir : "(unavailable)");
                report(true, "SaturnValley - ROM needed", msg);
                goto done;
            }
            fprintf(stderr, "Redux data is missing, and no ROM was found to prepare it. EarthBound will start without Redux.\n");
        } else if (!build_pack(base_dir, rom, pack, need_redux ? redux_pack : NULL, !need_eb)) {
            snprintf(msg, sizeof(msg),
                     "Could not build the game data from:\n\n%s\n\n"
                     "It must be an unmodified EarthBound (USA) ROM. If the setup tool "
                     "(%s) is missing from the game's folder, reinstall the game.",
                     rom, SETUP_EXE);
            report(true, "SaturnValley - setup failed", msg);
            if (need_eb) goto done;
        }
    }

#ifndef __ANDROID__
load_existing:;
#endif
    AssetPackStatus st = asset_pack_load(pack, err, sizeof(err));
    if (st != ASSET_PACK_OK) {
        snprintf(msg, sizeof(msg), "Could not load the game data (%s):\n\n%s\n\nCheck the selected game and its asset pack.", err, pack);
        report(true, "SaturnValley", msg);
        goto done;
    }

    apply_mods(mods_override ? mods_override : profile.mods);
    ok = true;

done:
    SDL_free(base_dir);
    return ok;
}

#endif /* EB_RUNTIME_ASSETS */
