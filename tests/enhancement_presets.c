/* Run from the repository root. Never use the player's SDL profile. */
#define SDL_MAIN_HANDLED
#include "../port/unix/platform/sdl2_settings.c"
#include <assert.h>

GameProfile profile;
bool platform_headless = true;
static int instant;
void platform_video_apply_setting(int id) {
    if (id == SETTING_FASTER_TEXT)
        instant = settings_get(SETTING_FASTER_TEXT);
}
bool bindings_load_line(const char *section, const char *key, const char *value) {
    return false;
}
void bindings_save(FILE *file) {}

int main(void) {
    settings_init();
    assert(settings_preset() == PRESET_ORIGINAL);
    strcpy(path, ".git/preset-test.ini");
    for (int run = 0; run <= 1; ++run) {
        for (int fast = 0; fast <= 1; ++fast) {
            FILE *file = fopen(path, "w");
            assert(file);
            fprintf(file, "[gameplay]\nrun_button=%d\nfaster_text=%d\n", run, fast);
            fclose(file);
            settings_reset_defaults();
            load();
            assert(settings_get(SETTING_RUN_BUTTON) == run);
            assert(settings_get(SETTING_FASTER_TEXT) == fast);
            assert(settings_preset() == (run != fast ? PRESET_CUSTOM :
                                         run ? PRESET_ENHANCED : PRESET_ORIGINAL));
            settings_set(SETTING_MASTER_VOLUME, 37);
            settings_apply_preset(PRESET_ORIGINAL);
            assert(settings_preset() == PRESET_ORIGINAL);
            settings_apply_preset(PRESET_ENHANCED);
            assert(instant == 1);
            settings_reset_defaults();
            load();
            assert(settings_preset() == PRESET_ENHANCED);
            settings_set(SETTING_RUN_BUTTON, 0);
            settings_reset_defaults();
            load();
            assert(settings_preset() == PRESET_CUSTOM);
            assert(settings_get(SETTING_FASTER_TEXT) == 1);
            settings_apply_preset(PRESET_ORIGINAL);
            assert(instant == 0);
            settings_reset_defaults();
            load();
            assert(settings_preset() == PRESET_ORIGINAL);
            assert(settings_get(SETTING_MASTER_VOLUME) == 37);
        }
    }
    assert(!settings_get(SETTING_SKIP_REMINDER_CALLS));
    assert(!settings_get(SETTING_EXPANDED_TRAVEL));
    settings_apply_preset(PRESET_REDUX);
    settings_reset_defaults();
    load();
    assert(settings_preset() == PRESET_REDUX);
    assert(settings_get(SETTING_SKIP_REMINDER_CALLS));
    assert(settings_get(SETTING_EXPANDED_TRAVEL));
    assert(settings_get(SETTING_CONTEXT_ACTION) && settings_get(SETTING_EQUIP_GOODS));
    settings_apply_preset(PRESET_ENHANCED);
    assert(!settings_get(SETTING_CONTEXT_ACTION) && !settings_get(SETTING_EQUIP_GOODS));
    for (int mask = 0; mask < 2048; ++mask) {
        settings_set(SETTING_RUN_BUTTON, mask & 1);
        settings_set(SETTING_FASTER_TEXT, (mask >> 1) & 1);
        settings_set(SETTING_CONTEXT_ACTION, (mask >> 2) & 1);
        settings_set(SETTING_EQUIP_GOODS, (mask >> 3) & 1);
        settings_set(SETTING_SKIP_REMINDER_CALLS, (mask >> 4) & 1);
        settings_set(SETTING_EXPANDED_TRAVEL, (mask >> 5) & 1);
        settings_set(SETTING_BATTLE_SPRITES, (mask >> 6) & 1);
        settings_set(SETTING_DEFENDER_GUTS, (mask >> 8) & 1);
        settings_set(SETTING_ENEMY_CRYING, (mask >> 9) & 1);
        settings_set(SETTING_BRAIN_STONE, (mask >> 10) & 1);
        settings_set(SETTING_SPEAKER_NAMES, (mask >> 7) & 1);
        settings_reset_defaults();
        load();
        assert(settings_get(SETTING_DEFENDER_GUTS) == ((mask >> 8) & 1));
        assert(settings_get(SETTING_ENEMY_CRYING) == ((mask >> 9) & 1));
        assert(settings_get(SETTING_BRAIN_STONE) == ((mask >> 10) & 1));
        assert(settings_preset() == (mask == 0 ? PRESET_ORIGINAL :
                                     mask == 3 ? PRESET_ENHANCED :
                                     mask == 2047 ? PRESET_REDUX : PRESET_CUSTOM));
    }
    return 0;
}
