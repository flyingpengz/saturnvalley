#include "core/rewind.h"

#ifdef EB_REWIND

#include <stdlib.h>
#include <string.h>

#include "core/log.h"
#include "core/state_dump.h"
#include "core/types.h"
#include "game/audio.h"
#include "game/cheats.h"

/* A step is usually 200 to 1600 bytes, so this holds many minutes of play. */
#ifndef REWIND_BUFFER_BYTES
#define REWIND_BUFFER_BYTES (16u * 1024 * 1024)
#endif
#define REWIND_MAX_STEPS 32768u /* 18 minutes */

/* One step back: runs of { u16 words to skip, u16 words to copy, the words },
 * in 8-byte words, stored in one piece in the ring. */
#define WORD 8u
#define RUN_HEADER 4u

typedef struct {
    uint32_t offset, size;
} Step;

static bool enabled;
static uint8_t *ring;        /* REWIND_BUFFER_BYTES */
static uint32_t ring_next;   /* where the next step goes */
static Step *steps;          /* REWIND_MAX_STEPS, a ring of its own */
static uint32_t oldest, count;
static uint32_t used;
static uint8_t *newest;      /* the last kept moment, whole */
static uint8_t *scratch;     /* the image being taken */
static uint8_t *packed;      /* the step being made */
static uint32_t words;       /* image size in words */
static bool have_newest;
static int frames_since;
static int view_w, view_h;

static void release(void) {
    free(ring);
    free(steps);
    free(newest);
    free(scratch);
    free(packed);
    ring = newest = scratch = packed = NULL;
    steps = NULL;
}

static bool reserve(void) {
    if (ring)
        return true;
    /* The music's number (audio_music_stamp) follows the game state */
    words = (uint32_t)((state_dump_memory_size() + sizeof(uint32_t) + WORD - 1) / WORD);
    size_t bytes = (size_t)words * WORD;
    ring = malloc(REWIND_BUFFER_BYTES);
    steps = malloc(REWIND_MAX_STEPS * sizeof(*steps));
    newest = calloc(1, bytes);
    scratch = calloc(1, bytes);
    /* The worst case is every other word changed */
    packed = malloc(bytes + (words / 2 + 2) * RUN_HEADER);
    if (words <= 0xFFFF && ring && steps && newest && scratch && packed)
        return true;
    LOG_WARN("rewind: not enough memory, turned off\n");
    release();
    enabled = false;
    return false;
}

void rewind_clear(void) {
    oldest = count = used = ring_next = 0;
    have_newest = false;
    frames_since = 0;
}

void rewind_set_enabled(bool on) {
    if (on == enabled)
        return;
    enabled = on;
    rewind_clear();
    if (!on)
        release();
}

bool rewind_enabled(void) {
    return enabled;
}

static uint64_t word_at(const uint8_t *image, uint32_t i) {
    uint64_t v;
    memcpy(&v, image + (size_t)i * WORD, WORD);
    return v;
}

/* The bytes that turn `after` back into `before` */
static uint32_t pack_step(const uint8_t *before, const uint8_t *after) {
    uint8_t *out = packed;
    uint32_t i = 0;
    for (;;) {
        uint32_t from = i;
        while (i < words && word_at(before, i) == word_at(after, i))
            i++;
        if (i == words)
            break;
        uint32_t start = i;
        while (i < words && word_at(before, i) != word_at(after, i))
            i++;
        const uint16_t run[2] = {(uint16_t)(start - from), (uint16_t)(i - start)};
        memcpy(out, run, RUN_HEADER);
        memcpy(out + RUN_HEADER, before + (size_t)start * WORD, (size_t)run[1] * WORD);
        out += RUN_HEADER + (size_t)run[1] * WORD;
    }
    return (uint32_t)(out - packed);
}

static void drop_oldest(void) {
    used -= steps[oldest].size;
    oldest = (oldest + 1) % REWIND_MAX_STEPS;
    count--;
}

static void store_step(uint32_t size) {
    if (ring_next + size > REWIND_BUFFER_BYTES) {
        /* The steps from here to the end are the oldest: they go first */
        while (count && steps[oldest].offset >= ring_next)
            drop_oldest();
        ring_next = 0;
    }
    while (count == REWIND_MAX_STEPS ||
           (count && steps[oldest].offset >= ring_next && steps[oldest].offset < ring_next + size))
        drop_oldest();
    memcpy(ring + ring_next, packed, size);
    steps[(oldest + count) % REWIND_MAX_STEPS] = (Step){ring_next, size};
    count++;
    used += size;
    ring_next += size;
}

void rewind_frame(void) {
    if (!enabled)
        return;
    if (!game_in_play() || view_w != EB_VIEWPORT_WIDTH || view_h != EB_VIEWPORT_HEIGHT) {
        rewind_clear();
        view_w = EB_VIEWPORT_WIDTH;
        view_h = EB_VIEWPORT_HEIGHT;
        return;
    }
    if (have_newest && ++frames_since < REWIND_INTERVAL)
        return;
    if (!reserve())
        return;
    frames_since = 0;
    state_dump_memory_save(scratch);
    uint32_t music = audio_music_stamp();
    memcpy(scratch + state_dump_memory_size(), &music, sizeof(music));
    if (have_newest)
        store_step(pack_step(newest, scratch));
    uint8_t *previous = newest;
    newest = scratch;
    scratch = previous;
    have_newest = true;
}

int rewind_back(int wanted) {
    int taken = 0;
    while (taken < wanted && count) {
        Step s = steps[(oldest + count - 1) % REWIND_MAX_STEPS];
        const uint8_t *in = ring + s.offset, *end = in + s.size;
        uint8_t *out = newest;
        while (in < end) {
            uint16_t run[2];
            memcpy(run, in, RUN_HEADER);
            in += RUN_HEADER;
            out += (size_t)run[0] * WORD;
            memcpy(out, in, (size_t)run[1] * WORD);
            in += (size_t)run[1] * WORD;
            out += (size_t)run[1] * WORD;
        }
        count--;
        used -= s.size;
        ring_next = s.offset;
        taken++;
    }
    if (taken) {
        state_dump_memory_load(newest);
        frames_since = 0;
    }
    return taken;
}

void rewind_finish(void) {
    if (!have_newest)
        return;
    uint32_t music;
    memcpy(&music, newest + state_dump_memory_size(), sizeof(music));
    audio_resync_after_rewind(music);
}

uint32_t rewind_steps_left(void) {
    return count;
}

uint32_t rewind_bytes_used(void) {
    return used;
}

#else

typedef int rewind_not_built; /* an empty file is not valid C */

#endif /* EB_REWIND */
