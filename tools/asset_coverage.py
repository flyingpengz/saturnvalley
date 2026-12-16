"""Measure how much of the embedded asset set can be rebuilt from the player's ROM.

For every asset the desktop build embeds (the same set ``ebtools embed-registry``
collects: ``asm/bin`` per the manifest, overridden by the build's packed assets),
find how many bytes are copies of ROM bytes or of decompressed ROM blocks
(``.lzhal`` files in ``asm/bin``). The rest would have to ship as literal bytes
in a "rebuild from ROM" recipe.

Prints counts only, never asset or ROM bytes.

Usage (from the repo root, after a normal build):
    uv run --no-sync python tools/asset_coverage.py earthbound.sfc \
        --packed-dir port/unix/build/game_lib/packed_assets --report coverage.json
"""

import argparse
import json
from pathlib import Path

from ebtools.cli.embed import _collect_assets
from ebtools.hallz import decompress

K = 16  # minimum match length that counts as a copy
STRIDE = 8  # index every STRIDE-th source position; matches >= K+STRIDE are always found


def build_index(blob: bytes) -> dict[bytes, int]:
    index: dict[bytes, int] = {}
    for pos in range(0, len(blob) - K + 1, STRIDE):
        index.setdefault(blob[pos : pos + K], pos)
    return index


def cover(target: bytes, blob: bytes, index: dict[bytes, int]) -> tuple[int, int]:
    """Greedy cover. Returns (copied_bytes, copy_ops)."""
    covered = bytearray(len(target))
    ops = 0
    i = 0
    n = len(target)
    while i + K <= n:
        src = index.get(target[i : i + K])
        if src is None:
            i += 1
            continue
        # extend backwards over uncovered bytes, then forwards
        s, t = src, i
        while t > 0 and s > 0 and not covered[t - 1] and blob[s - 1] == target[t - 1]:
            s -= 1
            t -= 1
        e_s, e_t = src + K, i + K
        while e_t < n and e_s < len(blob) and blob[e_s] == target[e_t]:
            e_s += 1
            e_t += 1
        for j in range(t, e_t):
            covered[j] = 1
        ops += 1
        i = e_t
    return sum(covered), ops


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("rom", type=Path)
    ap.add_argument("--bin-dir", type=Path, default=Path("asm/bin"))
    ap.add_argument("--packed-dir", type=Path, required=True)
    ap.add_argument("--report", type=Path, default=Path("coverage.json"))
    args = ap.parse_args()

    rom = args.rom.read_bytes()
    if len(rom) % 0x8000 == 512:
        rom = rom[512:]

    decomp_parts = []
    bad = 0
    for path in sorted(args.bin_dir.rglob("*.lzhal")):
        try:
            decomp_parts.append(decompress(path.read_bytes()))
        except Exception:
            bad += 1
    blob = rom + b"".join(decomp_parts)
    print(
        f"sources: ROM {len(rom)} bytes + {len(decomp_parts)} decompressed blocks "
        f"({len(blob) - len(rom)} bytes, {bad} failed)"
    )
    index = build_index(blob)

    assets = _collect_assets(args.bin_dir / "assets.manifest", args.bin_dir, args.packed_dir)
    rows = []
    tot = tot_copied = tot_ops = 0
    for rel, path in sorted(assets.items()):
        data = path.read_bytes()
        copied, ops = cover(data, blob, index) if data else (0, 0)
        origin = "packed" if args.packed_dir.resolve() in path.parents else "bin"
        rows.append({"asset": rel, "origin": origin, "size": len(data), "literal": len(data) - copied, "ops": ops})
        tot += len(data)
        tot_copied += copied
        tot_ops += ops

    rows.sort(key=lambda r: -r["literal"])
    args.report.write_text(json.dumps({"total": tot, "copied": tot_copied, "ops": tot_ops, "assets": rows}, indent=1))
    print(
        f"assets: {len(rows)}, total {tot} bytes, copied {tot_copied} ({100 * tot_copied / max(tot, 1):.2f}%), "
        f"literal {tot - tot_copied}, copy ops {tot_ops}"
    )
    print("largest literal remainders:")
    for r in rows[:40]:
        if r["literal"] == 0:
            break
        print(f"  {r['literal']:>9} / {r['size']:>9}  {r['origin']:6} {r['asset']}")


if __name__ == "__main__":
    main()
