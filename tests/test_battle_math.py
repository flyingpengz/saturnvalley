"""Battle math in the C port vs the original ROM.

``tests/c/battle_cases.txt`` holds cases recorded from the original game. The test
builds the host-only ``battle_math_test`` (libgame + a no-op platform) and replays
them. Set EB_TEST_PACK to a runtime US pack, or extract the assets libgame embeds.
"""

import os
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).parent.parent
C_DIR = ROOT / "tests" / "c"
RUNTIME_PACK = os.environ.get("EB_TEST_PACK")
BUILD_DIR = C_DIR / "build" / "runtime" if RUNTIME_PACK else C_DIR / "build"
CASES = C_DIR / "battle_cases.txt"
MANIFEST = ROOT / "asm" / "bin" / "assets.manifest"

needs_assets = pytest.mark.skipif(
    shutil.which("cmake") is None or (not RUNTIME_PACK and (not MANIFEST.exists() or shutil.which("ebtools") is None)),
    reason="needs cmake and either EB_TEST_PACK or extracted assets and ebtools",
)


def _build() -> Path:
    if not (BUILD_DIR / "CMakeCache.txt").exists():
        subprocess.run(  # noqa: S603
            [  # noqa: S607
                "cmake",
                "-S",
                str(C_DIR),
                "-B",
                str(BUILD_DIR),
                "-DCMAKE_BUILD_TYPE=Release",
                f"-DEB_RUNTIME_ASSETS={'ON' if RUNTIME_PACK else 'OFF'}",
            ],  # noqa: S607
            check=True,
            capture_output=True,
        )
    jobs = str(os.cpu_count() or 4)
    r = subprocess.run(  # noqa: S603
        ["cmake", "--build", str(BUILD_DIR), "--target", "battle_math_test", "-j", jobs],  # noqa: S607
        capture_output=True,
        text=True,
    )
    assert r.returncode == 0, r.stdout[-4000:] + r.stderr[-4000:]
    exe = BUILD_DIR / "battle_math_test"
    return exe if exe.exists() else exe.with_suffix(".exe")


@needs_assets
def test_port_matches_rom_cases():
    exe = _build()
    r = subprocess.run([str(exe), str(CASES)], capture_output=True, text=True, timeout=120)  # noqa: S603
    assert r.returncode == 0, r.stdout[-6000:]
    assert "cases match the ROM" in r.stdout
