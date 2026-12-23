/* Read a snapshot on the game thread. The Android UI never touches game
 * memory, PPU state or the decompression scratch space used by gameplay. */
#ifdef __ANDROID__
#include <SDL.h>
#include <jni.h>
#include <string.h>
#include "sdl2_settings.h"
#include "sdl2_menu.h"
#include "core/decomp.h"
#include "core/mode_stack.h"
#include "data/assets.h"
#include "entity/buffer_layout.h"
#include "game/game_state.h"
#include "game/inventory.h"
#include "game/position_buffer.h"
#include "game/text.h"
#include "game/town_map.h"
#include "game/qol.h"
#include "game_main.h"
#include "platform/platform.h"
#include "include/binary.h"

enum { WIDTH = 256, HEIGHT = 224, PARTY_STRIDE = 9 };
static uint16_t pending_aux;

bool android_call(const char *method, bool flag, const char *text) {
    JNIEnv *env = SDL_AndroidGetJNIEnv();
    if (!env || (*env)->PushLocalFrame(env, 8) < 0) return false;
    bool ok = false;
    jobject game = SDL_AndroidGetActivity();
    jclass cls = game ? (*env)->GetObjectClass(env, game) : NULL;
    jmethodID id = cls ? (*env)->GetMethodID(env, cls, method, "(ZLjava/lang/String;)V") : NULL;
    jstring arg = id ? (*env)->NewStringUTF(env, text) : NULL;
    if (arg) {
        (*env)->CallVoidMethod(env, game, id, (jboolean)flag, arg);
        ok = true;
    }
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        ok = false;
    }
    (*env)->PopLocalFrame(env, NULL);
    if (!ok) SDL_Log("Activity call failed: %s", method);
    return ok;
}

uint16_t companion_take_aux(void) {
    uint16_t result = pending_aux;
    pending_aux = 0;
    return result;
}

static jint rgb(unsigned color) {
    return 0xff000000u | (((color & 31) * 255 / 31) << 16) |
        ((((color >> 5) & 31) * 255 / 31) << 8) | (((color >> 10) & 31) * 255 / 31);
}

static int pixel(const uint8_t *tile, int x, int y) {
    const uint8_t *p = tile + 2 * (y & 7);
    int bit = 7 - (x & 7);
    return ((p[0] >> bit) & 1) | (((p[1] >> bit) & 1) << 1) |
           (((p[16] >> bit) & 1) << 2) | (((p[17] >> bit) & 1) << 3);
}

/* Same placement list and event gates as render_town_map_icons. The handheld
 * view keeps signs steady and draws its own moving marker above them. */
static void sign(jint *pixels, const uint8_t *tiles, size_t bytes, const uint8_t *entry) {
    const uint8_t *ptrs = ASSET_DATA(ASSET_TOWN_MAPS_ICON_SPRITEMAP_PTRS_BIN);
    const uint8_t *sprites = ASSET_DATA(ASSET_TOWN_MAPS_ICON_SPRITEMAPS_BIN);
    const uint8_t *pal = ASSET_DATA(ASSET_TOWN_MAPS_ICON_PAL);
    size_t index = 2 * entry[2];
    if (!ptrs || !sprites || !pal || index + 2 > ASSET_SIZE(ASSET_TOWN_MAPS_ICON_SPRITEMAP_PTRS_BIN)) return;
    uint16_t ptr = read_u16_le(ptrs + index);
    if (ptr < 0xf203) return;
    size_t base = ptr - 0xf203, off = base;
    for (int piece = 0; piece < 128 && off + 5 <= ASSET_SIZE(ASSET_TOWN_MAPS_ICON_SPRITEMAPS_BIN); piece++) {
        const uint8_t *s = sprites + off;
        if (s[0] == 0x80) {
            off = base + read_u16_le(s+1);
            continue;
        }
        int size = (s[4] & 1) ? 16 : 8;
        int attr = s[2];
        for (int j = 0; j < size; j++) {
            int y = entry[1] + (int8_t)s[0] + j;
            if (y < 0 || y >= HEIGHT) continue;
            for (int i = 0; i < size; i++) {
                int x = entry[0] + (int8_t)s[3] + i;
                if (x < 0 || x >= WIDTH) continue;
                int tx = (attr & 64) ? size - 1 - i : i;
                int ty = (attr & 128) ? size - 1 - j : j;
                int tile = s[1] + ((attr & 1) << 8) + tx/8 + 16*(ty/8);
                if (32u * (tile + 1) > bytes) continue;
                int color = pixel(tiles + 32 * tile, tx, ty);
                size_t offset = 2 * (color + 16 * ((attr >> 1) & 7));
                if (color && offset + 2 <= ASSET_SIZE(ASSET_TOWN_MAPS_ICON_PAL))
                    pixels[y * WIDTH + x] = rgb(read_u16_le(pal + offset));
            }
        }
        if (s[4] & 128) break;
        off += 5;
    }
}

static unsigned signs(int id, jint *pixels) {
    const uint8_t *entries = ASSET_DATA(ASSET_TOWN_MAPS_ICON_PLACEMENT_BIN);
    const uint8_t *labels = ASSET_DATA(ASSET_TOWN_MAPS_LABEL_GFX_LZHAL);
    if (!entries || !labels) return 0;
    size_t length = ASSET_SIZE(ASSET_TOWN_MAPS_ICON_PLACEMENT_BIN);
    uint8_t tiles[0x2400];
    size_t bytes = pixels ? decomp(labels, ASSET_SIZE(ASSET_TOWN_MAPS_LABEL_GFX_LZHAL),
                                   tiles, sizeof(tiles)) : 0;
    unsigned signature = 0;
    int current = 1;
    for (size_t pos = 0; pos < length && current <= id;) {
        if (entries[pos] == 255) {
            current++;
            pos++;
            continue;
        }
        if (pos + 5 > length) break;
        if (current == id) {
            int flag = read_u16_le(entries + pos + 3);
            bool show = event_flag_get(flag & 0x7fff) == !!(flag & 0x8000);
            signature = signature * 31u + show;
            if (show && pixels) sign(pixels, tiles, bytes, entries + pos);
        }
        pos += 5;
    }
    return signature;
}

/* Redux's maps have 768 tiles; EarthBound's have 512 (town_map.c). */
enum { MAP_GFX_SIZE = 0x6000 };

/* Same 2 palettes, 32-column tilemap and planar 4bpp tiles as town_map.c.
 * Cache the bitmap on the display, transferring only the marker while moving. */
static jintArray map_pixels(JNIEnv *env, int id) {
    static uint8_t data[BUF_TOWN_MAP_GFX + MAP_GFX_SIZE];
    memset(data, 0, sizeof(data));
    int asset = ASSET_TOWN_MAPS(id - 1);
    if (!ASSET_DATA(asset) || decomp(ASSET_DATA(asset), ASSET_SIZE(asset), data, sizeof(data)) <= BUF_TOWN_MAP_GFX)
        return NULL;
    jint palette[32];
    for (int i = 0; i < 32; i++) {
        palette[i] = rgb(read_u16_le(data + i * 2));
    }
    jint *pixels = SDL_malloc(WIDTH * HEIGHT * sizeof(jint));
    if (!pixels) return NULL;
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            int entry = read_u16_le(data + BUF_TOWN_MAP_TILEMAP + 2 * (32 * (y / 8) + x / 8));
            int tile = entry & 1023;
            int row = (y & 7) ^ ((entry & 0x8000) ? 7 : 0);
            int column = (x & 7) ^ ((entry & 0x4000) ? 7 : 0);
            int index = tile < MAP_GFX_SIZE / 32 ?
                pixel(data + BUF_TOWN_MAP_GFX + tile * 32, column, row) : 0;
            if (index && (entry & 1024)) index += 16;
            pixels[y * WIDTH + x] = palette[index];
        }
    }
    signs(id, pixels);
    jintArray array = (*env)->NewIntArray(env, WIDTH * HEIGHT);
    if (array) (*env)->SetIntArrayRegion(env, array, 0, WIDTH * HEIGHT, pixels);
    SDL_free(pixels);
    return array;
}

/* First five words: map ID (-1 before obtaining it), marker x/y, run mode,
 * flags. Each party row contains five letters, HP, max HP, PP and max PP. */
static int snapshot(jint *out, bool playing) {
    /* Redux's own run is held, like the Hold option */
    out[3] = settings_used(SETTING_RUN_BUTTON) ? settings_get(SETTING_RUN_BUTTON) : 1;
    out[4] = (game_is_fast_forward() ? 1 : 0) | (qol_run_held || redux_running() ? 2 : 0) |
             (menu_is_open() ? 4 : 0);
    int count = 5;
    if (!playing) {
        out[4] = 16;
        return count;
    }
    if (!g_mode_stack.depth || g_mode_stack.mode[0] != GAME_MODE_OVERWORLD ||
        g_mode_stack.state[0].overworld.phase >= OWP_BOOT_SETUP) return count;
    int members = SDL_min(4, game_state.player_controlled_party_count);
    bool has_map = town_map_in_key_items();
    for (int i = 0; i < members; i++) {
        int id = game_state.party_members[i];
        if (id < 1 || id > TOTAL_PARTY_COUNT) continue;
        const CharStruct *c = &party_characters[id - 1];
        for (int j = 0; j < 5; j++) out[count++] = c->name[j] < 0xB0 ? eb_char_to_ascii(c->name[j]) : '?';
        out[count++] = c->current_hp;
        out[count++] = c->max_hp;
        out[count++] = c->current_pp;
        out[count++] = c->max_pp;
        if (memchr(c->items, 0xca, sizeof(c->items))) has_map = true;
    }
    if (g_mode_stack.depth == 1) out[4] |= 8;
    if (!has_map) {
        out[0] = -1;
        return count;
    }
    const uint8_t *sectors = ASSET_DATA(ASSET_DATA_PER_SECTOR_TOWN_MAP_BIN);
    size_t offset = (game_state.leader_y_coord / 128) * 96 + (game_state.leader_x_coord >> 8) * 3;
    if (sectors && offset + 2 < ASSET_SIZE(ASSET_DATA_PER_SECTOR_TOWN_MAP_BIN)) {
        int id = sectors[offset] & 15;
        if (id >= 1 && id <= 6) {
            out[0] = id;
            out[1] = sectors[offset + 1];
            out[2] = sectors[offset + 2];
        }
    }
    return count;
}

void companion_tick(bool playing) {
    static bool enabled;
    static Uint32 last;
    bool want = settings_get(SETTING_DUAL_SCREEN) != 0;
    if (!want && !enabled) return;
    Uint32 now = SDL_GetTicks();
    if (want == enabled && now - last < 125) return;
    last = now;
    JNIEnv *env = SDL_AndroidGetJNIEnv();
    if (!env || (*env)->PushLocalFrame(env, 8) < 0) return;
    jobject game = SDL_AndroidGetActivity();
    if (!game) goto done;
    jclass cls = (*env)->GetObjectClass(env, game);
    jmethodID poll = (*env)->GetMethodID(env, cls, "companionPoll", "(Z)I");
    if (!poll) goto done;
    jint status = (*env)->CallIntMethod(env, game, poll, want);
    if ((*env)->ExceptionCheck(env)) goto done;
    enabled = want;
    if (!want || status < 0) goto done;
    jint values[5 + 4 * PARTY_STRIDE] = {0};
    int count = snapshot(values, playing);
    if (!playing) {
        /* The shortcuts belong to the game */
    } else if (status & 256) menu_companion_states();
    else if (!menu_is_open()) {
        if ((status & 512) && (values[4] & 8)) pending_aux |= AUX_GOODS;
        if (status & 1024) pending_aux |= AUX_FAST_FORWARD;
        if (status & 2048) pending_aux |= AUX_TOGGLE_RUN;
    }
    jintArray data = (*env)->NewIntArray(env, count);
    if (!data) goto done;
    (*env)->SetIntArrayRegion(env, data, 0, count, values);
    jintArray pixels = NULL;
    static unsigned last_signs;
    if (values[0] > 0) {
        unsigned visible = signs(values[0], NULL);
        if (values[0] != (status & 255) || visible != last_signs) {
            pixels = map_pixels(env, values[0]);
            if (pixels) last_signs = visible;
        }
    }
    if ((*env)->ExceptionCheck(env)) goto done;
    jmethodID update = (*env)->GetMethodID(env, cls, "companionUpdate", "([I[I)V");
    if (update) (*env)->CallVoidMethod(env, game, update, data, pixels);
done:
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        SDL_Log("Companion display update failed");
    }
    (*env)->PopLocalFrame(env, NULL);
}
#endif
