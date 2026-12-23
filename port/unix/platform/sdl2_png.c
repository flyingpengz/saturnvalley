/* A small PNG writer: per-row filters and one fixed-Huffman deflate block. */
#include "sdl2_png.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t crc32_update(uint32_t crc, const uint8_t *p, size_t n) {
    static const uint32_t nibble[16] = {
        0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
        0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C,
    };
    crc = ~crc;
    while (n--) {
        crc ^= *p++;
        crc = nibble[crc & 15] ^ (crc >> 4);
        crc = nibble[crc & 15] ^ (crc >> 4);
    }
    return ~crc;
}

static void put_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static bool write_chunk(FILE *f, const char *type, const uint8_t *data, uint32_t len) {
    uint8_t head[8], tail[4];
    put_be32(head, len);
    memcpy(head + 4, type, 4);
    put_be32(tail, crc32_update(crc32_update(0, head + 4, 4), data, len));
    return fwrite(head, 1, 8, f) == 8 && fwrite(data, 1, len, f) == len && fwrite(tail, 1, 4, f) == 4;
}

/* ---- Deflate ---- */

typedef struct {
    uint8_t *out;
    size_t size;
    uint32_t bits;
    int count;
} BitWriter;

static void put_bits(BitWriter *w, uint32_t value, int count) {
    w->bits |= value << w->count;
    w->count += count;
    while (w->count >= 8) {
        w->out[w->size++] = (uint8_t)w->bits;
        w->bits >>= 8;
        w->count -= 8;
    }
}

/* Huffman codes go in from their top bit */
static void put_code(BitWriter *w, uint32_t code, int count) {
    uint32_t reversed = 0;
    for (int i = 0; i < count; i++)
        reversed |= (code >> i & 1) << (count - 1 - i);
    put_bits(w, reversed, count);
}

static void put_symbol(BitWriter *w, int symbol) {
    if (symbol < 144)
        put_code(w, 0x30 + (uint32_t)symbol, 8);
    else if (symbol < 256)
        put_code(w, 0x190 + (uint32_t)symbol - 144, 9);
    else if (symbol < 280)
        put_code(w, (uint32_t)symbol - 256, 7);
    else
        put_code(w, 0xC0 + (uint32_t)symbol - 280, 8);
}

/* Lengths (less 3) have four codes for each number of extra bits, distances
 * (less 1) two. Returns the code. */
static int split_value(int value, int codes, int *extra) {
    int top = value, bits = 0;
    while (top >= 2 * codes) {
        top >>= 1;
        bits++;
    }
    *extra = bits;
    return top + bits * codes;
}

static void put_match(BitWriter *w, int length, int distance) {
    int extra;
    if (length == 258) {
        put_symbol(w, 285);
    } else {
        put_symbol(w, 257 + split_value(length - 3, 4, &extra));
        put_bits(w, (uint32_t)(length - 3) & ((1u << extra) - 1), extra);
    }
    put_code(w, (uint32_t)split_value(distance - 1, 2, &extra), 5);
    put_bits(w, (uint32_t)(distance - 1) & ((1u << extra) - 1), extra);
}

#define WINDOW 32768
#define HASH_BITS 15

static size_t deflate(const uint8_t *in, size_t n, uint8_t *out, int32_t *last) {
    BitWriter w = {.out = out};
    for (int i = 0; i < 1 << HASH_BITS; i++)
        last[i] = -1;
    put_bits(&w, 1, 1); /* the only block */
    put_bits(&w, 1, 2); /* fixed codes */
    for (size_t i = 0; i < n;) {
        size_t length = 0, distance = 0;
        if (i + 4 <= n) {
            uint32_t next = (uint32_t)in[i] | (uint32_t)in[i + 1] << 8 | (uint32_t)in[i + 2] << 16 |
                            (uint32_t)in[i + 3] << 24;
            uint32_t hash = next * 2654435761u >> (32 - HASH_BITS);
            int32_t at = last[hash];
            last[hash] = (int32_t)i;
            if (at >= 0 && i - (size_t)at <= WINDOW) {
                size_t most = n - i < 258 ? n - i : 258;
                while (length < most && in[(size_t)at + length] == in[i + length])
                    length++;
                distance = i - (size_t)at;
            }
        }
        if (length >= 4) {
            put_match(&w, (int)length, (int)distance);
            i += length;
        } else {
            put_symbol(&w, in[i++]);
        }
    }
    put_symbol(&w, 256);
    put_bits(&w, 0, 7); /* the last byte */
    return w.size;
}

/* ---- PNG ---- */

/* Each row starts with its filter: 0 as it is, 1 less the pixel to the left,
 * 2 less the pixel above. The one with the smallest values packs best. */
static void filter_rows(const uint32_t *pixels, int w, int h, uint8_t *out) {
    for (int y = 0; y < h; y++) {
        const uint32_t *row = pixels + (size_t)y * (size_t)w, *above = y ? row - w : NULL;
        uint64_t sums[3] = {0};
        for (int pass = 0, best = 0; pass < 2; pass++) {
            if (pass) {
                best = sums[1] < sums[best] ? 1 : best;
                best = sums[2] < sums[best] ? 2 : best;
                *out++ = (uint8_t)best;
            }
            for (int x = 0; x < w; x++) {
                for (int shift = 16; shift >= 0; shift -= 8) {
                    uint8_t v = (uint8_t)(row[x] >> shift);
                    uint8_t left = x ? (uint8_t)(row[x - 1] >> shift) : 0, up = above ? (uint8_t)(above[x] >> shift) : 0;
                    const uint8_t made[3] = {v, (uint8_t)(v - left), (uint8_t)(v - up)};
                    if (pass)
                        *out++ = made[best];
                    else
                        for (int k = 0; k < 3; k++)
                            sums[k] += made[k] < 128 ? made[k] : 256 - made[k];
                }
            }
        }
    }
}

bool png_write(const char *path, const uint32_t *pixels, int w, int h) {
    if (w <= 0 || h <= 0 || w > 16384 || h > 16384)
        return false;
    size_t raw_size = ((size_t)w * 3 + 1) * (size_t)h;
    uint8_t *raw = malloc(raw_size);
    uint8_t *packed = malloc(raw_size + raw_size / 8 + 64); /* at most 9 bits a byte */
    int32_t *last = malloc(sizeof(int32_t) << HASH_BITS);
    bool ok = raw && packed && last;
    if (ok) {
        filter_rows(pixels, w, h, raw);
        packed[0] = 0x78;
        packed[1] = 0x01;
        size_t size = 2 + deflate(raw, raw_size, packed + 2, last);
        uint32_t a = 1, b = 0;
        for (size_t i = 0; i < raw_size; i++) {
            a = (a + raw[i]) % 65521;
            b = (b + a) % 65521;
        }
        put_be32(packed + size, b << 16 | a);

        static const uint8_t signature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
        uint8_t header[13] = {[8] = 8 /* bits */, [9] = 2 /* RGB */};
        put_be32(header, (uint32_t)w);
        put_be32(header + 4, (uint32_t)h);
        FILE *f = fopen(path, "wb");
        ok = f && fwrite(signature, 1, 8, f) == 8 && write_chunk(f, "IHDR", header, 13) &&
             write_chunk(f, "IDAT", packed, (uint32_t)size + 4) && write_chunk(f, "IEND", header, 0);
        if (f && fclose(f) != 0)
            ok = false;
        if (f && !ok)
            remove(path);
    }
    free(raw);
    free(packed);
    free(last);
    return ok;
}
