"""Drive F1 > Saves > Export save and Import save on Linux.

    python tests/check_save_transfer.py [SHOT_DIR]

Runs without a window, like check_backups_menu.py, and needs the same isolated
build, REDUX_PACK and SV_PLAYTEST_SAVES. A stand-in zenity answers for the file
window. The cases without one use the Downloads folder. In both games it exports
the save, then imports an older one, a file that is no save, or nothing.
"""

import os
import re
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_backups_menu import OLD, SAVES_TAB
from check_cheats import SAVE
from check_cheats_menu import key, shot, tab
from check_redux_dialogue import EXE, LOAD, PACK, playtest_saves

SAVE_AS = [
    "wait 5",
    *key("F1"),
    "wait 10",
    *tab(SAVES_TAB),
    *key("Down", 6),
    *key("Return"),
    "wait 20",
    *shot("export"),
]
IMPORT = [*key("Down"), *key("Return"), "wait 20", *shot("import")]
YES = [*key("Right"), *key("Return"), "wait 60", "state still-here"]
ZENITY = """#!/bin/sh
echo "$@" >> "$TRANSFER/asked"
case "$*" in
*--directory*) echo "$TRANSFER/out" ;;
*) [ -f "$TRANSFER/in.srm" ] && echo "$TRANSFER/in.srm" || exit 1 ;;
esac
"""


def run(folder, game, case):
    work = folder / f"{game}-{case}"
    work.mkdir()
    home, tools = work / "home", work / "tools"
    (home / "Downloads").mkdir(parents=True)
    tools.mkdir()
    (work / "out").mkdir()
    dialog = case != "downloads"
    if dialog:
        (tools / "zenity").write_text(ZENITY)
        (tools / "zenity").chmod(0o755)
    env = {**os.environ, "SDL_VIDEODRIVER": "dummy", "SDL_AUDIODRIVER": "dummy", "HOME": str(home)}
    env.update(XDG_DATA_HOME=str(work / "data"), TRANSFER=str(work), PATH=str(tools))
    env["SATURNVALLEY_UPDATE_REPLY"] = str(folder / "reply.json")
    info = subprocess.check_output([EXE, "--game", game, "--profile-info"], text=True, env=env)  # noqa: S603
    save = work / dict(line.split("=", 1) for line in info.splitlines())["save"]
    current, old = ((playtest_saves() / name / "earthbound.srm").read_bytes() for name in (SAVE, OLD))
    name = f"SaturnValley-{'Redux' if game == 'redux' else 'EarthBound'}"
    incoming = work / "in.srm" if dialog else home / "Downloads" / f"{name}-2099-01-01.srm"
    if case != "cancelled":
        incoming.write_bytes(b"not a save" * 100 if case == "no-save" else old)
        os.utime(incoming, (4e9, 4e9))
    script = work / "test.play"
    steps = ["setting ui.menu_hint_shown 1", *LOAD, *SAVE_AS, *IMPORT]
    imports = case in ("dialog", "downloads")
    script.write_text("\n".join([*steps, *(YES if imports else ["state kept"]), "quit", ""]), encoding="ascii")
    pack = PACK if game == "redux" else os.environ.get("EB_PACK")
    save.write_bytes(current)
    with (work / "test.log").open("w+") as log:
        proc = subprocess.Popen(  # noqa: S603
            [EXE, "--game", game, "--no-mods", *(["--pack", pack] if pack else []), "--input", script],
            cwd=work, env=env, stdout=log, stderr=subprocess.STDOUT,
        )  # fmt: skip
        time.sleep(2)  # an import restarts the game: give that run its own script
        after = work / "after.play"
        after.write_text("\n".join([*LOAD, "quit", ""]), encoding="ascii")
        after.replace(script)
        assert proc.wait(timeout=90) == 0
        log.seek(0)
        trace = log.read()
    assert not re.search(r"ERR |TIMEOUT|WARNING|FATAL|still-here", trace), (game, case, trace[-3000:])
    exported = sorted((work / "out" if dialog else home / "Downloads").glob(f"{name}-20[!9]*.srm"))
    assert [p.read_bytes() for p in exported] == [current], exported
    backups = [p.read_bytes() for p in (save.parent / "backups").glob("*.srm")]
    levels = re.findall(r"Level:(\d+)", trace)
    if imports:
        assert len(levels) == 2 and int(levels[1]) < int(levels[0]) and current in backups, levels
    else:
        assert len(levels) == 1 and save.read_bytes() == current, levels
    print("ok  ", game, case, "level", " -> ".join(levels))


def main():
    folder = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path(tempfile.mkdtemp(prefix="save-transfer-"))
    folder.mkdir(parents=True, exist_ok=True)
    print("logs in", folder)
    (folder / "reply.json").write_text("{}")
    cases = ("dialog", "downloads", "no-save", "cancelled")

    with ThreadPoolExecutor(4) as pool:
        jobs = [
            pool.submit(run, folder, g, case) for g in ("earthbound", *(["redux"] if PACK else [])) for case in cases
        ]
        for job in jobs:
            job.result()
    print("save transfer check passed")


if __name__ == "__main__":
    main()
