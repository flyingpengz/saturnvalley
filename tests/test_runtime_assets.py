"""Runtime asset pack plumbing (EB_RUNTIME_ASSETS). Needs no ROM or extracted assets."""

import struct
from pathlib import Path

from ebtools.cli.build_pack import PACK_ALIGN, PACK_HEADER_SIZE, read_pack, write_pack
from ebtools.cli.embed import AssetPlan, asset_set_hash, read_asset_list, write_runtime_headers

ROOT = Path(__file__).resolve().parents[1]
RUNTIME_DIR = ROOT / "src" / "data" / "runtime"


def test_committed_runtime_headers_are_current(tmp_path):
    """src/data/runtime/*.h must be exactly what asset-header makes from asset_list.txt."""
    paths = read_asset_list(RUNTIME_DIR / "asset_list.txt")
    write_runtime_headers(paths, tmp_path)
    for name in ("asset_ids.h", "embedded_assets.h"):
        committed = (RUNTIME_DIR / name).read_bytes().replace(b"\r\n", b"\n")
        assert (tmp_path / name).read_bytes() == committed, (
            f"{name} is stale: ebtools asset-header src/data/runtime/asset_list.txt src/data/runtime"
        )


def test_header_carries_asset_set_hash():
    paths = read_asset_list(RUNTIME_DIR / "asset_list.txt")
    text = (RUNTIME_DIR / "asset_ids.h").read_text(encoding="utf-8")
    assert f"#define ASSET_SET_HASH 0x{asset_set_hash(paths):016X}ull" in text


def test_asset_set_hash_ignores_order_but_not_content():
    assert asset_set_hash(["a/1.bin", "b.bin"]) != asset_set_hash(["a/1.bin", "c.bin"])
    assert asset_set_hash(sorted(["b.bin", "a/1.bin"])) == asset_set_hash(["a/1.bin", "b.bin"])


def test_pack_round_trip_matches_c_layout(tmp_path):
    """write_pack output parses back, entries are aligned, and gaps carry no data."""
    files = {}
    for name, data in (("x/1.bin", b"abc"), ("x/3.bin", b""), ("y.bin", bytes(range(40)))):
        p = tmp_path / name.replace("/", "_")
        p.write_bytes(data)
        files[name] = p
    plan = AssetPlan(sorted(files), "US")
    ordered = plan.ordered_paths()
    assert None in ordered  # x/2.bin is a family gap
    pack = tmp_path / "t.svpack"
    write_pack(pack, ordered, files, 0x1122334455667788, b"\x01" * 20)

    raw = pack.read_bytes()
    assert raw[:8] == b"SVPACK\0\0"
    version, count, set_hash = struct.unpack_from("<IIQ", raw, 8)
    assert (version, count, set_hash) == (1, len(ordered), 0x1122334455667788)

    header, entries = read_pack(pack)
    assert header["rom_sha1"] == "01" * 20
    for want, (name, data) in zip(ordered, entries):
        if want is None:
            assert data is None and name == ""
        else:
            assert name == want and data == files[want].read_bytes()

    pos = PACK_HEADER_SIZE
    for _ in range(count):
        offset, _size, name_len = struct.unpack_from("<IIH", raw, pos)
        pos += 10 + name_len
        if name_len:
            assert offset % PACK_ALIGN == 0
