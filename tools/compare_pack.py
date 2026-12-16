"""Check that a runtime asset pack holds exactly the bytes an INCBIN build embeds.

The INCBIN build (EB_RUNTIME_ASSETS=OFF) embeds, for each path in its asset
list, asm/bin/<path> overridden by <build>/game_lib/packed_assets/<path>.
This compares each of those files with the pack's entry for the same AssetId.
Prints counts and asset names only, never asset bytes.

Usage (from the repo root, after `make unix`-style extraction and an INCBIN build):
    uv run --no-sync python tools/compare_pack.py PACK \
        --packed-dir port/unix/build-incbin/game_lib/packed_assets
"""

import argparse
import sys
from pathlib import Path

from ebtools.cli.build_pack import LOCALE, read_pack
from ebtools.cli.embed import AssetPlan, _collect_assets, asset_set_hash, read_asset_list


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("pack", type=Path)
    ap.add_argument("--bin-dir", type=Path, default=Path("asm/bin"))
    ap.add_argument("--packed-dir", type=Path, required=True)
    ap.add_argument("--asset-list", type=Path, default=Path("src/data/runtime/asset_list.txt"))
    args = ap.parse_args()

    paths = read_asset_list(args.asset_list)
    plan = AssetPlan(paths, LOCALE)
    header, entries = read_pack(args.pack)
    files = _collect_assets(args.bin_dir / "assets.manifest", args.bin_dir, args.packed_dir)

    problems = 0
    if header["set_hash"] != asset_set_hash(paths):
        print(f"ASSET_SET_HASH differs: pack {header['set_hash']:016X}, list {asset_set_hash(paths):016X}")
        problems += 1
    expected = plan.ordered_paths()
    if len(entries) != len(expected):
        print(f"entry count differs: pack {len(entries)}, expected {len(expected)}")
        return 1

    same = 0
    total = 0
    for want, (name, data) in zip(expected, entries):
        if want is None:
            if data is not None:
                print(f"gap entry has data: {name}")
                problems += 1
            continue
        if name != want:
            print(f"order differs: pack has {name}, expected {want}")
            problems += 1
            continue
        if want not in files:
            print(f"missing from the INCBIN inputs: {want}")
            problems += 1
            continue
        ref = files[want].read_bytes()
        total += len(ref)
        if data == ref:
            same += 1
        else:
            print(f"bytes differ: {want} (pack {len(data or b'')} bytes, INCBIN {len(ref)} bytes)")
            problems += 1

    print(
        f"{same} of {sum(1 for p in expected if p)} assets byte-identical ({total} bytes), "
        f"{sum(1 for p in expected if p is None)} gaps, {problems} problems"
    )
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
