/* EarthBound's work RAM as the achievements know it, read from this port's own
 * variables (see sdl2_achievements.h).
 *
 * Achievements name SNES addresses. The port keeps the same values in structs of
 * its own, often in narrower fields, so this table says where each one is now.
 * It lists only values that mean the same here as on the SNES. Anything else is
 * reported as missing, and achievements that need it are switched off: that is
 * better than unlocking one by mistake. Addresses count from $7E0000 and come
 * from the disassembly's RAM map (ram.asm, US version). */

#include "sdl2_achievements_memory.h"

#include <SDL.h>
#include <stddef.h>
#include "core/math.h"
#include "core/memory.h"
#include "entity/entity.h"
#include "game/audio.h"
#include "game/battle.h"
#include "game/display_text.h"
#include "game/door.h"
#include "game/game_state.h"
#include "game/map_loader.h"
#include "game/overworld.h"
#include "game/window.h"
#include "snes/ppu.h"

#if SDL_BYTEORDER != SDL_LIL_ENDIAN
#error "The table reads the port's variables as little-endian bytes"
#endif

typedef struct {
    uint32_t address;      /* of the first element */
    uint16_t size;         /* bytes the SNES gives an element */
    uint16_t stride;       /* from one element to the next */
    uint16_t count;
    const void *data;      /* the port's first element */
    uint8_t native_size;   /* a narrower one is extended */
    uint8_t is_signed;     /* with its sign, so -1 stays -1 */
    uint16_t native_stride;
    uint16_t add;          /* the port keeps an offset, the SNES an address */
} Range;

#define IS_SIGNED(x) _Generic((x), int8_t: 1, int16_t: 1, int32_t: 1, default: 0)
/* The same bytes in both */
#define SAME(addr, x) {addr, 1, 1, (uint16_t)sizeof(x), &(x), 1, 0, 1, 0}
/* One value */
#define VALUE(addr, bytes, x) {addr, bytes, bytes, 1, &(x), sizeof(x), IS_SIGNED(x), sizeof(x), 0}
#define WORD(addr, x) VALUE(addr, 2, x)
#define BYTE(addr, x) VALUE(addr, 1, x)
/* An array of words, whatever the port keeps */
#define WORDS(addr, x) \
    {addr, 2, 2, SDL_arraysize(x), &(x)[0], sizeof((x)[0]), IS_SIGNED((x)[0]), sizeof((x)[0]), 0}
/* Always 0: nothing there in the port */
#define ZERO(addr, bytes) {addr, 1, 1, bytes, NULL, 1, 0, 1, 0}
/* A field of each open window */
#define WINDOW(field, bytes, x) \
    {0x8650 + (field), bytes, 82, MAX_WINDOWS, &win.windows[0].x, sizeof(win.windows[0].x), \
     IS_SIGNED(win.windows[0].x), sizeof(WindowInfo), 0}

enum {
    BATTLERS = 0x9FAC,
    OPEN_WINDOWS = 0x88E4,
    OPEN_WINDOW_COUNT = 53,
};

/* In order of address */
static const Range ranges[] = {
    BYTE(0x0002, core.frame_counter),
    BYTE(0x000D, ppu.inidisp),
    BYTE(0x000F, ppu.bgmode),
    WORD(0x0024, rng_state.a),
    WORD(0x0026, rng_state.b),
    WORD(0x0065, core.pad1_held),
    WORD(0x0069, core.pad1_autorepeat),
    WORD(0x006D, core.pad1_pressed),
    WORD(0x007B, ow.demo_recording_flags),
    WORD(0x0081, ow.demo_frames_left),
    VALUE(0x00A7, 4, core.play_timer),
    WORD(0x0A34, ow.player_has_done_something_this_frame),
    WORDS(0x0A62, entities.script_table),
    WORDS(0x0B8E, entities.abs_x),
    WORDS(0x0BCA, entities.abs_y),
    WORDS(0x0C06, entities.abs_z),
    WORDS(0x0C42, entities.frac_x),
    WORDS(0x0C7E, entities.frac_y),
    WORDS(0x0CBA, entities.frac_z),
    WORDS(0x0CF6, entities.delta_x),
    WORDS(0x0D32, entities.delta_y),
    WORDS(0x0D6E, entities.delta_z),
    WORDS(0x0DAA, entities.delta_frac_x),
    WORDS(0x0DE6, entities.delta_frac_y),
    WORDS(0x0E22, entities.delta_frac_z),
    WORDS(0x10F2, entities.animation_frame),
    WORDS(0x1A86, entities.moving_directions),
    WORD(0x2890, ow.player_has_moved_since_map_load),
    WORDS(0x28DA, entities.obstacle_flags),
    WORDS(0x2AF6, entities.directions),
    WORDS(0x2B32, entities.movement_speeds),
    WORDS(0x2BAA, entities.surface_flags),
    WORDS(0x2C22, entities.walking_styles),
    WORDS(0x2C5E, entities.pathfinding_states),
    WORDS(0x2C9A, entities.npc_ids),
    WORDS(0x2CD6, entities.sprite_ids),
    WORDS(0x2D12, entities.enemy_ids),
    WORDS(0x2D4E, entities.enemy_spawn_tiles),
    WORDS(0x3186, entities.weak_enemy_value),
    WORD(0x436C, ow.debug_flag),
    WORD(0x438A, ow.current_teleport_destination_x),
    WORD(0x438C, ow.current_teleport_destination_y),
    WORD(0x438E, ml.current_sector_attributes),
    WORD(0x4676, dr.wipe_palettes_on_map_load),
    WORD(0x4A5C, ow.overworld_enemy_count),
    WORD(0x4A5E, ow.overworld_enemy_maximum),
    WORD(0x4A60, ow.magic_butterfly_spawned),
    WORD(0x4A66, ow.show_npc_flag),
    WORD(0x4A6C, ow.enemy_spawn_encounter_id),
    WORD(0x4A8C, bt.current_battle_group),
    WORD(0x4DB6, bt.touched_enemy),
    WORD(0x4DBA, ow.enemy_has_been_touched),
    WORD(0x4DBC, bt.battle_initiative),
    WORD(0x4DC2, ow.battle_mode),
    WORD(0x4DC4, bt.party_members_alive_overworld),
    WORD(0x5D56, ow.player_movement_flags),
    WORD(0x5D58, ow.player_intangibility_frames),
    WORD(0x5D5C, ow.last_sector_x),
    WORD(0x5D5E, ow.last_sector_y),
    WORD(0x5D60, ow.battle_swirl_countdown),
    WORD(0x5D62, ow.interacting_npc_id),
    WORDS(0x5D66, ow.overworld_damage_countdown_frames),
    WORD(0x5D74, ow.input_disable_frame_counter),
    WORD(0x5D76, ow.current_leader_direction),
    WORDS(0x5D8C, ow.hp_alert_shown),
    WORD(0x5D98, ow.overworld_status_suppression),
    WORD(0x5D9A, ow.pending_interactions),
    WORD(0x5D9C, ow.mushroomization_timer),
    WORD(0x5D9E, ow.mushroomization_modifier),
    WORD(0x5DA0, ow.mushroomized_walking_flag),
    WORD(0x5DBC, dr.door_found),
    WORD(0x5DBE, dr.door_found_type),
    WORD(0x5DC0, ow.current_queued_interaction_type),
    WORD(0x5DC2, dr.using_door),
    WORD(0x5DC4, ow.stairs_direction),
    WORD(0x5DC6, ow.escalator_entrance_direction),
    WORD(0x5DCA, ow.auto_movement_direction),
    WORD(0x5DD4, ml.current_map_music_track),
    WORD(0x5DD6, ml.next_map_music_track),
    WORD(0x5DD8, ow.disable_music_changes),
    WORD(0x5DDA, ml.do_map_music_fade),
    VALUE(0x5DDE, 4, ow.map_object_text),
    WORD(0x5E02, ow.current_queued_interaction),
    WORD(0x5E04, ow.next_queued_interaction),
    WINDOW(6, 2, x),
    WINDOW(8, 2, y),
    WINDOW(10, 2, width),
    WINDOW(12, 2, height),
    WINDOW(14, 2, text_x),
    WINDOW(16, 2, text_y),
    WINDOW(18, 1, number_padding),
    WINDOW(23, 4, working_memory),
    WINDOW(27, 4, argument_memory),
    WINDOW(31, 2, secondary_memory),
    WINDOW(51, 2, menu_page_number),
    WORD(0x8958, *(const int8_t *)&win.current_focus_window), /* 0xFF is none */
    BYTE(0x89C9, ow.render_hppp_windows),
    WORD(0x89CA, win.battle_menu_current_character_id),
    BYTE(0x9622, dt.instant_printing),
    WORD(0x9625, dt.selected_text_speed),
    WORD(0x9643, bt.battle_mode_flag),
    WORD(0x9645, dt.text_prompt_waiting_for_input),
    WORD(0x964B, dt.text_speed_based_wait),
    WORD(0x964D, dt.blinking_triangle_flag),
    WORD(0x964F, dt.text_sound_mode),
    WORD(0x9658, dt.attacker_enemy_id),
    WORD(0x965A, dt.target_enemy_id),
    BYTE(0x9695, bt.half_hppp_meter_speed),
    BYTE(0x9696, fastest_hppp_meter_speed),
    BYTE(0x9697, bt.disable_hppp_rolling),
    WORD(0x9698, bt.hppp_meter_flipout_mode),
    SAME(0x97F5, game_state),
    SAME(0x99CE, party_characters),
    SAME(0x9C08, event_flags),
    WORD(0x9C88, dt.current_interacting_event_flag),
    BYTE(0x9D11, dt.citem),
    VALUE(0x9D12, 4, dt.cnum),
    WORD(0x9D1F, ow.respawn_x),
    WORD(0x9D21, ow.respawn_y),
    WORD(0x9E35, ow.spawning_travelling_photographer_id),
    WORD(0x9E54, ow.dad_phone_timer),
    WORD(0x9E56, ow.dad_phone_queued),
    WORD(0x9F33, ow.bubble_monkey_mode),
    WORD(0x9F3F, ow.psi_teleport_destination),
    WORD(0x9F41, ow.psi_teleport_style),
    WORD(0x9F43, ow.psi_teleport_state),
    WORD(0x9F6F, ow.possessed_player_count),
    WORD(0x9F71, ow.pajama_flag),
    WORD(0x9F8A, bt.enemies_in_battle),
    WORDS(0x9F8C, bt.enemies_in_battle_ids),
    SAME(BATTLERS, bt.battlers_table),
    ZERO(BATTLERS + BATTLER_COUNT * 78, (32 - BATTLER_COUNT) * 78), /* never used, on the SNES either */
    VALUE(0xA96C, 4, bt.battler_target_flags),
    {0xA970, 2, 2, 1, &bt.current_attacker, 2, 0, 2, BATTLERS},
    {0xA972, 2, 2, 1, &bt.current_target, 2, 0, 2, BATTLERS},
    VALUE(0xA974, 4, bt.battle_exp_scratch),
    WORD(0xA978, bt.battle_money_scratch),
    WORD(0xA97A, bt.giygas_phase),
    BYTE(0xA97C, bt.battle_item_used),
    BYTE(0xA97D, bt.battle_menu_user),
    BYTE(0xA97E, bt.battle_menu_param1),
    WORD(0xA97F, bt.battle_menu_selected_action),
    BYTE(0xA981, bt.battle_menu_targetting),
    BYTE(0xA982, bt.battle_menu_selected_target),
    WORD(0xAA0C, bt.highest_enemy_level_in_battle),
    WORD(0xAA0E, bt.special_defeat),
    WORD(0xAA10, bt.item_dropped),
    WORD(0xAA12, bt.mirror_enemy),
    SAME(0xAA14, bt.mirror_battler_backup),
    WORD(0xAA62, bt.mirror_turn_timer),
    WORDS(0xAA64, bt.party_members_with_selected_actions),
    WORD(0xAA8E, bt.is_smaaaash_attack),
    WORD(0xAA90, bt.enemy_performing_final_attack),
    WORD(0xAA92, bt.skip_death_text_and_cleanup),
    WORD(0xAA94, bt.shield_has_nullified_damage),
    WORD(0xAA96, bt.damage_is_reflected),
    SAME(0xAA98, bt.used_enemy_letters),
    WORD(0xAAB4, bt.current_battle_sprites_allocated),
    WORDS(0xAABE, bt.current_battle_sprite_enemy_ids),
    WORD(0xAD56, bt.num_battlers_in_front_row),
    WORD(0xAD58, bt.num_battlers_in_back_row),
    WORD(0xAD8C, bt.vertical_shake_duration),
    WORD(0xAD94, bt.shake_duration),
    WORD(0xAD9E, bt.green_flash_duration),
    WORD(0xADA0, bt.red_flash_duration),
    WORD(0xADA4, bt.hp_pp_box_blink_duration),
    WORD(0xADA6, bt.hp_pp_box_blink_target),
    WORD(0xADA8, bt.reflect_flash_duration),
    BYTE(0xB4A1, current_save_slot),
    WORD(0xB4B6, ow.disabled_transitions),
    WORDS(0xB511, ow.delivery_attempts),
    WORDS(0xB525, ow.delivery_timers),
    WORD(0xB53B, audio_state.current_music_track),
    WORD(0xB549, ow.enable_auto_sector_music_changes),
};

/* OPEN_WINDOW_TABLE: for each window ID, its place in the list or -1 */
static uint8_t open_window_byte(uint32_t offset) {
    int16_t place = -1;
    for (int i = 0; i < MAX_WINDOWS; i++)
        if (win.windows[i].active && win.windows[i].id == offset / 2)
            place = (int16_t)i;
    return (uint8_t)((uint16_t)place >> (offset % 2 * 8));
}

static bool range_byte(const Range *r, uint32_t offset, uint8_t *out) {
    const uint32_t index = offset / r->stride, at = offset % r->stride;
    if (index >= r->count || at >= r->size)
        return false;
    if (!r->data) {
        *out = 0;
        return true;
    }
    const uint8_t *value = (const uint8_t *)r->data + (size_t)index * r->native_stride;
    if (r->add) {
        const uint16_t sum = (uint16_t)(value[0] + value[1] * 256 + r->add);
        *out = (uint8_t)(sum >> (at * 8));
    } else if (at < r->native_size) {
        *out = value[at];
    } else {
        *out = r->is_signed && (value[r->native_size - 1] & 0x80) ? 0xFF : 0;
    }
    return true;
}

bool achievements_memory_byte(uint32_t address, uint8_t *out) {
    if (address - OPEN_WINDOWS < OPEN_WINDOW_COUNT * 2) {
        *out = open_window_byte(address - OPEN_WINDOWS);
        return true;
    }
    /* The last range that starts at or before the address. The windows' fields
     * interleave, so look back over them too. */
    size_t low = 0, high = SDL_arraysize(ranges);
    while (low < high) {
        const size_t middle = (low + high) / 2;
        if (ranges[middle].address <= address)
            low = middle + 1;
        else
            high = middle;
    }
    while (low--) {
        const Range *r = &ranges[low];
        if (range_byte(r, address - r->address, out))
            return true;
        if (r->stride == r->size)
            return false;
    }
    return false;
}

uint32_t achievements_memory_read(uint32_t address, uint8_t *buffer, uint32_t size) {
    uint32_t n = 0;
    while (n < size && achievements_memory_byte(address + n, &buffer[n]))
        n++;
    return n;
}
