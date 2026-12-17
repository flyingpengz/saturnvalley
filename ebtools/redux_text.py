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


def _u32(data: bytes, offset: int) -> int:
    return struct.unpack_from("<I", data, offset)[0]


def build_dialogue(redux: bytes, base_dialogue: bytes, labels: dict[str, tuple[int, int]]) -> bytes:
    """Build the Redux dialogue blob.

    ``labels`` maps a dialogue label to (original SNES address, flat US blob
    offset). Labels whose original bytes are a jump into the relocated region
    become aliases. Other labels keep their US text.
    """
    if len(redux) != ROM_SIZE:
        raise ValueError("expected the 4 MiB Redux ROM image")
    if not base_dialogue:
        raise ValueError("missing US dialogue blob")
    if REDUX_TEXT_END > ROM_BASE + ROM_SIZE:
        raise ValueError("relocated region exceeds the ROM image")
    region_off = (len(base_dialogue) + 15) & ~15
    region_size = REDUX_TEXT_END - REDUX_TEXT_BASE
    region = redux[REDUX_TEXT_BASE - ROM_BASE : REDUX_TEXT_END - ROM_BASE]
    if not any(region):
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
        if not (REDUX_TEXT_BASE <= target < REDUX_TEXT_END):
            continue
        previous = aliases.get(flat)
        if previous is not None and previous != target:
            raise ValueError(f"{name}: conflicting alias for flat offset 0x{flat:x}")
        aliases[flat] = target

    if not aliases:
        raise ValueError("no relocated dialogue labels found")

    blob = bytearray(base_dialogue)
    blob.extend(b"\0" * (region_off - len(blob)))
    blob.extend(region)
    alias_off = len(blob)
    alias_count = len(aliases)
    for flat in sorted(aliases):
        blob.extend(struct.pack("<II", flat, aliases[flat]))
    blob.extend(
        TRAILER_MAGIC
        + struct.pack("<IIIII", TRAILER_VERSION, alias_off, alias_count, region_off, region_size)
    )
    return bytes(blob)
