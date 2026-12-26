/* Run by check_save_backups.py in an empty scratch directory. */
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifndef _WIN32
#include <unistd.h>
#endif
#include <utime.h>
#include "game/game_state.h"
#include "platform/platform.h"
#include "sdl2_backups.h"
#include "sdl2_fs.h"
#include "sdl2_profile.h"
#include "sdl2_update.h"

bool platform_headless = false;
void platform_save_set_path(const char *path);

/* The game's own checks (game_state.c), stood in for by the size */
bool save_image_loads(const uint8_t *data, size_t size) {
    return data && size == 0x2000;
}

enum { IMAGE = 0x2000, DAY = 24 * 60 * 60 };
static unsigned char image[IMAGE];

/* A save with file 1 in use, at this level */
static void make_image(int level) {
    memset(image, 0, sizeof(image));
    if (!level)
        return;
    SaveBlock *block = (SaveBlock *)image;
    block->game_state.favourite_thing[1] = 'P' + 0x30;
    memcpy(block->party_characters[0].name, "\x7e\x95\xa3\xa3", 4); /* Ness */
    block->party_characters[0].level = (uint8_t)level;
}

static void put(const char *path, int level, time_t when) {
    make_image(level);
    FILE *f = fopen(path, "wb");
    assert(f && fwrite(image, 1, sizeof(image), f) == sizeof(image) && fclose(f) == 0);
    struct utimbuf times = {when, when};
    assert(utime(path, &times) == 0);
}

static int level_of(const char *path) {
    SaveBlock block;
    FILE *f = fopen(path, "rb");
    if (!f)
        return -1;
    assert(fread(&block, sizeof(block), 1, f) == 1);
    fclose(f);
    return block.party_characters[0].level;
}

static SaveBackup list[BACKUPS_MAX];

/* Labels, newest first, such as "9 8 7" */
static const char *levels(void) {
    static char out[256];
    int count = backups_list(list, BACKUPS_MAX);
    out[0] = '\0';
    for (int i = 0; i < count; i++) {
        assert(strncmp(list[i].label, "Ness Lv ", 8) == 0);
        size_t len = strlen(out);
        snprintf(out + len, sizeof(out) - len, "%s%s", i ? " " : "", list[i].label + 8);
    }
    return out;
}

static void expect(const char *want) {
    const char *got = levels();
    if (strcmp(got, want) != 0) {
        fprintf(stderr, "expected backups \"%s\", got \"%s\"\n", want, got);
        exit(1);
    }
}

/* One in-game save: two blocks, as save_game() writes them */
static void save(int level, time_t when) {
    make_image(level);
    SDL_Delay(1010); /* saves in the same second count as one */
    assert(platform_save_write(image, 0, sizeof(SaveBlock)));
    assert(platform_save_write(image, sizeof(SaveBlock), sizeof(SaveBlock)));
    struct utimbuf times = {when, when};
    assert(utime(profile.save, &times) == 0);
}

static void start(const char *dir) {
    char path[64];
    make_dir(dir);
    snprintf(path, sizeof(path), "%s/", dir);
    assert(profile_paths(&profile, GAME_EARTHBOUND, path));
    snprintf(profile.save, sizeof(profile.save), "%searthbound.srm", path);
    snprintf(profile.states, sizeof(profile.states), "%ssavestate.bin", path);
    platform_save_set_path(profile.save);
}

/* Run by itself, because the game saves nothing more after it. A link that leads
 * to itself is there and can't be opened, like a file that another program holds. */
static int test_unreadable(void) {
#ifndef _WIN32
    platform_headless = true; /* no message box */
    start("u");
    put("u/kept.srm", 7, time(NULL));
    assert(symlink("earthbound.srm", profile.save) == 0);
    unsigned char byte;
    assert(platform_save_read(&byte, 0, 1) == 0);
    assert(!platform_save_write(image, 0, sizeof(image)));
    /* It can be read again: still nothing is written over it in this run */
    assert(rename("u/kept.srm", profile.save) == 0);
    assert(platform_save_read(&byte, 0, 1) == 1);
    assert(!platform_save_write(image, 0, 1) && level_of(profile.save) == 7);
#endif
    puts("A save that can't be read is left alone");
    return 0;
}

int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "unreadable"))
        return test_unreadable();

    assert(update_is_newer("v0.10.0", "0.9.9") && update_is_newer("1.0.0", "v0.9.9"));
    assert(!update_is_newer("0.6.1", "0.6.1") && !update_is_newer("0.6.0", "0.6.1"));
    assert(!update_is_newer("", "0.6.1") && !update_is_newer("0.7", "0.6.1") && !update_is_newer("0.7.0-rc", "0.6.1"));

    /* Local noon, so that a day's saves share a date */
    time_t now = time(NULL);
    struct tm noon = *localtime(&now);
    noon.tm_hour = 12;
    noon.tm_min = noon.tm_sec = 0;
    noon.tm_isdst = -1;
    const time_t day = mktime(&noon) - 30 * DAY;

    /* Each save keeps the one before it, whole */
    start("a");
    assert(backups_enabled());
    save(1, day);
    expect("");
    save(2, day + 60);
    expect("1");
    save(3, day + 120);
    expect("2 1");
    assert(level_of(profile.save) == 3);

    /* Going back keeps the save from now, and stops this run from saving */
    assert(!backups_restore("../earthbound.srm") && !backups_restore("earthbound-2000-01-01-000000.srm"));
    expect("2 1");
    assert(platform_save_write(image, 0, 1));
    assert(backups_restore(list[1].file));
    assert(level_of(profile.save) == 1);
    expect("3 2 1");
    assert(!platform_save_write(image, 0, 1) && level_of(profile.save) == 1);

    /* The same save twice makes one copy */
    assert(backups_keep_current());
    expect("3 2 1");

    /* Five newest, and the last of each of ten days */
    start("b");
    for (int d = 0; d < 14; d++)
        for (int i = 0; i < 3; i++) {
            put(profile.save, d * 3 + i + 1, day + d * DAY + i * 60);
            assert(backups_keep_current());
        }
    expect("42 41 40 39 38 36 33 30 27 24 21 18 15");
    /* An old save that is current again is kept too */
    put(profile.save, 99, day - 9 * DAY);
    assert(backups_keep_current());
    expect("42 41 40 39 38 36 33 30 27 24 21 18 15 99");

    /* Two saves dated the same second, and a blank one */
    start("c");
    put(profile.save, 1, day);
    assert(backups_keep_current());
    put(profile.save, 2, day);
    assert(backups_keep_current());
    expect("2 1");
    put(profile.save, 0, day + 5);
    assert(backups_keep_current());
    expect("2 1");

    /* Export copies the save, import keeps the one it replaces */
    char label[48], file[64];
    bool redux = true;
    start("t");
    assert(!save_export("t/out.srm")); /* nothing saved yet */
    put(profile.save, 30, day);
    assert(save_export("t/out.srm") && level_of("t/out.srm") == 30);
    put(profile.save, 40, day + 5);
    assert(save_import_check("t/out.srm", label, sizeof(label), &redux) && !strcmp(label, "Ness Lv 30") && !redux);
    assert(save_import("t/out.srm") && level_of(profile.save) == 30);
    expect("40");
    make_image(50);
    ((SaveBlock *)image)->padding[REDUX_SAVE_NAMES] = 'N' + 0x30;
    FILE *f = fopen("t/redux.srm", "wb");
    assert(f && fwrite(image, 1, sizeof(image), f) == sizeof(image) && fclose(f) == 0);
    assert(save_import_check("t/redux.srm", label, sizeof(label), &redux) && redux);
    f = fopen("t/short.srm", "wb");
    assert(f && fwrite(image, 1, 4000, f) == 4000 && fclose(f) == 0);
    assert(!save_import("t/short.srm") && !save_import("t/missing.srm") && level_of(profile.save) == 30);
    put("t/empty.srm", 0, day);
    assert(!save_import("t/empty.srm") && level_of(profile.save) == 30);
    save_export_name(file, sizeof(file));
    assert(!strncmp(file, "SaturnValley-EarthBound-20", 26) && strlen(file) == 38);

    /* No backup folder can be made: the save still happens, going back doesn't */
    start("d");
    put("d/backups", 1, day);
    put(profile.save, 1, day);
    assert(!backups_keep_current());

    /* Windows: a new release in a new folder finds the save of the newest old one */
    make_dir("games");
    make_dir("games/new");
    const char *const olds[] = {"games/0.6.0", "games/0.6.1", "games/other"};
    for (int i = 0; i < 3; i++) {
        char path[64];
        make_dir(olds[i]);
        snprintf(path, sizeof(path), "%s/earthbound.srm", olds[i]);
        put(path, 10 + i, day + i * 60);
        snprintf(path, sizeof(path), "%s/SaturnValley.exe", olds[i]);
        if (i < 2)
            put(path, 1, day);
    }
    put("games/0.6.1/savestate.bin.slot2.1", 5, day);
    start("e");
    backups_carry_over("games/new/");
    assert(level_of(profile.save) == 11 && level_of("games/0.6.1/earthbound.srm") == 11);
    assert(level_of("e/savestate.bin.slot2.1") == 5);
    struct stat info;
    assert(stat(profile.save, &info) == 0 && info.st_mtime == day + 60);

    /* A save copied next to the game by hand wins over the neighbours. A blank
     * file from a first start doesn't count as a save. */
    start("f");
    put(profile.save, 0, now);
    put("games/new/earthbound.srm", 20, day);
    backups_carry_over("games/new/");
    assert(level_of(profile.save) == 20);
    expect("");
    /* Once there is a save here, a newer one there only joins the backups */
    put("games/new/earthbound.srm", 21, day + 60);
    backups_carry_over("games/new/");
    assert(level_of(profile.save) == 20);
    expect("21");
    put("games/new/earthbound.srm", 19, day - 60);
    backups_carry_over("games/new/");
    expect("21");
    /* A save deleted in the game stays deleted */
    put(profile.save, 0, now);
    put("games/new/earthbound.srm", 20, day);
    backups_carry_over("games/new/");
    assert(level_of(profile.save) == 0);

    puts("Save backups, going back and carry-over passed");
    return 0;
}
