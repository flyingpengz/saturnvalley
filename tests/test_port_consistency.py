"""Consistency checks on the C port and its packed data.

They catch script pointers the port can't load, libc ``rand()`` in place of the
game RNG, and text-pointer tables packed without address remapping. Tests that
need extracted assets (``ebtools extract``) skip when those are missing.
"""

import re
import struct
from pathlib import Path

import pytest

ROOT = Path(__file__).parent.parent
SCRIPT_POINTERS_PATH = ROOT / "asm" / "bin" / "US" / "events" / "event_script_pointers.bin"

needs_pointers = pytest.mark.skipif(
    not SCRIPT_POINTERS_PATH.exists(), reason="event_script_pointers.bin missing (run ebtools extract)"
)


def _strip_c_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def _yml_entry(name: str) -> tuple[int, int]:
    text = (ROOT / "earthbound.yml").read_text()
    m = re.search(rf"name: '?{name}'?\n\s+offset: (0x[0-9A-Fa-f]+)\n\s+size: (0x[0-9A-Fa-f]+|\d+)", text)
    assert m, f"{name} missing from earthbound.yml"
    return int(m.group(1), 16), int(m.group(2), 0)


@needs_pointers
def test_event_script_pointers_resolve_to_loaded_banks():
    """Every script ID must land in a script bank event_script_data.c loads."""
    banks = [
        _yml_entry(name)
        for name in ("title_screen_scripts", "bank_c4_scripts", "bank_c3_scripts_combined", "bank_c0_scripts")
    ]
    ranges = [(0xC00000 + offset, 0xC00000 + offset + size) for offset, size in banks]
    data = SCRIPT_POINTERS_PATH.read_bytes()
    allowed = {0}  # EVENT_0: debug cursor in bank C2, unused by the port
    unresolved = []
    for script_id in range(len(data) // 3):
        addr = int.from_bytes(data[script_id * 3 : script_id * 3 + 3], "little")
        if script_id not in allowed and not any(lo <= addr < hi for lo, hi in ranges):
            unresolved.append((script_id, hex(addr)))
    assert not unresolved, f"Script IDs outside every loaded script bank: {unresolved}"


def test_no_libc_rand_in_game_code():
    """Gameplay randomness must come from the serialized game RNG (RAND)."""
    offenders = []
    for path in (ROOT / "src").rglob("*.c"):
        if {"vendor", "tools"} & set(path.parts):
            continue
        code = _strip_c_comments(path.read_text())
        if re.search(r"(?<![\w.>])s?rand\s*\(", code):
            offenders.append(str(path.relative_to(ROOT)))
    assert not offenders, f"libc rand()/srand() in game code: {offenders}"


def test_timed_delivery_pack_remaps_text_pointers(tmp_path):
    from ebtools.parsers.simple_tables import pack_timed_delivery

    entry = {
        "sprite_id": 1,
        "event_flag": 2,
        "attempt_limit": 3,
        "time_value": 4,
        "delivery_time": 5,
        "success_text_ptr": "0xC7A542",
        "failure_text_ptr": "0xC7A7D9",
        "enter_speed": 6,
        "exit_speed": 7,
    }
    json_path = tmp_path / "timed_delivery.json"
    json_path.write_text(__import__("json").dumps([entry]))
    out = tmp_path / "timed_delivery_table.bin"
    pack_timed_delivery(json_path, out, addr_remap={0xC7A542: 0x14D015, 0xC7A7D9: 0x14D40C})

    packed = out.read_bytes()
    assert len(packed) == 20
    success = struct.unpack_from("<H", packed, 10)[0] | packed[12] << 16
    failure = struct.unpack_from("<H", packed, 13)[0] | packed[15] << 16
    assert (success, failure) == (0x14D015, 0x14D40C)


NPC_CONFIG_JSON = ROOT / "src" / "assets" / "data" / "npc_config.json"


@pytest.mark.skipif(
    not NPC_CONFIG_JSON.exists(), reason="src/assets/data/npc_config.json missing (run ebtools extract)"
)
def test_npc_pack_remaps_secondary_text_pointers(tmp_path):
    """No PERSON/OBJECT secondary pointer may stay a raw pre-repack dialogue address.

    resolve_text_addr() only understands the flat dialogue offsets that
    pack-all assigns, so an unremapped "use item on me" pointer makes the
    item use close silently (e.g. Eraser eraser on NPC 671).
    """
    from ebtools.cli.pack_all import _original_dialogue_label_addrs
    from ebtools.config import load_common_data, load_dump_doc
    from ebtools.parsers.npc import NPC_TYPE_IDS, RECORD_SIZE, pack_npcs

    doc = load_dump_doc(ROOT / "earthbound.yml")
    common_data = load_common_data(ROOT / "commondefs.yml")
    original = set(_original_dialogue_label_addrs(doc).values())
    # Any flat offset below the SNES ROM range stands in for the compiled one.
    addr_remap = {addr: i for i, addr in enumerate(sorted(original))}

    out = tmp_path / "npc_config_table.bin"
    pack_npcs(NPC_CONFIG_JSON, common_data, out, addr_remap=addr_remap)
    packed = out.read_bytes()
    assert len(packed) % RECORD_SIZE == 0

    checked_types = {NPC_TYPE_IDS["PERSON"], NPC_TYPE_IDS["OBJECT"]}
    unresolved = []
    remapped = 0
    for npc_id in range(len(packed) // RECORD_SIZE):
        rec = packed[npc_id * RECORD_SIZE : (npc_id + 1) * RECORD_SIZE]
        if rec[0] not in checked_types:
            continue
        for offset in (9, 13):
            ptr = struct.unpack_from("<I", rec, offset)[0]
            if ptr in original:
                unresolved.append((npc_id, offset, f"0x{ptr:06X}"))
            elif offset == 13 and 0 < ptr < 0xC00000:
                remapped += 1
    assert not unresolved, f"raw dialogue addresses left in NPC table: {unresolved[:10]}"
    # Sanity: the table really carries secondary text pointers (Eraser eraser NPC 671 etc.).
    assert remapped > 0
