"""From repo root with a built runtime executable, gcc and SDL2 on PATH."""

import hashlib
import os
import shlex
import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
build = root / "port/unix/build"
exe = build / ("earthbound.exe" if os.name == "nt" else "earthbound")
scratch = Path(tempfile.mkdtemp(prefix="profile-check-", dir=build))
for folder in ("eb", "redux"):
    (scratch / folder).mkdir()


def run(*args, status=0):
    result = subprocess.run([exe, *args], cwd=scratch, capture_output=True, text=True, timeout=15)  # noqa: S603
    assert result.returncode == status, (args, result.stderr)
    return result


def paths(name):
    result = run("--game", name, "--profile-info")
    return dict(line.split("=", 1) for line in result.stdout.splitlines())


eb, redux = paths("earthbound"), paths("redux")
assert eb.keys() == redux.keys() and len(eb) == 6
assert set(eb.values()).isdisjoint(redux.values())
assert all(Path(p).parent.name == "MaternalBoundRedux" for p in redux.values())
assert "unavailable" in run("--headless", "--game", "redux", "--save", "earthbound.srm", status=1).stderr

# Valid v1 magic with a foreign donor or tag must fail before setup,
# including when --rom would otherwise allow a rebuild.
for offset in [24, 44]:
    header = bytearray(b"SVPACK\x00\x00" + bytes(40))
    header[8] = 1
    header[24:44] = bytes.fromhex("d67a8ef36ef616bc39306aa1b486e1bd3047815a")
    header[offset] ^= 1
    pack = scratch / "foreign.svpack"
    pack.write_bytes(header)
    result = run("--headless", "--pack", pack, "--frames", "1", status=1)
    assert "does not belong" in result.stderr and pack.read_bytes() == header

# Exercise native preview checks without writing into the user's profile.
preview = Path(redux["pack"])
if preview.is_file():
    data = preview.read_bytes()
    assert hashlib.sha256(data).hexdigest() == "58ba6acfc3e81c27209879d2f9c2b71bbc50285b1a0a7c4db898d0f8d1ee3da6"
    assert "does not belong" in run("--headless", "--pack", preview, "--frames", "1", status=1).stderr
    bad = scratch / "damaged.svpack"
    bad.write_bytes(data[:-1] + bytes([data[-1] ^ 1]))

platform = root / "port/unix/platform"
cc = os.environ.get("CC", "gcc")
flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "--libs", "sdl2"], text=True))  # noqa: S607
test = scratch / ("profiles.exe" if os.name == "nt" else "profiles")
sources = [platform / f"sdl2_{part}.c" for part in ("backups", "profile", "save", "savestate", "settings")]
sources.extend([root / "src/data/asset_pack.c", root / "src/game/variant.c"])
subprocess.run(  # noqa: S603
    [
        cc,
        "-std=gnu11",
        "-DEB_RUNTIME_ASSETS",
        "-Isrc",
        "-Isrc/include",
        "-Isrc/data/runtime",
        f"-I{platform}",
        "tests/game_profiles.c",
        *sources,
        "-o",
        test,
        *flags,
    ],
    cwd=root,
    check=True,
)
subprocess.run([test, preview, bad] if preview.is_file() else [test], cwd=scratch, check=True)  # noqa: S603
print("Profile defaults, pack rejection and Redux launch guard passed")
