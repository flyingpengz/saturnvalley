"""Reproduce the pinned MaternalBound Redux reference image and compare layouts.

The reference is the patch upstream commits next to its source. Applying it to
the verified US ROM gives the image a CoilSnake build of the same commit should
produce. Nothing here writes into the repository. Outputs are private files.

    python -m ebtools.redux_reference build ROM CHECKOUT OUT.sfc
    python -m ebtools.redux_reference compare ROM IMAGE [IMAGE ...] [--json]
"""

import argparse
import collections
import hashlib
import json
import struct
import subprocess
import sys
from pathlib import Path

from ebtools.redux import SIZE, TABLES, apply_bps, apply_ips

US_SHA1 = "d67a8ef36ef616bc39306aa1b486e1bd3047815a"
PINNED_COMMIT = "ee106660fd44e0212642a49b3b4c9860fbc59fe1"
PINNED_PATCH = "Patches/MaternalBound-Redux.bps"
PINNED_PATCH_SHA256 = "f36806e3f7c675b71321bbd102aa888df7b867380e78f67038a91d697a35eca1"
PINNED_IMAGE_SHA256 = "899c37156e74d027682f63b221e19588950edf2f68adc979367ba624ae3c4b51"
PINNED_IMAGE_SHA1 = "3a14090a38bbbd9c7133d776a0bd51cdde0651e5"
# The v1.1 backup IPS the released preview is built from.
V11_IMAGE_SHA256 = "209c20caf86d6025f7d604c84aa4e30705ffefd593baf3674b443bd18cfb4a29"

ROM_BASE = 0xC00000
# Fields the importer may copy. Text pointers and indexes into code are excluded.
TABLE_FIELDS = {
    "items": ((0, 35),),
    "actions": ((0, 4), (8, 12)),
    "enemies": ((0, 28), (32, 43), (54, 94)),
}
STATS_GROWTH = (0x15EA5B, 0x15EA77)
FONT_POINTERS = 0x3F054
FONT_NAMES = ("main", "mrsaturn", "battle", "tiny", "large")
# The released preview reads relocated dialogue from this fixed range.
PREVIEW_TEXT_RANGE = (0xF10000, 0xF91000)


def _sha256(data):
    return hashlib.sha256(data).hexdigest()


def checkout_commit(checkout: Path) -> str:
    result = subprocess.run(  # noqa: S603
        ["git", "-C", str(checkout), "rev-parse", "HEAD"],  # noqa: S607
        capture_output=True,
        text=True,
        check=False,  # noqa: S607
    )
    if result.returncode:
        raise ValueError(f"{checkout} is not a git checkout")
    return result.stdout.strip()


def build_reference(rom: bytes, checkout: Path, allow_other_commit=False) -> bytes:
    """Apply the pinned upstream patch to a clean US ROM and verify the result."""
    commit = checkout_commit(checkout)
    if commit != PINNED_COMMIT and not allow_other_commit:
        raise ValueError(f"upstream checkout is at {commit[:12]}, expected pinned {PINNED_COMMIT[:12]}")
    patch = (checkout / PINNED_PATCH).read_bytes()
    if commit != PINNED_COMMIT:
        if hashlib.sha1(rom, usedforsecurity=False).hexdigest() != US_SHA1:
            raise ValueError("expected the clean, unheadered EarthBound US ROM")
        image = apply_bps(rom, patch)
        if len(image) != SIZE:
            raise ValueError("expected a 4 MiB reference image")
        return image
    return image_from_patch(rom, patch)


def image_from_patch(rom: bytes, patch: bytes) -> bytes:
    """Apply the pinned upstream BPS (bundled with setup or from a checkout)."""
    if hashlib.sha1(rom, usedforsecurity=False).hexdigest() != US_SHA1:
        raise ValueError("expected the clean, unheadered EarthBound US ROM")
    if _sha256(patch) != PINNED_PATCH_SHA256:
        raise ValueError("MaternalBound Redux patch is missing or does not match the pinned version")
    image = apply_bps(rom, patch)
    if len(image) != SIZE or _sha256(image) != PINNED_IMAGE_SHA256:
        raise ValueError("reference image hash differs from the recorded pinned build")
    return image


def load_image(rom: bytes, path: Path) -> bytes:
    """Read a patched image, or apply a .bps/.ips to the ROM."""
    data = path.read_bytes()
    if data.startswith(b"BPS1"):
        return apply_bps(rom, data)
    if data.startswith(b"PATCH"):
        return apply_ips(rom, data)
    if len(data) == SIZE + 512:
        data = data[512:]
    if len(data) != SIZE:
        raise ValueError(f"{path.name}: expected a 4 MiB image or a patch")
    return data


def _records(image, name):
    _, start, count, stride = next(t for t in TABLES if t[0] == name)
    fields = TABLE_FIELDS[name]
    return [
        b"".join(image[start + i * stride + lo : start + i * stride + hi] for lo, hi in fields) for i in range(count)
    ]


# US spans from earthbound.yml. A changed span can be reused space in
# Redux. These are audit probes, never a source of importer addresses.
WORLD_SPANS = {
    # offset, rows, bytes per row, start of script/item fields
    "sector_palette": (0x17A800, 2560, 1, 1),
    "sector_attributes": (0x17B200, 2560, 2, 2),
    "sector_music": (0x1CD637, 2560, 1, 1),
    "encounters": (0x101880, 20480, 2, 2),
    "hotspots": (0x15F2FB, 56, 8, 8),
    "teleports": (0x15EBAB, 234, 8, 8),
    "psi_travel": (0x157880, 17, 31, 31),
    "shops": (0x1576B2, 66, 7, 7),
    "contacts": (0x157A8F, 7, 31, 27),
    "deliveries": (0x15F645, 10, 20, 10),
    "npcs": (0x0F8985, 1584, 17, 9),
    "sprite_pointers": (0x0F61E7, 1280, 2, 2),
    "door_pointers": (0x100000, 1280, 4, 4),
}


def world_report(us, image):
    """Count differences at US offsets without following unverified pointers."""
    result = {}
    for name, (start, count, stride, prefix) in WORLD_SPANS.items():
        end = start + count * stride
        if min(len(us), len(image)) < end:
            raise ValueError(f"truncated world table probe: {name}")
        # Delivery speeds follow the two 24-bit text pointers.
        stop = 16 if name == "deliveries" else stride
        changed = field_only = 0
        for pos in range(start, end, stride):
            a, b = us[pos : pos + stride], image[pos : pos + stride]
            if a != b:
                changed += 1
                field_only += a[:prefix] == b[:prefix] and a[stop:] == b[stop:]
        result[name] = {"rows": count, "changed": changed, "field_only": field_only}
    return result


def layout_report(us: bytes, image: bytes, labels=None) -> dict:
    """Describe how an image differs from the US ROM where the importer reads it."""
    report = {"sha256": _sha256(image), "sha1": hashlib.sha1(image, usedforsecurity=False).hexdigest()}
    report["known"] = {PINNED_IMAGE_SHA256: "pinned ee106660", V11_IMAGE_SHA256: "v1.1 backup IPS"}.get(
        report["sha256"], "unknown"
    )
    report["size"] = len(image)
    report["world_us_offsets"] = world_report(us, image)
    report["tables"] = {
        name: sum(a != b for a, b in zip(_records(us, name), _records(image, name), strict=True))
        for name in TABLE_FIELDS
    }
    report["stats_growth_changed"] = us[slice(*STATS_GROWTH)] != image[slice(*STATS_GROWTH)]
    fonts = {}
    for i, name in enumerate(FONT_NAMES):
        widths, gfx, stride, height = struct.unpack_from("<IIHH", image, FONT_POINTERS + i * 12)
        ok = all(a >= ROM_BASE and a - ROM_BASE + 96 * stride <= len(image) for a in (widths, gfx))
        fonts[name] = {"widths": hex(widths), "gfx": hex(gfx), "stride": stride, "height": height, "valid": ok}
    report["fonts"] = fonts
    if labels:
        jumps, unchanged, edited = _classify(us, image, labels)
        targets = sorted(jumps.values())
        lo, hi = PREVIEW_TEXT_RANGE
        report["dialogue"] = {
            "labels": len(labels),
            "relocated": len(jumps),
            "unchanged": len(unchanged),
            "edited_in_place": len(edited),
            "lowest_target": hex(targets[0]) if targets else None,
            "highest_target": hex(targets[-1]) if targets else None,
            "outside_preview_range": sum(not lo <= t < hi for t in targets),
            "banks": {f"{b:02X}": n for b, n in sorted(collections.Counter(t >> 16 for t in targets).items())},
            "edited_examples": edited[:8],
        }
    return report


def _classify(us, image, labels):
    jumps, rest = {}, []
    for name, (snes, _flat) in labels.items():
        off = snes - ROM_BASE
        if image[off] == 0x0A:
            target = struct.unpack_from("<I", image, off + 1)[0]
            if 0xF00000 <= target < ROM_BASE + SIZE:
                jumps[name] = target
                continue
        rest.append(name)
    unchanged = [n for n in rest if image[labels[n][0] - ROM_BASE :][:8] == us[labels[n][0] - ROM_BASE :][:8]]
    edited = [n for n in rest if n not in set(unchanged)]
    return jumps, unchanged, edited


def compare_images(us: bytes, a: bytes, b: bytes, labels=None) -> dict:
    """Field-level differences between two Redux images, for change review."""
    out = {
        "tables": {
            name: [i for i, (x, y) in enumerate(zip(_records(a, name), _records(b, name), strict=True)) if x != y]
            for name in TABLE_FIELDS
        },
        "stats_growth": a[slice(*STATS_GROWTH)] != b[slice(*STATS_GROWTH)],
        "banks": {},
    }
    for bank in range(len(a) // 0x10000):
        lo = bank * 0x10000
        diff = sum(x != y for x, y in zip(a[lo : lo + 0x10000], b[lo : lo + 0x10000], strict=True))
        if diff:
            out["banks"][f"{0xC0 + bank:02X}"] = diff
    if labels:
        ja, _, _ = _classify(us, a, labels)
        jb, _, _ = _classify(us, b, labels)
        out["dialogue_relocation_changed"] = sorted(set(ja) ^ set(jb))[:32]
    return out


def _labels(root: Path):
    from ebtools.redux_preview import _dialogue_labels

    return _dialogue_labels(root)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)
    build = sub.add_parser("build", help="write the pinned reference image to a new file")
    build.add_argument("rom", type=Path)
    build.add_argument("checkout", type=Path)
    build.add_argument("out", type=Path)
    compare = sub.add_parser("compare", help="report importer-relevant layout for each image")
    compare.add_argument("rom", type=Path)
    compare.add_argument("images", type=Path, nargs="+")
    compare.add_argument("--json", action="store_true")
    args = parser.parse_args(argv)
    from ebtools.cli.build_pack import BuildPackError, load_rom

    root = Path(__file__).resolve().parents[1]
    try:
        rom = load_rom(args.rom)
        if args.command == "build":
            image = build_reference(rom, args.checkout)
            if args.out.resolve().is_relative_to(root):
                raise ValueError("write the reference outside the repository")  # noqa: TRY301
            with args.out.open("xb") as dest:
                dest.write(image)
            print(f"Reference {PINNED_COMMIT[:12]}: sha256 {_sha256(image)}")
            return
        labels = _labels(root)
        images = [load_image(rom, p) for p in args.images]
        result = {str(p): layout_report(rom, img, labels) for p, img in zip(args.images, images, strict=True)}
        if len(images) == 2:
            result["difference"] = compare_images(rom, images[0], images[1], labels)
        if args.json:
            print(json.dumps(result, indent=2))
        else:
            _print(result)
    except (BuildPackError, OSError, ValueError) as exc:
        sys.exit(f"Redux reference failed: {exc}")


def _print(result):
    for path, rep in result.items():
        if path == "difference":
            diff = rep
            print("Difference between the two images:")
            for name, rows in diff["tables"].items():
                print(f"  {name}: {len(rows)} records differ {rows[:12]}")
            print(f"  stats growth differs: {diff['stats_growth']}, banks differing: {len(diff['banks'])}")
            continue
        print(f"{path}: {rep['known']} sha256 {rep['sha256'][:16]}")
        print(f"  changed vs US: {rep['tables']}, stats growth changed: {rep['stats_growth_changed']}")
        print("  World probes at US offsets (verify relocation before importing):")
        for name, rows in rep["world_us_offsets"].items():
            print(f"    {name}: {rows['changed']}/{rows['rows']} changed, {rows['field_only']} script/item fields only")
        d = rep.get("dialogue")
        if d:
            print(
                f"  dialogue: {d['relocated']} relocated, {d['unchanged']} unchanged, "
                f"{d['edited_in_place']} edited in place, targets {d['lowest_target']}..{d['highest_target']}, "
                f"{d['outside_preview_range']} outside the preview range"
            )
        bad = [n for n, f in rep["fonts"].items() if not f["valid"]]
        print(f"  fonts: {'all pointers valid' if not bad else 'invalid ' + ', '.join(bad)}")


if __name__ == "__main__":
    main()
