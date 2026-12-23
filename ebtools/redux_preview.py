"""Build a local native Redux preview from the verified release IPS and base pack."""

import argparse
import hashlib
import struct
import sys
import zlib
from pathlib import Path

from ebtools.cli.build_pack import PACK_ALIGN, PACK_HEADER_SIZE, BuildPackError, load_rom
from ebtools.cli.pack_all import _original_dialogue_label_addrs, _text_ref_macro_name
from ebtools.config import load_dump_doc
from ebtools.redux import TABLES, apply_ips
from ebtools.redux_text import build_dialogue

BASE = "792d8fd80f115ab1fda2fa56931a59f94cbe247146b9dcaf67b2faa524339a87"
TARGET = "209c20caf86d6025f7d604c84aa4e30705ffefd593baf3674b443bd18cfb4a29"
BUILTIN_IPS = "third_party/MaternalBound-Redux/MaternalBound-Redux.ips"
BUILTIN_IPS_SHA256 = "120890043a1f8c34c088e085a6d4636d6a4e2a2844541703c76a24247cec8612"


PREVIEW_HASH = "58ba6acfc3e81c27209879d2f9c2b71bbc50285b1a0a7c4db898d0f8d1ee3da6"
DELTA_NAME = "redux.svdelta"


def apply_delta(base: bytes, delta: bytes) -> bytes:
    """Each record appends literal edits followed by a range of the player's pack."""
    if hashlib.sha256(base).hexdigest() != BASE:
        raise ValueError("unexpected base pack")
    output = bytearray()
    cursor = 0
    while cursor < len(delta):
        if len(delta) - cursor < 12:
            raise ValueError("truncated Redux record")
        edits, offset, count = struct.unpack_from("<III", delta, cursor)
        cursor += 12
        if edits > len(delta) - cursor or offset + count > len(base) or len(output) + edits + count > 4442333:
            raise ValueError("invalid Redux record")
        output.extend(delta[cursor : cursor + edits])
        output.extend(base[offset : offset + count])
        cursor += edits
    if hashlib.sha256(output).hexdigest() != PREVIEW_HASH:
        raise ValueError("Redux data failed verification")
    return bytes(output)


def builtin_ips(resources: Path | None = None) -> bytes:
    """Read and verify the vendored Redux release data from the source tree."""
    root = resources or Path(__file__).resolve().parents[1]
    data = (root / BUILTIN_IPS).read_bytes()
    if hashlib.sha256(data).hexdigest() != BUILTIN_IPS_SHA256:
        raise ValueError("vendored MaternalBound Redux data is missing or damaged")
    return data


def preview_builtin(rom: bytes, base: bytes, resources: Path | None = None) -> bytes:
    """Build the built-in Redux pack from a clean US ROM and EarthBound pack."""
    delta = (resources or Path(__file__).resolve().parents[1]) / DELTA_NAME
    if delta.is_file() or getattr(sys, "frozen", False):
        return apply_delta(base, delta.read_bytes())
    # Source checkouts may use the private developer reference instead.
    return preview(rom, builtin_ips(resources), base, resources)


def _dialogue_labels(resources: Path | None = None) -> dict[str, tuple[int, int]]:
    root = resources or Path(__file__).resolve().parents[1]
    doc = load_dump_doc(root / "earthbound.yml")
    original = _original_dialogue_label_addrs(doc)
    flat: dict[str, int] = {}
    for line in (root / "src/data/text_refs.h").read_text(encoding="utf-8").splitlines():
        parts = line.split()
        if line.startswith("#define ") and len(parts) >= 3:
            flat[parts[1]] = int(parts[2].rstrip("u"), 16)
    return {
        name: (snes, flat[macro]) for name, snes in original.items() if (macro := _text_ref_macro_name(name)) in flat
    }


def _repack(pack: bytes, replacements: dict[str, bytes]) -> bytes:
    """Rewrite pack entries with new sizes, preserving order and header fields."""
    count = struct.unpack_from("<I", pack, 12)[0]
    cursor = PACK_HEADER_SIZE
    entries: list[tuple[str, bytes | None]] = []
    for _ in range(count):
        offset, size, length = struct.unpack_from("<IIH", pack, cursor)
        cursor += 10
        name = pack[cursor : cursor + length].decode()
        cursor += length
        data = replacements[name] if name in replacements else (pack[offset : offset + size] if length else None)
        entries.append((name, data))
    index = bytearray()
    blob = bytearray()
    pos = PACK_HEADER_SIZE + sum(10 + len(name.encode()) for name, _ in entries)
    for name, data in entries:
        encoded = name.encode()
        if data is None:
            index += struct.pack("<IIH", 0, 0, 0)
            continue
        pad = (-pos) % PACK_ALIGN
        blob.extend(b"\0" * pad)
        pos += pad
        index += struct.pack("<IIH", pos, len(data), len(encoded)) + encoded
        blob.extend(data)
        pos += len(data)
    return pack[:PACK_HEADER_SIZE] + bytes(index) + bytes(blob)


def pack_assets(pack: bytearray) -> dict[str, memoryview]:
    """Writable views of each named asset in a pack, keyed by path."""
    assets = {}
    cursor = PACK_HEADER_SIZE
    for _ in range(struct.unpack_from("<I", pack, 12)[0]):
        offset, size, length = struct.unpack_from("<IIH", pack, cursor)
        cursor += 10
        name = pack[cursor : cursor + length].decode()
        cursor += length
        if name:
            assets[name] = memoryview(pack)[offset : offset + size]
    return assets


def import_fonts(image: bytes, assets) -> None:
    """Import both font planes, which CoilSnake moves.

    Resolve the live pointer table rather than reading the old offsets as graphics.
    """
    for i, name in enumerate(("main", "mrsaturn", "battle", "tiny", "large")):
        widths, gfx, stride, height = struct.unpack_from("<IIHH", image, 0x3F054 + i * 12)
        for suffix, address, size in (("bin", widths, 96), ("gfx", gfx, 96 * stride)):
            start = address - 0xC00000
            dest = assets[f"US/fonts/{name}.{suffix}"]
            if start < 0 or start + size > len(image) or len(dest) != size or height not in (8, 16):
                raise ValueError(f"unexpected {name} font layout")
            dest[:] = image[start : start + size]


def preview(rom, ips, base, resources: Path | None = None):
    """Overlay compatible fields only. Never feed SNES code or script pointers to C."""
    if hashlib.sha256(base).hexdigest() != BASE:
        raise ValueError("expected the unmodified SaturnValley US asset pack")
    image = apply_ips(rom, ips)
    if hashlib.sha256(image).hexdigest() != TARGET:
        raise ValueError("this preview requires the supported MaternalBound Redux release IPS")
    pack = bytearray(base)
    pack[24:44] = hashlib.sha1(image, usedforsecurity=False).digest()
    pack[44:48] = b"RDX1"
    assets = pack_assets(pack)

    # Retain native text references, event scripts, and indexes into base
    # sprite/palette tables. The release uses unchanged battle dispatch.
    for (_, start, count, stride), name, fields in zip(
        TABLES,
        ("item_configuration", "battle_action", "enemy_configuration"),
        (((0, 35),), ((0, 4), (8, 12)), ((0, 28), (32, 43), (54, 94))),
        strict=True,
    ):
        output = assets[f"data/{name}_table.bin"]
        if len(output) != count * stride:
            raise ValueError(f"unexpected {name} table size")
        for i in range(0, len(output), stride):
            for lo, hi in fields:
                output[i + lo : i + hi] = image[start + i + lo : start + i + hi]

    assets["data/stats_growth_vars.bin"][:] = image[0x15EA5B:0x15EA77]
    import_fonts(image, assets)

    dialogue = build_dialogue(image, bytes(assets["dialogue/dialogue.bin"]), _dialogue_labels(resources))
    return _repack(bytes(pack), {"dialogue/dialogue.bin": dialogue})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("rom", "ips", "base", "output"):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    try:
        if args.output.suffix.lower() != ".svpack":
            raise ValueError("choose a new .svpack file in the Redux profile")  # noqa: TRY301
        data = preview(load_rom(args.rom), args.ips.read_bytes(), args.base.read_bytes())
        with args.output.open("xb") as dest:
            dest.write(data)
        print(f"Native preview: {len(data)} bytes, CRC32 {zlib.crc32(data):08x}")
    except (BuildPackError, OSError, ValueError) as exc:
        sys.exit(f"Redux preview failed: {exc}")


if __name__ == "__main__":
    main()
