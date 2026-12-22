"""Run with python -m unittest discover -s tests -p test_redux_reference.py.

Synthetic images only. tests/check_redux_reference.py covers the real inputs.
"""

import struct
import unittest
from pathlib import Path

from ebtools.redux import SIZE, TABLES
from ebtools.redux_reference import (
    FONT_POINTERS,
    WORLD_SPANS,
    world_report,
    PREVIEW_TEXT_RANGE,
    build_reference,
    compare_images,
    layout_report,
)


def image_with_fonts():
    data = bytearray(SIZE)
    for i in range(5):
        struct.pack_into("<IIHH", data, FONT_POINTERS + i * 12, 0xE00000, 0xE10000, 16, 16)
    return data


class ReferenceTests(unittest.TestCase):
    def setUp(self):
        self.us = image_with_fonts()
        self.labels = {"A": (0xC10000, 0x100000), "B": (0xC10010, 0x100010), "C": (0xC10020, 0x100020)}
        self.us[0x10000:0x10030] = b"\x01" * 0x30

    def test_world_probes_split_pointer_changes_and_boundaries(self):
        image = self.us.copy()
        start, count, stride, prefix = WORLD_SPANS["npcs"]
        image[start + prefix] ^= 1
        image[start + stride] ^= 1
        image[start + stride + prefix] ^= 1
        image[start + count * stride - 1] ^= 1
        image[start + count * stride] ^= 1
        delivery, _, size, ptr = WORLD_SPANS["deliveries"]
        image[delivery + ptr] ^= 1
        image[delivery + size + 16] ^= 1
        report = world_report(self.us, image)
        self.assertEqual(report["deliveries"]["field_only"], 1)
        self.assertEqual(report["npcs"], {"rows": 1584, "changed": 3, "field_only": 2})
        self.assertEqual(report["hotspots"]["changed"], 0)
        with self.assertRaisesRegex(ValueError, "truncated"):
            world_report(self.us, image[:1024])

    def test_report_classifies_dialogue_and_fields(self):
        image = bytearray(self.us)
        image[0x10000] = 0x0A
        struct.pack_into("<I", image, 0x10001, 0xF31000)
        image[0x10010:0x10018] = b"\x02" * 8
        _, items, _, stride = TABLES[0]
        image[items + stride + 3] = 7  # name byte: an importable field
        image[items + 2 * stride + 36] = 7  # help text pointer: excluded
        rep = layout_report(bytes(self.us), bytes(image), self.labels)
        self.assertEqual(rep["tables"]["items"], 1)
        d = rep["dialogue"]
        self.assertEqual((d["relocated"], d["edited_in_place"], d["unchanged"]), (1, 1, 1))
        self.assertEqual(d["lowest_target"], "0xf31000")
        self.assertEqual(d["outside_preview_range"], 0 if 0xF31000 < PREVIEW_TEXT_RANGE[1] else 1)
        self.assertTrue(all(f["valid"] for f in rep["fonts"].values()))

    def test_jump_outside_expanded_banks_is_not_relocation(self):
        image = bytearray(self.us)
        image[0x10000] = 0x0A
        struct.pack_into("<I", image, 0x10001, 0x42340A9B)
        d = layout_report(bytes(self.us), bytes(image), self.labels)["dialogue"]
        self.assertEqual((d["relocated"], d["edited_in_place"]), (0, 1))

    def test_compare_lists_records_and_banks(self):
        a = bytes(self.us)
        b = bytearray(self.us)
        _, start, _, stride = TABLES[2]
        b[start + 5 * stride] ^= 1
        diff = compare_images(a, a, bytes(b), self.labels)
        self.assertEqual(diff["tables"]["enemies"], [5])
        self.assertEqual(list(diff["banks"]), [f"{0xC0 + start // 0x10000:02X}"])
        self.assertEqual(diff["dialogue_relocation_changed"], [])

    def test_build_rejects_wrong_rom(self):
        with self.assertRaises(ValueError):
            build_reference(b"\0" * 0x300000, Path("."))


if __name__ == "__main__":
    unittest.main()
