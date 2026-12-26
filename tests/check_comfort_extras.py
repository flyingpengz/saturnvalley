"""Finish text, Pause when away, Fast-forward music, Endless running and the crash log, in both games.

    python tests/check_comfort_extras.py [SHOT_DIR]

Runs without a window, like check_cheats_menu.py, and needs the same isolated
build, REDUX_PACK and SV_PLAYTEST_SAVES. With SHOT_DIR it keeps the logs and pictures.
"""

import array
import os
import re
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_cheats import SAVE, scratch_save
from check_cheats_menu import key, shot
from check_redux_dialogue import EXE, LOAD, PACK, playtest_saves

NAMES = ("gameplay.finish_text", "gameplay.pause_when_away", "gameplay.endless_run", "audio.fast_forward_music")
# The runs share one settings.ini, so each sets what it needs.
ROOM = ["setting ui.menu_hint_shown 1", "setting video.aspect 3", "setting video.window_scale 3"]
ROOM += [f"setting {name} 0" for name in NAMES]
ROOM += ["flag 11 1", "teleport 2024 1488 4", "wait 60", "until idle 600"]
# Texts with several pages: Mom after the ending, and the newspaper
SAY = {"earthbound": "say 10301D", "redux": "say C8474D"}
PAGE = ["until in:TEXT_PROMPT 900", "text"]
LAPS = ["60 LEFT+Y", "60 RIGHT+Y"] * 10


def talk(press, setting):
    return [
        *ROOM,
        f"setting gameplay.finish_text {setting}",
        "SAY",
        "wait 40",
        "press A" if press else "wait 6",
        *PAGE,
        "wait 40",
        "state still",
        "press A",
        "note next",
        *PAGE,
        "state end",
    ]


def fast_forward(setting):
    return [
        *ROOM,
        f"setting audio.fast_forward_music {setting}",
        "wait 60",
        "aux TAB",
        "wait 1",
        *["60 LEFT", "60 RIGHT"] * 8,
        "SAY",  # a letter's click every frame
        "wait 200",
        "state end",
    ]


def away(setting):
    return [
        *ROOM,
        f"setting gameplay.pause_when_away {setting}",
        "wait 5",
        "focus off",
        "wait 5",
        "state left",
        "wait 60",
        *shot("away"),
        "state still",
        "focus on",
        "wait 30",
        "state back",
        "20 LEFT",
        "state end",
    ]


def pause(button):
    """Start pauses and resumes, also where it is a trigger. The trigger counts as let go at rest."""
    down, up = (32767, -32768) if button.endswith("trigger") else (1, 0)
    press = [f"vpad {button} {down}", "wait 5", f"vpad {button} {up}", "wait 5"]
    return [
        *ROOM,
        "setting gameplay.start_pause 1",
        f"bindpad start {button}",
        "vpad add xbox",
        "wait 5",
        *press,
        "state left",
        "wait 60",
        "state still",
        *press,
        "wait 30",
        "state back",
        "bindpad start start",
        "vpad remove",
        "state end",
    ]


CASES = {
    "text-plain": talk(False, 0),
    "text-off": talk(True, 0),
    "text-idle": talk(False, 1),
    "text-on": talk(True, 1),
    "away-off": away(0),
    "away-on": away(1),
    "pause-button": pause("start"),
    "pause-trigger": pause("lefttrigger"),
    "fast-off": fast_forward(0),
    "fast-on": fast_forward(1),
    "run-off": [*ROOM, *LAPS, "stamina", "state end"],
    "run-on": [*ROOM, "setting gameplay.endless_run 1", *LAPS, "stamina", "state end"],
    # Turning it on while the party is out of breath
    "run-late": [*ROOM, *LAPS, "setting gameplay.endless_run 1", "60 LEFT+Y", "stamina", "state end"],
    "pages": [
        *ROOM,
        *key("F1"),
        "wait 10",
        *key("Down"),
        *shot("audio"),
        *key("Down", 2),
        *shot("enhancements"),
        *key("Right"),
        *key("Down", 4),
        *shot("last-row"),
        *key("Escape", 2),
        "wait 5",
        "state end",
    ],
}
WINDOWED = ("away", "pause", "fast", "pages")
CRASHES = {
    "segv": r"SIGSEGV|bad memory access",
    "abort": "the game stopped itself",
    "loop": "SIGSEGV|stack overflow",
}


def run(folder, game, name, steps):
    work = folder / f"{game}-{name}"
    work.mkdir()
    (work / "earthbound.srm").write_bytes((playtest_saves() / SAVE / "earthbound.srm").read_bytes())
    script = work / "test.play"
    steps = [SAY[game] if step == "SAY" else step for step in steps]
    script.write_text("\n".join([*LOAD, *steps, "quit", ""]), encoding="ascii")
    pack = PACK if game == "redux" else os.environ.get("EB_PACK")
    windowed = name.split("-")[0] in WINDOWED
    env = {
        **os.environ,
        "SDL_VIDEODRIVER": "dummy",
        "SDL_AUDIODRIVER": "disk" if name.startswith("fast") else "dummy",
        "SDL_DISKAUDIOFILE": str(work / "sound.raw"),
    }
    args = [EXE, "--game", game, "--no-mods", *(["--pack", pack] if pack else []), "--input", script]
    proc = subprocess.run(  # noqa: S603
        args + ([] if windowed else ["--headless"]),
        cwd=work,
        env=env,
        capture_output=True,
        text=True,
        timeout=120,
    )
    trace = proc.stdout + proc.stderr
    (work / "test.log").write_text(trace, encoding="utf-8")
    if not name.startswith("crash"):
        assert not proc.returncode and not re.search(r"ERR |TIMEOUT|WARNING|FATAL|SPC700", trace), (
            game,
            name,
            trace[-3000:],
        )
    return trace


def frame(trace, label):
    return int(re.search(rf"^STATE {label} frame=(\d+)", trace, re.M)[1])


def pages(trace):
    return [line for line in trace.splitlines() if line.startswith("WIN ")]


def silence(folder, game, name):
    """Share of the last 200 thirtieths of a second (all in fast-forward) with no sound."""
    sound = array.array("h", (folder / f"{game}-{name}" / "sound.raw").read_bytes())[-200 * 2136 :]
    blocks = [sound[i : i + 2136] for i in range(0, len(sound), 2136)]
    return sum(max(block) == min(block) for block in blocks) / len(blocks)


def check_crashes(folder, check):
    info = subprocess.check_output([EXE, "--game", "earthbound", "--profile-info"], text=True)  # noqa: S603
    log = Path(dict(line.split("=", 1) for line in info.splitlines())["settings"]).with_name("crash-log.txt")
    before = log.read_bytes() if log.exists() else None
    try:
        for how, reason in CRASHES.items():
            log.unlink(missing_ok=True)
            run(folder, "earthbound", f"crash-{how}", ["setting gameplay.faster_text 1", f"crash {how}"])
            text = log.read_text(encoding="utf-8") if log.exists() else ""
            good = (
                text.count("====") == 2
                and re.search(f"Reason: .*({reason})", text)
                and len(re.findall(r"^  earthbound\S*\+0x", text, re.M)) > 4
                and "Doing: OVERWORLD" in text
                and "gameplay.faster_text=1" in text
                and str(Path.home()) not in text
            )
            check("both", f"crash log: {how}", good, text)
        # A long log starts over
        log.write_text("x" * 70000)
        run(folder, "earthbound", "crash-long", ["crash abort"])
        check("both", "crash log starts over", log.stat().st_size < 10000, log.stat().st_size)
    finally:
        if before is None:
            log.unlink(missing_ok=True)
        else:
            log.write_bytes(before)


def main():
    folder = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path(tempfile.mkdtemp(prefix="comfort-"))
    folder.mkdir(parents=True, exist_ok=True)
    print("logs in", folder)
    failed = []

    def check(game, name, good, detail=""):
        print("ok  " if good else "FAIL", game, name, "" if good else detail)
        if not good:
            failed.append(name)

    with scratch_save(), ThreadPoolExecutor(6) as pool:
        jobs = {}
        for game in SAY:
            for name, steps in CASES.items():
                if game == "redux" or not name.startswith("run"):
                    jobs[game, name] = pool.submit(run, folder, game, name, steps)
                    time.sleep(0.05)
        traces = {job: result.result() for job, result in jobs.items()}

    for game in SAY:
        plain, off, idle, on = (traces[game, f"text-{n}"] for n in ("plain", "off", "idle", "on"))
        check(game, "a press does nothing without Finish text", frame(off, "still") == frame(plain, "still"))
        check(game, "Finish text waits for a press", frame(idle, "end") == frame(plain, "end"))
        check(game, "Finish text shows the rest", frame(on, "still") < frame(plain, "still") - 5)
        length = [frame(t, "end") - frame(t, "still") for t in (plain, on)]
        check(game, "the next page types again", length[0] == length[1], length)
        check(game, "the words stay the same", pages(plain) == pages(on) and pages(on), pages(on))
        check(game, "the press doesn't skip the page", "TEXT_PROMPT" in on.split("STATE still")[1].splitlines()[0])

        off, on = traces[game, "away-off"], traces[game, "away-on"]
        check(game, "plays on in the background without it", frame(off, "still") - frame(off, "left") > 50)
        check(game, "pauses when away", frame(on, "still") == frame(on, "left"))
        check(
            game, "goes on when back", frame(on, "back") > frame(on, "still") and "idle=yes" in on.split("STATE end")[1]
        )

        for name in ("pause-button", "pause-trigger"):
            trace = traces[game, name]
            check(
                game,
                name,
                frame(trace, "still") == frame(trace, "left") and frame(trace, "back") > frame(trace, "still"),
            )

        quiet = [silence(folder, game, f"fast-{n}") for n in ("off", "on")]
        check(game, "fast-forward is silent, or not", quiet[0] > 0.95 and quiet[1] < 0.02, quiet)
        length = [frame(traces[game, f"fast-{n}"], "end") for n in ("off", "on")]
        check(game, "music doesn't change the game", length[0] == length[1], length)

    tired = {n: re.search(r"STAMINA (.*)", traces["redux", n])[1] for n in ("run-off", "run-on", "run-late")}
    check("redux", "running tires the party without it", "tired=1" in tired["run-off"], tired)
    check("redux", "Endless running", "seconds=15 " in tired["run-on"] and "tired=0" in tired["run-on"], tired)
    check("redux", "Endless running helps at once", "tired=0" in tired["run-late"], tired)
    check_crashes(folder, check)
    if failed:
        raise SystemExit(f"{len(failed)} failed")
    print("comfort extras check passed")


if __name__ == "__main__":
    main()
