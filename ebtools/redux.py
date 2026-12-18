"""Stage candidate Redux tables from a local US ROM and a user-supplied patch.

This is a data compatibility probe. No patched ROM or playable pack is written.
"""

import argparse
import hashlib
import struct
import sys
import zlib
from pathlib import Path

from ebtools.cli.build_pack import BuildPackError, load_rom

SIZE = 0x400000
# EarthBound US layout from earthbound.yml. Treat relocated data as unsupported.
TABLES = (
    ("items", 0x155000, 254, 39),
    ("actions", 0x157B68, 319, 12),
    ("enemies", 0x159589, 231, 94),
)


class Reader:
    def __init__(self, data):
        self.data = data
        self.pos = 0

    def take(self, n):
        start = self.pos
        if n > len(self.data) - start:
            raise ValueError("truncated patch")
        self.pos += n
        return self.data[start : self.pos]

    def number(self):
        # BPS uses biased variable-length integers, high bit marks the last byte.
        value = 0
        for shift in range(0, 35, 7):
            b = self.take(1)[0]
            value += (b & 127) << shift
            if b & 128:
                return value
            value += 128 << shift
        raise ValueError("oversized BPS integer")


def apply_bps(source, patch):
    if len(patch) < 19 or not patch.startswith(b"BPS1"):
        raise ValueError("bad BPS header")
    src_crc, dst_crc, patch_crc = struct.unpack("<III", patch[-12:])
    if zlib.crc32(patch[:-4]) != patch_crc or zlib.crc32(source) != src_crc:
        raise ValueError("wrong BPS source or corrupt patch")
    stream = Reader(patch[4:-12])
    if stream.number() != len(source):
        raise ValueError("incorrect BPS source length")
    size = stream.number()
    if size > SIZE:
        raise ValueError("unsupported BPS target size")
    stream.take(stream.number())
    target = bytearray()
    relative = [0, 0]
    while len(target) < size:
        command = stream.number()
        mode, length = command & 3, (command >> 2) + 1
        if length > size - len(target):
            raise ValueError("BPS command exceeds target")
        if mode == 1:
            target.extend(stream.take(length))
            continue
        offset = len(target)
        if mode >= 2:
            delta = stream.number()
            offset = relative[mode - 2] + (delta >> 1) * (-1 if delta & 1 else 1)
            relative[mode - 2] = offset + length
        if mode == 3:
            if not 0 <= offset < len(target):
                raise ValueError("invalid BPS target copy")
            # Overlapping copies repeat the already produced prefix.
            block = target[offset : offset + length]
            target.extend((block * ((length + len(block) - 1) // len(block)))[:length])
        else:
            if offset < 0 or offset + length > len(source):
                raise ValueError("invalid BPS source copy")
            target.extend(source[offset : offset + length])
    if stream.pos != len(stream.data) or zlib.crc32(target) != dst_crc:
        raise ValueError("BPS output verification failed")
    return bytes(target)


def apply_ips(source, patch):
    if not patch.startswith(b"PATCH"):
        raise ValueError("expected an uncompressed .bps or .ips patch")
    target = bytearray(source.ljust(SIZE, b"\0"))
    stream = Reader(patch[5:])
    while (address := stream.take(3)) != b"EOF":
        offset = int.from_bytes(address, "big")
        length = int.from_bytes(stream.take(2), "big")
        if length:
            data = stream.take(length)
        else:
            length = int.from_bytes(stream.take(2), "big")
            data = stream.take(1) * length
        if not length or offset + length > SIZE:
            raise ValueError("invalid IPS write")
        target[offset : offset + length] = data
    if stream.data[stream.pos :] not in (b"", SIZE.to_bytes(3, "big")):
        raise ValueError("unsupported IPS trailer or target size")
    return bytes(target)


def extract_tables(source, patch):
    target = apply_bps(source, patch) if patch.startswith(b"BPS1") else apply_ips(source, patch)
    if len(target) != SIZE:
        raise ValueError("expected a 4 MiB Redux image")
    payload = bytearray()
    changes = {}
    for name, start, count, stride in TABLES:
        end = start + count * stride
        changes[name] = sum(source[i : i + stride] != target[i : i + stride] for i in range(start, end, stride))
        payload.extend(target[start:end])
    if not any(changes.values()):
        raise ValueError("no changes at known table locations")
    # Include both digests for reproducibility. CRC covers the entire record.
    data = b"SVRDTB01" + hashlib.sha1(source, usedforsecurity=False).digest() + hashlib.sha256(target).digest()
    data += struct.pack("<III", *changes.values()) + payload
    return data + struct.pack("<I", zlib.crc32(data)), changes


def stage(rom, patch, out):
    source = load_rom(rom)
    if patch.stat().st_size > 16 * 1024 * 1024:
        raise ValueError("patch too large")
    data, changes = extract_tables(source, patch.read_bytes())
    if out.suffix.lower() != ".svdata":
        raise ValueError("choose a new .svdata file")
    with out.open("xb") as dest:
        dest.write(data)
    print(f"Candidate tables only, changed records: {changes}")
    print(f"Patched SHA-256: {data[28:60].hex()}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("rom", "patch", "out"):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    try:
        stage(args.rom, args.patch, args.out)
    except (BuildPackError, ValueError, OSError) as exc:
        sys.exit(f"Redux import failed: {exc}")
