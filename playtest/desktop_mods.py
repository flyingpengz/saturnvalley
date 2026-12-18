"""Exercise runtime mod loading with synthetic overrides in a private directory."""

import subprocess
import sys
import tempfile
from pathlib import Path


def check(exe, root):
    mods = root / "mods"
    smoke = Path(__file__).resolve().parent / "scripts/smoke.play"

    def run(*args):
        result = subprocess.run(  # noqa: S603
            [exe, "--headless", "--input", smoke, "--save", root / "test.srm", "--mods", mods, *args],
            cwd=root,
            check=True,
            timeout=30,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
        )
        out = result.stdout.decode(errors="replace")
        assert "STATE end frame=774" in out and "ERR " not in out, out
        return out

    for folder, label in [("a-first", "Alpha"), ("Z-last", "Zulu")]:
        directory = mods / folder / "us/data"
        directory.mkdir(parents=True)
        (directory / "file_select_text_start_new_game.bin").write_bytes(bytes(ord(c) + 48 for c in label) + bytes(1))
    first = mods / "a-first"
    (first / "mod.ini").write_text("name=Sample\nversion=1\n")
    (first / "unknown.txt").write_text("unknown")
    (first / "us/fonts").mkdir()
    (first / "us/fonts/main.gfx").write_bytes(b"short")
    (first / "E1CFAF.gfx.lzhal").write_bytes(b"short")
    out = run()
    for expected in (
        "Z-last overrides a-first",
        "Zulu",
        "wrong size for fixed layout",
        "incomplete LZHAL stream",
        "unknown.txt is not an asset path",
    ):
        assert expected in out, out
    assert "mod.ini is not" not in out
    order = mods / "saturnvalley.order"
    order.write_text("+Z-last\n+a-first\n")
    assert "Alpha" in run()
    order.write_text("-Z-last\n+a-first\n")
    out = run()
    assert "Alpha" in out and "Mod conflict" not in out
    out = run("--no-mods")
    assert "Start New Game" in out and "Mod a-first" not in out
    print("Mods OK")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder:
        check(Path(sys.argv[1]).resolve(), Path(folder))
