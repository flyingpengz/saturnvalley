"""Extract relocated Redux dialogue into the native dialogue container.

MaternalBound Redux leaves the original US text addresses in place. Each
original label address now holds a ``jump`` (0x0A) to the recompiled text in
the expanded ROM banks $F1-$F8. Native references still use SaturnValley's
flat dialogue offsets, so the container keeps the US blob first and appends
the relocated region, an alias table (flat offset -> relocated address) and
a small trailer. src/game/display_text.c reads the trailer.
"""

import struct

REDUX_TEXT_BASE = 0xF10000
REDUX_TEXT_END = 0xF91000
ROM_BASE = 0xC00000
ROM_SIZE = 0x400000
TRAILER_MAGIC = b"RDXT"
TRAILER_SIZE = 24
TRAILER_VERSION = 1
# Version 2 adds the SNES base address of the relocated region, so a build
# with a different CCScript offset (upstream ee106660 uses $F31000) loads.
TRAILER_V2_SIZE = 28


def _u32(data: bytes, offset: int) -> int:
    return struct.unpack_from("<I", data, offset)[0]


def build_dialogue(
    redux: bytes,
    base_dialogue: bytes,
    labels: dict[str, tuple[int, int]],
    region: tuple[int, int] | None = None,
) -> bytes:
    """Build the Redux dialogue blob.

    ``labels`` maps a dialogue label to (original SNES address, flat US blob
    offset). Labels whose original bytes are a jump into the relocated region
    become aliases. Other labels keep their US text.

    ``region`` is (first, end) SNES addresses of the relocated text. Without it
    the preview's fixed range and the version 1 trailer are used unchanged.
    With a region, each alias is also written into the US copy as the jump
    Redux puts at that label, so text that runs on into a relocated label
    takes the jump as it does in the ROM. Redux's own jumps overwrite the
    first bytes of three short healing loop labels the same way.

    With a region, the table also maps each US label's SNES address to its
    flat offset. Relocated text calls some US scripts by raw address (for
    example ShopSys.ccs ``call(0xc5e24b)``), which the US blob only knows by
    flat offset. SNES keys sort after every flat key.
    """
    text_base, text_end = region or (REDUX_TEXT_BASE, REDUX_TEXT_END)
    if len(redux) != ROM_SIZE:
        raise ValueError("expected the 4 MiB Redux ROM image")
    if not base_dialogue:
        raise ValueError("missing US dialogue blob")
    if not ROM_BASE + 0x300000 <= text_base < text_end <= ROM_BASE + ROM_SIZE:
        raise ValueError("relocated region outside the expanded banks")
    region_off = (len(base_dialogue) + 15) & ~15
    region_size = text_end - text_base
    text = redux[text_base - ROM_BASE : text_end - ROM_BASE]
    if not any(text):
        raise ValueError("relocated dialogue region is empty")

    aliases: dict[int, int] = {}
    for name, (snes, flat) in labels.items():
        if flat < 0x100000 or flat - 0x100000 >= len(base_dialogue):
            raise ValueError(f"{name}: flat offset outside the US dialogue blob")
        if not (ROM_BASE <= snes < ROM_BASE + 0x300000):
            raise ValueError(f"{name}: original address outside the US ROM")
        off = snes - ROM_BASE
        if redux[off] != 0x0A:
            continue
        target = _u32(redux, off + 1)
        if not (text_base <= target < text_end):
            continue
        previous = aliases.get(flat)
        if previous is not None and previous != target:
            raise ValueError(f"{name}: conflicting alias for flat offset 0x{flat:x}")
        aliases[flat] = target

    if not aliases:
        raise ValueError("no relocated dialogue labels found")

    snes_aliases: dict[int, int] = {}
    if region is not None:
        for name, (snes, flat) in labels.items():
            if snes_aliases.setdefault(snes, flat) != flat:
                raise ValueError(f"{name}: two flat offsets for ${snes:06X}")

    blob = bytearray(base_dialogue)
    if region is not None:
        for flat, target in aliases.items():
            at = flat - 0x100000
            if at + 5 > len(blob):
                raise ValueError(f"no room for a jump at flat offset 0x{flat:x}")
            blob[at : at + 5] = b"\x0a" + struct.pack("<I", target)
    blob.extend(b"\0" * (region_off - len(blob)))
    blob.extend(text)
    alias_off = len(blob)
    table = {**aliases, **snes_aliases}
    alias_count = len(table)
    for key in sorted(table):
        blob.extend(struct.pack("<II", key, table[key]))
    fields = (alias_off, alias_count, region_off, region_size)
    if region is None:
        blob.extend(TRAILER_MAGIC + struct.pack("<IIIII", TRAILER_VERSION, *fields))
    else:
        blob.extend(TRAILER_MAGIC + struct.pack("<IIIIII", 2, *fields, text_base))
    return bytes(blob)
