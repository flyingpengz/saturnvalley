/* A small PNG reader for the characters of the randomizer. The files can come from
 * anywhere, so every length in them is checked. */
#include "sdl2_png.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_FILE = 4 << 20, MAX_CODES = 288 };

typedef struct {
    const uint8_t *in;
    size_t size, at;
    uint8_t *out;
    size_t room, done;
    uint32_t bits;
    int count;
    bool bad;
} Inflate;

static uint32_t take(Inflate *s, int count) {
    while (s->count < count) {
        if (s->at >= s->size) {
            s->bad = true;
            return 0;
        }
        s->bits |= (uint32_t)s->in[s->at++] << s->count;
        s->count += 8;
    }
    const uint32_t value = s->bits & ((1u << count) - 1);
    s->bits >>= count;
    s->count -= count;
    return value;
}

/* Codes of one length are consecutive numbers, and so are their symbols here */
typedef struct {
    uint16_t lengths[16]; /* how many codes have each length */
    uint16_t symbols[MAX_CODES];
} Huffman;

static bool make_codes(Huffman *h, const uint8_t *lengths, int count) {
    uint16_t next[16] = {0};
    int left = 1;
    memset(h, 0, sizeof(*h));
    for (int i = 0; i < count; i++)
        h->lengths[lengths[i]]++;
    h->lengths[0] = 0;
    for (int i = 1; i < 16; i++) {
        left = left * 2 - h->lengths[i];
        if (left < 0)
            return false;
        next[i] = (uint16_t)(next[i - 1] + h->lengths[i - 1]);
    }
    for (int i = 0; i < count; i++)
        if (lengths[i])
            h->symbols[next[lengths[i]]++] = (uint16_t)i;
    return true;
}

static int symbol(Inflate *s, const Huffman *h) {
    int code = 0, first = 0, index = 0;
    for (int i = 1; i < 16 && !s->bad; i++) {
        code |= (int)take(s, 1);
        if (code - first < h->lengths[i])
            return h->symbols[index + code - first];
        index += h->lengths[i];
        first = (first + h->lengths[i]) * 2;
        code *= 2;
    }
    s->bad = true;
    return 0;
}

static void put_byte(Inflate *s, uint8_t byte) {
    if (s->done < s->room)
        s->out[s->done++] = byte;
    else
        s->bad = true;
}

static void packed_block(Inflate *s, const Huffman *codes, const Huffman *distances) {
    static const uint16_t lengths[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                         31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint8_t length_bits[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                            2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    while (!s->bad) {
        const int code = symbol(s, codes);
        if (code < 256) {
            if (!s->bad)
                put_byte(s, (uint8_t)code);
            continue;
        }
        if (code == 256)
            return;
        if (code >= 257 + 29) {
            s->bad = true;
            return;
        }
        const size_t length = lengths[code - 257] + take(s, length_bits[code - 257]);
        const int way = symbol(s, distances);
        if (way >= 30) {
            s->bad = true;
            return;
        }
        /* From the fifth distance on, every two codes take one more bit */
        const int more = way < 4 ? 0 : way / 2 - 1;
        const size_t distance = (way < 4 ? (size_t)way : (size_t)(2 + way % 2) << more) + 1 + take(s, more);
        if (distance > s->done)
            s->bad = true;
        for (size_t i = 0; i < length && !s->bad; i++)
            put_byte(s, s->out[s->done - distance]);
    }
}

static void plain_block(Inflate *s) {
    take(s, s->count % 8);
    const uint32_t length = take(s, 16), check = take(s, 16);
    if (length != (~check & 0xFFFF))
        s->bad = true;
    for (uint32_t i = 0; i < length && !s->bad; i++)
        put_byte(s, (uint8_t)take(s, 8));
}

static void own_codes(Inflate *s, Huffman *codes, Huffman *distances) {
    static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    uint8_t lengths[320] = {0}, first[19] = {0};
    const int literals = (int)take(s, 5) + 257, ways = (int)take(s, 5) + 1, count = (int)take(s, 4) + 4;
    for (int i = 0; i < count; i++)
        first[order[i]] = (uint8_t)take(s, 3);
    if (literals > MAX_CODES || !make_codes(codes, first, 19))
        s->bad = true;
    for (int i = 0; i < literals + ways && !s->bad;) {
        const int code = symbol(s, codes);
        if (code < 16) {
            lengths[i++] = (uint8_t)code;
            continue;
        }
        /* The last length again, or a run of zeros */
        const uint8_t value = code == 16 && i ? lengths[i - 1] : 0;
        int run = code == 16 ? 3 + (int)take(s, 2) : code == 17 ? 3 + (int)take(s, 3) : 11 + (int)take(s, 7);
        if ((code == 16 && !i) || i + run > literals + ways)
            s->bad = true;
        while (run-- && !s->bad)
            lengths[i++] = value;
    }
    if (!s->bad && (!make_codes(codes, lengths, literals) || !make_codes(distances, lengths + literals, ways)))
        s->bad = true;
}

bool inflate_all(const uint8_t *in, size_t size, uint8_t *out, size_t room) {
    Inflate s = {.in = in, .size = size, .out = out, .room = room};
    bool last = false;
    while (!last && !s.bad) {
        Huffman codes, distances;
        last = take(&s, 1);
        const uint32_t kind = take(&s, 2);
        if (kind == 0) {
            plain_block(&s);
        } else if (kind == 1) {
            uint8_t lengths[MAX_CODES], ways[30];
            for (int i = 0; i < MAX_CODES; i++)
                lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            memset(ways, 5, sizeof(ways));
            make_codes(&codes, lengths, MAX_CODES);
            make_codes(&distances, ways, (int)sizeof(ways));
            packed_block(&s, &codes, &distances);
        } else if (kind == 2) {
            own_codes(&s, &codes, &distances);
            packed_block(&s, &codes, &distances);
        } else {
            s.bad = true;
        }
    }
    return !s.bad && s.done == room;
}

/* ---- PNG ---- */

static uint32_t be32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static uint8_t *read_file(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    uint8_t *data = NULL;
    if (fseek(f, 0, SEEK_END) == 0) {
        const long length = ftell(f);
        if (length > 0 && length <= MAX_FILE && fseek(f, 0, SEEK_SET) == 0)
            data = malloc((size_t)length);
        if (data && fread(data, 1, (size_t)length, f) != (size_t)length) {
            free(data);
            data = NULL;
        }
        *size = data ? (size_t)length : 0;
    }
    fclose(f);
    return data;
}

static int paeth(int a, int b, int c) {
    const int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

/* Undo the filter of each row, in place */
static bool unfilter(uint8_t *raw, size_t stride, int h, size_t step) {
    for (int y = 0; y < h; y++) {
        uint8_t *row = raw + (stride + 1) * (size_t)y + 1;
        const uint8_t *up = y ? row - stride - 1 : NULL;
        const int filter = row[-1];
        if (filter > 4)
            return false;
        for (size_t x = 0; x < stride; x++) {
            const int a = x >= step ? row[x - step] : 0, b = up ? up[x] : 0, c = up && x >= step ? up[x - step] : 0;
            const int guess[] = {0, a, b, (a + b) / 2, paeth(a, b, c)};
            row[x] = (uint8_t)(row[x] + guess[filter]);
        }
    }
    return true;
}

typedef struct {
    int w, h, bits, type, channels;
    uint32_t palette[256];
} Image;

static uint32_t *to_pixels(const Image *image, const uint8_t *raw, size_t stride) {
    uint32_t *pixels = malloc((size_t)image->w * (size_t)image->h * sizeof(*pixels));
    for (int y = 0; pixels && y < image->h; y++) {
        const uint8_t *row = raw + (stride + 1) * (size_t)y + 1;
        for (int x = 0; x < image->w; x++) {
            uint32_t color;
            if (image->type == 3) {
                const int at = x * image->bits;
                color = image->palette[row[at / 8] >> (8 - image->bits - at % 8) & ((1 << image->bits) - 1)];
            } else {
                const uint8_t *p = row + x * image->channels;
                color = (image->channels == 4 ? (uint32_t)p[3] << 24 : 0xFF000000u) | (uint32_t)p[0] << 16 |
                        (uint32_t)p[1] << 8 | p[2];
            }
            pixels[y * image->w + x] = color;
        }
    }
    return pixels;
}

uint32_t *png_decode(const uint8_t *file, size_t size, int max_size, int *w, int *h) {
    static const uint8_t signature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    size_t packed_size = 0;
    uint8_t *packed = malloc(size), *raw = NULL;
    uint32_t *pixels = NULL;
    Image image = {0};
    if (packed && size > 33 && !memcmp(file, signature, 8) && !memcmp(file + 12, "IHDR", 4) && be32(file + 8) == 13) {
        const uint32_t width = be32(file + 16), height = be32(file + 20);
        image.bits = file[24];
        image.type = file[25];
        image.channels = image.type == 2 ? 3 : image.type == 6 ? 4 : image.type == 3 ? 1 : 0;
        const bool bits = image.bits == 8 || (image.type == 3 && (image.bits == 1 || image.bits == 2 || image.bits == 4));
        if (width && height && width <= (uint32_t)max_size && height <= (uint32_t)max_size && image.channels && bits &&
            !file[28] /* not interlaced */) {
            image.w = (int)width;
            image.h = (int)height;
        }
    }
    for (int i = 0; i < 256; i++)
        image.palette[i] = 0xFF000000u;
    for (size_t at = 33; image.w && at + 12 <= size;) {
        const size_t length = be32(file + at);
        const uint8_t *type = file + at + 4, *data = type + 4;
        if (length > size - at - 12 || !memcmp(type, "IEND", 4))
            break;
        if (!memcmp(type, "PLTE", 4))
            for (size_t i = 0; i < 256 && i * 3 + 3 <= length; i++)
                image.palette[i] = (image.palette[i] & 0xFF000000u) | (uint32_t)data[i * 3] << 16 |
                                   (uint32_t)data[i * 3 + 1] << 8 | data[i * 3 + 2];
        if (!memcmp(type, "tRNS", 4) && image.type == 3)
            for (size_t i = 0; i < 256 && i < length; i++)
                image.palette[i] = (image.palette[i] & 0xFFFFFFu) | (uint32_t)data[i] << 24;
        if (!memcmp(type, "IDAT", 4)) {
            memcpy(packed + packed_size, data, length);
            packed_size += length;
        }
        at += length + 12;
    }
    image.palette[0] &= 0xFFFFFFu;
    if (image.w && packed_size > 2) {
        const size_t stride = ((size_t)image.w * (size_t)(image.channels * image.bits) + 7) / 8;
        const size_t room = (stride + 1) * (size_t)image.h;
        raw = malloc(room);
        /* Two bytes of zlib come before the data */
        if (raw && inflate_all(packed + 2, packed_size - 2, raw, room) &&
            unfilter(raw, stride, image.h, image.bits == 8 ? (size_t)image.channels : 1))
            pixels = to_pixels(&image, raw, stride);
    }
    free(packed);
    free(raw);
    *w = image.w;
    *h = image.h;
    return pixels;
}

uint32_t *png_read(const char *path, int max_size, int *w, int *h) {
    size_t size = 0;
    uint8_t *file = read_file(path, &size);
    uint32_t *pixels = file ? png_decode(file, size, max_size, w, h) : NULL;
    free(file);
    return pixels;
}
