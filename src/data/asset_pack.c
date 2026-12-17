/*
 * Runtime asset pack loader -- see asset_pack.h for the file format.
 * Only built with EB_RUNTIME_ASSETS; INCBIN builds define embedded_assets[]
 * in their generated embedded_assets_array.c instead.
 */
#ifdef EB_RUNTIME_ASSETS

#include "data/asset_pack.h"
#include "game/variant.h"
#include "embedded_assets.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

AssetEntry embedded_assets[ASSET_COUNT];
static unsigned int asset_sizes[ASSET_COUNT];
static char *asset_names[ASSET_COUNT]; /* path in the pack; NULL for a gap */
static bool pack_loaded;

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t rd64(const uint8_t *p) {
    return (uint64_t)rd32(p) | ((uint64_t)rd32(p + 4) << 32);
}

static void set_err(char *err, size_t err_size, const char *fmt, ...) {
    if (!err || err_size == 0)
        return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, err_size, fmt, ap);
    va_end(ap);
}

/* Only one preview dataset is mapped. Check before offering a remembered
 * launch and again on the exact buffer handed to the engine. */
#define REDUX_PREVIEW_BYTES 4442333u
static bool preview_matches(const uint8_t *buf, size_t size) {
    if (size != REDUX_PREVIEW_BYTES)
        return false;
    uint32_t crc = 0xffffffffu;
    for (size_t i = 0; i < size; ++i) {
        crc ^= buf[i];
        for (int b = 0; b < 8; ++b)
            crc = (crc >> 1) ^ (0xedb88320u & -(crc & 1u));
    }
    return ~crc == 0x3d5e1ac4u;
}

/* Validate a pack header; `size` is the bytes available at `hdr`. */
static AssetPackStatus check_header(const uint8_t *hdr, size_t size, GameVariant variant, char *err, size_t err_size) {
    if (size >= 8 && !memcmp(hdr, "SVRDTB01", 8)) {
        set_err(err, err_size, "a Redux table probe is not a playable pack");
        return ASSET_PACK_WRONG_GAME;
    }
    if (size < ASSET_PACK_HEADER_SIZE || memcmp(hdr, ASSET_PACK_MAGIC, 8) != 0) {
        set_err(err, err_size, "not a SaturnValley asset pack");
        return ASSET_PACK_INVALID;
    }
    /* v1 packs from the original extractor carry the unheadered US ROM
     * digest and a zero tag. The asset path hash alone cannot identify a game. */
    static const uint8_t earthbound_us[20] = {
        0xd6, 0x7a, 0x8e, 0xf3, 0x6e, 0xf6, 0x16, 0xbc, 0x39, 0x30,
        0x6a, 0xa1, 0xb4, 0x86, 0xe1, 0xbd, 0x30, 0x47, 0x81, 0x5a
    };
    static const uint8_t redux_ips[20] = {
        0x01, 0x47, 0x0c, 0x16, 0x19, 0xdd, 0x80, 0xe7, 0x3b, 0x51,
        0x8a, 0x22, 0x95, 0x9c, 0x94, 0x4c, 0xe1, 0x1c, 0x75, 0x54
    };
    bool redux = variant == GAME_REDUX;
    if (memcmp(hdr + 24, redux ? redux_ips : earthbound_us, 20) ||
        (redux ? memcmp(hdr + 44, "RDX1", 4) != 0 : rd32(hdr + 44) != 0)) {
        set_err(err, err_size, "pack does not match this game");
        return ASSET_PACK_WRONG_GAME;
    }
    if (rd32(hdr + 8) != ASSET_PACK_VERSION) {
        set_err(err, err_size, "asset pack version %u, expected %u", (unsigned)rd32(hdr + 8),
                (unsigned)ASSET_PACK_VERSION);
        return ASSET_PACK_STALE;
    }
    if (rd64(hdr + 16) != (uint64_t)ASSET_SET_HASH || rd32(hdr + 12) != (uint32_t)ASSET_COUNT) {
        set_err(err, err_size, "asset pack was built for a different version of the game");
        return ASSET_PACK_STALE;
    }
    return ASSET_PACK_OK;
}

AssetPackStatus asset_pack_probe(const char *path, GameVariant variant) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return ASSET_PACK_MISSING;
    uint8_t hdr[ASSET_PACK_HEADER_SIZE];
    size_t n = fread(hdr, 1, sizeof(hdr), f);
    AssetPackStatus status = check_header(hdr, n, variant, NULL, 0);
    if (status == ASSET_PACK_OK && variant == GAME_REDUX) {
        uint8_t *data = malloc(REDUX_PREVIEW_BYTES);
        if (!data || fseek(f, 0, SEEK_SET) != 0 ||
            fread(data, 1, REDUX_PREVIEW_BYTES, f) != REDUX_PREVIEW_BYTES ||
            fgetc(f) != EOF || ferror(f) || !preview_matches(data, REDUX_PREVIEW_BYTES))
            status = ASSET_PACK_INVALID;
        free(data);
    }
    fclose(f);
    return status;
}

AssetPackStatus asset_pack_load(const char *path, char *err, size_t err_size) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        set_err(err, err_size, "cannot open %s", path);
        return ASSET_PACK_MISSING;
    }
    uint8_t *buf = NULL;
    size_t size = 0;
    if (fseek(f, 0, SEEK_END) == 0) {
        long end = ftell(f);
        if (end > 0 && fseek(f, 0, SEEK_SET) == 0) {
            size = (size_t)end;
            buf = malloc(size);
            if (buf && fread(buf, 1, size, f) != size) {
                free(buf);
                buf = NULL;
            }
        }
    }
    fclose(f);
    if (!buf) {
        set_err(err, err_size, "cannot read %s", path);
        return ASSET_PACK_MISSING;
    }

    AssetPackStatus st = check_header(buf, size, game_variant, err, err_size);
    /* Accept only the exact known preview layout. Check before publishing
     * pointers. The CRC detects accidental corruption, not authenticity. */
    if (st == ASSET_PACK_OK && game_variant == GAME_REDUX && !preview_matches(buf, size)) {
        set_err(err, err_size, "unrecognized Redux preview contents");
        st = ASSET_PACK_INVALID;
    }
    if (st != ASSET_PACK_OK) {
        free(buf);
        return st;
    }

    /* Parse the whole index before touching embedded_assets[]. */
    static uint32_t offsets[ASSET_COUNT];
    static uint32_t sizes[ASSET_COUNT];
    static uint32_t name_pos[ASSET_COUNT];
    static uint32_t name_lengths[ASSET_COUNT];
    static uint8_t present[ASSET_COUNT]; /* 0 for a family gap (no path) */
    size_t pos = ASSET_PACK_HEADER_SIZE;
    size_t names_total = 0;
    for (size_t i = 0; i < ASSET_COUNT; i++) {
        if (size - pos < 10) {
            set_err(err, err_size, "asset pack index is truncated");
            free(buf);
            return ASSET_PACK_INVALID;
        }
        offsets[i] = rd32(buf + pos);
        sizes[i] = rd32(buf + pos + 4);
        size_t name_len = (size_t)buf[pos + 8] | ((size_t)buf[pos + 9] << 8);
        pos += 10;
        present[i] = name_len != 0;
        if (size - pos < name_len || offsets[i] > size || sizes[i] > size - offsets[i]) {
            set_err(err, err_size, "asset pack entry %u is out of bounds", (unsigned)i);
            free(buf);
            return ASSET_PACK_INVALID;
        }
        name_pos[i] = (uint32_t)pos;
        name_lengths[i] = (uint32_t)name_len;
        if (present[i])
            names_total += name_len + 1;
        pos += name_len;
    }

    /* Keep the paths (NUL-terminated copies) for asset_pack_find(). */
    char *names = malloc(names_total ? names_total : 1);
    if (!names) {
        set_err(err, err_size, "out of memory");
        free(buf);
        return ASSET_PACK_INVALID;
    }
    char *p = names;
    for (size_t i = 0; i < ASSET_COUNT; i++) {
        if (!present[i]) {
            asset_names[i] = NULL;
            continue;
        }
        memcpy(p, buf + name_pos[i], name_lengths[i]);
        p[name_lengths[i]] = '\0';
        asset_names[i] = p;
        p += name_lengths[i] + 1;
    }

    for (size_t i = 0; i < ASSET_COUNT; i++) {
        asset_sizes[i] = sizes[i];
        /* Like the INCBIN table: a real asset always has a pointer (even when
         * empty), a gap has none. */
        embedded_assets[i].data = present[i] ? buf + offsets[i] : NULL;
        embedded_assets[i].size_ptr = &asset_sizes[i];
    }
    pack_loaded = true;
    return ASSET_PACK_OK;
}

/* ASCII case-insensitive: mod folders on Windows may differ in case. */
static bool path_eq(const char *a, const char *b) {
    for (; *a && *b; a++, b++) {
        unsigned char ca = (unsigned char)*a, cb = (unsigned char)*b;
        if (ca >= 'A' && ca <= 'Z')
            ca = (unsigned char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z')
            cb = (unsigned char)(cb - 'A' + 'a');
        if (ca != cb)
            return false;
    }
    return *a == '\0' && *b == '\0';
}

int asset_pack_find(const char *path) {
    if (!path || !pack_loaded)
        return -1;
    for (int i = 0; i < ASSET_COUNT; i++) {
        if (asset_names[i] && path_eq(asset_names[i], path))
            return i;
    }
    return -1;
}

bool asset_pack_override(int id, uint8_t *data, size_t size) {
    if (!pack_loaded || id < 0 || (unsigned)id >= ASSET_COUNT || !data || size > 0xFFFFFFFFu)
        return false;
    /* Only prior overrides are individually owned. Pack entries share a buffer. */
    static uint8_t *replacements[ASSET_COUNT];
    free(replacements[id]);
    replacements[id] = data;
    asset_sizes[id] = (unsigned int)size;
    embedded_assets[id].data = data;
    embedded_assets[id].size_ptr = &asset_sizes[id];
    return true;
}

#endif /* EB_RUNTIME_ASSETS */
