/* Run from the repository root. Never use the player's SDL profile.
 * gcc -Isrc -Isrc/include -Iport/unix/platform $(sdl2-config --cflags) tests/enhancement_settings.c $(sdl2-config --libs) -o enhancement_settings */
#define SDL_MAIN_HANDLED
#include "../port/unix/platform/sdl2_settings.c"
#include <assert.h>
#include <unistd.h>

GameProfile profile;
bool platform_headless = true;
void platform_video_apply_setting(int id) { (void)id; }
bool bindings_load_line(const char *section, const char *key, const char *value) {
    (void)section; (void)key; (void)value;
    return false;
}
void bindings_save(FILE *file) { (void)file; }
void bindings_load_done(void) {}

/* The only optional gameplay changes the Enhancements and Controls tabs offer. */
static const SettingId kept[] = {
    SETTING_RUN_BUTTON, SETTING_FASTER_TEXT, SETTING_CONTEXT_ACTION, SETTING_SKIP_REMINDER_CALLS,
    SETTING_FINISH_TEXT, SETTING_PAUSE_WHEN_AWAY, SETTING_ENDLESS_RUN,
    SETTING_FASTER_DOORS, SETTING_HIDE_BARS, SETTING_ORIGINAL_TITLE, SETTING_RUN_SPEED,
    SETTING_HARD_MODE, SETTING_REDUX_RUN, SETTING_NO_HOMESICKNESS, SETTING_AUTOSAVE,
};
#define KEPT (sizeof(kept) / sizeof(kept[0]))

/* Some are only for Redux and Run button is not, so ask in the right game. */
static int saved(SettingId id) {
    settings_set_redux(id == SETTING_REDUX_RUN || id == SETTING_ENDLESS_RUN || id == SETTING_HIDE_BARS || id == SETTING_ORIGINAL_TITLE);
    int value = settings_get(id);
    settings_set_redux(false);
    return value;
}

int main(void) {
    settings_init();
    /* Linked worktrees have a .git file. Reserve a unique scratch path
     * in the test working directory, including for concurrent runs. */
    strcpy(path, "enhancement-test-XXXXXX");
    int fd = mkstemp(path);
    if (fd < 0 || close(fd) != 0)
        return 1;

    /* Exactly these, Start pauses and Rewind (both on) are there. These and every cheat start off. */
    size_t shown = 0;
    for (int i = 0; i < SETTING_COUNT; ++i) {
        const SettingInfo *info = settings_info((SettingId)i);
        if (info->tab && strcmp(info->tab, "Cheats") == 0)
            assert(info->def == 0);
        if (i != SETTING_START_PAUSE && i != SETTING_REWIND && info->tab && strncmp(info->key, "gameplay.", 9) == 0) {
            bool listed = false;
            for (size_t k = 0; k < KEPT; ++k)
                listed |= kept[k] == (SettingId)i;
            assert(listed);
            assert(info->def == 0);
            ++shown;
        }
    }
    assert(shown == KEPT);

    /* Each one loads from its own key. Keys of removed options (older
     * profiles) are ignored and dropped on the next save. */
    for (unsigned mask = 0; mask < (1u << KEPT); ++mask) {
        FILE *file = fopen(path, "w");
        assert(file);
        fprintf(file, "[gameplay]\nrun_button=%u\nfaster_text=%u\ncontext_action=%u\n"
                      "skip_reminder_calls=%u\nfinish_text=%u\npause_when_away=%u\n"
                      "endless_run=%u\nfaster_doors=%u\nhide_bars=%u\noriginal_title=%u\nrun_speed=%u\nhard_mode=%u\nredux_run=%u\n"
                      "no_homesickness=%u\nautosave=%u\n"
                      "equip_goods=1\nexpanded_travel=1\n"
                      "battle_sprites=1\nspeaker_names=1\ndefender_guts=1\n"
                      "enemy_crying=1\nbrain_stone=1\n",
                mask & 1, (mask >> 1) & 1, (mask >> 2) & 1, (mask >> 3) & 1,
                (mask >> 4) & 1, (mask >> 5) & 1, (mask >> 6) & 1,
                (mask >> 7) & 1, (mask >> 8) & 1, (mask >> 9) & 1, (mask >> 10) & 1,
                (mask >> 11) & 1, (mask >> 12) & 1, (mask >> 13) & 1, (mask >> 14) & 1);
        fclose(file);
        settings_reset_defaults();
        load();
        for (size_t k = 0; k < KEPT; ++k)
            assert(saved(kept[k]) == (int)((mask >> k) & 1));
        settings_save();
        settings_reset_defaults();
        load();
        for (size_t k = 0; k < KEPT; ++k)
            assert(saved(kept[k]) == (int)((mask >> k) & 1));
    }
    settings_set(SETTING_RUN_BUTTON, !settings_get(SETTING_RUN_BUTTON));
    FILE *file = fopen(path, "r");
    assert(file);
    char line[256];
    while (fgets(line, sizeof(line), file))
        assert(!strstr(line, "equip_goods") && !strstr(line, "brain_stone"));
    fclose(file);
    remove(path);
    return 0;
}
