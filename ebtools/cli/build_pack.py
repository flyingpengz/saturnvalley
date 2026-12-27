"""The ``build-pack`` command: build the runtime asset pack from a ROM.

EB_RUNTIME_ASSETS builds of the game (port/unix) embed no assets. On first
launch they run this command (frozen as saturnvalley-setup) to turn the
player's ROM into one pack file, in the format src/data/asset_pack.h reads.

The pack holds exactly the bytes an INCBIN build would embed: it runs
``extract`` and ``pack-all`` in a temporary workspace (never the repo's
asm/bin or src/assets), collects assets the way ``embed-registry`` does
(asm/bin per the manifest, overridden by pack-all's output, which carries the
src/custom_assets overrides), and orders them by the committed
src/data/runtime/asset_list.txt that the game's AssetId enum was generated from.
"""

import contextlib
import hashlib
import io
import os
import shutil
import struct
import sys
import tempfile
import time
import zipfile
from pathlib import Path
from typing import Annotated

from cyclopts import Parameter

from ebtools.cli.embed import AssetPlan, _collect_assets, asset_set_hash, read_asset_list

CLEAN_US_SHA1 = "d67a8ef36ef616bc39306aa1b486e1bd3047815a"
ROM_SIZE = 0x300000
COPIER_HEADER = 0x200

PACK_MAGIC = b"SVPACK\0\0"
PACK_VERSION = 1
PACK_HEADER_SIZE = 48
PACK_ALIGN = 16
LOCALE = "US"


class BuildPackError(Exception):
    """A failure to report to the player in one line (no traceback)."""


class WrongRomError(BuildPackError):
    """The file the player chose isn't the ROM. Another choice can fix it."""


def resources_root() -> Path:
    """Where the repo files build-pack needs live: the frozen bundle, or the repo root."""
    if getattr(sys, "frozen", False):
        return Path(sys._MEIPASS) / "resources"  # type: ignore[attr-defined]
    return Path(__file__).resolve().parents[2]


def _unzip_rom(rom_path: Path) -> bytes:
    """Read the first .sfc or .smc of a ROM's size in a zip file."""
    try:
        with zipfile.ZipFile(rom_path) as archive:
            for info in archive.infolist():
                if info.filename.lower().endswith((".sfc", ".smc")) and info.file_size in (
                    ROM_SIZE,
                    ROM_SIZE + COPIER_HEADER,
                ):
                    return archive.read(info)
    except (zipfile.BadZipFile, RuntimeError, NotImplementedError, OSError) as e:
        raise WrongRomError(f"cannot read {rom_path.name}: {e}") from e
    raise WrongRomError(f"{rom_path.name} has no EarthBound (USA) .sfc or .smc file in it")


def load_rom(rom_path: Path, *, verify: bool = True) -> bytes:
    """Read a ROM (or a zip with one in it), drop a 512-byte copier header, and check it is the clean US ROM."""
    try:
        rom = rom_path.read_bytes()
    except OSError as e:
        raise BuildPackError(f"cannot read ROM {rom_path}: {e.strerror}") from e
    if rom.startswith(b"PK\x03\x04"):
        rom = _unzip_rom(rom_path)
    if len(rom) == ROM_SIZE + COPIER_HEADER:
        rom = rom[COPIER_HEADER:]
    if verify:
        sha1 = hashlib.sha1(rom, usedforsecurity=False).hexdigest()
        if len(rom) != ROM_SIZE or sha1 != CLEAN_US_SHA1:
            raise WrongRomError(
                f"{rom_path.name} is not a clean EarthBound (USA) ROM "
                f"(size {len(rom)}, SHA-1 {sha1}; expected {ROM_SIZE} bytes, SHA-1 {CLEAN_US_SHA1})"
            )
    return rom


def write_pack(
    out_path: Path,
    ordered_paths: list[str | None],
    files: dict[str, Path],
    set_hash: int,
    rom_sha1: bytes,
) -> int:
    """Write a pack (atomically: temp file + rename). Returns its size."""
    index = bytearray()
    blob_parts: list[bytes] = []
    entries: list[tuple[bytes, bytes]] = []
    for path in ordered_paths:
        name = path.encode("utf-8") if path else b""
        data = files[path].read_bytes() if path else b""
        entries.append((name, data))
    index_size = sum(10 + len(name) for name, _ in entries)
    pos = PACK_HEADER_SIZE + index_size
    for name, data in entries:
        pad = (-pos) % PACK_ALIGN
        if name:
            blob_parts.append(b"\0" * pad)
            pos += pad
            offset = pos
            blob_parts.append(data)
            pos += len(data)
        else:
            offset = 0
        index += struct.pack("<IIH", offset, len(data), len(name)) + name

    header = PACK_MAGIC + struct.pack("<IIQ", PACK_VERSION, len(entries), set_hash) + rom_sha1 + b"\0" * 4
    assert len(header) == PACK_HEADER_SIZE

    out_path.parent.mkdir(parents=True, exist_ok=True)
    tmp = out_path.with_name(out_path.name + ".tmp")
    with tmp.open("wb") as f:
        f.write(header)
        f.write(index)
        for part in blob_parts:
            f.write(part)
    tmp.replace(out_path)
    return pos


def read_pack(pack_path: Path) -> tuple[dict, list[tuple[str, bytes | None]]]:
    """Parse a pack into (header fields, [(path, data or None for a gap)] in AssetId order)."""
    raw = pack_path.read_bytes()
    if raw[:8] != PACK_MAGIC:
        raise BuildPackError(f"{pack_path} is not an asset pack")
    version, count, set_hash = struct.unpack_from("<IIQ", raw, 8)
    rom_sha1 = raw[24:44]
    entries: list[tuple[str, bytes | None]] = []
    pos = PACK_HEADER_SIZE
    for _ in range(count):
        offset, size, name_len = struct.unpack_from("<IIH", raw, pos)
        pos += 10
        name = raw[pos : pos + name_len].decode("utf-8")
        pos += name_len
        entries.append((name, raw[offset : offset + size] if name_len else None))
    return {"version": version, "count": count, "set_hash": set_hash, "rom_sha1": rom_sha1.hex()}, entries


def _is_native_redux(path: Path) -> bool:
    try:
        with path.open("rb") as f:
            return f.read(48)[44:48] == b"RDX2"
    except OSError:
        return False


def _keep_preview(pack: Path) -> None:
    """Copy the old preview pack and its save aside before the native pack replaces it."""
    try:
        with pack.open("rb") as f:
            if f.read(48)[44:48] != b"RDX1":
                return
    except OSError:
        return
    for source, name in ((pack, "assets-preview.svpack"), (pack.with_name("redux.srm"), "redux-preview.srm")):
        backup = pack.with_name(name)
        if source.is_file() and not backup.exists():
            shutil.copy2(source, backup)
            print(f"Kept a copy of the Redux preview: {backup}")


def _step(text: str, fraction: float, progress: bool) -> None:
    """Say what comes next. A launcher shows "progress 0.4 Text" lines while it waits."""
    print(f"progress {fraction} {text}" if progress else f"{text}...", flush=True)


def _run_quietly(log: io.TextIOBase, func, *args, **kwargs) -> None:
    """Run an ebtools step with its (very chatty) output sent to the log."""
    with contextlib.redirect_stdout(log), contextlib.redirect_stderr(log):
        try:
            func(*args, **kwargs)
        except SystemExit as e:
            if e.code not in (0, None):
                raise BuildPackError(f"{func.__name__} failed (exit {e.code})") from e


def build_pack(
    rom: Path,
    out: Path,
    *,
    redux_out: Annotated[Path | None, Parameter(help="Also write the built-in MaternalBound Redux pack here")] = None,
    redux_only: Annotated[bool, Parameter(help="Rebuild only Redux without replacing EarthBound")] = False,
    native_redux: Annotated[
        bool, Parameter(help="Write the native Redux pack (RDX2) instead of the preview; needs the bundled patch")
    ] = False,
    redux_patch: Annotated[
        Path | None, Parameter(help="Pinned upstream MaternalBound-Redux.bps (defaults to the bundled copy)")
    ] = None,
    resources: Path | None = None,
    keep_workspace: Annotated[bool, Parameter(help="Keep the temporary workspace (for debugging)")] = False,
    no_verify: Annotated[bool, Parameter(help="Skip the clean-ROM SHA-1 check")] = False,
    progress: Annotated[bool, Parameter(help="Print progress lines a launcher can show")] = False,
) -> None:
    """Build the runtime asset pack for EB_RUNTIME_ASSETS builds from a ROM.

    Parameters
    ----------
    rom
        EarthBound (USA) ROM (.sfc/.smc, with or without a 512-byte copier header, or zipped).
    out
        Pack file to write (written atomically).
    redux_out
        Optional path for the built-in MaternalBound Redux pack. It uses the
        same ROM and the vendored GPLv3 Redux data; no user patch is needed.
    resources
        Directory holding earthbound.yml, commondefs.yml, src/custom_assets,
        src/data/text_refs.h, src/data/runtime/asset_list.txt and the vendored
        Redux data. Defaults to the repo root (or the frozen bundle).
    """
    try:
        _build_pack(
            rom,
            out,
            resources or resources_root(),
            keep_workspace,
            not no_verify,
            redux_out,
            redux_only,
            redux_patch if native_redux or redux_patch else None,
            native_redux,
            progress,
        )
    except WrongRomError as e:
        print(f"error: {e}", file=sys.stderr)
        if progress:
            # "game" is this file's id in recomplauncher.json
            print("wrong-input game That isn't an unmodified EarthBound (USA) ROM.", flush=True)
        sys.exit(1)
    except BuildPackError as e:
        print(f"error: {e}", file=sys.stderr)
        sys.exit(1)


def _build_pack(
    rom_path: Path,
    out: Path,
    res: Path,
    keep_workspace: bool,
    verify: bool,
    redux_out: Path | None = None,
    redux_only: bool = False,
    redux_patch: Path | None = None,
    native_redux: bool = False,
    progress: bool = False,
) -> None:
    from ebtools.cli.extract import extract
    from ebtools.cli.pack_all import pack_all

    t0 = time.monotonic()
    rom_path = rom_path.resolve()
    out = out.resolve()
    if redux_only and redux_out is None:
        raise BuildPackError("Redux repair requires a destination")
    if native_redux:
        from ebtools.redux_pack import bundled_patch

        redux_patch = redux_patch or bundled_patch(res)
        if redux_out is None:
            raise BuildPackError("the native Redux pack needs a destination")
        if redux_patch is None:
            # A source checkout without the patch can still set up the preview.
            if _is_native_redux(redux_out):
                raise BuildPackError("this setup tool has no Redux patch, so the native Redux pack was left untouched")
            print("No Redux patch is bundled; building the Redux preview instead.", file=sys.stderr)
            native_redux = False
        else:
            try:
                patch_bytes = redux_patch.read_bytes()
            except OSError as e:
                raise BuildPackError(f"cannot read Redux patch {redux_patch}: {e.strerror}") from e
    if redux_out is not None:
        redux_out = redux_out.resolve()
        if redux_out in (out, rom_path):
            raise BuildPackError("Redux output must be separate from EarthBound and the ROM")
    if out == rom_path:
        raise BuildPackError("Cannot replace the source ROM")
    rom = load_rom(rom_path, verify=verify)
    rom_sha1 = hashlib.sha1(rom, usedforsecurity=False).digest()
    print(f"ROM OK: {rom_path.name} (SHA-1 {rom_sha1.hex()})")

    asset_list = read_asset_list(res / "src" / "data" / "runtime" / "asset_list.txt")
    expected_text_refs = (res / "src" / "data" / "text_refs.h").read_bytes()

    ws = Path(tempfile.mkdtemp(prefix="saturnvalley-pack-"))
    cwd = Path.cwd()
    log_path = ws / "build-pack.log"
    try:
        for name in ("earthbound.yml", "commondefs.yml"):
            shutil.copy2(res / name, ws / name)
        custom = res / "src" / "custom_assets"
        if custom.is_dir():
            shutil.copytree(custom, ws / "src" / "custom_assets")
        (ws / "src" / "data").mkdir(parents=True, exist_ok=True)
        (ws / "earthbound.sfc").write_bytes(rom)

        os.chdir(ws)
        with log_path.open("w", encoding="utf-8") as log:
            _step("Extracting assets from the ROM", 0.05, progress)
            _run_quietly(
                log, extract, Path("earthbound.yml"), Path("earthbound.sfc"), commondata=Path("commondefs.yml")
            )
            print(f"  done ({time.monotonic() - t0:.1f}s)", flush=True)
            _step("Packing assets", 0.4, progress)
            _run_quietly(
                log,
                pack_all,
                Path("src/assets"),
                Path("packed"),
                bin_dir=Path("asm/bin"),
                yaml_config=Path("earthbound.yml"),
                commondata=Path("commondefs.yml"),
                text_refs_dir=Path("src/data"),
            )
            print(f"  done ({time.monotonic() - t0:.1f}s)", flush=True)
        os.chdir(cwd)

        # The game's compiled dialogue label offsets (text_refs.h) must match the
        # dialogue blob in this pack.
        got_text_refs = (ws / "src" / "data" / "text_refs.h").read_bytes()
        if got_text_refs.replace(b"\r\n", b"\n") != expected_text_refs.replace(b"\r\n", b"\n"):
            raise BuildPackError("the dialogue built from this ROM does not match this version of the game")  # noqa: TRY301

        files = _collect_assets(ws / "asm" / "bin" / "assets.manifest", ws / "asm" / "bin", ws / "packed")
        missing = [p for p in asset_list if p not in files]
        if missing:
            raise BuildPackError(f"{len(missing)} assets were not produced, e.g. {missing[0]}")  # noqa: TRY301

        # Regenerate a clean base in scratch during Redux-only repair.
        if redux_only:
            out = ws / "base.svpack"
        plan = AssetPlan(asset_list, LOCALE)
        size = write_pack(out, plan.ordered_paths(), files, asset_set_hash(asset_list), rom_sha1)
        print(f"Wrote {out} ({size} bytes, {len(plan.enum_entries)} entries) in {time.monotonic() - t0:.1f}s")
        if redux_out is not None:
            _step("Building MaternalBound Redux data", 0.7, progress)
            if native_redux:
                from ebtools.redux_pack import build_from_patch

                redux_data = build_from_patch(rom, patch_bytes, out.read_bytes(), res)
            else:
                from ebtools.redux_preview import preview_builtin

                redux_data = preview_builtin(rom, out.read_bytes(), res)
            redux_out.parent.mkdir(parents=True, exist_ok=True)
            if native_redux:
                _keep_preview(redux_out)
            redux_tmp = redux_out.with_name(redux_out.name + ".tmp")
            with redux_tmp.open("wb") as f:
                f.write(redux_data)
            redux_tmp.replace(redux_out)
            print(f"Wrote {redux_out} ({len(redux_data)} bytes) in {time.monotonic() - t0:.1f}s")
    except BuildPackError:
        os.chdir(cwd)
        if log_path.exists():
            print(f"(log: {log_path})", file=sys.stderr)
            keep_workspace = True
        raise
    except Exception as e:
        os.chdir(cwd)
        keep_workspace = True
        raise BuildPackError(f"{type(e).__name__}: {e} (log: {log_path})") from e
    finally:
        os.chdir(cwd)
        if not keep_workspace:
            shutil.rmtree(ws, ignore_errors=True)
