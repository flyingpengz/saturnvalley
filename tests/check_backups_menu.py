"""Drive F1 > States > Save backups and the new-version notices.

    python tests/check_backups_menu.py [SHOT_DIR]

Runs without a window or the network, like check_cheats_menu.py, and needs the
same isolated build, REDUX_PACK and SV_PLAYTEST_SAVES. In both games it saves,
then goes back to an older backup by keyboard, by controller, and by
keyboard after opening the list with the mouse. With SHOT_DIR
it keeps the pictures.
"""

import os
import re
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_cheats import SAVE
from check_cheats_menu import click, key, shot, tap
from check_redux_dialogue import EXE, LOAD, PACK, playtest_saves

STATES_TAB = 6
OLD = "earthbsave11-Winters"
OPEN = {
    "keyboard": [*key("F1"), "wait 10", *key("Right", STATES_TAB), *key("Down", 5), *shot("states"), *key("Return")],
    "pad": [
        "vpad add xbox",
        "wait 5",
        *tap("guide"),
        "wait 10",
        *tap("rightshoulder", STATES_TAB),
        *tap("dpdown", 5),
        *shot("states"),
        *tap("a"),
    ],
    "mouse": [*key("F1"), "wait 10", *click(901, 69), *click(612, 328)],
}
# Out of the list and in again, then the second backup. The pop-up starts on Cancel.
PICK = {
    "keyboard": [*key("Escape"), *key("Return"), *key("Down"), *shot("list"), *key("Return"), "wait 5"]
    + [*shot("ask"), *key("Right"), *key("Return")],
    "pad": [*tap("b"), *tap("a"), *tap("dpdown"), *shot("list"), *tap("a"), "wait 5"]
    + [*shot("ask"), *tap("dpright"), *tap("a")],
    # The first Enter after the click has to count
    "mouse": [*key("Return"), "wait 5", *key("Escape"), *key("Down"), *shot("list"), *key("Return"), "wait 5"]
    + [*shot("ask"), *key("Right"), *key("Return")],
}
SIZES = {"keyboard": ("3", "3"), "pad": ("1", "1"), "mouse": ("3", "3")}  # aspect, window size


def save_path(game, work):
    info = subprocess.check_output([EXE, "--game", game, "--profile-info"], text=True)  # noqa: S603
    path = work / dict(line.split("=", 1) for line in info.splitlines())["save"]
    if game == "redux" and not path.parent.parent.name.startswith("SaturnValleyQA"):
        raise RuntimeError("Requires the SV_ISOLATED_TEST build")
    return path


def run(folder, game, device):
    work = folder / f"{game}-{device}"
    work.mkdir()
    save = save_path(game, work)
    backups = save.parent / "backups"
    if save.exists() or backups.exists():
        raise RuntimeError(f"Move the scratch profile's own save away first: {save}")
    current, old = ((playtest_saves() / name / "earthbound.srm").read_bytes() for name in (SAVE, OLD))
    script = work / "test.play"
    aspect, scale = SIZES[device]
    steps = [
        "setting ui.menu_hint_shown 1",
        f"setting video.aspect {aspect}",
        f"setting video.window_scale {scale}",
        *LOAD,
        *OPEN[device],
        *PICK[device],
        "wait 60",
        "state still-here",
    ]
    script.write_text("\n".join([*steps, "quit", ""]), encoding="ascii")
    env = {**os.environ, "SDL_VIDEODRIVER": "dummy", "SDL_AUDIODRIVER": "dummy"}
    env["SATURNVALLEY_UPDATE_REPLY"] = str(folder / "reply.json")
    env["SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS"] = "1"
    pack = PACK if game == "redux" else os.environ.get("EB_PACK")
    try:
        backups.mkdir()
        save.write_bytes(current)
        for day, data in ((11, current[:-1] + b"\x01"), (12, old), (13, current[:-1] + b"\x02")):
            (backups / f"{save.stem}-2026-12-{day}-184201.srm").write_bytes(data)
        log = (work / "test.log").open("w+")
        proc = subprocess.Popen(  # noqa: S603
            [EXE, "--game", game, "--no-mods", *(["--pack", pack] if pack else []), "--input", script],
            cwd=work, env=env, stdout=log, stderr=subprocess.STDOUT,
        )  # fmt: skip
        # Going back restarts the game with the same arguments: give that run its own script
        time.sleep(2)
        after = work / "after.play"
        after.write_text("\n".join([*LOAD, "quit", ""]), encoding="ascii")
        after.replace(script)
        assert proc.wait(timeout=90) == 0
        log.seek(0)
        trace = log.read()
        log.close()
        assert not re.search(r"ERR |TIMEOUT|WARNING|FATAL|still-here", trace), (game, device, trace[-3000:])
        levels = re.findall(r"Level:(\d+)", trace)  # on the file select screen
        names = sorted(p.name for p in backups.iterdir())
        assert len(names) == 4, names
        assert any(p.read_bytes() == current for p in backups.iterdir()), "the current save was not kept"
        assert len(levels) == 2 and int(levels[1]) < int(levels[0]), levels
        print("ok  ", game, device, "level", " -> ".join(levels))
    finally:
        save.unlink(missing_ok=True)
        for path in backups.iterdir():
            path.unlink()
        backups.rmdir()


def main():
    folder = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path(tempfile.mkdtemp(prefix="backups-menu-"))
    folder.mkdir(parents=True, exist_ok=True)
    print("logs in", folder)
    (folder / "reply.json").write_text('{"tag_name": "v99.0.0"}')

    def redux():
        for device in OPEN:  # one after the other: they share the scratch profile
            run(folder, "redux", device)

    with ThreadPoolExecutor(3) as pool:
        jobs = [pool.submit(run, folder, "earthbound", device) for device in OPEN]
        jobs += [pool.submit(redux)] if PACK else []
        for job in jobs:
            job.result()
    print("backups menu check passed")


if __name__ == "__main__":
    main()
