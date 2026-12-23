"""Run with python -m unittest discover -s tests -p test_redux_pack.py.

Synthetic data only. tests/check_redux_reference.py covers the real inputs.
"""

import struct
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from ebtools.redux import SIZE, TABLES
from ebtools.redux_pack import (
    ACTION_TABLE_LOADS,
    ASM_ROUTINES,
    DATA_REVISION,
    FOOTER_SIZE,
    PATCH_NAME,
    ROM_BASE,
    TAG,
    action_table_address,
    bundled_patch,
    import_actions,
    import_doors,
    import_npc_interactions,
    import_world_text,
    map_asmcalls,
    seal,
    verify,
)
from ebtools.redux_reference import PINNED_IMAGE_SHA1, US_SHA1, image_from_patch
from ebtools.redux_text import build_dialogue


def pack_body():
    body = bytearray(b"SVPACK\0\0" + bytes(40) + b"payload" * 10)
    body[24:44] = bytes.fromhex(PINNED_IMAGE_SHA1)
    body[44:48] = TAG
    return bytes(body)


def image_with_action_table(address):
    image = bytearray(SIZE)
    for snes in ACTION_TABLE_LOADS:
        off = snes - ROM_BASE
        image[off] = 0xBF
        image[off + 1 : off + 4] = address.to_bytes(3, "little")
    return image


class DoorTests(unittest.TestCase):
    def test_rebase_inline_values_and_payload_bounds(self):
        image = bytearray(SIZE)
        grid = 0x100000
        image[grid : grid + 5120] = struct.pack("<I", 0xFFAE) * 1280
        struct.pack_into("<I", image, grid + 4, 0xE08000)
        struct.pack_into("<HBBBHBBBH", image, 0x208000, 2, 7, 8, 1, 0xFFFF, 3, 4, 2, 5)
        struct.pack_into("<IHHHB", image, 0xF0005, 0xF31000, 143, 12, 41, 7)
        ptrs, config, data = bytearray(5120), bytearray(14), bytearray(16)
        assets = {"maps/door_pointer_table.bin": ptrs, "maps/door_config_table.bin": config, "maps/door_data.bin": data}
        self.assertEqual(import_doors(image, assets), 2)
        self.assertEqual(struct.unpack_from("<III", ptrs), (0xCF264F, 0xCF2651, 0xCF264F))
        self.assertEqual(config[2:], image[0x208000:0x20800C])
        self.assertEqual(data[5:], image[0xF0005:0xF0010])
        image[0x20800A] = 6
        with self.assertRaisesRegex(ValueError, "invalid door payload"):
            import_doors(image, assets)
        struct.pack_into("<I", image, grid + 4, 0xFFFFFF)
        with self.assertRaisesRegex(ValueError, "invalid door pointer"):
            import_doors(image, assets)


class NpcTests(unittest.TestCase):
    def test_interaction_union_and_loads(self):
        image = bytearray(SIZE)
        for pos in (0xC32F, 0x1AD78):
            image[pos - 1 : pos + 3] = bytes([0xBF, 0, 0, 0xE0])
        start = 0x200000
        out = bytearray((b"\x01" + bytes(16)) * 1584)
        out[17] = 2
        image[start : start + len(out)] = out
        struct.pack_into("<II", image, start + 9, 0xF31000, 0xF31234)
        struct.pack_into("<I", image, start + 30, 500)
        self.assertEqual(import_npc_interactions(image, out), 2)
        self.assertEqual(struct.unpack_from("<I", out, 30)[0], 500)
        image[start + 15] = 0
        with self.assertRaisesRegex(ValueError, "invalid dialogue target"):
            import_npc_interactions(image, out)
        image[0xC32F] = 1
        with self.assertRaisesRegex(ValueError, "inconsistent NPC"):
            import_npc_interactions(image, out)


class WorldTextTests(unittest.TestCase):
    def test_target_widths_and_rejection(self):
        image = bytearray(SIZE)
        phone = bytearray(7 * 31)
        delivery = bytearray([0xA5] * 200)
        assets = {"data/telephone_contacts_table.bin": phone, "data/timed_delivery_table.bin": delivery}
        for row in range(1, 6):
            struct.pack_into("<I", image, 0x157A8F + 31 * row + 27, 0xF31000 + row)
        for row in range(10):
            pos = 0x15F645 + 20 * row + 10
            image[pos : pos + 6] = bytes([row, 1, 0xFA, row, 2, 0xFB])
        self.assertEqual(import_world_text(image, assets), {"contacts": 5, "deliveries": 20})
        self.assertEqual(phone[58:62], bytes([1, 16, 243, 0]))
        self.assertEqual(delivery[149:157], bytes([165, 7, 1, 250, 7, 2, 251, 165]))
        image[0x15F645 + 155] = 0xC7
        with self.assertRaisesRegex(ValueError, "deliveries row 7"):
            import_world_text(image, assets)


class SealTests(unittest.TestCase):
    def test_round_trip_and_damage(self):
        sealed = seal(pack_body())
        self.assertEqual(verify(sealed), DATA_REVISION)
        for broken in (
            sealed[:-1],
            sealed[: len(sealed) // 2],
            sealed[:60] + bytes([sealed[60] ^ 1]) + sealed[61:],
            sealed[:-FOOTER_SIZE] + b"SVRDX9\0\0" + sealed[-8:],
        ):
            with self.subTest(size=len(broken)), self.assertRaises(ValueError):
                verify(broken)

    def test_rejects_other_reference_and_tag(self):
        body = bytearray(pack_body())
        body[24] ^= 1
        with self.assertRaises(ValueError):
            verify(seal(bytes(body)))
        body = bytearray(pack_body())
        body[44:48] = b"RDX1"
        with self.assertRaises(ValueError):
            verify(seal(bytes(body)))


class ActionTests(unittest.TestCase):
    def test_table_address_must_agree(self):
        image = image_with_action_table(0xFAA6A7)
        self.assertEqual(action_table_address(image), 0xFAA6A7)
        image[ACTION_TABLE_LOADS[3] - ROM_BASE + 1] ^= 1
        with self.assertRaises(ValueError):
            action_table_address(image)

    def test_unknown_code_pointer_keeps_us(self):
        _, us_start, count, stride = TABLES[1]
        us = bytearray(SIZE)
        for i in range(count):
            us[us_start + i * stride + 8 : us_start + i * stride + 12] = (0xC20000 + i).to_bytes(4, "little")
        image = image_with_action_table(0xFA0000)
        start = 0xFA0000 - ROM_BASE
        image[start : start + count * stride] = us[us_start : us_start + count * stride]
        image[start + 5 * stride] = 1  # direction changes
        image[start + 6 * stride + 8 : start + 6 * stride + 12] = (0xC20009).to_bytes(4, "little")  # another US routine
        image[start + 7 * stride + 8 : start + 7 * stride + 12] = (0xFC0000).to_bytes(4, "little")  # new code
        image[start + 318 * stride + 8 : start + 318 * stride + 12] = (0xFC0D3A).to_bytes(4, "little")  # Lucky sandwich
        dest = bytearray(us[us_start : us_start + count * stride])
        dest[249 * stride + 4] = 0x55  # the food text, relocated by the base pack
        report = import_actions(bytes(us), bytes(image), dest)
        self.assertEqual(report["unresolved_code"], [7])
        self.assertEqual(report["changed"], 3)
        self.assertEqual(dest[318 * stride + 4], 0x55)
        self.assertEqual(int.from_bytes(dest[318 * stride + 8 : 318 * stride + 12], "little"), 0xFC0D3A)
        self.assertEqual(dest[5 * stride], 1)
        self.assertEqual(int.from_bytes(dest[6 * stride + 8 : 6 * stride + 12], "little"), 0xC20009)
        self.assertEqual(int.from_bytes(dest[7 * stride + 8 : 7 * stride + 12], "little"), 0xC20007)


class AsmcallTests(unittest.TestCase):
    def test_known_routines_become_ids(self):
        image = bytearray(SIZE)
        places, placed = {}, {}
        for ident, _name, signature, offset in ASM_ROUTINES:
            if signature not in placed:
                placed[signature] = 0x3E0000 + len(placed) * 0x100
                off = placed[signature]
                image[off : off + len(signature)] = signature
            places[ident] = ROM_BASE + placed[signature] + offset
        text = 0x331000
        image[text : text + 6] = b"\x1a\x0c" + places[1].to_bytes(3, "little") + b"\x00"
        image[text + 6 : text + 12] = b"\x1a\x0c" + (0xC10000).to_bytes(3, "little") + b"\x00"
        image[text + 12 : text + 18] = b"\x1a\x0c" + places[11].to_bytes(3, "little") + b"\x00"
        image[text + 18 : text + 24] = b"\x1a\x0c" + (0xC2ABCD).to_bytes(3, "little") + b"\x00"
        out, report = map_asmcalls(bytes(image), (0xF31000, 0x1000000))
        self.assertEqual(out[text : text + 6], b"\x1a\x0c\x01\x00\x00\x00")
        self.assertEqual(out[text + 12 : text + 18], b"\x1a\x0c\x0b\x00\x00\x00")
        self.assertEqual(report["mapped"], {"doLetterbox": 1, "_disable_blink": 1})
        self.assertEqual(report["us"], {"HIDE_HPPP_WINDOWS_LONG": 1})
        self.assertEqual(report["unmapped"], {"C2ABCD": 1})

    def test_missing_routine_is_an_error(self):
        with self.assertRaises(ValueError):
            map_asmcalls(bytes(SIZE), (0xF31000, 0x1000000))


class DialogueV2Tests(unittest.TestCase):
    def test_v2_trailer_carries_region_base(self):
        rom = bytearray(SIZE)
        rom[0x10000] = 0x0A
        rom[0x10001:0x10005] = struct.pack("<I", 0xF31010)
        rom[0x331010:0x331014] = b"TEXT"
        blob = build_dialogue(bytes(rom), b"US" * 8, {"A": (0xC10000, 0x100000)}, (0xF31000, 0xF32000))
        magic, version, alias_off, count, region_off, size, base = struct.unpack("<4sIIIIII", blob[-28:])
        self.assertEqual((magic, version, count, size, base), (b"RDXT", 2, 2, 0x1000, 0xF31000))
        self.assertEqual(blob[region_off + 0x10 : region_off + 0x14], b"TEXT")
        self.assertEqual(struct.unpack_from("<II", blob, alias_off), (0x100000, 0xF31010))
        # Relocated text may call a US label by its SNES address.
        self.assertEqual(struct.unpack_from("<II", blob, alias_off + 8), (0xC10000, 0x100000))


class BundledPatchTests(unittest.TestCase):
    def test_bundled_patch_is_optional(self):
        with tempfile.TemporaryDirectory() as root:
            self.assertIsNone(bundled_patch(Path(root)))
            (Path(root) / PATCH_NAME).write_bytes(b"BPS1")
            self.assertEqual(bundled_patch(Path(root)), Path(root) / PATCH_NAME)

    def test_wrong_rom_or_patch_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "clean"):
            image_from_patch(bytes(SIZE), b"BPS1")
        clean = mock.Mock(**{"hexdigest.return_value": US_SHA1})
        with mock.patch("ebtools.redux_reference.hashlib.sha1", return_value=clean):  # noqa: SIM117
            with self.assertRaisesRegex(ValueError, "pinned version"):
                image_from_patch(bytes(SIZE), b"BPS1 not the pinned patch")


if __name__ == "__main__":
    unittest.main()
