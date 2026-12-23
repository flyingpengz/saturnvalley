"""Run mods on a versioned Redux pack in the isolated Windows build.

Needs REDUX_PACK and the playtest saves. The mods go in the scratch Redux profile and are removed again.
Covers a replaced menu text and PSI name, a conflict, the saved order, a disabled
mod, a wrong size, an unknown path, --no-mods and
a replaced name in the PSI menu.
"""

import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from check_redux_dialogue import LOAD, SCENE_SAVES, playtest_saves  # noqa: E402

from ebtools.redux_preview import pack_assets  # noqa: E402

EXE = Path(os.environ.get("REDUX_EXE", ROOT / "port/unix/build/isolated/earthbound.exe"))
PACK = os.environ["REDUX_PACK"]
START = "US/data/file_select_text_start_new_game.bin"


def eb(text):
    return bytes(ord(c) + 0x30 for c in text)


def main():
    info = subprocess.check_output([EXE, "--game", "redux", "--profile-info"], text=True)  # noqa: S603
    paths = dict(line.split("=", 1) for line in info.splitlines())
    mods, save = Path(paths["mods"]), Path(paths["save"])
    if not mods.resolve().parent.parent.name.startswith("SaturnValleyQA") or mods.exists():
        raise RuntimeError("Requires the SV_ISOLATED_TEST build and no existing test mods")
    assets = pack_assets(bytearray(Path(PACK).read_bytes()))
    names = bytes(assets["data/psi_name_table.bin"])
    assert names.count(eb("Lifeup")) == 1
    folder = Path(tempfile.mkdtemp(dir=EXE.parent, prefix="mods-"))
    original = save.read_bytes() if save.exists() else None

    def add(mod, path, data):
        file = mods / mod / path
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_bytes(data)

    def play(name, *extra, steps=("until in:SELECTION_MENU 2000 START|-", "wait 15", "text", "quit")):
        script = folder / f"{name}.play"
        script.write_text("\n".join(steps) + "\n", encoding="ascii")
        proc = subprocess.run(  # noqa: S603
            [EXE, "--game", "redux", "--headless", "--pack", PACK, *extra, "--input", script],
            cwd=folder,
            capture_output=True,
            text=True,
            timeout=60,
        )
        trace = proc.stdout + proc.stderr
        script.with_suffix(".log").write_text(trace, encoding="utf-8")
        assert not proc.returncode and "ERR " not in trace and "TIMEOUT" not in trace, trace[-2000:]
        return trace

    try:
        save.write_bytes(bytes(32768))
        add("Alpha", START, eb("Alpha") + b"\0")
        add("Alpha", "data/psi_name_table.bin", names.replace(eb("Lifeup"), eb("Patchy")))
        add("Beta", START, eb("Beta") + b"\0")
        add("Broken", "US/fonts/main.gfx", bytes(16))
        add("Broken", "data/not_an_asset.bin", b"x")
        trace = play("order")
        assert "Mod Alpha: 2 asset file(s) overridden, 0 skipped" in trace, trace
        assert "Mod conflict: Beta overrides Alpha: " + START in trace, trace
        assert "Mod Broken: 0 asset file(s) overridden, 2 skipped" in trace, trace
        assert "wrong size for fixed layout" in trace and "is not an asset path" in trace, trace
        assert "Beta" in trace.split("override")[-1], trace
        (mods / "saturnvalley.order").write_text("+Beta\n+Alpha\n-Broken\n", encoding="ascii")
        trace = play("saved-order")
        assert "Mod conflict: Alpha overrides Beta" in trace and "Broken" not in trace, trace
        assert "[1Alpha]" in trace, trace
        trace = play("no-mods", "--no-mods")
        assert "Mod " not in trace and "Alpha" not in trace, trace
        # In play: Ness's PSI list shows the replaced name.
        source = playtest_saves() / SCENE_SAVES["teleport"] / "earthbound.srm"
        save.write_bytes(source.read_bytes())
        steps = [
            *LOAD,
            "until idle 600",
            "press X",
            "wait 50",
            "press DOWN",
            "wait 15",
            "press A",
            "wait 50",
            "text",
            "quit",
        ]
        trace = play("psi-name", steps=steps)
        assert "Patchy" in trace and "Lifeup" not in trace, trace[-3000:]
    finally:
        shutil.rmtree(mods, ignore_errors=True)
        if original is not None:
            save.write_bytes(original)
        else:
            save.unlink(missing_ok=True)
    print("Redux mods passed")


if __name__ == "__main__":
    main()
