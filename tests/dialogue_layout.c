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
    return 0;
}
