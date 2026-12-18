"""Check UTF-8 Windows paths using a private copy of an EarthBound pack.

From the repo root, run python tests/check_windows_paths.py EXE PACK.
"""

import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


def check(exe, pack, folder):
    folder.mkdir()
    assets = folder / "assets.svpack"
    save = folder / "test.srm"
    script = folder / "load.play"
    shutil.copyfile(pack, assets)
    script.write_text("wait 60\nstate running\nend\n", encoding="ascii")
    for _ in range(2):
        result = subprocess.run(  # noqa: S603
            [
                exe,
                "--game",
                "earthbound",
                "--headless",
                "--no-mods",
                "--pack",
                assets,
                "--save",
                save,
                "--input",
                script,
            ],
            cwd=folder,
            capture_output=True,
            timeout=30,
        )
        assert result.returncode == 0 and b"STATE running" in result.stdout, (folder, result.stderr)
        assert save.stat().st_size == 8192, folder


if __name__ == "__main__":
    binary, source = (Path(arg).resolve(strict=True) for arg in sys.argv[1:])
    with tempfile.TemporaryDirectory() as tmp:
        for name in ("plain", "Jos\u00e9", "\u6771\u4eac"):
            check(binary, source, Path(tmp) / name)
    print("Pack, input and save path checks passed")
