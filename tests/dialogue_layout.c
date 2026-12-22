/* gcc -std=c11 -Isrc tests/dialogue_layout.c -o dialogue-layout */
#include "game/dialogue_layout.h"
#include <assert.h>

int main(void) {
    /* 16 bytes of US text, 4 relocated bytes, one alias and a v1 trailer. */
    uint8_t blob[52] = {
        [20] = 15,0,16,0, 3,0,0xf1,0,
        'R','D','X','T', 1,0,0,0, 20,0,0,0, 1,0,0,0, 16,0,0,0, 4,0,0,0
    };
    DialogueLayout layout;
    assert(dialogue_layout(&layout, blob, 16, false));
    assert(layout.base_end == 16 && layout.script_end == 16 && !layout.alias_count);
    assert(dialogue_layout(&layout, blob, sizeof(blob), true));
    assert(layout.base_end == 16 && layout.script_end == 20 && layout.region_size == 4);
    assert(layout.alias_count == 1);
    for (size_t i = 0; i < sizeof(blob); ++i)
        assert(!dialogue_layout(&layout, blob, i, true));
    /* Reject out-of-range keys, targets into metadata, corrupt offsets and counts. */
    const unsigned bad[][2] = {{20,16},{24,4},{28,0},{32,2},{36,19},{36,21},
                                {40,0},{43,255},{44,0},{44,17},{48,5},{51,255}};
    for (size_t i = 0; i < sizeof(bad)/sizeof(bad[0]); ++i) {
        uint8_t copy[sizeof(blob)];
        memcpy(copy, blob, sizeof(blob));
        copy[bad[i][0]] = (uint8_t)bad[i][1];
        assert(!dialogue_layout(&layout, copy, sizeof(copy), true));
        assert(!layout.script_end && !layout.alias_count);
    }
    assert(dialogue_layout(&layout, blob, sizeof(blob), true) && layout.region_base == REDUX_TEXT_BASE);

    /* v2 carries the region base: the same blob relocated to $F31000. */
    uint8_t v2[56] = {
        [20] = 15,0,16,0, 2,0x10,0xf3,0,
        'R','D','X','T', 2,0,0,0, 20,0,0,0, 1,0,0,0, 16,0,0,0, 4,0,0,0, 0,0x10,0xf3,0
    };
    assert(dialogue_layout(&layout, v2, sizeof(v2), true));
    assert(layout.region_base == 0xF31000u && layout.region_size == 4 && layout.script_end == 20);
    for (size_t i = 0; i < sizeof(v2); ++i)
        assert(!dialogue_layout(&layout, v2, i, true));
    /* Target below the v2 base, a base outside the expanded banks, a region past $FFFFFF. */
    const unsigned bad2[][2] = {{25,0x0f}, {54,0xe0}, {55,1}};
    for (size_t i = 0; i < sizeof(bad2)/sizeof(bad2[0]); ++i) {
        uint8_t copy[sizeof(v2)];
        memcpy(copy, v2, sizeof(v2));
        copy[bad2[i][0]] = (uint8_t)bad2[i][1];
        assert(!dialogue_layout(&layout, copy, sizeof(copy), true));
    }
    uint8_t edge[sizeof(v2)];
    memcpy(edge, v2, sizeof(v2));
    edge[52] = 0xfd; edge[53] = 0xff; edge[54] = 0xff; /* base $FFFFFD: 4 bytes would pass $FFFFFF */
    edge[24] = 0xfd; edge[25] = 0xff; edge[26] = 0xff;
    assert(!dialogue_layout(&layout, edge, sizeof(edge), true));

    /* v2 also maps a US label's SNES address to its flat offset. */
    uint8_t snes[64] = {
        [20] = 15,0,16,0, 2,0x10,0xf3,0, 0x4b,0xe2,0xc5,0, 3,0,16,0,
        'R','D','X','T', 2,0,0,0, 20,0,0,0, 2,0,0,0, 16,0,0,0, 4,0,0,0, 0,0x10,0xf3,0
    };
    assert(dialogue_layout(&layout, snes, sizeof(snes), true) && layout.alias_count == 2);
    /* SNES key aimed into the region, a flat key aimed at flat text, a key in bank $F0. */
    const unsigned bad3[][2] = {{32,2}, {33,0x10}, {34,0xf3}, {26,16}, {27,0}, {30,0xf0}};
    for (size_t i = 0; i < sizeof(bad3)/sizeof(bad3[0]); i += (i == 0 ? 3 : i == 3 ? 2 : 1)) {
        uint8_t copy[sizeof(snes)];
        memcpy(copy, snes, sizeof(snes));
        size_t n = i == 0 ? 3 : i == 3 ? 2 : 1;
        for (size_t j = 0; j < n; ++j) copy[bad3[i + j][0]] = (uint8_t)bad3[i + j][1];
        assert(!dialogue_layout(&layout, copy, sizeof(copy), true));
    }
    return 0;
}
