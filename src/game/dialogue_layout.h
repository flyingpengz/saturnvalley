#ifndef GAME_DIALOGUE_LAYOUT_H
#define GAME_DIALOGUE_LAYOUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define REDUX_TEXT_BASE 0xF10000u
#define REDUX_TRAILER_SIZE 24u

/* v1: US text with alignment padding | relocated scripts | aliases | trailer.
 * Reader offsets are relative to the start of the entire asset. */
typedef struct {
    size_t base_end, region_size, script_end, alias_count;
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
    if (size < REDUX_TRAILER_SIZE) return false;
    size_t end = size - REDUX_TRAILER_SIZE;
    const uint8_t *t = data + end;
    if (memcmp(t, "RDXT", 4) || dialogue_u32(t + 4) != 1) return false;
    size_t aliases = dialogue_u32(t + 8), count = dialogue_u32(t + 12);
    size_t start = dialogue_u32(t + 16), len = dialogue_u32(t + 20);
    if (!start || !len || !count || start >= aliases || aliases > end ||
        len != aliases - start || (end - aliases) % 8 || count != (end - aliases) / 8)
        return false;
    uint32_t previous = 0;
    for (size_t i = 0; i < count; ++i) {
        const uint8_t *e = data + aliases + i * 8;
        uint32_t key = dialogue_u32(e), target = dialogue_u32(e + 4);
        if (key < 0x100000u || key - 0x100000u >= start || key <= previous ||
            target < REDUX_TEXT_BASE || target - REDUX_TEXT_BASE >= len)
            return false;
        previous = key;
    }
    *out = (DialogueLayout){start, len, aliases, count};
    return true;
}
#endif
