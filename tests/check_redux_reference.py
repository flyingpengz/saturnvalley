"""Compare the versioned Redux pack with the pinned upstream reference build.

    python tests/check_redux_reference.py ROM UPSTREAM_CHECKOUT BASE.svpack [V1.1.ips]

Builds the pinned reference image and an RDX2 pack in a scratch folder, then
checks that everything the pack imports matches the reference byte for byte.
With the isolated Windows build present it also loads the pack, a damaged
copy and a truncated copy in the game. Give the v1.1 backup IPS to confirm the
preview still rebuilds to its recorded hash. Nothing is written to the profile.
"""

import bisect
import hashlib
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import yaml
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from ebtools.cli.build_pack import load_rom  # noqa: E402
from ebtools.redux import TABLES  # noqa: E402
from ebtools.redux_pack import TEXT_POINTERS, TEXT_REGION, action_table_address, build, verify  # noqa: E402
from ebtools.redux_preview import PREVIEW_HASH, _dialogue_labels, pack_assets, preview  # noqa: E402
from ebtools.redux_reference import TABLE_FIELDS, WORLD_SPANS, _classify, build_reference  # noqa: E402

EXE = ROOT / "port/unix/build/isolated/earthbound.exe"
ROM_BASE = 0xC00000


def fields(data, start, count, stride, spans):
    return [b"".join(data[start + i * stride + lo : start + i * stride + hi] for lo, hi in spans) for i in range(count)]


def check_npc_layout(rom, image, project, base_pack, pack):
    # Both LDA long,X instructions must reference the same live NPC table.
    start, count, stride, prefix = WORLD_SPANS["npcs"]
    bases = set()
    for pos in (0xC32F, 0x1AD78):
        if rom[pos - 1 : pos + 3] != b"\xbf" + (ROM_BASE + start).to_bytes(3, "little") or image[pos - 1] != 0xBF:
            raise ValueError(f"unexpected NPC table load at {pos:#x}")
        bases.add(int.from_bytes(image[pos : pos + 3], "little") - ROM_BASE)
    if len(bases) != 1:
        raise ValueError("inconsistent NPC table addresses")
    base = bases.pop()
    if base < 0 or base + count * stride > len(image):
        raise ValueError("NPC table outside reference image")
    # Upstream uses tabs before inline comments on some shop pointers.
    rows = yaml.safe_load((project / "npc_config_table.yml").read_text(encoding="utf-8").expandtabs())
    if set(rows) != set(range(count)):
        raise ValueError("unexpected NPC IDs")
    types = {"person": 1, "item": 2, "object": 3}
    directions = {"up": 0, "right": 2, "down": 4, "left": 6}
    show = {"always": 0, "when event flag unset": 1, "when event flag set": 2}
    asset = "data/npc_config_table.bin"
    imported = pack_assets(bytearray(pack[:-16]))[asset]
    changed = 0
    for index, row in rows.items():
        expected = struct.pack(
            "<BHBHHB",
            types[row["Type"]],
            row["Sprite"],
            directions[row["Direction"]],
            row["Movement"],
            row["Event Flag"],
            show[row["Show Sprite"]],
        )
        pos = base + index * stride
        if image[pos : pos + prefix] != expected:
            raise ValueError(f"NPC {index}: configuration differs from source")
        offset = index * stride
        record = bytes(imported[offset : offset + stride])
        if record != image[pos : pos + stride]:
            raise ValueError(f"NPC {index}: imported record differs from the pinned image")
        old = start + index * stride
        changed += rom[old : old + prefix] != expected
    print(f"NPCs at {base + ROM_BASE:#x}: {count} headers verified, {changed} changed")


def check_npc_placements(project, pack):
    grid = yaml.safe_load((project / "map_sprites.yml").read_text(encoding="utf-8").expandtabs())
    assets = pack_assets(bytearray(pack[:-16]))
    pointers = assets["data/sprite_placement_ptr_table.bin"]
    data = assets["data/sprite_placement_table.bin"]
    for sector in range(1280):
        expected = grid[sector // 32][sector % 32] or []
        ptr = struct.unpack_from("<H", pointers, sector * 2)[0]
        if ptr == 0 and not expected:
            continue
        if ptr < 0x6BE7:
            raise ValueError(f"missing placement list in sector {sector}")
        pos = ptr - 0x6BE7
        count = struct.unpack_from("<H", data, pos)[0]
        actual = [struct.unpack_from("<HBB", data, pos + 2 + 4 * i) for i in range(count)]
        if actual != [(row["NPC ID"], row["Y"], row["X"]) for row in expected]:
            raise ValueError(f"NPC sector {sector} differs from source")
    print("NPC placements: 1280 native lists match source")


def door_placements(image, sector):
    # The pinned build shares a zero-count record in the upper half of bank 00.
    ptr = struct.unpack_from("<I", image, WORLD_SPANS["door_pointers"][0] + sector * 4)[0]
    if ptr == 0xFFAE and image[ptr : ptr + 2] == b"\0\0":
        return []
    pos = ptr - ROM_BASE
    if pos < 0 or pos + 2 > len(image):
        raise ValueError(f"invalid door pointer in sector {sector}")
    count = struct.unpack_from("<H", image, pos)[0]
    if pos + 2 + count * 5 > len(image):
        raise ValueError(f"truncated door list in sector {sector}")
    return [struct.unpack_from("<BBB", image, pos + 2 + i * 5) for i in range(count)]


def check_map_palettes(image, pack):
    from ebtools.hallz.decompress import decompress

    assets = pack_assets(bytearray(pack[:-16]))
    bases = struct.unpack("<32I", assets["data/map_palette_ptr_table.bin"])
    assert bases == struct.unpack_from("<32I", image, 0x2F10FB)
    overrides = 0
    for index, base in enumerate(bases):
        key = f"maps/palettes/{index}.pal"
        file = assets[key if key in assets else "US/" + key]
        size = bases[index + 1] - base if index < 31 else len(file) - overrides * 192
        for pos in range(0, size, 192):
            original = base - ROM_BASE + pos
            expected = image[original : original + 192]
            got = bytes(file[pos : pos + 192])
            if expected[:2] != bytes(2):
                old = struct.unpack_from("<H", expected, 32)[0] + 0x1A0000
                new = struct.unpack_from("<H", got, 32)[0] - (bases[-1] & 0xFFFF)
                assert new >= 0 and assets["maps/palettes/31.pal"][new : new + 192] == image[old : old + 192]
                got = got[:32] + expected[32:34] + got[34:]
                overrides += 1
            assert got == expected, (index, pos)
    assert overrides == 14
    for index in range(20):
        for table, key in ((0x2F11CB, f"maps/anim_gfx/{index}.gfx.raw"), (0x2F121B, f"maps/anim_props/{index}.bin")):
            start = struct.unpack_from("<I", image, table + index * 4)[0] - ROM_BASE
            expected = decompress(image[start:]) if key.endswith(".raw") else image[start : start + len(assets[key])]
            assert assets[key] == expected, key
    meta = assets["maps/anim_pal/meta_table.bin"]
    assert meta == image[0x1FE55D:0x1FE61B]
    pos = 0
    for index in range(1, 9):
        addr, count = struct.unpack_from("<IB", meta, pos)
        assert assets[f"maps/anim_pal/{index}.pal.raw"] == decompress(image[addr - ROM_BASE :])
        pos += 5 + count
    print("Verified 32 map palettes, 14 overrides, 20 animated tile sets and 8 palette sequences")


def check_tilesets(image, project, pack):
    from ebtools.hallz.decompress import decompress

    assets = pack_assets(bytearray(pack[:-16]))
    events = yaml.safe_load((project / "map_changes.yml").read_text(encoding="utf-8").expandtabs())
    ptrs = assets["maps/event_control_ptr_table.bin"]
    data = assets["maps/tile_event_control_table.bin"]
    changes = 0
    for group in range(20):

        def raw(folder, ext):
            key = f"maps/{folder}/{group}.{ext}.raw"  # noqa: B023
            return assets[key if key in assets else "US/" + key]

        offset = struct.unpack_from("<I", image, 0x2F105B + group * 4)[0] - ROM_BASE
        assert raw("gfx", "gfx") == decompress(image[offset:]), group
        # FTS stores big-endian tile attributes followed by one collision byte.
        lines = (project / f"Tilesets/{group:02}.fts").read_text().splitlines()
        records = b"".join(bytes.fromhex(line) for line in lines if len(line) == 96)
        expected = bytearray(32768)
        expected[::2], expected[1::2] = records[1::3], records[::3]
        assert raw("arrangements", "arr") == expected, group

        pos = struct.unpack_from("<H", ptrs, group * 2)[0] - struct.unpack_from("<H", ptrs)[0]
        for event in events[group]:
            pairs = event["Tile Changes"]
            assert struct.unpack_from("<HH", data, pos) == (event["Event Flag"], len(pairs)), group
            pos += 4
            for pair in pairs:
                assert struct.unpack_from("<HH", data, pos) == (pair["Before"], pair["After"]), group
                pos += 4
                changes += 1
        assert struct.unpack_from("<H", data, pos)[0] == 0, group
    print(f"Verified 20 graphics sets, 20480 arrangements and {changes} scripted replacements")


def check_terrain(rom, project, pack):
    assets = pack_assets(bytearray(pack[:-16]))
    chunks = [assets[("US/" if n in (3, 8) else "") + f"maps/tiles/chunk_{n:02}.bin"] for n in range(1, 11)]
    blocks = [int(word, 16) for word in (project / "map_tiles.map").read_text().split()]
    assert len(blocks) == 256 * 320
    for index, block in enumerate(blocks):
        y, x = divmod(index, 256)
        pos = y // 8 * 256 + x
        high = chunks[8 + (y // 4) % 2][pos] >> (2 * (y % 4))
        assert block == chunks[y % 8][pos] + (high & 3) * 256, (x, y)

    ptr = assets["data/map/collision_pointers_blob.bin"]
    masks = assets["data/map/collision_arrangement_table.bin"]
    offsets = [p - 0xD88F50 for p in struct.unpack_from("<20I", rom, 0x2F117B)] + [len(ptr)]
    for group in range(20):
        lines = (project / f"Tilesets/{group:02}.fts").read_text().splitlines()
        expected = [bytes.fromhex(line)[2::3] for line in lines if len(line) == 96]
        for i, pos in enumerate(range(offsets[group], offsets[group + 1], 2)):
            start = struct.unpack_from("<H", ptr, pos)[0]
            assert masks[start : start + 16] == expected[i], (group, i)
    print(f"Map: {len(blocks)} blocks and {len(ptr) // 2} collision records verified")

    def rows(name):
        return yaml.safe_load((project / f"{name}.yml").read_text(encoding="utf-8").expandtabs())

    grid = rows("map_enemy_placement")
    assert len(grid) == 20480
    for i, row in grid.items():
        assert struct.unpack_from("<H", assets["data/map_enemy_placement.bin"], 2 * i)[0] == row["Enemy Map Group"], i
    for i, row in rows("map_enemy_groups").items():
        offset = struct.unpack_from("<I", assets["data/enemy_placement_groups_ptr_table.bin"], i * 4)[0] - 0xD0BBAC
        data = assets["data/enemy_placement_groups.bin"]
        expected = struct.pack("<HBB", row["Event Flag"], row["Sub-Group 1 Rate"], row["Sub-Group 2 Rate"])
        for n in (1, 2):
            for entry in row[f"Sub-Group {n}"].values():
                expected += struct.pack("<BH", entry["Probability"], entry["Enemy Group"])
        assert data[offset : offset + len(expected)] == expected, i
    for i, row in rows("enemy_groups").items():
        offset = struct.unpack_from("<I", assets["data/btl_entry_ptr_table.bin"], i * 8)[0] - 0xD0D52D
        data = assets["data/enemy_battle_groups_table.bin"]
        expected = b"".join(struct.pack("<BH", e["Amount"], e["Enemy"]) for e in row["Enemies"] or []) + b"\xff"
        assert data[offset : offset + len(expected)] == expected, i
        bg = struct.unpack_from("<HH", assets["data/btl_entry_bg_table.bin"], i * 4)
        assert bg == (row["Background 1"], row["Background 2"]), i
    print("Enemy grid, spawn groups, battle rosters and background IDs verified")


def check_door_layout(rom, image, project, pack):
    assets = pack_assets(bytearray(pack[:-16]))
    pointers = assets["maps/door_pointer_table.bin"]
    config = assets["maps/door_config_table.bin"]
    data = assets["maps/door_data.bin"]
    directions = {"down": 0, "up": 1, "right": 2, "left": 3}
    grid = yaml.safe_load((project / "map_doors.yml").read_text(encoding="utf-8"))
    types = {"switch": 0, "ladder": 1, "rope": 1, "door": 2, "escalator": 3, "stairway": 4, "object": 5, "person": 6}
    if set(grid) != set(range(40)) or any(set(row) != set(range(32)) for row in grid.values()):
        raise ValueError("unexpected door grid dimensions")
    total = changed = 0
    for sector in range(1280):
        y, x = divmod(sector, 32)
        expected = [(d["Y"], d["X"], types[d["Type"]]) for d in grid[y][x] or []]
        if door_placements(image, sector) != expected:
            raise ValueError(f"door sector {sector}: placements differ from source")
        pos = struct.unpack_from("<I", pointers, sector * 4)[0] - 0xCF264F
        if pos < 0 or struct.unpack_from("<H", config, pos)[0] != len(expected):
            raise ValueError(f"wrong native door count in sector {sector}")
        source = struct.unpack_from("<I", image, 0x100000 + sector * 4)[0] - ROM_BASE
        for index, row in enumerate(grid[y][x] or []):
            at = pos + 2 + index * 5
            original = source + 2 + index * 5
            if config[at : at + 5] != image[original : original + 5]:
                raise ValueError(f"wrong native door in sector {sector}")
            kind, offset = struct.unpack_from("<BH", config, at + 2)
            length = (6, 0, 11, 0, 0, 4, 4)[kind]
            if length and data[offset : offset + length] != image[0xF0000 + offset : 0xF0000 + offset + length]:
                raise ValueError(f"wrong payload in sector {sector}")
            if kind == 2:
                flag, dy, dx, style = struct.unpack_from("<HHHB", data, offset + 4)
                if (flag, dx, dy & 0x3FFF, dy >> 14, style) != (
                    row["Event Flag"],
                    row["Destination X"],
                    row["Destination Y"],
                    directions[row["Direction"]],
                    row["Style"],
                ):
                    raise ValueError(f"wrong native destination in sector {sector}")
        total += len(expected)
        changed += door_placements(rom, sector) != expected
    print(f"Doors: {total} placements verified, {changed} sectors changed including types")


def check_world_layout(image, project):
    """Verify US-offset candidates independently against the pinned source."""
    for key, filename, fmt, columns in (
        ("hotspots", "map_hotspots.yml", "<4H", ("X1", "Y1", "X2", "Y2")),
        ("teleports", "teleport_destination_table.yml", "<HHBBH", ("X", "Y", "Direction", "Warp Style", "Unknown")),
    ):
        rows = yaml.safe_load((project / filename).read_text(encoding="utf-8"))
        start, count, stride, _ = WORLD_SPANS[key]
        # CoilSnake includes an extra empty row beyond the 234 native slots.
        native_count = count
        if key == "teleports":
            count += 1
        if set(rows) != set(range(count)) or struct.calcsize(fmt) != stride:
            raise ValueError(f"{filename}: unexpected row IDs or stride ({len(rows)} rows)")
        for i in range(count):
            values = tuple(rows[i][field] for field in columns)
            if i >= native_count and any(values):
                raise ValueError(f"{filename}: extra row {i} needs native support")
            if struct.unpack_from(fmt, image, start + i * stride) != values:
                raise ValueError(f"{filename}: row {i} differs from the pinned image")
        print(f"{filename}: {count} rows match the pinned image")


def check_sprites(project, pack):
    """Imported sprite groups match sprite_groups.yml; frames stay inside their banks."""
    rows = yaml.safe_load((project / "sprite_groups.yml").read_text(encoding="utf-8"))
    assets = pack_assets(bytearray(pack[:-16]))
    table = bytes(assets["overworld_sprites/sprite_grouping_ptr_table.bin"])
    data = bytes(assets["overworld_sprites/sprite_grouping_data.bin"])
    banks = bytes(assets["overworld_sprites/banks/11.bin"])
    if set(rows) != set(range(len(table) // 4)) or banks[:4] != b"SVSB":
        raise ValueError(f"{len(table) // 4} sprite groups for {len(rows)} source rows")
    first, count = banks[4], banks[5]
    if len(banks) != 8 + count * 0x10000:
        raise ValueError("sprite bank container size")
    for i, row in rows.items():
        off = struct.unpack_from("<I", table, 4 * i)[0] - 0xEF1A7F
        head = data[off : off + 9]
        want = (
            row["North/South Collision Width"],
            row["North/South Collision Height"],
            row["East/West Collision Width"],
            row["East/West Collision Height"],
        )
        if tuple(head[4:8]) != want:
            raise ValueError(f"sprite group {i}: collision box differs from source")
        if not row["Length"]:
            continue
        index = (head[8] & 0x3F) - first
        if not 0 <= index < count:
            raise ValueError(f"sprite group {i}: bank ${head[8]:02X} not imported")
        frame = head[1] >> 4, head[0]
        size = frame[0] * frame[1] * 32
        for k in range(row["Length"]):
            ptr = struct.unpack_from("<H", data, off + 9 + 2 * k)[0] & 0xFFFC
            if ptr + size > 0x10000:
                raise ValueError(f"sprite group {i} frame {k} runs past its bank")
    print(f"sprite groups: {len(rows)} match sprite_groups.yml, {count} banks from ${first | 0xC0:02X}")


def check_battle_sprites(project, pack):
    """Every enemy shows its Project PNG with its palette, and its map sprite and script."""
    enemies = yaml.safe_load((project / "enemy_configuration_table.yml").read_text(encoding="utf-8").expandtabs())
    assets = pack_assets(bytearray(pack))
    config = bytes(assets["data/enemy_configuration_table.bin"])
    art = bytes(assets["data/battle_sprites_pointers.bin"])
    if art[:4] != b"SVBX":
        raise ValueError("battle sprite container")
    count, palettes = struct.unpack_from("<HH", art, 4)
    table, extra_palettes = 8, 8 + 5 * count
    dims = {1: (4, 4), 2: (8, 4), 3: (4, 8), 4: (8, 8), 5: (16, 8), 6: (16, 16)}
    checked = extra = 0
    for i, row in enumerate(enemies.values()):
        rec = config[94 * i : 94 * (i + 1)]
        sprite, overworld, script = (struct.unpack_from("<H", rec, off)[0] for off in (28, 30, 43))
        if (overworld, script) != (row["Overworld Sprite"], row["Movement pattern"]):
            raise ValueError(f"enemy {i}: map sprite {overworld} or movement {script} differs from source")
        path = project / "BattleSprites" / f"{i:03d}.png"
        if path.exists() != bool(sprite):
            raise ValueError(f"enemy {i}: battle sprite {sprite} but PNG is {'there' if path.exists() else 'missing'}")
        if not sprite:
            continue
        offset, size = struct.unpack_from("<IB", art, table + 5 * (sprite - 1))
        if offset:
            gfx, extra = art[offset:], extra + 1
        else:
            key = f"battle_sprites/{sprite - 1}.gfx.raw"
            gfx = bytes(assets[key if key in assets else "US/" + key])
        pal = rec[53]
        if pal >= palettes:
            raise ValueError(f"enemy {i}: palette {pal} outside the pack")
        colors = (
            bytes(assets[f"battle_sprites/palettes/{pal}.pal"])
            if pal < 32
            else art[extra_palettes + 32 * (pal - 32) : extra_palettes + 32 * (pal - 31)]
        )
        colors = [tuple((c >> s & 31) << 3 for s in (0, 5, 10)) for c in struct.unpack("<16H", colors)]
        w, h = dims[size]
        image = Image.open(path)
        source = image.getpalette()
        if image.size != (w * 8, h * 8):
            raise ValueError(f"enemy {i}: size {size} for a {image.size} PNG")
        for block in range(w * h // 16):
            bx, by = block * 4 % w * 8, block * 4 // w * 32
            for tile in range(16):
                t = (block * 16 + tile) * 32
                for y in range(8):
                    p0, p1, p2, p3 = gfx[t + 2 * y], gfx[t + 2 * y + 1], gfx[t + 16 + 2 * y], gfx[t + 17 + 2 * y]
                    for x in range(8):
                        s = 7 - x
                        v = p0 >> s & 1 | (p1 >> s & 1) << 1 | (p2 >> s & 1) << 2 | (p3 >> s & 1) << 3
                        q = image.getpixel((bx + tile % 4 * 8 + x, by + tile // 4 * 8 + y))
                        if (
                            (v == 0) != (q == 0)
                            or v
                            and colors[v] != tuple(c & 0xF8 for c in source[3 * q : 3 * q + 3])
                        ):
                            raise ValueError(f"enemy {i} ({path.name}): pixel differs from source")
        checked += 1
    print(
        f"battle sprites: {checked} enemies match their PNG ({extra} from the extra sprites), {count} sprites, {palettes} palettes"
    )


def check_animations(project, pack):
    """Full-screen animations against the upstream pictures, pixel for pixel."""
    from PIL import Image

    from ebtools.hallz.decompress import decompress
    from ebtools.redux_pack import ANIMATION_FRAMES

    assets = pack_assets(bytearray(pack))
    for key, (entry, frames, _delay) in ANIMATION_FRAMES.items():
        data = decompress(bytes(assets[key]))
        size = len(data) - 8 - frames * 1792
        tiles = [
            [
                [data[16 * t + 2 * y] >> (7 - x) & 1 | (data[16 * t + 2 * y + 1] >> (7 - x) & 1) << 1 for x in range(8)]
                for y in range(8)
            ]
            for t in range(size // 16)
        ]
        for frame in range(frames):
            cells = struct.unpack_from("<896H", data, size + 8 + frame * 1792)
            picture = Image.open(project / f"Animations/{entry - 1}/{frame:03}.png").convert("RGB").load()
            colors = {}
            for y in range(224):
                for x in range(256):
                    cell = cells[y // 8 * 32 + x // 8]
                    tx, ty = x % 8 ^ (7 if cell & 0x4000 else 0), y % 8 ^ (7 if cell & 0x8000 else 0)
                    value = tiles[cell & 0x3FF][ty][tx]
                    if colors.setdefault(value, picture[x, y]) != picture[x, y]:
                        raise ValueError(f"animation {entry} frame {frame} differs at {x},{y}")
    print("Verified 28 animation frames against the upstream pictures")

    # Game Over, for Ness and for Jeff. Its tile numbers are 10 bits.
    tiles = decompress(bytes(assets["E1CFAF.gfx.lzhal"]))
    cells = struct.unpack_from("<1024H", decompress(bytes(assets["E1D5E8.arr.lzhal"])))
    for start, name in ((0, "Ness"), (0x8000, "Jeff")):
        picture = Image.open(project / f"Logos/DeathScreen_{name}.png").convert("RGB").load()
        colors = {}
        for y in range(224):
            for x in range(256):
                cell = cells[y // 8 * 32 + x // 8]
                tx, ty = x % 8 ^ (7 if cell & 0x4000 else 0), y % 8 ^ (7 if cell & 0x8000 else 0)
                at = start + (cell & 0x3FF) * 32 + 2 * ty
                planes = (tiles[at], tiles[at + 1], tiles[at + 16], tiles[at + 17])
                value = sum((plane >> (7 - tx) & 1) << bit for bit, plane in enumerate(planes)), cell >> 10 & 7
                if colors.setdefault(value, picture[x, y]) != picture[x, y]:
                    raise ValueError(f"Game Over for {name} differs at {x},{y}")

    # Battle swirls: upstream draws the inside of each frame's windows in black.
    pictures = sorted((project / "Swirls").rglob("*.png"), key=lambda p: (int(p.parent.name), int(p.stem)))
    for i, path in enumerate(pictures):
        data, pos = bytes(assets[f"swirls/{i}.swirl"]), 1
        size, lines = (4 if data[0] & 7 == 4 else 2), []
        while data[pos] and len(lines) < 224:
            each, count = data[pos] & 0x80, data[pos] & 0x7F or 128
            pos += 1
            for _ in range(count):
                lines.append(data[pos : pos + size])
                pos += size if each else 0
            pos += 0 if each else size
        lines += [b"\xff\0"] * (224 - len(lines))
        picture = Image.open(path).convert("L").load()
        for y, line in enumerate(lines[:224]):
            for x in range(256):
                inside = any(line[k] <= x <= line[k + 1] for k in range(0, len(line), 2))
                if inside == (picture[x, y] > 127):
                    raise ValueError(f"swirl frame {i} differs at {x},{y}")
    print(f"Verified the Game Over pictures and {len(pictures)} swirl frames")


def check_screens(image, project, pack):
    """Town map icons, cast names and PSI arrangements follow the Project."""
    from ebtools.hallz.decompress import decompress

    assets = pack_assets(bytearray(pack))
    maps = yaml.safe_load((project / "TownMaps/icon_positions.yml").read_text(encoding="utf-8").expandtabs())
    data, pos, icons = bytes(assets["town_maps/icon_placement.bin"]), 0, 0
    for rows in maps.values():
        for row in rows:
            x, y, _icon, flag = struct.unpack_from("<BBBH", data, pos)
            if (x, y, flag) != (row["X"], row["Y"], row["Event Flag"]):
                raise ValueError(f"town map icon {icons} differs from source")
            pos, icons = pos + 5, icons + 1
        if data[pos] != 0xFF:
            raise ValueError("town map icon list too long")
        pos += 1
    names = yaml.safe_load((project / "Cast/dynamic_names.yml").read_text(encoding="utf-8").expandtabs())
    text = bytes((c - 0x30) & 0xFF if c else 0 for c in assets["US/ending/guardian_text.bin"]).decode("ascii")
    if text.split("\0")[:-1] != [row["text"] for row in names.values()]:
        raise ValueError(f"cast names {text!r}")
    # Music: each song's packs, then every pack through the pointer table.
    if bytes(assets["music/dataset_table.bin"]) != image[0x4F70A : 0x4F70A + 573]:
        raise ValueError("song list differs from the reference")
    for i in range(169):
        bank, address = struct.unpack_from("<BH", image, 0x4F947 + 3 * i)
        start, blob = (bank << 16 | address) - 0xC00000, bytes(assets[f"audiopacks/{i}.ebm"])
        if blob[-2:] != bytes(2) or blob != image[start : start + len(blob)]:
            raise ValueError(f"audio pack {i} differs from the reference")
    settings = bytes(assets["data/psi_anim_cfg.bin"])
    for i in range(68):
        if i < 34:
            blob = bytes(assets[f"psianims/arrangements/{i}.arr.bundled"])
        else:
            # Redux's own animations: settings, colors, tiles and arrangement.
            record = settings[34 * 12 + 36 * (i - 34) :][:36]
            if record[:12] != image[0x320000 + 12 * i :][:12] or record[12:20] != image[0x320600 + 8 * i :][:8]:
                raise ValueError(f"PSI animation {i} differs from the reference")
            tiles, tiles_size, at, size = struct.unpack_from("<4I", record, 20)
            address = 0x0C0000 + struct.unpack_from("<H", record)[0]
            if settings[tiles : tiles + tiles_size] != image[address : address + tiles_size]:
                raise ValueError(f"PSI tiles {i} differ from the reference")
            blob = settings[at : at + size]
        bundles = struct.unpack_from("<H", blob, 2)[0]
        offsets = struct.unpack_from(f"<{bundles + 1}H", blob, 4)
        start = 4 + 2 * (bundles + 1)
        raw = b"".join(bytes(decompress(blob[start + a : start + b])) for a, b in zip(offsets, offsets[1:]))
        ptr = int.from_bytes(image[0x320400 + 4 * i : 0x320403 + 4 * i], "little") - 0xC00000
        if raw != bytes(decompress(memoryview(image)[ptr:])):
            raise ValueError(f"PSI arrangement {i} differs from the reference")
    for i, name in enumerate(("main", "mrsaturn", "large", "battle", "tiny")):
        widths = yaml.safe_load((project / f"Fonts/{i}_widths.yml").read_text(encoding="utf-8").expandtabs())
        if list(assets[f"US/fonts/{name}.bin"]) != [widths[k] for k in range(128)]:
            raise ValueError(f"{name} font widths differ from source")
    psi = yaml.safe_load((project / "psi_name_table.yml").read_text(encoding="utf-8").expandtabs())
    table = bytes(assets["data/psi_name_table.bin"])
    for i, row in psi.items():
        name = bytes(c - 0x30 for c in table[25 * i : 25 * i + 25].split(b"\0")[0]).decode("ascii")
        if name != row["Name"]:
            raise ValueError(f"PSI name {i}: {name!r}")
    abilities = yaml.safe_load((project / "psi_ability_table.yml").read_text(encoding="utf-8").expandtabs())
    table = bytes(assets["data/psi_ability_table.bin"])
    for i, row in abilities.items():
        levels = [row[f"Level learned by {who}"] for who in ("Ness", "Paula", "Poo")]
        spot = [row["PSI Menu position (X)"], row["PSI Menu position (Y)"]]
        entry = table[15 * i :][:15]
        if i and (int.from_bytes(entry[4:6], "little") != row["Action"] or list(entry[6:11]) != levels + spot):
            raise ValueError(f"PSI ability {i} differs from source")
    misc = yaml.safe_load((project / "text_misc.yml").read_text(encoding="utf-8").expandtabs())

    def text_of(key, start=0):
        return bytes((c - 0x30) & 0xFF for c in bytes(assets[key])[start:].split(b"\0")[0]).decode("ascii")

    battle = {
        "Bash": 0,
        "Goods": 1,
        "Auto Fight": 2,
        "PSI": 3,
        "Defend": 4,
        "Pray": 5,
        "Shoot": 6,
        "Spy": 7,
        "Run Away": 8,
        "Mirror": 9,
        "Do Nothing": 10,
    }
    for label, i in battle.items():
        if text_of("US/data/battle_menu_text.bin", 16 * i) != misc["Battle Menu"][label]:
            raise ValueError(f"battle menu label {label} differs from source")
    # text_misc.yml keeps EarthBound's keys; new_controls.ccs reorders the actions.
    menu = [text_of("US/data/command_window_text.bin", 10 * i) for i in range(6)]
    if menu != ["Goods", "Equip", "PSI", "Status", "Key Items", "Tools"] or sorted(menu) != sorted(
        misc["Out of Battle Menu"].values()
    ):
        raise ValueError(f"main menu labels {menu} differ from source")
    if text_of("data/phone_call_text.bin") != misc["Window Titles"]["Phone Window Title"]:
        raise ValueError("phone window title differs from source")
    if text_of("data/status_equip_window_text_14.bin") != misc["Equip Menu"]["To"]:
        raise ValueError("teleport window title differs from source")
    # Every line of the coffee and tea scenes, in order.
    scenes = (project / "ccscript/dialogue/coffee_tea_sequences.ccs").read_text(encoding="utf-8")
    coffee, tea = scenes.split("l_0xe10000:", 1)[1].split("l_0xe10652:", 1)
    for key, lines in (("US/coffee.bin", coffee), ("US/tea.bin", tea)):
        blob, pos = bytes(assets[key]), 0
        lines = re.findall(r'"(.*?)"', re.sub(r"//.*", "", lines))
        parts = [part for line in lines for part in re.split(r"\[.*?\]|\{.*?\}", line) if part]
        for line in parts:
            pos = blob.find(bytes(ord(c) + 0x30 for c in line), pos)
            if pos < 0:
                raise ValueError(f"{key} lacks {line!r}")
        if len(lines) < 20:
            raise ValueError(f"{key}: only {len(lines)} lines in source")
    source = (project / "ccscript/expansion/dont_care_names.ccs").read_text(encoding="utf-8")
    names_source = re.findall(r'^\s*dont_care_name\s*\("(.*?)"\)', source, re.M)
    care = bytes(assets["US/data/dont_care_names.bin"])
    found = [bytes(c - 0x30 for c in care[k : k + 11].rstrip(b"\0")).decode("ascii") for k in range(0, len(care), 11)]
    if len(found) != 49 or found != names_source:
        raise ValueError(f"Don't Care names {found}")
    print(f"screens: {icons} town map icons, {len(names)} cast names and 34 PSI arrangements match")


# Every short text the pinned image loads from code that reads differently from
# EarthBound's, by the LOADPTR. Imported ones are in ebtools/redux_pack.py.
IMPORTED_TEXT_LOADS = {
    0x012EBA,
    0x013432,
    0x01945B,
    0x01AB1A,
    0x01C423,
    0x01F70F,
    0x01F72A,
    0x01F745,
    0x01F760,
    0x01F77B,
    0x02378B,
    0x023808,
    0x0454BF,
    0x04E915,
    0x04E9B7,
    0x04EA60,
}
# Not texts, dialogue imported elsewhere, or the same text followed by another neighbor.
OTHER_TEXT_LOADS = {
    0x012FDA,
    0x012FEF,
    0x01A163,
    0x01DBFC,
    0x01F189,
    0x01F208,
    0x01FB05,
    0x01FBB7,
    0x01FC69,
    0x02B1F4,
    0x02B21C,
    0x03E7BB,
    0x03E7CE,
}


def check_text_loads(rom, image):
    """No other short text loaded by the code differs from EarthBound's."""

    def loads(data):
        found = {}
        for match in re.finditer(rb"(?=\xa9(..)\x85(.)\xa9(..)\x85(.))", data[:0x50000], re.S):
            if match[2][0] + 2 == match[4][0]:
                target = int.from_bytes(match[1] + match[3], "little") - ROM_BASE
                if 0 <= target < len(data):
                    found[match.start()] = target
        return found

    def text(data, pos):
        return data[pos : pos + 90].split(b"\0")[0][:70]

    old, new = loads(rom), loads(image)
    changed = set()
    for load in old.keys() & new.keys():
        a, b = text(rom, old[load]), text(image, new[load])
        if a != b and len(a) > 1 and any(t[:3] and all(0x50 <= c < 0xB0 for c in t[:3]) for t in (a, b)):
            changed.add(load)
    unknown = changed - IMPORTED_TEXT_LOADS - OTHER_TEXT_LOADS
    if unknown or not changed >= IMPORTED_TEXT_LOADS:
        raise ValueError(f"unexpected text loads {sorted(map(hex, unknown))}, missing {IMPORTED_TEXT_LOADS - changed}")
    print(f"short texts: {len(IMPORTED_TEXT_LOADS)} loads imported")


def check_event_scripts(rom, image, project, pack):
    """Redux's new movement scripts and C3 edits are in the pack (movement_reloc.ccs)."""
    source = (project / "ccscript/redux/movement_reloc.ccs").read_text(encoding="utf-8")
    custom = re.findall(r"adr24\((\w+)\.(\w+)\)", source.split("command DEFINE_CUSTOM_POINTERS", 1)[1].split("}", 1)[0])
    assets = pack_assets(bytearray(pack[:-16]))
    blob = bytes(assets["US/events/event_script_pointers.bin"])
    count, nbanks = struct.unpack_from("<HB", blob, 4)
    if blob[:4] != b"SVES" or count != 895 + len(custom):
        raise ValueError(f"{count} event scripts for {895 + len(custom)} in movement_reloc.ccs")
    pos = 7 + 7 * nbanks
    data = pos + 3 * count
    banks = {}
    for i in range(nbanks):
        bank, base, size = struct.unpack_from("<BHI", blob, 7 + 7 * i)
        banks[bank] = (blob[data : data + size], base)
        data += size
    if data != len(blob):
        raise ValueError("event script container size")
    us = rom[0x0400D4 : 0x0400D4 + 895 * 3]
    # 788-798 are the title screen (m2_title_screen_movements.ccs).
    entries = blob[pos : pos + 895 * 3]
    moved = [i for i in range(895) if entries[3 * i : 3 * i + 3] != us[3 * i : 3 * i + 3]]
    if moved != list(range(788, 799)) or any(entries[3 * i + 2] not in banks for i in moved):
        raise ValueError(f"unexpected moved event scripts {moved}")
    for i, (_module, label) in enumerate(custom, 895):
        ptr = int.from_bytes(blob[pos + 3 * i : pos + 3 * i + 3], "little")
        if ptr >> 16 not in banks:
            raise ValueError(f"script {i} ({label}) in bank ${ptr >> 16:02X}, not imported")
    # PostWarp_Letterbox: m_ondraw($9FF0), instantLetterbox by its native id,
    # then UPDATE_LETTERBOX_HDMA_TABLE ($C2D0AC).
    ptr = int.from_bytes(blob[pos + 3 * 896 : pos + 3 * 896 + 3], "little")
    code, base = banks[ptr >> 16]
    if code[(ptr & 0xFFFF) - base :][:11] != bytes.fromhex("22f09f42020000 42acd0c2".replace(" ", "")):
        raise ValueError("script 896 is not PostWarp_Letterbox with native routines")
    c3 = bytes(assets["US/events/bank_c3_scripts_combined.bin"])
    if c3 != image[0x030000 : 0x030000 + len(c3)]:
        raise ValueError("bank C3 scripts differ from the reference")
    changed = sum(a != b for a, b in zip(c3, rom[0x030000:]))
    print(
        f"event scripts: {count} ({len(custom)} new from movement_reloc.ccs), banks "
        f"{', '.join(f'${b:02X}' for b in sorted(banks))}, {changed} bytes of C3 edits"
    )


def check_shops(project, pack):
    """Each expanded shop's seven items match expand_shops.ccs in the pinned source."""
    ccs = project / "ccscript"
    items = dict(re.findall(r"define\s+(\w+)\s*=\s*(\d+)", (ccs / "definitions/items.ccs").read_text(encoding="utf-8")))
    items["NONE"] = "0"
    source = (ccs / "expansion/expand_shops.ccs").read_text(encoding="utf-8").split("NewShopTable:", 1)[1]
    rows = [
        [int(items[name.strip()]) for name in m.split(",")] for m in re.findall(r"ShopDefinition\(([^)]*)\)", source)
    ]
    custom = (ccs / "expansion/expand_shops.ccs").read_text(encoding="utf-8").split("NewShopTable:", 1)[0]
    rows += [
        [int(items[name.strip()]) for name in m.split(",")]
        for m in re.findall(r"^\s*ShopDefinition\(([^)]*)\)", custom, re.M)
    ]
    table = bytes(pack_assets(bytearray(pack[:-16]))["data/store_table.bin"])
    if len(rows) != len(table) // 7 or bytes(sum(rows, [])) != table:
        raise ValueError(
            f"store table differs from expand_shops.ccs ({len(rows)} source rows, {len(table) // 7} imported)"
        )
    print(f"store table: {len(rows)} shops match expand_shops.ccs")


def compare(rom, image, pack, report):
    assets = pack_assets(bytearray(pack[:-16]))
    failures = []
    for key, asset, expected in (
        ("hotspots", "data/hotspot_coordinates.bin", 1),
        ("teleports", "data/teleport_destination_table.bin", 9),
    ):
        start, count, stride, _ = WORLD_SPANS[key]
        if report[key] != expected or bytes(assets[asset]) != image[start : start + count * stride]:
            failures.append(f"{key}: expected {expected} changed rows and an exact reference match")

    for key, asset in (("contacts", "telephone_contacts_table"), ("deliveries", "timed_delivery_table")):
        start, count, stride, _ = WORLD_SPANS[key]
        if bytes(assets[f"data/{asset}.bin"]) != image[start : start + count * stride]:
            failures.append(f"{key}: packed records differ from pinned image")
    if report["world_text"] != {"contacts": 5, "deliveries": 20}:
        failures.append("unexpected contact or delivery target count")

    for (key, start, count, stride), name in zip(
        (TABLES[0], TABLES[2]), ("item_configuration", "enemy_configuration"), strict=True
    ):
        spans = TABLE_FIELDS[key]
        got = fields(assets[f"data/{name}_table.bin"], 0, count, stride, spans)
        want = fields(image, start, count, stride, spans)
        bad = [i for i, (a, b) in enumerate(zip(got, want, strict=True)) if a != b]
        if bad:
            failures.append(f"{key}: rows {bad[:10]} differ from the reference")
        print(f"{key}: {count} rows match the reference")

    _, _, count, stride = TABLES[1]
    live = action_table_address(image) - ROM_BASE
    table = assets["data/battle_action_table.bin"]
    unresolved = set(report["actions"]["unresolved_code"])
    for i in range(count):
        row, ref = table[i * stride : (i + 1) * stride], image[live + i * stride : live + (i + 1) * stride]
        if row[:4] != ref[:4] or (i not in unresolved and row[8:12] != ref[8:12]):
            failures.append(f"action {i} differs from the reference")
    # Rows whose text Redux moved must point at it. The others keep their US label.
    us_start = TABLES[1][1]
    flat = dict(_dialogue_labels().values())
    moved = 0
    for i in range(count - 1):  # The Lucky sandwich uses the original food text.
        at = i * stride + 4
        text = int.from_bytes(image[live + at : live + at + 4], "little")
        if text == int.from_bytes(rom[us_start + at : us_start + at + 4], "little"):
            continue
        moved += 1
        want = text if TEXT_REGION[0] <= text < TEXT_REGION[1] else flat[text]
        if int.from_bytes(table[at : at + 4], "little") != want:
            failures.append(f"action {i} text differs from the reference")
    print(f"action text: {moved} rows moved by Redux")
    if table[count * stride :] != image[live + count * stride : live + (count + 1) * stride]:
        failures.append("the skip sandwich action differs from the reference")
    if bytes(assets["data/playable_character_graphics_table.bin"]) != image[0x3F2B5 : 0x3F2B5 + 272]:
        failures.append("party sprites differ from the reference")
    print(f"actions: {count - len(unresolved)} rows match, code kept from US for {sorted(unresolved)}")

    if bytes(assets["data/condiment_table.bin"]) != image[0x15EA77:0x15EBAB]:
        failures.append("condiments differ from the reference")
    if bytes(assets["data/initial_stats.bin"]) != image[0x15F5F5:0x15F645]:
        failures.append("starting items differ from the reference")
    if bytes(assets["data/stats_growth_vars.bin"]) != image[0x15EA5B:0x15EA77]:
        failures.append("stats growth differs")
    for i, name in enumerate(("main", "mrsaturn", "battle", "tiny", "large")):
        widths, gfx, stride_f, _ = struct.unpack_from("<IIHH", image, 0x3F054 + i * 12)
        for suffix, addr, size in (("bin", widths, 128), ("gfx", gfx, 128 * stride_f)):
            if bytes(assets[f"US/fonts/{name}.{suffix}"]) != image[addr - ROM_BASE : addr - ROM_BASE + size]:
                failures.append(f"font {name}.{suffix} differs")
    print("stats growth and five fonts checked")

    # Item help and enemy encounter/defeat text point at Redux's text.
    flat = dict(_dialogue_labels(ROOT).values())
    pointers = 0
    for name, table, offsets in TEXT_POINTERS:
        _key, start, count, stride = TABLES[table]
        out = assets[f"data/{name}_table.bin"]
        for i in range(count):
            for off in offsets:
                want = struct.unpack_from("<I", image, start + i * stride + off)[0]
                got = struct.unpack_from("<I", out, i * stride + off)[0]
                if want == struct.unpack_from("<I", rom, start + i * stride + off)[0]:
                    continue
                pointers += 1
                if got != (want if TEXT_REGION[0] <= want < TEXT_REGION[1] or not want else flat.get(want)):
                    failures.append(f"{name} {i} text pointer {got:#x} for ${want:06X}")
    print(f"text pointers: {pointers} item and enemy text pointers follow Redux")

    blob = bytes(assets["dialogue/dialogue.bin"])
    magic, version, alias_off, aliases, region_off, region_size, base = struct.unpack("<4sIIIIII", blob[-28:])
    if (magic, version, base, region_size) != (b"RDXT", 2, TEXT_REGION[0], TEXT_REGION[1] - TEXT_REGION[0]):
        failures.append("unexpected dialogue trailer")
    labels = _dialogue_labels(ROOT)
    relocated = 0
    for snes, _flat in labels.values():
        off = snes - ROM_BASE
        if image[off] == 0x0A and TEXT_REGION[0] <= struct.unpack_from("<I", image, off + 1)[0] < TEXT_REGION[1]:
            relocated += 1
    us_labels = len({snes for snes, _flat in labels.values()})
    if aliases != relocated + us_labels:
        failures.append(f"{aliases} aliases for {relocated} relocated and {us_labels} US labels")
    # Each relocated label's jump is also written into the US copy, and every
    # byte Redux changed in place lies inside one of those jumps, so text that
    # runs on into a relocated label reads Redux's version. Four labels sit
    # within a neighbour's jump: CoilSnake wrote their jumps first and the
    # neighbour's overwrote all but the top target bytes, so they are dead in
    # Redux as well. Those leftovers are counted, not imported.
    jumps, _unchanged, edited = _classify(rom, image, labels)
    starts = sorted(labels[n][0] for n in jumps)
    unwritten = 0
    for name, target in jumps.items():
        at = labels[name][1] - 0x100000
        unwritten += blob[at : at + 5] != struct.pack("<BI", 0x0A, target)
    ends = sorted(s for s, _f in labels.values())
    clobbered = {
        s
        for s in ends
        if any(a != s and a < s + 5 and s < a + 5 for a in starts[max(0, bisect.bisect_left(starts, s) - 1) :][:3])
    }
    uncovered, leftovers = 0, set()
    for name in edited:
        snes = labels[name][0]
        end = ends[bisect.bisect_right(ends, snes)] if snes < ends[-1] else snes + 1
        for a in range(snes, end):
            if image[a - ROM_BASE] != rom[a - ROM_BASE]:
                i = bisect.bisect_right(starts, a) - 1
                if i >= 0 and a < starts[i] + 5:
                    continue
                owner = next((c for c in clobbered if c <= a < c + 5), None)
                if owner is None:
                    uncovered += 1
                else:
                    leftovers.add(owner)
    if unwritten or uncovered:
        failures.append(f"{unwritten} jumps not written, {uncovered} in-place bytes outside a jump")
    if len(leftovers) > 4:
        failures.append(f"{len(leftovers)} labels with overwritten jumps")
    print(
        f"dialogue: {len(edited)} labels edited in place, all inside relocated jumps "
        f"({len(leftovers)} overwritten label jumps left over)"
    )
    text = blob[region_off : region_off + region_size]
    ref = image[TEXT_REGION[0] - ROM_BASE : TEXT_REGION[1] - ROM_BASE]
    diff = [i for i in range(len(ref)) if text[i] != ref[i]]
    mapped = sum(report["asmcalls"]["mapped"].values())
    # Only the three address bytes of each mapped asmcall may differ.
    if len(diff) > 3 * mapped:
        failures.append(f"{len(diff)} text bytes differ for {mapped} mapped calls")
    print(f"dialogue: {aliases} aliases, region matches except {len(diff)} bytes in {mapped} mapped calls")
    unmapped = report["asmcalls"]["unmapped"]
    print(f"asmcall targets without a native equivalent: {len(unmapped)} ({sum(unmapped.values())} sites)")
    return failures


def run_game(pack, frames=60):
    if not EXE.exists():
        return None
    proc = subprocess.run(  # noqa: S603
        [EXE, "--game", "redux", "--headless", "--no-mods", "--pack", pack, "--frames", str(frames)],
        capture_output=True,
        text=True,
        timeout=60,
        check=False,
    )
    return proc.returncode, proc.stdout + proc.stderr


def main():
    if len(sys.argv) not in (4, 5):
        sys.exit(__doc__)
    rom = load_rom(Path(sys.argv[1]))
    image = build_reference(rom, Path(sys.argv[2]))
    project = Path(sys.argv[2]) / "Project"
    check_world_layout(image, project)
    base = Path(sys.argv[3]).read_bytes()
    pack, report = build(rom, image, base, ROOT)
    check_map_palettes(image, pack)
    check_tilesets(image, project, pack)
    check_terrain(rom, project, pack)
    check_door_layout(rom, image, project, pack)
    check_npc_layout(rom, image, project, base, pack)
    check_npc_placements(project, pack)
    check_shops(project, pack)
    check_sprites(project, pack)
    check_battle_sprites(project, pack)
    check_animations(project, pack)
    check_screens(image, project, pack)
    check_event_scripts(rom, image, project, pack)
    check_text_loads(rom, image)
    print(f"reference ok, pack r{verify(pack)} sha256 {hashlib.sha256(pack).hexdigest()[:16]}")
    failures = compare(rom, image, pack, report)

    if len(sys.argv) == 5:
        old = preview(rom, Path(sys.argv[4]).read_bytes(), base, ROOT)
        if hashlib.sha256(old).hexdigest() != PREVIEW_HASH:
            failures.append("preview no longer rebuilds to its recorded hash")
        print("preview rebuilds unchanged")

    with tempfile.TemporaryDirectory() as tmp:
        good = Path(tmp, "redux.svpack")
        good.write_bytes(pack)
        damaged = Path(tmp, "damaged.svpack")
        damaged.write_bytes(pack[:100000] + bytes([pack[100000] ^ 1]) + pack[100001:])
        cut = Path(tmp, "interrupted.svpack")
        cut.write_bytes(pack[: len(pack) // 2])
        for path, ok in ((good, True), (damaged, False), (cut, False)):
            result = run_game(path)
            if result is None:
                print("isolated build missing: skipped game loads")
                break
            code, log = result
            loaded = code == 0 and "FATAL" not in log
            if loaded != ok:
                failures.append(f"{path.name}: expected {'load' if ok else 'rejection'}, got exit {code}: {log[-200:]}")
            print(f"{path.name}: {'loads' if loaded else 'rejected'}")
        for name, data in (("damaged", damaged.read_bytes()), ("interrupted", cut.read_bytes())):
            try:
                verify(data)
                failures.append(f"verify accepted the {name} pack")
            except ValueError:
                pass

    if failures:
        sys.exit("\n".join(["FAILED:", *failures]))
    print("Redux reference comparison passed")


if __name__ == "__main__":
    main()
