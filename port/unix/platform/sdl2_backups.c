#include "sdl2_backups.h"
#include "sdl2_profile.h"
#include "sdl2_fs.h"
#include "game/game_state.h"
#include "platform/platform.h"
#include <SDL.h>
#include <dirent.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <utime.h>

enum {
    SAVE_IMAGE_MAX = 64 * 1024, /* a .srm is 8 KB; refuse to treat anything huge as one */
    KEEP_NEWEST = 5,
    KEEP_DAYS = 10,
};

typedef struct {
    unsigned char *data;
    size_t size;
    time_t when;
} SaveImage;

static bool image_read(const char *path, SaveImage *image) {
    *image = (SaveImage){0};
    struct stat info;
    FILE *f = stat(path, &info) == 0 && S_ISREG(info.st_mode) && info.st_size > 0 && info.st_size <= SAVE_IMAGE_MAX
                  ? fopen(path, "rb") : NULL;
    if (!f)
        return false;
    image->size = (size_t)info.st_size;
    image->when = info.st_mtime;
    image->data = malloc(image->size);
    bool ok = image->data && fread(image->data, 1, image->size, f) == image->size;
    fclose(f);
    if (!ok) {
        free(image->data);
        image->data = NULL;
    }
    return ok;
}

/* The files in use, as "Ness Lv 12, Ness Lv 30". Returns how many. */
static int image_describe(const SaveImage *image, char *out, size_t size) {
    int used = 0;
    out[0] = '\0';
    for (int slot = 0; slot < SAVE_COUNT; slot++) {
        SaveBlock block;
        size_t at = (size_t)slot * SAVE_COPY_COUNT * sizeof(block);
        if (at + sizeof(block) > image->size)
            break;
        memcpy(&block, image->data + at, sizeof(block));
        if (!block.game_state.favourite_thing[1]) /* as on the file select screen */
            continue;
        char name[sizeof(block.party_characters[0].name) + 1] = "";
        for (size_t i = 0; i + 1 < sizeof(name) && block.party_characters[0].name[i]; i++) {
            int c = block.party_characters[0].name[i] - 0x30; /* the game's text is ASCII + 0x30 */
            name[i] = (char)(c >= ' ' && c < 0x7F ? c : '?');
        }
        size_t len = strlen(out);
        snprintf(out + len, size - len, "%s%s Lv %d", used ? ", " : "", name, block.party_characters[0].level);
        used++;
    }
    return used;
}

/* Nothing saved yet: every block is empty after its header */
static bool image_blank(const SaveImage *image) {
    for (size_t i = 0; i < image->size && i < SAVE_FILE_SIZE; i++)
        if (i % sizeof(SaveBlock) >= sizeof(SaveHeader) && image->data[i])
            return false;
    return true;
}

static bool image_same(const SaveImage *a, const SaveImage *b) {
    return a->size == b->size && memcmp(a->data, b->data, a->size) == 0;
}

/* Written whole or not at all, with the date it had */
static bool image_write(const char *path, const SaveImage *image) {
    if (!save_replace_file(path, image->data, image->size))
        return false;
    struct utimbuf times = {image->when, image->when};
    utime(path, &times);
    return true;
}

/* profile.save as "FOLDER" + "NAME" + ".srm" */
static void save_parts(char folder[1024], char name[32]) {
    snprintf(folder, 1024, "%s", profile.save);
    char *start = folder;
    for (char *p = folder; *p; p++)
        if (*p == '/' || *p == '\\')
            start = p + 1;
    snprintf(name, 32, "%.31s", start);
    name[strcspn(name, ".")] = '\0';
    *start = '\0';
}

static bool backup_path(char *out, size_t size, const char *file) {
    char folder[1024], name[32];
    save_parts(folder, name);
    int n = snprintf(out, size, "%sbackups/%s", folder, file);
    return n > 0 && (size_t)n < size;
}

/* NAME-2026-12-23-142705.srm */
static bool backup_name_parse(const char *file, const char *name, char when[24]) {
    size_t len = strlen(name);
    int year, month, day, clock, end = 0;
    if (strncmp(file, name, len) != 0 ||
        sscanf(file + len, "-%4d-%2d-%2d-%6d.srm%n", &year, &month, &day, &clock, &end) != 4 || !end ||
        file[len + (size_t)end] || strlen(file) >= sizeof(((SaveBackup *)0)->file))
        return false;
    snprintf(when, 24, "%04u-%02u-%02u %02u:%02u", (unsigned)year % 10000, (unsigned)month % 100,
             (unsigned)day % 100, (unsigned)clock / 10000 % 100, (unsigned)clock / 100 % 100);
    return true;
}

static int newest_first(const void *a, const void *b) {
    return strcmp(((const SaveBackup *)b)->file, ((const SaveBackup *)a)->file);
}

/* Names and dates only. *out is malloc'd. */
static int backups_scan(SaveBackup **out) {
    char path[1200], folder[1024], name[32];
    int count = 0, room = 0;
    *out = NULL;
    save_parts(folder, name);
    DIR *d = backup_path(path, sizeof(path), "") ? opendir(path) : NULL;
    if (!d)
        return 0;
    const struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        SaveBackup b = {0};
        if (!backup_name_parse(e->d_name, name, b.when))
            continue;
        snprintf(b.file, sizeof(b.file), "%.63s", e->d_name);
        if (count == room) {
            SaveBackup *more = realloc(*out, (size_t)(room += BACKUPS_MAX) * sizeof(b));
            if (!more)
                break;
            *out = more;
        }
        (*out)[count++] = b;
    }
    closedir(d);
    if (count)
        qsort(*out, (size_t)count, sizeof(**out), newest_first);
    return count;
}

int backups_list(SaveBackup *out, int max) {
    SaveBackup *all;
    int count = backups_scan(&all);
    if (count > max)
        count = max;
    for (int i = 0; i < count; i++) {
        char path[1200];
        SaveImage image;
        out[i] = all[i];
        if (!backup_path(path, sizeof(path), out[i].file) || !image_read(path, &image)) {
            snprintf(out[i].label, sizeof(out[i].label), "Can't be read");
            continue;
        }
        if (!image_describe(&image, out[i].label, sizeof(out[i].label)))
            snprintf(out[i].label, sizeof(out[i].label), "No file in use");
        free(image.data);
    }
    free(all);
    return count;
}

/* Keep the newest few, the last one of each recent day, and the one just added:
 * after going back to an old save, that one is old too. */
static void backups_thin(const char *added) {
    SaveBackup *all;
    int count = backups_scan(&all), days = 0;
    for (int i = 0; i < count; i++) {
        bool last_of_day = i == 0 || strncmp(all[i].when, all[i - 1].when, 10) != 0;
        days += last_of_day;
        char path[1200];
        if (i >= KEEP_NEWEST && !(last_of_day && days <= KEEP_DAYS) && strcmp(all[i].file, added) != 0 &&
            backup_path(path, sizeof(path), all[i].file))
            remove(path);
    }
    free(all);
}

static bool backup_add(const SaveImage *image) {
    char folder[1200], name[32], path[1200];
    SaveBackup *all;
    int count = backups_scan(&all);
    SaveImage other;
    bool have = false;
    if (count && backup_path(path, sizeof(path), all[0].file) && image_read(path, &other)) {
        have = image_same(image, &other);
        free(other.data);
    }
    free(all);
    if (have)
        return true;
    if (!backup_path(folder, sizeof(folder), ""))
        return false;
    folder[strlen(folder) - 1] = '\0';
    make_dir(folder);
    save_parts(path, name);
    /* Two different saves from the same second: move on to a free name */
    for (time_t when = image->when; when < image->when + 60; when++) {
        char file[64], date[32];
        const struct tm *local = localtime(&when);
        if (!local || !strftime(date, sizeof(date), "%Y-%m-%d-%H%M%S", local))
            return false;
        snprintf(file, sizeof(file), "%.24s-%s.srm", name, date);
        if (!backup_path(path, sizeof(path), file))
            return false;
        if (image_read(path, &other)) {
            have = image_same(image, &other);
            free(other.data);
            if (have)
                return true;
            continue;
        }
        if (!image_write(path, image))
            return false;
        backups_thin(file);
        return true;
    }
    return false;
}

bool backups_enabled(void) {
    return !platform_headless && save_uses_profile();
}

bool backups_keep_current(void) {
    SaveImage image;
    struct stat info;
    if (!image_read(profile.save, &image))
        return stat(profile.save, &info) != 0 || info.st_size == 0;
    bool ok = image_blank(&image) || backup_add(&image);
    free(image.data);
    return ok;
}

/* Keep the current save, then use this one */
static bool image_use(const SaveImage *image) {
    bool ok = backups_enabled() && backups_keep_current() && image_write(profile.save, image);
    if (ok)
        save_lock();
    return ok;
}

bool backups_restore(const char *file) {
    char path[1200], folder[1024], name[32], when[24];
    SaveImage image;
    save_parts(folder, name);
    if (!backups_enabled() || !backup_name_parse(file, name, when) || !backup_path(path, sizeof(path), file) ||
        !image_read(path, &image)) /* first: keeping the current save may thin this one out */
        return false;
    bool ok = image_use(&image);
    free(image.data);
    return ok;
}

/* ---- Moving a save to another device ---- */

/* Redux keeps its longer names in every file it saves */
static bool image_redux(const SaveImage *image) {
    for (size_t at = 0; at + sizeof(SaveBlock) <= image->size && at < SAVE_FILE_SIZE; at += sizeof(SaveBlock))
        if (image->data[at + offsetof(SaveBlock, game_state.favourite_thing) + 1] &&
            image->data[at + offsetof(SaveBlock, padding) + REDUX_SAVE_NAMES])
            return true;
    return false;
}

static bool import_read(const char *path, SaveImage *image, char *label, size_t size) {
    if (!image_read(path, image))
        return false;
    if (save_image_loads(image->data, image->size) && image_describe(image, label, size))
        return true;
    free(image->data);
    image->data = NULL;
    return false;
}

void save_export_name(char *out, size_t size) {
    char date[16] = "save";
    const time_t now = time(NULL);
    const struct tm *local = localtime(&now);
    if (local)
        strftime(date, sizeof(date), "%Y-%m-%d", local);
    snprintf(out, size, "SaturnValley-%s-%s.srm", profile.variant == GAME_REDUX ? "Redux" : "EarthBound", date);
}

bool save_export(const char *path) {
    SaveImage image;
    char label[48];
    if (!import_read(profile.save, &image, label, sizeof(label)))
        return false;
    bool ok = save_replace_file(path, image.data, image.size);
    free(image.data);
    return ok;
}

bool save_import_check(const char *path, char *label, size_t size, bool *redux) {
    SaveImage image;
    bool ok = import_read(path, &image, label, size);
    *redux = ok && image_redux(&image);
    free(image.data);
    return ok;
}

bool save_import(const char *path) {
    SaveImage image;
    char label[48];
    if (!import_read(path, &image, label, sizeof(label)))
        return false;
    bool ok = image_use(&image);
    free(image.data);
    return ok;
}

void open_folder(const char *folder) {
    char url[3200] = "file://";
    size_t len = strlen(url);
    if (folder[0] != '/')
        url[len++] = '/'; /* file:///C:/... */
    for (const char *p = folder; *p && len + 4 < sizeof(url); p++) {
        unsigned char c = (unsigned char)(*p == '\\' ? '/' : *p);
        if (SDL_isalnum(c) || strchr("/:.-_~", c))
            url[len++] = (char)c;
        else
            len += (size_t)snprintf(url + len, 4, "%%%02X", c);
    }
    url[len] = '\0';
    if (SDL_OpenURL(url) != 0)
        SDL_Log("Could not open %s: %s", url, SDL_GetError());
}

void backups_open_folder(void) {
    char folder[1024], name[32];
    save_parts(folder, name);
    if (folder[0]) {
        open_folder(folder);
        return;
    }
#ifdef _WIN32
    char *full = _fullpath(NULL, ".", 0);
#else
    char *full = realpath(".", NULL);
#endif
    if (full)
        open_folder(full);
    free(full);
}

/* ---- Saves from older versions ---- */

static bool old_save_read(const char *dir, SaveImage *image) {
    char path[1200], label[48];
    int n = snprintf(path, sizeof(path), "%searthbound.srm", dir);
    if (n < 0 || (size_t)n >= sizeof(path) || !image_read(path, image))
        return false;
    if (image_describe(image, label, sizeof(label)))
        return true;
    free(image->data);
    return false;
}

static void copy_file(const char *from, const char *to) {
    struct stat info;
    if (stat(to, &info) == 0 || stat(from, &info) != 0)
        return;
    FILE *in = fopen(from, "rb");
    if (!in)
        return;
    FILE *out = fopen(to, "wb");
    if (!out) {
        fclose(in);
        return;
    }
    bool ok = true;
    char chunk[4096];
    size_t got;
    while (ok && (got = fread(chunk, 1, sizeof(chunk), in)) > 0)
        ok = fwrite(chunk, 1, got, out) == got;
    ok = ok && !ferror(in);
    fclose(in);
    if (fclose(out) != 0 || !ok) {
        remove(to);
        return;
    }
    struct utimbuf times = {info.st_mtime, info.st_mtime};
    utime(to, &times);
}

/* The newest save of another copy of the game, in a folder beside this one */
static bool neighbour_save(const char *game_dir, char dir[1200], SaveImage *image) {
    char parent[1024];
    snprintf(parent, sizeof(parent), "%s", game_dir);
    size_t len = strlen(parent);
    while (len && strchr("/\\", parent[len - 1]))
        parent[--len] = '\0';
    while (len && !strchr("/\\", parent[len - 1]))
        parent[--len] = '\0';
    DIR *d = len ? opendir(parent) : NULL;
    if (!d)
        return false;
    bool found = false;
    const struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        char folder[1400], game[1500];
        struct stat info;
        SaveImage other;
        if (e->d_name[0] == '.')
            continue;
        snprintf(folder, sizeof(folder), "%s%s/", parent, e->d_name);
        snprintf(game, sizeof(game), "%sSaturnValley.exe", folder);
        if (strlen(folder) >= 1100 || stat(game, &info) != 0 || !old_save_read(folder, &other))
            continue;
        if (found && other.when <= image->when) {
            free(other.data);
            continue;
        }
        if (found)
            free(image->data);
        *image = other;
        snprintf(dir, 1200, "%.1199s", folder);
        found = true;
    }
    closedir(d);
    return found;
}

void backups_carry_over(const char *game_dir) {
    SaveImage now, old;
    const char *const dirs[] = {"", game_dir};
    bool have = image_read(profile.save, &now);
    SaveBackup *all;
    int kept = backups_scan(&all);
    free(all);
    if (have && (kept || !image_blank(&now))) {
        /* A newer save put beside the game, after playing an old version:
         * don't choose between them, offer it with the backups. */
        for (int i = 0; i < 2; i++) {
            if (!old_save_read(dirs[i], &old))
                continue;
            if (old.when > now.when && !image_same(&old, &now))
                backup_add(&old);
            free(old.data);
        }
        free(now.data);
        return;
    }
    if (have)
        free(now.data);
    if (kept)
        return; /* the save was deleted, not missing */
    char dir[1200] = "";
    bool found = false;
    for (int i = 0; i < 2 && !found; i++) {
        found = old_save_read(dirs[i], &old);
        snprintf(dir, sizeof(dir), "%.1199s", found ? dirs[i] : "");
    }
    if (!found && !neighbour_save(game_dir, dir, &old))
        return;
    bool ok = image_write(profile.save, &old);
    free(old.data);
    if (!ok)
        return;
    SDL_Log("Copied your save from %s", dir[0] ? dir : "the working directory");
    static const char *const states[] = {"", ".slot1", ".slot2", ".slot3", ".slot4"};
    for (size_t i = 0; i < SDL_arraysize(states); i++) {
        for (int bank = 0; bank < SAVESTATE_SLOTS; bank++) {
            char from[1300], to[1300];
            snprintf(from, sizeof(from), "%ssavestate.bin%s.%d", dir, states[i], bank);
            snprintf(to, sizeof(to), "%s%s.%d", profile.states, states[i], bank);
            copy_file(from, to);
        }
    }
}
