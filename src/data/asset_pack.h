/*
 * Runtime asset pack (EB_RUNTIME_ASSETS builds).
 *
 * Desktop builds do not embed the game's assets. They load them at startup
 * from a pack file that `ebtools build-pack` (frozen as saturnvalley-setup)
 * builds from the player's own ROM. The pack fills `embedded_assets[]`, so
 * every ASSET_DATA/ASSET_SIZE and ASSET_*_DATA/_SIZE call site works unchanged.
 *
 * File layout (all integers little-endian):
 *
 *   offset size
 *   0      8    magic "SVPACK\0\0"
 *   8      4    format version (ASSET_PACK_VERSION)
 *   12     4    entry count (== ASSET_COUNT)
 *   16     8    ASSET_SET_HASH of the asset path list the pack was built for
 *   24     20   SHA-1 of the ROM (headerless) it was built from
 *   44     4    zero (EarthBound), RDX1 (Redux preview) or RDX2 (versioned
 *               Redux, SHA-1 above is the pinned reference image and the
 *               file ends with a 16-byte footer: "SVRDX2\0\0", u32 data
 *               revision, u32 CRC32 of all earlier bytes)
 *   48     ...  index: per AssetId, in enum order:
 *                 u32 offset (from file start), u32 size, u16 path length, path
 *                 (a family gap has offset 0, size 0 and an empty path)
 *   ...         blob: each asset's bytes, 16-byte aligned
 *
 * Mods: after the pack loads, a mod can replace single assets' bytes with
 * asset_pack_override(). port/unix/platform/sdl2_assets.c applies the drop-in
 * mod folders this way.
 */
#ifndef DATA_ASSET_PACK_H
#define DATA_ASSET_PACK_H

#include <stdbool.h>
#include "game/variant.h"
#include <stddef.h>
#include <stdint.h>

#define ASSET_PACK_MAGIC "SVPACK\0\0"
#define ASSET_PACK_VERSION 1u
#define ASSET_PACK_HEADER_SIZE 48u

typedef enum {
    ASSET_PACK_OK = 0,
    ASSET_PACK_WRONG_GAME, /* foreign ROM identity or variant tag */
    ASSET_PACK_MISSING,  /* file absent or unreadable */
    ASSET_PACK_INVALID,  /* not a pack, wrong version, or corrupt */
    ASSET_PACK_STALE,    /* a valid pack for a different asset set (ASSET_SET_HASH) */
} AssetPackStatus;

/* Check a pack's header without loading it. */
AssetPackStatus asset_pack_probe(const char *path, GameVariant variant);

/* True for a native Redux pack (RDX2), even a stale or damaged one. False for
 * the preview. */
bool asset_pack_is_native_redux(const char *path);

/* Load a pack and point embedded_assets[] at its data. On failure, writes a
 * one-line reason to err (if given) and leaves the table untouched. The data
 * stays resident for the life of the process. */
AssetPackStatus asset_pack_load(const char *path, char *err, size_t err_size);

/* Point embedded_assets[] at another game's pack for looking around (the
 * Museum), or back at the pack this process started with (path NULL). The
 * first pack's data and mods are kept and come back unchanged. A visited pack
 * has no mods applied. Never call this once the game itself is running: the
 * engine keeps pointers into the pack. */
bool asset_pack_visit(const char *path, GameVariant variant);

/* The AssetId of the asset whose path (as in asset_list.txt) is `path`
 * (ASCII case-insensitive), or -1 if there is none or no pack is loaded. */
int asset_pack_find(const char *path);

/* Replace asset `id` with `size` bytes at `data`. The pack takes ownership of
 * `data` (from malloc; valid until replaced or process exit). Returns false if
 * no pack is loaded, `id` is out of range, or `data` is NULL. */
bool asset_pack_override(int id, uint8_t *data, size_t size);

#endif /* DATA_ASSET_PACK_H */
