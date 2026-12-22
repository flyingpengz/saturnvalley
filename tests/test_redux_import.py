"""Run with python -m unittest discover -s tests -p test_redux_import.py."""

import hashlib
import struct
import unittest
import zlib
from pathlib import Path

from ebtools.redux import SIZE, TABLES, apply_bps, apply_ips, extract_tables


def bps(source, target, commands):
    # Fixtures use single-byte sizes and empty metadata.
    body = b"BPS1" + bytes((128 + len(source), 128 + len(target), 128)) + commands
    body += struct.pack("<II", zlib.crc32(source), zlib.crc32(target))
    return body + struct.pack("<I", zlib.crc32(body))


class PatchTests(unittest.TestCase):
    def test_all_bps_commands_and_overlap(self):
        source = b"ABCDEF"
        target = b"ABxDExDExDE"
        commands = bytes([132, 129, 120, 134, 134, 151, 132])
        patch = bps(source, target, commands)
        self.assertEqual(apply_bps(source, patch), target)
        with self.assertRaises(ValueError):
            apply_bps(source, patch[:-1] + bytes([patch[-1] ^ 1]))
        with self.assertRaises(ValueError):
            apply_bps(b"ACBDEF", patch)
        with self.assertRaises(ValueError):
            apply_bps(source, bps(source, b"bad", bytes([139, 128])))

    def test_bps_relative_backwards(self):
        self.assertEqual(apply_bps(b"ABCD", bps(b"ABCD", b"DC", bytes([130, 134, 130, 133]))), b"DC")

    def test_ips_records_and_stage(self):
        source = bytes(0x300000)
        patch = b"PATCH\x15\x50\x00\0\x01A\x15\x50\x27\0\0\0\x03BEOF"
        data, changes = extract_tables(source, patch)
        self.assertEqual(changes, {"items": 2, "actions": 0, "enemies": 0})
        self.assertEqual(len(data), 76 + sum(n * width for _, _, n, width in TABLES))
        self.assertEqual(data[72], ord("A"))
        self.assertEqual(data[111:114], b"BBB")
        self.assertEqual(zlib.crc32(data[:-4]), int.from_bytes(data[-4:], "little"))
        self.assertEqual(len(apply_ips(source, patch)), SIZE)
        self.assertFalse(any(source))

    def test_rejections(self):
        for patch in (
            b"PATCH",
            b"PATCHEOF",
            b"PATCHEOFbad",
            b"PATCH\x40\0\0\0\1AEOF",
            b"PATCH\0\0\0\0\x02A",
            b"BPS1",
            b"random",
        ):
            with self.subTest(patch=patch), self.assertRaises(ValueError):
                extract_tables(bytes(0x300000), patch)


class BuiltinReduxTests(unittest.TestCase):
    def test_relocated_data_and_damage(self):
        from unittest.mock import patch

        from ebtools import redux_preview as rp
        from tools.setup_tool.redux_delta import build_delta

        base = bytes(range(256)) * 2
        target = b"prefix" + base[65:242] + b"new text" + base[:128] + b"tail"
        delta = build_delta(base, target)
        self.assertLess(len(delta), len(target))
        with (
            patch.object(rp, "BASE", hashlib.sha256(base).hexdigest()),
            patch.object(rp, "PREVIEW_HASH", hashlib.sha256(target).hexdigest()),
        ):
            self.assertEqual(rp.apply_delta(base, delta), target)
            for bad in (b"", delta[:-1], delta + b"x", bytes([255]) * 12, delta[:-1] + b"!"):
                with self.assertRaises(ValueError):
                    rp.apply_delta(base, bad)
            with self.assertRaises(ValueError):
                rp.apply_delta(base[:-1], delta)

    def test_licenses(self):
        root = Path(__file__).resolve().parents[1]
        self.assertIn("GNU GENERAL PUBLIC LICENSE", (root / "LICENSE").read_text(encoding="utf-8"))
        self.assertIn(
            "GNU GENERAL PUBLIC LICENSE", (root / "third_party/MaternalBound-Redux/LICENSE").read_text(encoding="utf-8")
        )


class ReduxTextTests(unittest.TestCase):
    def test_dialogue_container_aliases_and_bounds(self):
        from ebtools.redux_text import (
            REDUX_TEXT_BASE,
            REDUX_TEXT_END,
            ROM_BASE,
            TRAILER_MAGIC,
            build_dialogue,
        )

        rom = bytearray(0x400000)
        base = bytes(range(256)) * 4
        original = 0xC12345
        target = REDUX_TEXT_BASE + 0x20
        struct.pack_into("<BI", rom, original - ROM_BASE, 0x0A, target)
        rom[REDUX_TEXT_BASE - ROM_BASE : REDUX_TEXT_BASE - ROM_BASE + 4] = b"TEXT"
        labels = {
            "MSG_TEST": (original, 0x100000 + 16),
            "MSG_PLAIN": (0xC12400, 0x100000 + 32),
            "MSG_OUTSIDE": (0xC12410, 0x100000 + 48),
        }
        struct.pack_into("<BI", rom, 0xC12410 - ROM_BASE, 0x0A, REDUX_TEXT_END)
        blob = build_dialogue(bytes(rom), base, labels)
        self.assertEqual(blob[: len(base)], base)
        trailer = blob[-24:]
        self.assertEqual(trailer[:4], TRAILER_MAGIC)
        version, alias_off, count, region_off, region_size = struct.unpack("<IIIII", trailer[4:])
        self.assertEqual((version, count, region_size), (1, 1, REDUX_TEXT_END - REDUX_TEXT_BASE))
        self.assertEqual(blob[alias_off : alias_off + 8], struct.pack("<II", 0x100000 + 16, target))
        self.assertEqual(blob[region_off : region_off + 4], b"TEXT")

        bad = bytearray(rom)
        struct.pack_into("<BI", bad, original - ROM_BASE, 0x0A, REDUX_TEXT_END + 1)
        with self.assertRaises(ValueError):
            build_dialogue(bytes(bad), base, labels)
        with self.assertRaises(ValueError):
            build_dialogue(bytes(rom[:0x300000]), base, labels)
        with self.assertRaises(ValueError):
            build_dialogue(bytes(rom), base, {"MSG_TEST": (original, 0x200000)})

        # A native pack (explicit region) also writes the jump into the US
        # copy, so text that runs on into MSG_TEST is redirected; the preview
        # layout above leaves the US bytes alone.
        region = (REDUX_TEXT_BASE, REDUX_TEXT_END)
        native = build_dialogue(bytes(rom), base, labels, region)
        self.assertEqual(native[16:21], struct.pack("<BI", 0x0A, target))
        self.assertEqual(native[:16] + native[21 : len(base)], base[:16] + base[21:])
        self.assertEqual(native[-28:-24], TRAILER_MAGIC)
