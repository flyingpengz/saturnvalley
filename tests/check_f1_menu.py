"""Walk the F1 pages in both games: Mods, Change buttons and Reset all settings.

    python tests/check_f1_menu.py [SHOT_DIR]

Linux only, because every run gets its own XDG_DATA_HOME. Runs without a window and
needs the isolated build, EB_PACK, REDUX_PACK and SV_PLAYTEST_SAVES. With SHOT_DIR it
keeps the pictures.
"""

import os
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_cheats import SAVE
from check_cheats_menu import key, pad_tab, shot, tab, tap
from check_redux_dialogue import EXE, LOAD, PACK, playtest_saves

CONTROLS, MODS, MORE = 2, 5, 7
# aspect, window size, viewport. The last shows the tabs or a page, not both
SIZES = ((3, 1, "400x224"), (3, 3, "400x224"), (0, 1, "256x224"))
START = ["setting ui.menu_hint_shown 1", "setting video.aspect {aspect}", "setting video.window_scale {scale}", *LOAD]
PAD = ["vpad add xbox", "wait 5", *tap("guide"), "wait 10"]
CASES = {
    # Scaling goes one step for each push of the stick, however long it is held or shakes
    "stick": [*PAD, *tap("dpright"), *tap("dpdown", 2), "vpad leftx 30000", "wait 90", "vpad leftx 9000", "wait 5"]
    + ["vpad leftx 30000", "vpad lefty 32000", "wait 5", "vpad lefty 0", "vpad leftx 0", "wait 5"]
    + [*shot("stick"), *tap("b", 3)],
    # What was pressed while playing stays out of the menu
    "played": [*(key("Right") + key("Return") + key("Down") + key("Return")) * 2]
    + [*key("F1"), "wait 60", *shot("played"), *key("Escape", 3)],
    # Turn the second mod off, then move it first
    "mods-keyboard": [*key("F1"), "wait 10", *tab(MODS), *key("Down"), *key("Right"), *shot("mods")]
    + [*key("Down"), *key("Return"), *shot("moved"), *key("Escape", 2)],
    "mods-pad": [*PAD, *pad_tab(MODS), *tap("dpdown"), *tap("dpright"), *shot("mods")]
    + [*tap("dpdown"), *tap("a"), *shot("moved"), *tap("b", 2)],
    # A gets the key P. Escape leaves the list, then the page, then the menu
    "buttons": [*key("F1"), "wait 10", *tab(CONTROLS), *key("Return"), "wait 5"]
    + [*key("Down", 4), *key("Return"), *key("P"), *shot("buttons"), *key("Escape"), *shot("back"), *key("Escape", 2)],
    # Cancel keeps a cheat on, Reset turns it off and leaves the buttons alone
    "cancel": ["setting cheats.infinite_hp 1", *key("F1"), "wait 10", *tab(MORE), *key("Down", 3)]
    + [*shot("more"), *key("Return"), "wait 5", *shot("ask"), *key("Return"), "wait 5", *key("Escape", 2)],
    "reset": ["setting cheats.infinite_hp 1", *key("F1"), "wait 10", *tab(MORE), *key("Down", 3)]
    + [*key("Return"), "wait 5", *key("Right"), *key("Return"), "wait 5", *key("Escape", 2)],
}


def run(folder, game, name, size):
    aspect, scale, viewport = size
    work = folder / f"{game}-{name}-{viewport}-{scale}x"
    work.mkdir()
    env = {**os.environ, "XDG_DATA_HOME": str(work), "SDL_VIDEODRIVER": "dummy", "SDL_AUDIODRIVER": "dummy"}
    info = subprocess.check_output([EXE, "--game", game, "--profile-info"], env=env, text=True)  # noqa: S603
    paths = dict(line.split("=", 1) for line in info.splitlines())
    source = playtest_saves() / SAVE / "earthbound.srm"
    data = (work / paths["pack"]).parent
    data.mkdir(parents=True, exist_ok=True)
    shutil.copy(source, work / "earthbound.srm")
    shutil.copy(source, work / paths["save"])
    for mod in ("first", "second"):
        (data / "mods" / mod).mkdir(parents=True)
    script = work / "test.play"
    steps = [s.format(aspect=aspect, scale=scale) for s in START] + CASES[name] + ["wait 10", "state end", "quit", ""]
    script.write_text("\n".join(steps), encoding="ascii")
    pack = PACK if game == "redux" else os.environ["EB_PACK"]
    proc = subprocess.run(  # noqa: S603
        [EXE, "--game", game, "--pack", pack, "--viewport", viewport, "--input", script],
        cwd=work, env=env, capture_output=True, text=True, timeout=120,
    )  # fmt: skip
    trace = proc.stdout + proc.stderr
    (work / "test.log").write_text(trace, encoding="utf-8")
    assert not proc.returncode and "STATE end" in trace and "ERR " not in trace, (game, name, trace[-3000:])
    files = {p.name: p.read_text(encoding="utf-8") for p in data.rglob("*") if p.suffix in (".ini", ".order")}
    return files


def main():
    folder = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path(tempfile.mkdtemp(prefix="f1-menu-"))
    folder.mkdir(parents=True, exist_ok=True)
    print("logs in", folder)
    with ThreadPoolExecutor(4) as pool:
        jobs = {
            (g, n, s): pool.submit(run, folder, g, n, s) for g in ("earthbound", "redux") for n in CASES for s in SIZES
        }
        results = {job: result.result() for job, result in jobs.items()}
    for (game, name, size), files in results.items():
        ini = files["settings.ini"]
        if name.startswith("mods"):
            order = files["saturnvalley.order"].split()
            assert order == ["-second", "+first"], order
        elif name == "stick":
            assert "scaling=0\n" in ini, ini
        elif name == "played":
            assert "mute_in_background=0\n" in ini, ini
        elif name == "buttons":
            assert "a=P" in ini, ini
        else:
            assert f"infinite_hp={int(name == 'cancel')}" in ini, ini
        print("ok  ", game, name, f"{size[2]} at {size[1]}x")
    print("F1 menu check passed")


if __name__ == "__main__":
    main()
