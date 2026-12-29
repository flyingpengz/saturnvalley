"""Redux's equipment windows never show a half-drawn frame. Needs no ROM."""

import os
import shutil
import subprocess
from pathlib import Path

import pytest

C_DIR = Path(__file__).parent / "c"
TAMP = C_DIR.parent.parent / "src" / "vendor" / "tamp" / "tamp"


@pytest.mark.skipif(
    shutil.which("cmake") is None or not TAMP.exists(), reason="needs cmake and the src/vendor/tamp submodule"
)
def test_equip_preview(tmp_path):
    jobs = str(os.cpu_count() or 4)
    for command in (
        ["cmake", "-S", str(C_DIR), "-B", str(tmp_path), "-DCMAKE_BUILD_TYPE=Release", "-DEB_RUNTIME_ASSETS=ON"],
        ["cmake", "--build", str(tmp_path), "--target", "redux_equip_preview_test", "-j", jobs],
        [str(tmp_path / "redux_equip_preview_test")],
    ):
        r = subprocess.run(command, capture_output=True, text=True)  # noqa: S603
        assert r.returncode == 0, r.stdout[-4000:] + r.stderr[-4000:]
