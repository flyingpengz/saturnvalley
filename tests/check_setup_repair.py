"""Run with the clean ROM path and a current native Redux pack.

    python tests/check_setup_repair.py ROM REDUX.svpack

Configure port/unix/build/isolated with -DCMAKE_C_FLAGS=-DSV_ISOLATED_TEST
and put the current frozen setup tool, built with --redux-bps, next to its
executable. Close the game.
"""

import hashlib
import subprocess
import sys
import tempfile
from pathlib import Path

exe = Path(__file__).resolve().parents[1] / "port/unix/build/isolated/earthbound.exe"
rom = Path(sys.argv[1]).resolve(strict=True)
native = Path(sys.argv[2]).read_bytes()


def profile(game):
    info = subprocess.check_output([exe, "--game", game, "--profile-info"], text=True)  # noqa: S603
    path = Path(dict(line.split("=", 1) for line in info.splitlines())["pack"]).resolve()
    if path.parent.parent.name != "SaturnValleyQA37fccf":
        raise RuntimeError("Refusing to modify a non-test profile")
    return path


def rebuild():
    subprocess.run(  # noqa: S603
        [exe, "--headless", "--no-mods", "--rom", rom, "--frames", "1"], cwd=exe.parent, check=True, timeout=300
    )


eb, rd = profile("earthbound"), profile("redux")
base, preview = eb.read_bytes(), rd.read_bytes()
if (
    hashlib.sha256(base).hexdigest() != "792d8fd80f115ab1fda2fa56931a59f94cbe247146b9dcaf67b2faa524339a87"
    or hashlib.sha256(preview).hexdigest() != "58ba6acfc3e81c27209879d2f9c2b71bbc50285b1a0a7c4db898d0f8d1ee3da6"
):
    raise RuntimeError("Expected clean test packs")
kept = [rd.with_name(name) for name in ("assets-preview.svpack", "redux-preview.srm")]
if any(path.exists() for path in kept):
    raise RuntimeError("Move the test profile's old preview copies away first")
# Upgrading: the preview and its save are copied aside once, and the save stays.
with tempfile.TemporaryDirectory() as tmp:
    out = Path(tmp)
    (out / "assets.svpack").write_bytes(preview)
    (out / "redux.srm").write_bytes(b"save")
    subprocess.run(  # noqa: S603
        [
            exe.with_name("saturnvalley-setup.exe"),
            rom,
            out / "eb.svpack",
            out / "assets.svpack",
            "--redux-only",
            "--native-redux",
        ],
        check=True,
        timeout=300,
    )
    assert (out / "assets.svpack").read_bytes() == native
    assert (out / "assets-preview.svpack").read_bytes() == preview
    assert (out / "redux.srm").read_bytes() == (out / "redux-preview.srm").read_bytes() == b"save"
    assert not (out / "eb.svpack").exists()
try:
    # EarthBound needs a rebuild while the Redux path holds a foreign pack.
    rd.write_bytes(base)
    eb.write_bytes(base[:16])
    rebuild()
    assert eb.read_bytes() == base and rd.read_bytes() == base
    stamp = eb.stat().st_mtime_ns
    # A working preview is left alone. Only Setup & Repair replaces it.
    rd.write_bytes(preview)
    rebuild()
    assert rd.read_bytes() == preview
    # A damaged native pack is rebuilt.
    rd.write_bytes(native[:-1])
    rebuild()
    assert rd.read_bytes() == native and eb.stat().st_mtime_ns == stamp
finally:
    if eb.read_bytes() != base:
        eb.write_bytes(base)
    if rd.read_bytes() != preview:
        rd.write_bytes(preview)
print("Upgrade, kept preview, foreign pack protection and Redux-only repair passed")
