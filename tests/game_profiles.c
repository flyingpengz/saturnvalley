/* Run in a fresh scratch directory containing empty eb/ and redux/ folders. */
#define SDL_MAIN_HANDLED
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "platform/platform.h"
#include "sdl2_profile.h"
#include "data/asset_pack.h"
#include "sdl2_settings.h"

bool platform_headless = false;
void platform_video_apply_setting(int id) { (void)id; }
bool bindings_load_line(const char *section, const char *key, const char *value) { return false; }
void bindings_save(FILE *file) {}
void platform_save_set_path(const char *path);
void platform_savestate_set_path(const char *path);

static void select_profile(GameVariant variant) {
    assert(profile_paths(&profile, variant, variant == GAME_REDUX ? "redux/" : "eb/"));
    platform_save_set_path(profile.save);
    platform_savestate_set_path(NULL);
    settings_init();
}

static void store(int value) {
    assert(platform_save_write(&value, 0, sizeof(value)));
    for (int slot = 0; slot < 2; slot++) {
        assert(platform_savestate_begin(slot));
        assert(platform_savestate_write(slot, 0, &value, sizeof(value)));
        assert(platform_savestate_commit(slot));
    }
    settings_set(SETTING_MASTER_VOLUME, value);
}

static void verify(int value) {
    int got = 0;
    assert(platform_save_read(&got, 0, sizeof(got)) == sizeof(got) && got == value);
    platform_savestate_set_path("temporary");
    platform_savestate_set_path(NULL);
    for (int slot = 0; slot < 2; slot++) {
        got = 0;
        assert(platform_savestate_read(slot, 0, &got, sizeof(got)) == sizeof(got) && got == value);
    }
    assert(settings_get(SETTING_MASTER_VOLUME) == value);
}

int main(int argc, char **argv) {
    if (argc == 3) {
        char err[128];
        assert(asset_pack_probe(argv[1], GAME_REDUX) == ASSET_PACK_OK);
        assert(asset_pack_probe(argv[1], GAME_EARTHBOUND) == ASSET_PACK_WRONG_GAME);
        assert(asset_pack_probe(argv[2], GAME_REDUX) == ASSET_PACK_INVALID);
        game_variant = GAME_REDUX;
        assert(asset_pack_load(argv[2], err, sizeof(err)) == ASSET_PACK_INVALID);
        assert(asset_pack_load(argv[1], err, sizeof(err)) == ASSET_PACK_OK);
        game_variant = GAME_EARTHBOUND;
    }
    assert(!profile_paths(&profile, GAME_REDUX, NULL));
    assert(!profile_paths(&profile, GAME_REDUX, ""));
    assert(!profile_paths(&profile, GAME_REDUX, "missing-separator"));
    select_profile(GAME_EARTHBOUND);
    assert(!strcmp(profile.save, "earthbound.srm") && !strcmp(profile.states, "savestate.bin"));
    assert(!strcmp(profile.snapshots, "snaps") && !strcmp(profile.pack, "eb/assets.svpack"));
    /* Refuse a nonempty working directory, even if run by hand. */
    if (fopen(profile.save, "rb") || fopen("savestate.bin.0", "rb") ||
        fopen("savestate.bin.1", "rb") || fopen(profile.settings, "rb") ||
        fopen("redux/settings.ini", "rb") || fopen("redux/savestate.bin.1", "rb"))
        return 2;
    store(37);
    select_profile(GAME_REDUX);
    assert(!strcmp(profile.pack, "redux/assets.svpack") && !strcmp(profile.mods, "redux/mods"));
    assert(!strcmp(profile.snapshots, "redux/snaps"));
    int dummy;
    assert(!platform_save_read(&dummy, 0, sizeof(dummy)));
    assert(!platform_savestate_read(0, 0, &dummy, sizeof(dummy)));
    assert(settings_get(SETTING_MASTER_VOLUME) == 100);
    store(61);
    select_profile(GAME_EARTHBOUND);
    verify(37);
    store(42);
    select_profile(GAME_REDUX);
    verify(61);
    puts("Independent saves, both quick-state slots and settings passed");
    return 0;
}
