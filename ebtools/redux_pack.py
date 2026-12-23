"""Build the versioned native Redux pack from the pinned upstream reference.

Unlike the preview, which accepts one fixed file, this pack is checked by
structure. Inputs are the player's clean US ROM, the pinned upstream checkout
(for its committed BPS) and the verified EarthBound base pack. Setup bundles
that BPS as PATCH_NAME, so players need only their ROM (`build_from_patch`).

    python -m ebtools.redux_pack ROM CHECKOUT BASE.svpack OUT.svpack [--report]

Layout: the preview pack format with tag RDX2 and the reference image SHA-1
in the header, then a 16-byte footer: magic, data revision, CRC32 of every
byte before the footer. src/data/asset_pack.c checks all three.
"""

import argparse
import collections
import hashlib
import json
import re
import struct
import sys
import zlib
from pathlib import Path

from ebtools.cli.build_pack import BuildPackError, load_rom
from ebtools.redux import TABLES
from ebtools.redux_preview import BASE, _dialogue_labels, _repack, import_fonts, pack_assets
from ebtools.redux_reference import PINNED_COMMIT, PINNED_IMAGE_SHA1, WORLD_SPANS, build_reference, image_from_patch
from ebtools.redux_text import build_dialogue

TAG = b"RDX2"
# Upstream's committed patch at the pinned commit, bundled in the setup tool.
PATCH_NAME = "MaternalBound-Redux.bps"
FOOTER_MAGIC = b"SVRDX2\0\0"
FOOTER_SIZE = 16
# Increase when the imported data changes for the same reference image.
DATA_REVISION = 26  # ending and Starman Jr. animations, swirls, Game Over
# CCScript compiles at $F31000 (upstream Makefile). Relocated text and the
# tables that follow it run to the end of the 4 MiB image.
TEXT_REGION = (0xF31000, 0x1000000)

ROM_BASE = 0xC00000
PARTY_SPRITES = 0xC3F2B5 - ROM_BASE  # PLAYABLE_CHAR_GFX_TABLE, 17 rows of 8 words
# Redux moves the battle action table (Extended_Battle_Action_Table.ccs). Every
# LDA long,X that reads it must agree on the new address.
ACTION_TABLE_LOADS = (0xC11FF1, 0xC1B6E4, 0xC1B80E, 0xC1C9E7, 0xC1CD55, 0xC1CDCF, 0xC244D4, 0xC256EE)
ACTION_FIELDS = ((0, 4), (8, 12))

# Routines Redux text calls through [1A 0C addr24 ret] (cc_asmcall) that have a
# native equivalent, found by their code rather than by address. The id
# replaces the address in the imported text. Entries are (id, name, signature,
# offset of the entry point in the signature); several routines that upstream
# assembles back to back share one signature. Keep in step with
# redux_asmcall() in src/game/display_text_cc.c. Calls to unmodified US
# routines keep their address and are handled by it.
_HP_BOX = bytes.fromhex(  # data_24.ccs HP_Box_Control: _enable_blink, _disable_blink, _black_box
    "a900144c4459a900044c44594b620600f402005cdd9cc1a9000c8d1d9a8d7c9a8ddb9a8d3a9ba901008d23966b"
)
_MOONSIDE_HP = bytes.fromhex(  # data_53.ccs Store_HP, Restore_HP, HP_Red_Box, Restore_HP_Box_Palette
    "ad159a8d2b96add39a8d2d966bad2b968d159a9c2b96ad2d968dd39a9c2d966badcd9929ff008d2f96a90821850e"
    "a9e0008510a24000a9000222d28ec0a90800226b85c06be220ad2f968dcd99228fecc19c2f966b"
)
ASM_ROUTINES = (
    # LDA #23, STA $ADAE, LDA #4, STA $ADB0, then the bar loop up to its CMP.
    (
        1,
        "doLetterbox",
        bytes.fromhex(
            "a917008daeada904008db0ada90000a0e000485a8db2ad8cb4ad22acd0c2a9020022e829c4225687c07a688888881a1a1ac92800"
        ),
        0,
    ),
    (
        2,
        "instantLetterbox",
        bytes.fromhex("a917008daeada904008db0ada928008db2ada9b8008db4ad22acd0c2a9020022e829c4225687c06b"),
        0,
    ),
    (
        3,
        "closeLetterbox",
        bytes.fromhex(
            "a917008daeada904008db0ada92700a0b900485a8db2ad8cb4ad22acd0c2a9020022e829c4225687c07a68c8c8c83a3a3ac90000"
        ),
        0,
    ),
    # run_stamina_mechanic.ccs: both timers full (primary $BF, secondary $8F).
    (4, "stamina_reset", bytes.fromhex("e220a9bf8d5032a90f09808d5132c2206b"), 0),
    # ccexpand.ccs CCUseItem: item from argument memory, party leader, slot 0,
    # then into OVERWORLD_USE_ITEM at $C1AFAB.
    (
        5,
        "CCUseItem",
        bytes.fromhex(
            "c2310b7b69d0ff5b229efafba506e2208501c220ad919829ff001a852a8504642ca90100852e"
            "64026424642664284b620600f402005cabafc1"
        ),
        0,
    ),
    # cc_effects.ccs doFadeOut: one parameter byte, FADE_OUT(1, speed), wait.
    (6, "doFadeOut", bytes.fromhex("a001002232fafbadba9729ff00aaa90100227a88c0ad280029ff00f0034c52e5"), 0),
    # reset_routine.ccs Reset: reinitialise the CPU and jump to the reset vector code.
    (7, "Reset", bytes.fromhex("a900005ba9ff011ba90000a20000a0000018fbe235c2ca5c0080c0"), 0),
    # psi_battle_anims.ccs In_Battle_Check: LDA BATTLE_MODE_FLAG.
    (8, "In_Battle_Check", bytes.fromhex("1f025b02101e02ad43966b"), 7),
    # ShopSys.ccs Saturn_Font_Check: LDA WINDOW_STATS[0].font.
    (9, "Saturn_Font_Check", bytes.fromhex("fb000a5a70fb00ad65866b"), 7),
    (10, "_enable_blink", _HP_BOX, 0),
    (11, "_disable_blink", _HP_BOX, 6),
    (12, "_black_box", _HP_BOX, 12),
    (13, "Store_HP", _MOONSIDE_HP, 0x00),
    (14, "Restore_HP", _MOONSIDE_HP, 0x0D),
    (15, "HP_Red_Box", _MOONSIDE_HP, 0x20),
    (16, "Restore_HP_Box_Palette", _MOONSIDE_HP, 0x45),
    # goods_menu_equip.ccs ASM_Unequip: two parameter bytes (char, slot).
    (
        17,
        "ASM_Unequip",
        bytes.fromhex(
            "c2310b487b69eeff5b68a002002232fafbadbb9729ff00f0034c99eb4b620600f402005cdc03c1a506aa"
            "adba9729ff00f0034cb4ebda4b620600f402005c0a04c1fa"
        ),
        0,
    ),
    # movscr_codes.ccs _ASM_refreshgraphics (m_refresh_graphics), called from
    # movement scripts: render with the entity's current animation frame.
    (18, "_ASM_refreshgraphics", bytes.fromhex("a488b9f2108d92285cc4a4c0"), 0),
    # m2_title_screen_movements.ccs: decompress the colors of the "2" to
    # BUFFER+$1000. Movement scripts only.
    (
        19,
        "ASM_copy_2_into_high_buffer",
        bytes.fromhex("c2310b7b69eaff5baf9eecc0850eafa3ecc08510a900108512a97f008514229e1ac42b6b"),
        0,
    ),
)
# Unmodified US routines Redux text calls by address; redux_asmcall() runs
# their native ports.
US_ASM_ROUTINES = {
    0xC10000: "HIDE_HPPP_WINDOWS_LONG",  # stdext.ccs close_hp
    0xC13D03: "DEBUG_Y_BUTTON_FLAG",
    0xC13EE7: "DEBUG_Y_BUTTON_GOODS",
    0xC3E4CA: "CLEAR_INSTANT_PRINTING",
    0xC3E4D4: "SET_INSTANT_PRINTING",
}
ASMCALL = re.compile(rb"\x1a\x0c(...)([\x00-\x03\x80-\x83])", re.DOTALL)
ITEM_FIELDS = ((0, 35),)
ENEMY_FIELDS = ((0, 45), (53, 94))  # all but the two text pointers
# Text pointers: item help text, enemy encounter and defeat text.
TEXT_POINTERS = (("item_configuration", 0, (35,)), ("enemy_configuration", 2, (45, 49)))


# expansion/expand_shops.ccs moves the store table and adds shops 66-68.
# Its only reader is the LDA long,X at $C19DF7 (US: $D576B2).
SHOP_TABLE_LOAD = 0xC19DF7
SHOP_COUNT = 69
SHOP_STRIDE = 7


def import_shops(image: bytes) -> bytes:
    off = SHOP_TABLE_LOAD - ROM_BASE
    if image[off] != 0xBF:
        raise ValueError(f"expected LDA long,X at ${SHOP_TABLE_LOAD:06X}")
    start = int.from_bytes(image[off + 1 : off + 4], "little") - ROM_BASE
    if not 0 <= start <= len(image) - SHOP_COUNT * SHOP_STRIDE:
        raise ValueError("shop table outside the image")
    return bytes(image[start : start + SHOP_COUNT * SHOP_STRIDE])


# Every LOADPTR SPRITE_GROUPING_PTR_TABLE (US $EF133F): LDA #lo / STA dp /
# LDA #bank. Redux relocates the table, its groups and the graphics banks.
# Redux relocates the movement (event) script pointer table to add scripts
# 895 on (movement_reloc.ccs). The LDA long at $C093DA reads its address.
EVENT_TABLE_LOAD = 0x093DA
US_EVENT_SCRIPTS = 895
# m2_title_screen_movements.ccs replaces the title screen scripts (788-798).
TITLE_SCRIPTS = range(787, 799)
C3_SCRIPTS = (0x030000, 0xE012)  # bank_c3_scripts_combined.bin
SCRIPT_CALLROUTINE = re.compile(rb"\x42(...)", re.DOTALL)
SCRIPT_LONG = re.compile(rb"[\x03\x04](..[\xc0-\xff])", re.DOTALL)


def import_event_scripts(rom: bytes, image: bytes, assets: dict) -> tuple[dict[str, bytes], dict]:
    """Import Redux's extra movement scripts and its in-place script edits.

    US/events/event_script_pointers.bin becomes an "SVES" container: the full
    pointer table, then every bank that new or moved scripts live in, copied
    whole.
    The native loader registers those banks next to C3/C4. Recognised Redux
    routines called from them (callroutine $42) get their native id, as in
    text.
    """
    lo = image[EVENT_TABLE_LOAD + 1 : EVENT_TABLE_LOAD + 4]
    table = int.from_bytes(lo, "little") - ROM_BASE
    us = bytes(assets["US/events/event_script_pointers.bin"])
    if len(us) != US_EVENT_SCRIPTS * 3:
        raise ValueError("unexpected US event script table")
    entries = []
    while True:
        i = len(entries)
        ptr = int.from_bytes(image[table + 3 * i : table + 3 * i + 3], "little")
        if i >= US_EVENT_SCRIPTS and ptr >> 16 < 0xC0:
            break
        entries.append(ptr)
    for i in range(US_EVENT_SCRIPTS):
        if i not in TITLE_SCRIPTS and entries[i] != int.from_bytes(us[3 * i : 3 * i + 3], "little"):
            raise ValueError(f"Redux moved event script {i}")
    c3 = image[C3_SCRIPTS[0] : C3_SCRIPTS[0] + C3_SCRIPTS[1]]
    # New banks: those of the new scripts and of long jumps or calls that
    # Redux wrote into bank C3 (where the opcode itself is new).
    banks = {p >> 16 for i, p in enumerate(entries) if i >= US_EVENT_SCRIPTS or i in TITLE_SCRIPTS}
    us_c3 = rom[C3_SCRIPTS[0] : C3_SCRIPTS[0] + C3_SCRIPTS[1]]
    for m in SCRIPT_LONG.finditer(c3):
        if c3[m.start()] != us_c3[m.start()]:
            banks.add(m.group(1)[2])
    banks -= {0xC3, 0xC4}
    routines = find_routines(image)
    blob = bytearray(b"SVES" + struct.pack("<HB", len(entries), len(banks)))
    data = bytearray()
    mapped = collections.Counter()
    for bank in sorted(banks):
        start = (bank - 0xC0) << 16
        chunk = bytearray(image[start : start + 0x10000])
        for m in SCRIPT_CALLROUTINE.finditer(bytes(chunk)):
            target = int.from_bytes(m.group(1), "little")
            if target in routines:
                ident, name = routines[target]
                chunk[m.start(1) : m.end(1)] = ident.to_bytes(3, "little")
                mapped[name] += 1
        blob += struct.pack("<BHI", bank, 0, len(chunk))
        data += chunk
    for ptr in entries:
        blob += ptr.to_bytes(3, "little")
    blob += data
    report = {
        "scripts": len(entries),
        "banks": [f"{b:02X}" for b in sorted(banks)],
        "c3_bytes_changed": sum(x != y for x, y in zip(c3, us_c3)),
        "routines": dict(mapped),
    }
    return {"US/events/event_script_pointers.bin": bytes(blob), "US/events/bank_c3_scripts_combined.bin": c3}, report


SPRITE_TABLE_LOADS = (0x1DF9, 0x1E79, 0x1FE0, 0x7A8B, 0x4B1D0)
US_GROUP_DATA = 0xEF1A7F  # native group pointers stay relative to this
SPRITE_BANK_MAGIC = b"SVSB"


def sprite_table_address(image: bytes) -> int:
    found = set()
    for pos in SPRITE_TABLE_LOADS:
        code = image[pos : pos + 8]
        if code[0] != 0xA9 or code[3] != 0x85 or code[5] != 0xA9 or code[7] != 0x00:
            raise ValueError(f"expected LOADPTR at file offset {pos:#x}")
        found.add(code[6] << 16 | code[2] << 8 | code[1])
    if len(found) != 1:
        raise ValueError("sprite group table loads disagree")
    return found.pop()


def import_sprites(image: bytes) -> dict[str, bytes]:
    """Repack Redux's sprite groups and graphics banks for the native loader.

    Groups lie between the lowest group pointer and the table itself. Native
    code reads group pointers relative to the US $EF1A7F, so they are rebased.
    The banks the groups use go behind an SVSB header in banks/11.bin.
    """
    table = sprite_table_address(image) - ROM_BASE
    pointers = []
    while True:
        ptr = struct.unpack_from("<I", image, table + 4 * len(pointers))[0]
        if not ROM_BASE <= ptr < table + ROM_BASE:
            break
        pointers.append(ptr - ROM_BASE)
    if not pointers:
        raise ValueError("empty sprite group table")
    start = min(pointers)
    if table - start > 0xFFFF - (US_GROUP_DATA & 0xFFFF):
        raise ValueError("unexpected sprite group layout")
    data = image[start:table]
    banks = set()
    ordered = sorted(set(pointers)) + [table]
    for here, after in zip(ordered, ordered[1:]):
        bank = image[here + 8]
        frames = (after - here - 9) // 2
        if not bank:
            continue
        if bank < 0xC0 or frames < 0:
            raise ValueError(f"sprite group at ${here + ROM_BASE:06X}: bad bank or size")
        banks.add(bank)
    first, last = min(banks), max(banks)
    if last - first + 1 > 16 or (first & 0x3F) + last - first + 1 > 0x40:
        raise ValueError("sprite banks outside the native range")
    blob = bytearray(SPRITE_BANK_MAGIC + bytes([first & 0x3F, last - first + 1, 0, 0]))
    for bank in range(first, last + 1):
        blob += image[(bank - 0xC0) << 16 : (bank - 0xBF) << 16]
    ptrs = b"".join(struct.pack("<I", US_GROUP_DATA + p - start) for p in pointers)
    return {
        "overworld_sprites/sprite_grouping_ptr_table.bin": ptrs,
        "overworld_sprites/sprite_grouping_data.bin": bytes(data),
        "overworld_sprites/banks/11.bin": bytes(blob),
    }


BATTLE_SPRITE_LOADS = (0x2EBE0, 0x2F014, 0x2F065)  # LDA long,X of the sprite table
BATTLE_PALETTE_LOAD = 0x2EF74  # LOADPTR
BATTLE_SPRITE_SLOTS, BATTLE_PALETTE_SLOTS = 110, 32  # in the native asset list
BATTLE_SPRITE_BYTES = (0, 512, 1024, 1024, 2048, 4096, 8192)  # by size enum


def import_battle_sprites(image: bytes, assets) -> tuple[dict[str, bytes], dict]:
    """Decode the enemies' battle sprites and palettes.

    CoilSnake renumbers both. The first ones fill the native asset slots, so
    mods can still replace them. The rest go behind the pointer table, in the
    SVBX layout described in src/game/battle_ui.c.
    """
    from ebtools.hallz.decompress import decompress

    tables = {int.from_bytes(image[p : p + 3], "little") for p in BATTLE_SPRITE_LOADS}
    if len(tables) != 1 or any(image[p - 1] != 0xBF for p in BATTLE_SPRITE_LOADS):
        raise ValueError("battle sprite table loads disagree")
    table = tables.pop() - ROM_BASE
    code = image[BATTLE_PALETTE_LOAD : BATTLE_PALETTE_LOAD + 8]
    if code[0] != 0xA9 or code[3] != 0x85 or code[5] != 0xA9 or code[7]:
        raise ValueError("expected LOADPTR of the battle sprite palettes")
    palettes = (code[6] << 16 | code[2] << 8 | code[1]) - ROM_BASE
    if palettes <= table or (palettes - table) % 5:
        raise ValueError("unexpected battle sprite table layout")
    count = (palettes - table) // 5
    start, enemies, stride = TABLES[2][1:4]
    rows = [image[start + i * stride : start + (i + 1) * stride] for i in range(enemies)]
    if max(struct.unpack_from("<H", row, 28)[0] for row in rows) > count:
        raise ValueError("an enemy uses a battle sprite outside the table")
    palette_count = max(row[53] for row in rows) + 1

    out = {}
    entries, extra_gfx = [], bytearray()
    extras = 8 + 5 * count + 32 * max(palette_count - BATTLE_PALETTE_SLOTS, 0)
    for i in range(count):
        ptr, size = struct.unpack_from("<IB", image, table + 5 * i)
        if not 1 <= size <= 6 or not ROM_BASE <= ptr < ROM_BASE + len(image):
            raise ValueError(f"invalid battle sprite {i + 1}")
        gfx = bytes(decompress(memoryview(image)[ptr - ROM_BASE :]))
        if len(gfx) != BATTLE_SPRITE_BYTES[size]:
            raise ValueError(f"battle sprite {i + 1} has {len(gfx)} bytes")
        offset = 0
        if i < BATTLE_SPRITE_SLOTS:
            key = f"battle_sprites/{i}.gfx.raw"
            out[key if key in assets else "US/" + key] = gfx
        else:
            offset = extras + len(extra_gfx)
            extra_gfx += gfx
        entries.append(struct.pack("<IB", offset, size))
    colors = [image[palettes + 32 * i : palettes + 32 * (i + 1)] for i in range(palette_count)]
    for i, data in enumerate(colors[:BATTLE_PALETTE_SLOTS]):
        out[f"battle_sprites/palettes/{i}.pal"] = data
    missing = [key for key in out if key not in assets]
    if missing:
        raise ValueError(f"unexpected battle sprite asset {missing[0]}")
    out["data/battle_sprites_pointers.bin"] = b"".join(
        (b"SVBX", struct.pack("<HH", count, palette_count), *entries, *colors[BATTLE_PALETTE_SLOTS:], extra_gfx)
    )
    return out, {"sprites": count, "palettes": palette_count}


def _load_ptr(image: bytes, load: int) -> int:
    """File offset read by a LOADPTR (LDA #lo / STA dp / LDA #bank)."""
    code = image[load : load + 8]
    if code[0] != 0xA9 or code[3] != 0x85 or code[5] != 0xA9 or code[7]:
        raise ValueError(f"expected LOADPTR at {load:06X}")
    return (code[6] << 16 | code[2] << 8 | code[1]) - ROM_BASE


# Compressed graphics CoilSnake moved, by the LOADPTR that reads each one.
SCREEN_GRAPHICS = {
    "US/intro/title_screen.gfx.lzhal": 0x00EBF2,
    "US/intro/title_screen.arr.lzhal": 0x00EC1D,
    "US/intro/title_screen_letters.gfx.lzhal": 0x00EC49,
    "US/intro/title_screen.pal.lzhal": 0x00ECC6,
    # Game Over: tiles for Ness and Jeff, arrangement, palette
    "E1CFAF.gfx.lzhal": 0x04C32F,
    "E1D5E8.arr.lzhal": 0x04C388,
    "E1D4F4.pal.lzhal": 0x04C3C3,
    "US/E1AE7C.bin.lzhal": 0x03F492,
    "US/E1AE83.bin.lzhal": 0x00EC83,
    "US/E1AEFD.bin.lzhal": 0x00EC9D,
    "US/town_maps/label.gfx.lzhal": 0x04D62F,
    "US/ending/cast_names.gfx.lzhal": 0x04E446,
    "US/ending/credits_font.gfx.lzhal": 0x04F1A7,
}
GAS_STATION = {"US/intro/gas_station.gfx.lzhal": 0x2C0000, "US/intro/gas_station.arr.lzhal": 0x2BB70D}
SWIRL_TABLE, SWIRLS = 0x1EE182, 126  # 32-bit pointers to HDMA window tables
ANIMATION_LOAD = 0x047AB0  # LOADPTR of ANIMATION_SEQUENCE_POINTERS, 8 bytes per entry
ANIMATION_FRAMES = {
    "graphics/animations/lightning_reflect.anim.lzhal": (1, 6, 3),
    "graphics/animations/lightning_strike.anim.lzhal": (2, 7, 16),
    "graphics/animations/starman_jr_teleport.anim.lzhal": (3, 8, 8),
    "graphics/animations/boom.anim.lzhal": (4, 2, 16),
    "graphics/animations/zombies.anim.lzhal": (5, 3, 8),
    "US/graphics/animations/the_end.anim.lzhal": (6, 2, 8),
}  # entry, frames, delay: the native player has these built in
TOWN_MAP_TABLE = 0x202190
TOWN_MAPS = 6
ICON_PLACEMENT_LOAD = 0x04D464  # LOADPTR of six pointers to $FF-terminated lists
TITLE_SPRITEMAP_TABLE = 0x21CF9D  # nine near pointers
TITLE_SPRITEMAP_BANK = 0x00A0FF  # the draw callback's LDA #bank
TITLE_SPRITEMAP_BASE = 0xCE08  # where the native loader expects the US data
TITLE_SPRITEMAPS, TITLE_SPRITEMAP_SIZE = 9, 45  # nine sprites of five bytes
TITLE_C4_SCRIPTS = (0x042172, 2048)
PSI_ARRANGEMENT_TABLE = 0x320400
PSI_ARRANGEMENTS = 34
MUSIC_DATASETS = 0x04F70A
AUDIO_PACK_TABLE = 0x04F947
AUDIO_PACKS = 169
# Extended_PSI_Animations.ccs: settings, palettes and the full count.
PSI_CONFIG_TABLE = 0x320000
PSI_PALETTE_TABLE = 0x320600
PSI_ANIMATIONS = 68
PSI_GRAPHICS_BANK = 0x0C0000
GUARDIAN_LOADS = (0x04E915, 0x04E9B7, 0x04EA60)
# Same place and size in both ROMs.
FIXED_TABLES = {
    "data/btl_entry_bg_table.bin": 0x0BD89A,
    "data/bg_distortion_table.bin": 0x0AF708,
    "ending/photographer_cfg.bin": 0x212F8A,
    "data/status_equip_text.bin": 0x045B4D,
    "data/status_equip_window_text_8_13.bin": 0x045C1C,
    "US/data/debug_menu_text.bin": 0x03E874,
}

# Short texts CoilSnake moved (text_misc.yml), by the LOADPTR that reads each one.
MOVED_TEXT = {
    "US/data/file_select_text_flavor_plain.bin": 0x01F70F,
    "US/data/file_select_text_flavor_mint.bin": 0x01F72A,
    "US/data/file_select_text_flavor_strawberry.bin": 0x01F745,
    "US/data/file_select_text_flavor_banana.bin": 0x01F760,
    "US/data/file_select_text_flavor_peanut.bin": 0x01F77B,
    "data/status_equip_window_text_14.bin": 0x01AB1A,
    "data/phone_call_text.bin": 0x01945B,
    "data/menu_overflow_text.bin": 0x0454BF,
}
# Battle menu labels with their own LOADPTR: index in the table, load ("Tools", "Transform").
MOVED_BATTLE_LABELS = {7: 0x02378B, 9: 0x023808}
# Saturn Valley's coffee and Tenda Village's tea: LDA #lo/STA/LDA #bank/STA in 16 bits.
FLYOVERS = {"US/coffee.bin": 0x049DBD, "US/tea.bin": 0x049DC9}


def _text_at(image: bytes, start: int, limit: int) -> bytes:
    """A zero-terminated text with its terminator."""
    end = image.find(b"\0", start, start + limit + 1)
    if end < 0:
        raise ValueError(f"text without an end at {start:06X}")
    return image[start : end + 1]


def _flyover_at(image: bytes, start: int) -> bytes:
    """A flyover text (coffee_tea_sequences.ccs): codes 01, 02 and 08 take a byte, 00 ends it."""
    pos = start
    while image[pos]:
        if image[pos] not in (1, 2, 8, 9) and image[pos] < 0x50:
            raise ValueError(f"unexpected flyover code {image[pos]:02X} at {pos:06X}")
        pos += 2 if image[pos] in (1, 2, 8) else 1
    return image[start : pos + 1]


def import_audio(image: bytes, assets) -> dict[str, bytes]:
    """Import every audio pack and the list of packs for each song.

    CoilSnake rebuilds them all. Songs move inside their packs, and pack 1 has
    the sound driver with the matching song addresses, so take the whole set.
    """
    out = {}
    size = len(assets["music/dataset_table.bin"])
    out["music/dataset_table.bin"] = image[MUSIC_DATASETS : MUSIC_DATASETS + size]
    for i in range(AUDIO_PACKS):
        bank, address = struct.unpack_from("<BH", image, AUDIO_PACK_TABLE + 3 * i)
        start = pos = (bank << 16 | address) - ROM_BASE
        if not 0 <= start < len(image):
            raise ValueError(f"invalid audio pack {i}")
        # Blocks of length, address and data; a length of 0 ends the pack.
        while length := int.from_bytes(image[pos : pos + 2], "little"):
            pos += 4 + length
            if pos + 2 > len(image) or pos - start > 0x10000:
                raise ValueError(f"unterminated audio pack {i}")
        out[f"audiopacks/{i}.ebm"] = image[start : pos + 2]
    missing = [key for key in out if key not in assets]
    if missing or f"audiopacks/{AUDIO_PACKS}.ebm" in assets:
        raise ValueError("unexpected audio pack count")
    return out


def extra_psi_animations(image: bytes) -> bytes:
    """Return the animations after the first 34, for the end of data/psi_anim_cfg.bin.

    Each 36-byte record has the 12 bytes of settings, 4 colors, then the offset
    in the asset and size of the tiles and of the bundled arrangement.
    """
    from ebtools.hallz.decompress import decompress, get_compressed_data
    from ebtools.parsers.psi_arrangements import FRAME_SIZE, bundle_arrangement

    count = PSI_ANIMATIONS - PSI_ARRANGEMENTS
    base = PSI_ARRANGEMENTS * 12 + count * 36
    records, blob, tiles = bytearray(), bytearray(), {}
    for i in range(PSI_ARRANGEMENTS, PSI_ANIMATIONS):
        settings = image[PSI_CONFIG_TABLE + 12 * i :][:12]
        address = int.from_bytes(settings[:2], "little")
        if address not in tiles:
            data = get_compressed_data(memoryview(image)[PSI_GRAPHICS_BANK + address :][:0x10000])
            if len(decompress(memoryview(data))) != 0x1000:
                raise ValueError(f"unexpected PSI tiles for animation {i}")
            tiles[address] = (base + len(blob), len(data))
            blob += data
        pointer = int.from_bytes(image[PSI_ARRANGEMENT_TABLE + 4 * i :][:4], "little")
        raw = decompress(memoryview(image)[pointer - ROM_BASE :])
        if len(raw) != settings[6] * FRAME_SIZE:
            raise ValueError(f"unexpected PSI arrangement for animation {i}")
        bundle = bundle_arrangement(raw)
        records += settings + image[PSI_PALETTE_TABLE + 8 * i :][:8]
        records += struct.pack("<IIII", *tiles[address], base + len(blob), len(bundle))
        blob += bundle
    return bytes(records + blob)


def swirl_table(image: bytes, start: int) -> bytes:
    """One battle swirl frame: the transfer mode, then an HDMA table up to its 0."""
    size, pos = (4 if image[start] & 7 == 4 else 2), start + 1
    while image[pos]:
        count = image[pos]
        pos += 1 + size * ((count & 0x7F or 128) if count & 0x80 else 1)
        if pos - start > 1024:
            raise ValueError(f"invalid swirl at {start:06X}")
    return image[start : pos + 1]


def import_screens(rom: bytes, image: bytes, assets) -> tuple[dict[str, bytes], dict]:
    """Import the title screens, town maps, PSI arrangements and ending art."""
    from ebtools.hallz.decompress import decompress, get_compressed_data
    from ebtools.parsers.psi_arrangements import bundle_arrangement

    def packed(offset):
        return get_compressed_data(memoryview(image)[offset : offset + 0x10000])

    def pointer(offset):
        value = int.from_bytes(image[offset : offset + 4], "little")
        if not ROM_BASE <= value < ROM_BASE + len(image):
            raise ValueError(f"invalid pointer at {offset:06X}")
        return value - ROM_BASE

    out = {key: packed(_load_ptr(image, load)) for key, load in SCREEN_GRAPHICS.items()}
    out.update({key: packed(offset) for key, offset in GAS_STATION.items()})
    for i in range(SWIRLS):
        out[f"swirls/{i}.swirl"] = swirl_table(image, pointer(SWIRL_TABLE + 4 * i))

    table = _load_ptr(image, ANIMATION_LOAD)
    for key, (i, frames, delay) in ANIMATION_FRAMES.items():
        entry = table + 8 * i
        tiles, count, wait = struct.unpack_from("<HBB", image, entry + 4)
        data = packed(pointer(entry))
        # The native player works out the tile size from the decompressed size.
        if (count, wait) != (frames, delay) or len(decompress(data)) != tiles + 8 + frames * 1792:
            raise ValueError(f"unexpected layout of animation {i}")
        out[key] = data
    for i in range(TOWN_MAPS):
        key = f"town_maps/{i}.bin.lzhal"
        out[key if key in assets else "US/" + key] = packed(pointer(TOWN_MAP_TABLE + 4 * i))

    table = _load_ptr(image, ICON_PLACEMENT_LOAD)
    placement = bytearray()
    for i in range(TOWN_MAPS):
        pos = pointer(table + 4 * i)
        while image[pos] != 0xFF:
            placement += image[pos : pos + 5]
            pos += 5
        placement.append(0xFF)
    out["town_maps/icon_placement.bin"] = bytes(placement)

    if image[TITLE_SPRITEMAP_BANK - 1] != 0xA9:
        raise ValueError("expected LDA of the title spritemap bank")
    bank = (image[TITLE_SPRITEMAP_BANK] << 16) - ROM_BASE
    maps, table = bytearray(), bytearray()
    for ptr in struct.unpack_from(f"<{TITLE_SPRITEMAPS}H", image, TITLE_SPRITEMAP_TABLE):
        data = image[bank + ptr :][:TITLE_SPRITEMAP_SIZE]
        # Bit 7 of the last byte ends a spritemap.
        if [k for k in range(4, TITLE_SPRITEMAP_SIZE, 5) if data[k] & 0x80] != [TITLE_SPRITEMAP_SIZE - 1]:
            raise ValueError("unexpected title screen spritemap")
        table += struct.pack("<H", TITLE_SPRITEMAP_BASE + len(maps))
        maps += data
    out["US/intro/title_screen_spritemaps.bin"] = bytes(maps + table)
    start, size = TITLE_C4_SCRIPTS
    out["US/intro/title_screen_scripts.bin"] = image[start : start + size]

    changed = []
    us_table = 0x0CF58F
    for i in range(PSI_ARRANGEMENTS):
        raw = decompress(memoryview(image)[pointer(PSI_ARRANGEMENT_TABLE + 4 * i) :])
        us = int.from_bytes(rom[us_table + 4 * i : us_table + 4 * i + 4], "little") - ROM_BASE
        if raw != decompress(memoryview(rom)[us:]):
            out[f"psianims/arrangements/{i}.arr.bundled"] = bundle_arrangement(raw)
            changed.append(i)

    settings = bytes(assets["data/psi_anim_cfg.bin"])
    if len(settings) != PSI_ARRANGEMENTS * 12:
        raise ValueError("unexpected PSI animation settings size")
    out["data/psi_anim_cfg.bin"] = settings + extra_psi_animations(image)

    # Three whole names; the US text is appended to the names of Paula and Poo.
    names = bytearray()
    for load in GUARDIAN_LOADS:
        pos = _load_ptr(image, load)
        names += image[pos : image.index(0, pos) + 1]
    out["US/ending/guardian_text.bin"] = bytes(names)
    for key, start in FIXED_TABLES.items():
        out[key] = image[start : start + len(assets[key])]

    for key, load in MOVED_TEXT.items():
        out[key] = _text_at(image, _load_ptr(image, load), 24)
    labels = bytearray(assets["US/data/battle_menu_text.bin"])
    for index, load in MOVED_BATTLE_LABELS.items():
        labels[16 * index : 16 * index + 16] = _text_at(image, _load_ptr(image, load), 15).ljust(16, b"\0")
    out["US/data/battle_menu_text.bin"] = bytes(labels)
    start = _load_ptr(image, 0x013432)
    out["US/data/command_window_text.bin"] = image[start : start + 60]
    out.update({key: _flyover_at(image, _load_ptr(image, load)) for key, load in FLYOVERS.items()})

    # "PK Fire" and the other PSI names, which Redux moves.
    start = _load_ptr(image, 0x01C423)
    out["data/psi_name_table.bin"] = image[start : start + 17 * 25]

    # All 128 glyphs of each font: EarthBound has 96, Redux adds accents.
    for i, name in enumerate(("main", "mrsaturn", "battle", "tiny", "large")):
        widths, gfx, stride, _height = struct.unpack_from("<IIHH", image, 0x3F054 + i * 12)
        for suffix, address, size in (("bin", widths, 128), ("gfx", gfx, 128 * stride)):
            start = address - ROM_BASE
            out[f"US/fonts/{name}.{suffix}"] = image[start : start + size]

    # dont_care_names.ccs: 11 bytes a name instead of 6.
    if image[0x01E569] != 0xBF:
        raise ValueError("expected LDA of the Don't Care names")
    start = int.from_bytes(image[0x01E56A:0x01E56D], "little") - ROM_BASE
    names = image[start : start + 49 * 11]
    if any(names[i] or not names[i - 10] for i in range(10, len(names), 11)):
        raise ValueError("unexpected Don't Care names")
    out["US/data/dont_care_names.bin"] = names

    missing = [key for key in out if key not in assets]
    if missing:
        raise ValueError(f"unexpected screen asset {missing[0]}")
    return out, {"psi_arrangements": changed, "town_map_icons": len(placement) // 5}


def action_table_address(image: bytes) -> int:
    found = set()
    for snes in ACTION_TABLE_LOADS:
        off = snes - ROM_BASE
        if image[off] != 0xBF:
            raise ValueError(f"expected LDA long,X at ${snes:06X}")
        found.add(int.from_bytes(image[off + 1 : off + 4], "little"))
    if len(found) != 1:
        raise ValueError("battle action table loads disagree")
    return found.pop()


def _copy_fields(dest, src, src_start, count, stride, fields):
    changed = 0
    for i in range(count):
        row = i * stride
        before = bytes(dest[row : row + stride])
        for lo, hi in fields:
            dest[row + lo : row + hi] = src[src_start + row + lo : src_start + row + hi]
        changed += bytes(dest[row : row + stride]) != before
    return changed


def import_text_pointers(us: bytes, image: bytes, assets, labels) -> dict:
    """Point item and enemy text at Redux's text.

    Native tables hold flat dialogue offsets. A Redux pointer into the
    relocated region is stored as is (the engine resolves region addresses);
    one at an original US label becomes that label's flat offset.
    """
    flat = dict(labels.values())
    report = {}
    for name, table, offsets in TEXT_POINTERS:
        _key, start, count, stride = TABLES[table]
        out = assets[f"data/{name}_table.bin"]
        counts = collections.Counter()
        for i in range(count):
            for off in offsets:
                at = start + i * stride + off
                ptr = struct.unpack_from("<I", image, at)[0]
                if ptr == struct.unpack_from("<I", us, at)[0]:
                    counts["unchanged"] += 1
                    continue
                if TEXT_REGION[0] <= ptr < TEXT_REGION[1]:
                    value = ptr
                elif ptr == 0:
                    value = 0
                elif ptr in flat:
                    value = flat[ptr]
                else:
                    raise ValueError(f"{name} {i}: text pointer ${ptr:06X} is not a known label")
                struct.pack_into("<I", out, i * stride + off, value)
                counts["redux"] += 1
        report[name] = dict(counts)
    return report


def import_npc_interactions(image, out):
    """Read the pinned NPC table through both LDA long,X references."""
    _, count, stride, prefix = WORLD_SPANS["npcs"]
    loads = (0xC32F, 0x1AD78)
    bases = {int.from_bytes(image[pos : pos + 3], "little") - ROM_BASE for pos in loads}
    if len(bases) != 1 or any(image[pos - 1 : pos] != b"\xbf" for pos in loads):
        raise ValueError("inconsistent NPC table loads")
    start = bases.pop()
    if len(out) != count * stride or start < 0 or start + len(out) > len(image):
        raise ValueError("invalid NPC table size or address")
    for i in range(count):
        pos = start + i * stride
        kind = image[pos]
        primary, secondary = struct.unpack_from("<II", image, pos + prefix)
        if kind not in (1, 2, 3) or (kind == 2) != (out[i * stride] == 2):
            raise ValueError(f"NPC {i}: unexpected interaction type")
        # Only item boxes use the second dword for an item or cash amount.
        if kind == 2 and secondary > 0xFFFF:
            raise ValueError(f"NPC {i}: invalid reward")
        for target in (primary,) if kind == 2 else (primary, secondary):
            if target and not TEXT_REGION[0] <= target < TEXT_REGION[1]:
                raise ValueError(f"NPC {i}: invalid dialogue target {target:#x}")
    # Revision 12 imports the sprite groups, so take the whole header: sprite,
    # direction, movement, event flag and visibility, as well as type and text.
    return _copy_fields(out, image, start, count, stride, ((0, stride),))


MAP_CHUNKS = (0x160000, 0x162800, 0x165000, 0x168000, 0x16A800, 0x16D000, 0x170000, 0x172800, 0x175000, 0x178000)


def import_map_palettes(image, assets):
    """Keep palette indices stable and put overrides after the normal files."""
    from ebtools.hallz.decompress import decompress

    out = {}
    ptrs = assets["data/map_palette_ptr_table.bin"]
    ptrs[:] = image[0x2F10FB:0x2F117B]
    bases = struct.unpack("<32I", ptrs)
    # Redux's event palettes precede file 0. Native lookup finds the last
    # file whose low word is <= the target, so append them to file 31.
    tail = bases[-1] - 0xDA0000 + len(assets["maps/palettes/31.pal"])
    overrides = bytearray()
    for i, base in enumerate(bases):
        key = f"maps/palettes/{i}.pal"
        if key not in assets:
            key = "US/" + key
        start = base - ROM_BASE
        size = len(assets[key])
        if size % 192 or (i < 31 and base + size != bases[i + 1]):
            raise ValueError(f"unexpected palette extent {i}")
        data = bytearray(image[start : start + size])
        for pos in range(0, size, 192):
            if struct.unpack_from("<H", data, pos)[0]:
                low = struct.unpack_from("<H", data, pos + 32)[0]
                target = 0x1A0000 + low
                if low % 192 or target + 192 > bases[0] - ROM_BASE or image[target : target + 2] != bytes(2):
                    raise ValueError("invalid event palette")
                struct.pack_into("<H", data, pos + 32, tail + len(overrides))
                overrides.extend(image[target : target + 192])
        out[key] = bytes(data)
    out["maps/palettes/31.pal"] += overrides

    # Animation controls retain their native layout in the pinned build.
    for index in range(20):
        gfx, props = (
            struct.unpack_from("<I", image, table + 4 * index)[0] - ROM_BASE for table in (0x2F11CB, 0x2F121B)
        )
        key = f"maps/anim_props/{index}.bin"
        out[key] = image[props : props + len(assets[key])]
        out[f"maps/anim_gfx/{index}.gfx.raw"] = bytes(decompress(memoryview(image)[gfx:]))
    meta = image[0x1FE55D:0x1FE61B]
    out["maps/anim_pal/meta_table.bin"] = meta
    pos = 0
    for index in range(1, 9):
        ptr, count = struct.unpack_from("<IB", meta, pos)
        frames = decompress(memoryview(image)[ptr - ROM_BASE :])
        if len(frames) != count * 192:
            raise ValueError(f"invalid palette animation {index}")
        out[f"maps/anim_pal/{index}.pal.raw"] = bytes(frames)
        pos += 5 + count
    return out


def import_tilesets(image, assets):
    """Decode the two live HAL streams per tileset, preserving locale keys."""
    from ebtools.hallz.decompress import decompress

    replacements = {}
    for table, folder, ext, size in ((0x2F105B, "gfx", "gfx", 0x7000), (0x2F10AB, "arrangements", "arr", 0x8000)):
        for index, ptr in enumerate(struct.unpack_from("<20I", image, table)):
            offset = ptr - ROM_BASE
            if not 0 <= offset < len(image):
                raise ValueError(f"invalid tileset pointer for {folder} {index}")
            data = decompress(memoryview(image)[offset:])
            name = f"maps/{folder}/{index}.{ext}.raw"
            if name not in assets:
                name = "US/" + name
            if name not in assets or len(data) != size:
                raise ValueError(f"unexpected tileset asset {name}")
            replacements[name] = bytes(data)

    # LOAD_MAP_BLOCK_EVENT_CHANGES loads a bank and a long indexed table.
    # The native reader subtracts the first offset from all other offsets.
    table = int.from_bytes(image[0x70D:0x710], "little") - ROM_BASE
    bank = (image[0x704] - 0xC0) << 16
    if table != 0xF60AF or bank != 0x2A0000:
        raise ValueError("unexpected Redux map event layout")
    pointers = assets["maps/event_control_ptr_table.bin"]
    events = assets["maps/tile_event_control_table.bin"]
    pointers[:] = image[table : table + len(pointers)]
    events[:] = image[bank : bank + len(events)]
    return replacements


def import_terrain(rom, image, assets):
    # Only the first 40 rows of each chunk belong to the world map.
    for n, start in enumerate(MAP_CHUNKS, 1):
        prefix = "US/" if n in (3, 8) else ""
        assets[f"{prefix}maps/tiles/chunk_{n:02}.bin"][:10240] = image[start : start + 10240]

    # The engine uses US per-tileset offsets. Rebuild those lists from
    # Redux's relocated pointers and deduplicate the 4x4 collision masks.
    pointers = assets["data/map/collision_pointers_blob.bin"]
    masks = {}
    old = struct.unpack_from("<20I", rom, 0x2F117B)
    live = struct.unpack_from("<20I", image, 0x2F117B)
    for base, end, source in zip(old, (*old[1:], old[0] + len(pointers)), live, strict=True):
        for offset in range(0, end - base, 2):
            index = struct.unpack_from("<H", image, source - ROM_BASE + offset)[0]
            mask = image[0x180000 + index : 0x180010 + index]
            dest = masks.setdefault(mask, len(masks) * 16)
            struct.pack_into("<H", pointers, base - old[0] + offset, dest)
    return b"".join(masks)


def import_encounters(image, assets):
    """Rebase variable-length spawn and battle records for the native readers."""
    grid = image[0x101880:0x10B880]
    if max(struct.unpack("<20480H", grid)) >= 203:
        raise ValueError("unknown encounter group")
    assets["data/map_enemy_placement.bin"][:] = grid
    assets["data/btl_entry_bg_table.bin"][:] = image[0xBD89A:0xBE02A]
    replacements = {}
    for name, output, start, base, stride in (
        ("enemy_placement_groups_ptr_table", "enemy_placement_groups", 0x10B880, 0xD0BBAC, 4),
        ("btl_entry_ptr_table", "enemy_battle_groups_table", 0x10C60D, 0xD0D52D, 8),
    ):
        table = assets[f"data/{name}.bin"]
        records = bytearray()
        for row in range(0, len(table), stride):
            pos = struct.unpack_from("<I", image, start + row)[0] - ROM_BASE
            if not 0 <= pos < len(image):
                raise ValueError(f"invalid pointer in {name}")
            struct.pack_into("<I", table, row, base + len(records))
            end = pos
            if stride == 4:
                # Each active rate has its own eight weighted slots.
                end += 4
                for rate in image[pos + 2 : end]:
                    remaining = 8 if rate else 0
                    limit = end + 8 * 3
                    while remaining:
                        weight, group = struct.unpack_from("<BH", image, end)
                        if end >= limit or weight > remaining or group >= 484:
                            raise ValueError("invalid encounter weight or battle group")
                        remaining -= weight
                        end += 3
            else:
                table[row + 4 : row + stride] = image[start + row + 4 : start + row + stride]
                while image[end] != 0xFF:
                    if struct.unpack_from("<H", image, end + 1)[0] >= 231:
                        raise ValueError("invalid enemy ID")
                    end += 3
                end += 1
            records.extend(image[pos:end])
        replacements[f"data/{output}.bin"] = bytes(records)
    return replacements


def import_doors(image, assets):
    """Rebase scattered lists for door.c. Keep bank CF payload offsets intact."""
    pointers = assets["maps/door_pointer_table.bin"]
    config = assets["maps/door_config_table.bin"]
    data = assets["maps/door_data.bin"]
    start, sectors, stride, _ = WORLD_SPANS["door_pointers"]
    if len(pointers) != sectors * stride or len(config) < 2 or start + len(pointers) > len(image):
        raise ValueError("invalid door grid")
    config[:] = bytes(len(config))
    data[:] = bytes(len(data))
    used = 2  # All empty sectors share the initial zero count.
    total = 0
    for sector in range(sectors):
        ptr = struct.unpack_from("<I", image, start + sector * stride)[0]
        pos = ptr - ROM_BASE
        if ptr == 0xFFAE and image[ptr : ptr + 2] == b"\0\0":
            pos = ptr
        if pos < 0 or pos + 2 > len(image):
            raise ValueError(f"invalid door pointer in sector {sector}")
        count = struct.unpack_from("<H", image, pos)[0]
        struct.pack_into("<I", pointers, sector * stride, 0xCF264F + (used if count else 0))
        if not count:
            continue
        size = 2 + count * 5
        if pos + size > len(image) or used + size > len(config):
            raise ValueError(f"oversized door list in sector {sector}")
        config[used : used + size] = image[pos : pos + size]
        used += size
        total += count
        for y, x, kind, offset in struct.iter_unpack("<BBBH", image[pos + 2 : pos + size]):
            if x >= 32 or y >= 32 or kind > 6:
                raise ValueError(f"invalid door in sector {sector}")
            # Ladder, rope, stairway and escalator values are inline.
            length = {0: 6, 2: 11, 5: 4, 6: 4}.get(kind)
            if not length:
                continue
            if offset + length > len(data):
                raise ValueError(f"invalid door payload in sector {sector}")
            source = 0xF0000 + offset
            target = struct.unpack_from("<I", image, source + (2 if kind == 0 else 0))[0]
            if target and not TEXT_REGION[0] <= target < TEXT_REGION[1]:
                raise ValueError(f"invalid door dialogue in sector {sector}")
            data[offset : offset + length] = image[source : source + length]
    return total


def import_npc_placements(image, assets):
    """Rebase Redux's bank CF lists for the native sprite placement reader."""
    if image[0x2260] != 0xBF:
        raise ValueError("missing sprite placement load")
    grid = int.from_bytes(image[0x2261:0x2264], "little") - ROM_BASE
    pointers = assets["data/sprite_placement_ptr_table.bin"]
    data = assets["data/sprite_placement_table.bin"]
    if len(pointers) != 1280 * 2 or grid < 0 or grid + len(pointers) > len(image):
        raise ValueError("invalid sprite placement grid")
    # Native pointers are relative to $CF6BE7. Redux uses $CF61E7.
    data[:] = bytes(len(data))
    used = 0
    for sector, (ptr,) in enumerate(struct.iter_unpack("<H", image[grid : grid + len(pointers)])):
        if not ptr:
            struct.pack_into("<H", pointers, sector * 2, 0)
            continue
        pos = 0xF0000 + ptr
        if ptr < 0x61E7 or ptr > 0xFFFE:
            raise ValueError(f"invalid sprite list pointer in sector {sector}")
        count = struct.unpack_from("<H", image, pos)[0]
        size = 2 + 4 * count
        if ptr + size > 0x10000 or used + size > len(data):
            raise ValueError(f"oversized sprite list in sector {sector}")
        for npc, _, _ in struct.iter_unpack("<HBB", image[pos + 2 : pos + size]):
            if npc >= WORLD_SPANS["npcs"][1]:
                raise ValueError(f"unknown NPC {npc} in sector {sector}")
        struct.pack_into("<H", pointers, sector * 2, 0x6BE7 + used)
        data[used : used + size] = image[pos : pos + size]
        used += size
    return used


def import_world_text(image, assets):
    """Use live Redux targets, including labels without a US jump stub."""
    report = {}
    for key, filename, offsets, width in (
        ("contacts", "telephone_contacts_table", (27,), 4),
        ("deliveries", "timed_delivery_table", (10, 13), 3),
    ):
        start, count, stride, _ = WORLD_SPANS[key]
        out = assets[f"data/{filename}.bin"]
        if len(out) != count * stride or start + len(out) > len(image):
            raise ValueError(f"unexpected {key} table size")
        targets = 0
        for row in range(count):
            for offset in offsets:
                pos = row * stride + offset
                raw = image[start + pos : start + pos + width]
                addr = int.from_bytes(raw, "little")
                if not addr and key == "contacts" and row in (0, 6):
                    continue  # Native empty slots
                if not TEXT_REGION[0] <= addr < TEXT_REGION[1]:
                    raise ValueError(f"{key} row {row}: invalid Redux dialogue target {addr:#x}")
                out[pos : pos + width] = raw
                targets += 1
        report[key] = targets
    return report


LUCKY_SANDWICH_CODE = struct.pack("<I", 0xFC0D3A)


def import_actions(us: bytes, image: bytes, dest, labels=None) -> dict:
    """Copy action fields, keeping code pointers the native engine knows.

    A pointer is accepted only when some US action already uses it, since the
    native dispatch maps US routine addresses. Others keep the US pointer and
    are reported for a native implementation. extra_action() adds upstream's
    appended row 319.

    A text pointer is copied only where Redux moved the action to other text,
    such as the bazookas' animated shots. The rest keep their US label, which
    the dialogue aliases already send to Redux's version.
    """
    _, us_start, count, stride = TABLES[1]
    address = action_table_address(image)
    start = address - ROM_BASE
    if not 0 <= start <= len(image) - count * stride:
        raise ValueError("battle action table outside the image")
    known = {us[us_start + i * stride + 8 : us_start + i * stride + 12] for i in range(count)}
    # lucky_sandwich_revamp.ccs, ported as btlact_lucky_sandwich_step(). It uses the
    # text of the original food action.
    known.add(LUCKY_SANDWICH_CODE)
    lucky, food = 318 * stride, 249 * stride
    if (
        image[start + lucky + 4 : start + lucky + 12]
        != image[start + food + 4 : start + food + 8] + LUCKY_SANDWICH_CODE
    ):
        raise ValueError("unexpected Lucky sandwich action")
    dest[lucky + 4 : lucky + 8] = dest[food + 4 : food + 8]
    flat = dict((labels or {}).values())
    unresolved = []
    moved = []
    changed = 0
    for i in range(count):
        row = i * stride
        before = bytes(dest[row : row + stride])
        dest[row : row + 4] = image[start + row : start + row + 4]
        text = image[start + row + 4 : start + row + 8]
        if row != lucky and labels is not None and text != us[us_start + row + 4 : us_start + row + 8]:
            address = int.from_bytes(text, "little")
            if not TEXT_REGION[0] <= address < TEXT_REGION[1]:
                if address not in flat:
                    raise ValueError(f"action {i}: text pointer ${address:06X} is not a known label")
                address = flat[address]
            dest[row + 4 : row + 8] = struct.pack("<I", address)
            moved.append(i)
        pointer = image[start + row + 8 : start + row + 12]
        if pointer in known:
            dest[row + 8 : row + 12] = pointer
        else:
            unresolved.append(i)
        changed += bytes(dest[row : row + stride]) != before
    return {"address": hex(address), "changed": changed, "unresolved_code": unresolved, "moved_text": moved}


def extra_action(us: bytes, image: bytes) -> bytes:
    """Upstream's appended action 319: skip sandwiches restore stamina."""
    _, us_start, count, stride = TABLES[1]
    start = action_table_address(image) - ROM_BASE + count * stride
    row = image[start : start + stride]
    text, code = struct.unpack("<II", row[4:])
    known = {us[us_start + i * stride + 8 : us_start + i * stride + 12] for i in range(count)}
    if not TEXT_REGION[0] <= text < TEXT_REGION[1] or struct.pack("<I", code) not in known:
        raise ValueError("unexpected skip sandwich action")
    return row


def find_routines(image: bytes) -> dict[int, tuple[int, str]]:
    """Map SNES address -> (native id, name) for each recognised routine."""
    found = {}
    for ident, name, signature, offset in ASM_ROUTINES:
        hits = [m.start() for m in re.finditer(re.escape(signature), image)]
        if len(hits) != 1:
            raise ValueError(f"expected one {name} routine, found {len(hits)}")
        found[ROM_BASE + hits[0] + offset] = (ident, name)
    return found


def map_asmcalls(image: bytes, region: tuple[int, int]) -> tuple[bytes, dict]:
    """Rewrite recognised asmcall targets in the text region to native ids.

    Returns the patched image and counts of mapped and unmapped call sites.
    Scanning raw bytes can match data that only looks like a call; a target
    must also be a code address for it to count.
    """
    routines = find_routines(image)
    out = bytearray(image)
    lo, hi = region[0] - ROM_BASE, region[1] - ROM_BASE
    mapped = collections.Counter()
    native_us = collections.Counter()
    unmapped = collections.Counter()
    for m in ASMCALL.finditer(image, lo, hi):
        target = int.from_bytes(m.group(1), "little")
        if target in routines:
            ident, name = routines[target]
            out[m.start(1) : m.end(1)] = ident.to_bytes(3, "little")
            mapped[name] += 1
        elif target in US_ASM_ROUTINES:
            native_us[US_ASM_ROUTINES[target]] += 1
        elif ROM_BASE <= target < ROM_BASE + len(image):
            unmapped[f"{target:06X}"] += 1
    return bytes(out), {"mapped": dict(mapped), "us": dict(native_us), "unmapped": dict(unmapped.most_common())}


def build(rom: bytes, image: bytes, base: bytes, resources: Path | None = None) -> tuple[bytes, dict]:
    if hashlib.sha256(base).hexdigest() != BASE:
        raise ValueError("expected the unmodified SaturnValley US asset pack")
    if hashlib.sha1(image, usedforsecurity=False).hexdigest() != PINNED_IMAGE_SHA1:
        raise ValueError("expected the pinned Redux reference image")
    pack = bytearray(base)
    pack[24:44] = bytes.fromhex(PINNED_IMAGE_SHA1)
    pack[44:48] = TAG
    assets = pack_assets(pack)
    report = {"reference": PINNED_COMMIT, "data_revision": DATA_REVISION}

    for (key, start, count, stride), name, fields in (
        (TABLES[0], "item_configuration", ITEM_FIELDS),
        (TABLES[2], "enemy_configuration", ENEMY_FIELDS),
    ):
        out = assets[f"data/{name}_table.bin"]
        if len(out) != count * stride:
            raise ValueError(f"unexpected {name} table size")
        report[key] = _copy_fields(out, image, start, count, stride, fields)
    actions = assets["data/battle_action_table.bin"]
    if len(actions) != TABLES[1][2] * TABLES[1][3]:
        raise ValueError("unexpected battle action table size")
    labels = _dialogue_labels(resources)
    report["actions"] = import_actions(rom, image, actions, labels)
    assets["data/stats_growth_vars.bin"][:] = image[0x15EA5B:0x15EA77]
    assets["data/condiment_table.bin"][:] = image[0x15EA77:0x15EBAB]
    assets["data/initial_stats.bin"][:] = image[0x15F5F5:0x15F645]
    # Everything but the help text pointer. Shield and PSI Shield list beta before sigma.
    abilities = assets["data/psi_ability_table.bin"]
    if len(abilities) != 54 * 15:
        raise ValueError("unexpected PSI ability table size")
    _copy_fields(abilities, image, 0x158A50, 54, 15, ((0, 11),))
    # Verified against Project YAML. These are fixed-width coordinate
    # records with no script pointers. PSI menu IDs have their own mapping.
    for key, filename in (("hotspots", "hotspot_coordinates"), ("teleports", "teleport_destination_table")):
        start, count, stride, _ = WORLD_SPANS[key]
        out = assets[f"data/{filename}.bin"]
        if len(out) != count * stride:
            raise ValueError(f"unexpected {filename} size")
        report[key] = _copy_fields(out, image, start, count, stride, ((0, stride),))
    report["doors"] = import_doors(image, assets)
    report["npc_placement_bytes"] = import_npc_placements(image, assets)
    report["npc_interactions"] = import_npc_interactions(image, assets["data/npc_config_table.bin"])
    report["world_text"] = import_world_text(image, assets)
    import_fonts(image, assets)

    report["text_pointers"] = import_text_pointers(rom, image, assets, labels)
    text_image, report["asmcalls"] = map_asmcalls(image, TEXT_REGION)
    dialogue = build_dialogue(text_image, bytes(assets["dialogue/dialogue.bin"]), labels, TEXT_REGION)
    count = struct.unpack_from("<I", dialogue, len(dialogue) - 28 + 12)[0]
    report["dialogue_aliases"] = count
    replacements = import_encounters(image, assets)
    replacements.update(import_tilesets(image, assets))
    replacements.update(import_map_palettes(image, assets))
    replacements["data/map/collision_arrangement_table.bin"] = import_terrain(rom, image, assets)
    replacements["dialogue/dialogue.bin"] = dialogue
    replacements["data/battle_action_table.bin"] = bytes(actions) + extra_action(rom, image)
    # CoilSnake's party sprites: the robots of Paula, Jeff and Poo, and the plush bear.
    replacements["data/playable_character_graphics_table.bin"] = image[PARTY_SPRITES : PARTY_SPRITES + 17 * 16]
    replacements["data/store_table.bin"] = shops = import_shops(image)
    sprites = import_sprites(image)
    replacements.update(sprites)
    report["sprite_groups"] = len(sprites["overworld_sprites/sprite_grouping_ptr_table.bin"]) // 4
    report["shops"] = len(shops) // SHOP_STRIDE
    battle_sprites, report["battle_sprites"] = import_battle_sprites(image, assets)
    replacements.update(battle_sprites)
    screens, report["screens"] = import_screens(rom, image, assets)
    replacements.update(screens)
    replacements.update(import_audio(image, assets))
    scripts, report["event_scripts"] = import_event_scripts(rom, image, assets)
    replacements.update(scripts)
    body = _repack(bytes(pack), replacements)
    return seal(body), report


def build_from_patch(rom: bytes, patch: bytes, base: bytes, resources: Path | None = None) -> bytes:
    """Build the sealed pack from the player's ROM and the bundled upstream BPS."""
    return build(rom, image_from_patch(rom, patch), base, resources)[0]


def bundled_patch(resources: Path) -> Path | None:
    path = resources / PATCH_NAME
    return path if path.is_file() else None


def seal(body: bytes) -> bytes:
    return body + FOOTER_MAGIC + struct.pack("<II", DATA_REVISION, zlib.crc32(body))


def verify(pack: bytes) -> int:
    """Return the data revision of a sealed RDX2 pack or raise ValueError."""
    if len(pack) < 48 + FOOTER_SIZE or pack[44:48] != TAG:
        raise ValueError("not a versioned Redux pack")
    footer = pack[-FOOTER_SIZE:]
    if footer[:8] != FOOTER_MAGIC:
        raise ValueError("Redux pack footer missing")
    revision, crc = struct.unpack("<II", footer[8:])
    if zlib.crc32(pack[:-FOOTER_SIZE]) != crc:
        raise ValueError("Redux pack is damaged")
    if pack[24:44] != bytes.fromhex(PINNED_IMAGE_SHA1):
        raise ValueError("Redux pack was built from another reference")
    return revision


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for arg in ("rom", "checkout", "base", "output"):
        parser.add_argument(arg, type=Path)
    parser.add_argument("--report", action="store_true", help="print the import report as JSON")
    args = parser.parse_args(argv)
    try:
        if args.output.suffix.lower() != ".svpack":
            raise ValueError("choose a new .svpack file")  # noqa: TRY301
        rom = load_rom(args.rom)
        image = build_reference(rom, args.checkout)
        data, report = build(rom, image, args.base.read_bytes())
        # Write beside the target first so an interrupted run leaves no pack.
        tmp = args.output.with_suffix(".svpack.tmp")
        with tmp.open("xb") as dest:
            dest.write(data)
        try:
            tmp.rename(args.output)
        except OSError:
            tmp.unlink()
            raise
        print(f"Redux pack r{DATA_REVISION}: {len(data)} bytes, sha256 {hashlib.sha256(data).hexdigest()}")
        if args.report:
            print(json.dumps(report, indent=2))
    except (BuildPackError, OSError, ValueError) as exc:
        sys.exit(f"Redux pack failed: {exc}")


if __name__ == "__main__":
    main()
