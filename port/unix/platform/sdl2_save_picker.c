/* Asks where Saves > Export and Import should put or find a save (sdl2_backups.h).
 * Uses the system's own file dialog. Android asks in Java. */
#ifndef __ANDROID__
#include "sdl2_backups.h"
#include "sdl2_menu.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>

/* The path starts as the suggested name, or empty */
static bool ask(bool exporting, char *path, size_t size) {
    WCHAR wide[1024] = {0};
    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, SDL_arraysize(wide)))
        return false;
    OPENFILENAMEW dialog = {0};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = GetActiveWindow();
    dialog.lpstrTitle = exporting ? L"Export save" : L"Import save";
    dialog.lpstrFilter = L"Saves (*.srm)\0*.srm\0All files\0*.*\0";
    dialog.lpstrDefExt = L"srm";
    dialog.lpstrFile = wide;
    dialog.nMaxFile = SDL_arraysize(wide);
    dialog.Flags = OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY |
                   (exporting ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (!(exporting ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog)))
        return false;
    return WideCharToMultiByte(CP_UTF8, 0, wide, -1, path, (int)size, NULL, NULL) > 0;
}

#elif defined(__APPLE__)
#include "sdl2_setup.h"

static bool ask(bool exporting, char *path, size_t size) {
    return exporting ? setup_choose_export(path, size) : setup_choose_import(path, size);
}

#else
#include "sdl2_profile.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
#define PICK_WITHOUT_DIALOG 1

typedef enum { DIALOG_MISSING, DIALOG_CANCELLED, DIALOG_CHOSE } DialogResult;

/* Run a desktop's file dialog, which prints the path. The window is kept alive
 * meanwhile, or the desktop calls the game frozen. */
static DialogResult dialog_run(const char *const argv[], char *path, size_t size) {
    int out[2], status = 0;
    pid_t pid;
    if (pipe(out) != 0)
        return DIALOG_MISSING;
    fcntl(out[0], F_SETFD, FD_CLOEXEC);
    fcntl(out[0], F_SETFL, O_NONBLOCK);
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, out[1], STDOUT_FILENO);
    posix_spawn_file_actions_addclose(&actions, out[1]);
    int failed = posix_spawnp(&pid, argv[0], &actions, NULL, (char *const *)argv, environ);
    posix_spawn_file_actions_destroy(&actions);
    close(out[1]);
    if (failed) {
        close(out[0]);
        return DIALOG_MISSING;
    }
    size_t len = 0;
    bool fits = true;
    for (;;) {
        char chunk[1024];
        ssize_t got = read(out[0], chunk, sizeof(chunk));
        if (got > 0) {
            fits = fits && len + (size_t)got < size;
            if (fits) {
                memcpy(path + len, chunk, (size_t)got);
                len += (size_t)got;
            }
        } else if (got == 0 || (errno != EAGAIN && errno != EINTR)) {
            break;
        } else {
            SDL_PumpEvents();
            SDL_Delay(16);
        }
    }
    close(out[0]);
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }
    path[fits ? len : 0] = '\0';
    path[strcspn(path, "\n")] = '\0';
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
        return path[0] ? DIALOG_CHOSE : DIALOG_CANCELLED;
    return WIFEXITED(status) && WEXITSTATUS(status) == 1 ? DIALOG_CANCELLED : DIALOG_MISSING;
}

/* An export picks a folder: zenity 4.0 doesn't show a suggested name */
static DialogResult dialog(bool exporting, const char *start, char *path, size_t size) {
    const char *const zenity[] = {"zenity", "--file-selection",
                                  exporting ? "--title=Export save: choose a folder" : "--title=Import save",
                                  "--filename", start, exporting ? "--directory" : "--file-filter=Saves (*.srm) | *.srm",
                                  exporting ? NULL : "--file-filter=All files | *", NULL};
    const char *const kdialog[] = {"kdialog", "--title", exporting ? "Export save: choose a folder" : "Import save",
                                   exporting ? "--getexistingdirectory" : "--getopenfilename", start,
                                   exporting ? NULL : "Saves (*.srm);;All files (*)", NULL};
    const char *desktop = SDL_getenv("XDG_CURRENT_DESKTOP");
    const bool kde = desktop && strstr(desktop, "KDE");
    DialogResult result = dialog_run(kde ? kdialog : zenity, path, size);
    if (result == DIALOG_MISSING)
        result = dialog_run(kde ? zenity : kdialog, path, size);
    return result;
}

/* Where a browser puts things, or the home folder */
static bool downloads(char *out, size_t size) {
    const char *home = SDL_getenv("HOME");
    struct stat info;
    if (!home || !*home)
        return false;
    int n = snprintf(out, size, "%s/Downloads", home);
    if (n < 0 || (size_t)n >= size)
        return false;
    if (stat(out, &info) != 0 || !S_ISDIR(info.st_mode))
        snprintf(out, size, "%s", home);
    return true;
}

/* folder/name.srm, or with -2 and so on if there is one */
static bool free_name(const char *folder, const char *suggested, char *path, size_t size) {
    struct stat info;
    const int stem = (int)strcspn(suggested, ".");
    for (int i = 1; i < 100; i++) {
        char again[8] = "";
        if (i > 1)
            snprintf(again, sizeof(again), "-%d", i);
        int n = snprintf(path, size, "%s/%.*s%s.srm", folder, stem, suggested, again);
        if (n < 0 || (size_t)n >= size)
            return false;
        if (stat(path, &info) != 0)
            return true;
    }
    return false;
}

/* The newest file in the folder that this game could have exported */
static bool newest_export(const char *folder, char *path, size_t size) {
    struct stat info;
    const char *prefix = profile.variant == GAME_REDUX ? "SaturnValley-Redux" : "SaturnValley-EarthBound";
    DIR *d = opendir(folder);
    if (!d)
        return false;
    time_t newest = 0;
    const struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        char file[3400];
        const size_t len = strlen(e->d_name);
        if (strncmp(e->d_name, prefix, strlen(prefix)) != 0 || len < 4 || strcmp(e->d_name + len - 4, ".srm") != 0)
            continue;
        snprintf(file, sizeof(file), "%s/%s", folder, e->d_name);
        if (strlen(file) < size && stat(file, &info) == 0 && S_ISREG(info.st_mode) && info.st_mtime > newest) {
            newest = info.st_mtime;
            memcpy(path, file, strlen(file) + 1);
        }
    }
    closedir(d);
    return newest != 0;
}

static bool in_downloads; /* chosen without a dialog */

/* With no dialog, or no mouse for it (Steam Deck in Game Mode), this uses the
 * Downloads folder. */
static bool ask(bool exporting, char *path, size_t size) {
    char suggested[128], folder[3072], start[1100];
    snprintf(suggested, sizeof(suggested), "%.127s", path);
    in_downloads = false;
    const bool have_downloads = downloads(folder, 1024);
    const char *game_mode = SDL_getenv("SteamGamepadUI");
    if (!game_mode || strcmp(game_mode, "1") != 0) {
        snprintf(start, sizeof(start), "%.1023s/", have_downloads ? folder : "");
        char *const answer = exporting ? folder : path;
        DialogResult result = dialog(exporting, start, answer, exporting ? sizeof(folder) : size);
        if (result == DIALOG_CHOSE && exporting && !free_name(folder, suggested, path, size)) {
            menu_save_exported(false);
            return false;
        }
        if (result != DIALOG_MISSING)
            return result == DIALOG_CHOSE;
    }
    in_downloads = downloads(folder, 1024) &&
                   (exporting ? free_name(folder, suggested, path, size) : newest_export(folder, path, size));
    if (!in_downloads)
        menu_save_note(exporting ? "Could not find your Downloads folder. Nothing was exported."
                                 : "Put an exported save in your Downloads folder first, with the name it came with.");
    return in_downloads;
}
#endif

/* What was pressed over the dialog must not reach the menu */
static bool ask_path(bool exporting, char *path, size_t size) {
    bool ok = ask(exporting, path, size);
    SDL_PumpEvents();
    static const Uint32 presses[] = {SDL_KEYDOWN, SDL_TEXTINPUT, SDL_MOUSEBUTTONDOWN, SDL_CONTROLLERBUTTONDOWN};
    for (size_t i = 0; i < SDL_arraysize(presses); i++)
        SDL_FlushEvent(presses[i]);
    return ok;
}

void save_pick_export(const char *suggested_name) {
    char path[3072];
    SDL_strlcpy(path, suggested_name, sizeof(path));
    if (!ask_path(true, path, sizeof(path)))
        return;
    const bool ok = save_export(path);
    menu_save_exported(ok);
#ifdef PICK_WITHOUT_DIALOG
    if (ok && in_downloads)
        menu_save_note("Your save is in your Downloads folder. Its name starts with SaturnValley.");
#endif
}

void save_pick_import(void) {
    char path[3072] = "";
    if (ask_path(false, path, sizeof(path)))
        menu_save_picked(path);
}
#endif
