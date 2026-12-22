#ifndef GAME_DIALOGUE_LAYOUT_H
#define GAME_DIALOGUE_LAYOUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define REDUX_TEXT_BASE 0xF10000u
#define REDUX_TRAILER_SIZE 24u
#define REDUX_TRAILER_V2_SIZE 28u

/* US text with alignment padding | relocated scripts | aliases | trailer.
 * v1 (preview) relocates to the fixed REDUX_TEXT_BASE. v2 appends the SNES
 * base of the region, for builds with another CCScript offset.
 * Reader offsets are relative to the start of the entire asset. */
typedef struct {
    size_t base_end, region_size, script_end, alias_count;
    uint32_t region_base;
} DialogueLayout;

static inline uint32_t dialogue_u32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static inline bool dialogue_layout(DialogueLayout *out, const uint8_t *data, size_t size, bool redux) {
    *out = (DialogueLayout){0};
    if (!data || !size || size > UINT32_MAX) return false;
    if (!redux) {
        out->base_end = out->script_end = size;
        return true;
    }
    size_t end;
    const uint8_t *t;
    uint32_t base = REDUX_TEXT_BASE;
    bool v2 = false;
    if (size >= REDUX_TRAILER_V2_SIZE && !memcmp(data + size - REDUX_TRAILER_V2_SIZE, "RDXT", 4) &&
        dialogue_u32(data + size - REDUX_TRAILER_V2_SIZE + 4) == 2) {
        end = size - REDUX_TRAILER_V2_SIZE;
        t = data + end;
        v2 = true;
        base = dialogue_u32(t + 24);
        /* Expanded banks only, and the region must end inside the 24-bit space. */
        if (base < 0xF00000u || base > 0xFFFFFFu) return false;
    } else {
        if (size < REDUX_TRAILER_SIZE) return false;
        end = size - REDUX_TRAILER_SIZE;
        t = data + end;
        if (memcmp(t, "RDXT", 4) || dialogue_u32(t + 4) != 1) return false;
    }
    size_t aliases = dialogue_u32(t + 8), count = dialogue_u32(t + 12);
    size_t start = dialogue_u32(t + 16), len = dialogue_u32(t + 20);
    if (!start || !len || !count || start >= aliases || aliases > end ||
        len != aliases - start || len > 0x1000000u - base || (end - aliases) % 8 ||
        count != (end - aliases) / 8)
        return false;
    uint32_t previous = 0;
    for (size_t i = 0; i < count; ++i) {
        const uint8_t *e = data + aliases + i * 8;
        uint32_t key = dialogue_u32(e), target = dialogue_u32(e + 4);
        bool flat_key = key >= 0x100000u && key - 0x100000u < start;
        /* Version 2: a US SNES address (bank $C0-$EF) maps to its flat offset. */
        bool snes_key = v2 && key >= 0xC00000u && key < 0xF00000u;
        bool region_target = target >= base && target - base < len;
        bool flat_target = target >= 0x100000u && target - 0x100000u < start;
        if (key <= previous || !((flat_key && region_target) || (snes_key && flat_target)))
            return false;
        previous = key;
    }
    *out = (DialogueLayout){start, len, aliases, count, base};
    return true;
}
#endif
