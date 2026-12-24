"""Rewind, in both games.

    python tests/check_rewind.py [SHOT_DIR]

Plays a stretch, rewinds to exactly where it began and plays the same buttons again.
Every frame of the second time must look like the first, and the story flags, items,
characters and HP must match at the end. Covers walking, doors, talking, menus, whole
battles and losing one, and some of it again in a randomized adventure. Runs without a window on Linux, and needs the isolated build,
EB_PACK, REDUX_PACK, SV_PLAYTEST_SAVES and a C compiler. With SHOT_DIR it keeps the logs.
"""

import ctypes
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_cheats import FIGHT, SAVE
from check_randomizer import CHAOS, build, options
from check_redux_dialogue import EXE, LOAD, PACK, playtest_saves

FAST_AFTER = 180  # game_main.c REWIND_FAST_AFTER
FRAME = 400 * 224 * 3
STREET = ["flag 11 1", "teleport 2024 1488 4", "wait 60", "until idle 600"]
DOOR = ["flag 11 1", "teleport 2648 399 0", "wait 30"]
SAY = {"earthbound": "say 10301D", "redux": "say C8474D"}
END = ["state end", "hpt", "rng", "digest"]
# (how to get there, what to do twice)
SCENES = {
    "walk": (STREET, ["60 LEFT", "60 DOWN", "60 RIGHT+Y", "60 UP"]),
    "door": (DOOR, ["until in:DOOR_TRANSITION 200 UP", "until idle 600", "40 DOWN", "20 LEFT"]),
    "talk": (STREET, ["SAY", "until in:TEXT_PROMPT 900", "press A", "until in:TEXT_PROMPT 900", "wait 20"]),
    "menu": (STREET, ["press A", "wait 30", "press RIGHT", "wait 10", "press A", "wait 40", "press B", "wait 30"]),
    "encounter": (FIGHT[:-3], FIGHT[-3:]),
    "battle": (FIGHT, ["press A", "wait 6"] * 90),
    "psi": (
        FIGHT,
        [
            "press DOWN",
            "press RIGHT",
            "press A",
            "wait 20",
            "press A",
            "wait 20",
            "press A",
            "wait 20",
            "press A",
            "until input 2500 A*|-",
            "wait 60",
        ],
    ),
    "win": (FIGHT, ["ehp 0 1", "ehp 1 1", "ehp 2 1", "until idle 9000 A*|-", "wait 30"]),
    "lose": (
        FIGHT,
        [
            *(c for i in (1, 2, 3, 4) for c in (f"hp {i} 0", f"status {i} 1 1")),
            *["press B", "wait 6", "press A", "wait 6"] * 60,
            "text",
        ],
    ),
}
SHUFFLED = {f"shuffled {scene}": scene for scene in ("walk", "door", "battle", "win")}


def adventure(game):
    """The code of a randomized adventure with everything on Chaos."""
    code = ctypes.create_string_buffer(15)
    ctypes.CDLL(build()).randomizer_code(ctypes.byref(options(7, game == "redux", CHAOS)), code)
    return code.value.decode()


def play(folder, game, scene, wait, back):
    setup, stretch = SCENES[SHUFFLED.get(scene, scene)]
    code = adventure(game) if scene in SHUFFLED else None
    stretch = [SAY[game] if step == "SAY" else step for step in stretch]
    if wait > 1:  # two more frames are one more step
        stretch += ["wait 2"]
    work = folder / f"{game}-{scene}-{wait}-{back}"
    work.mkdir()
    env = {**os.environ, "XDG_DATA_HOME": str(work)}
    info = subprocess.check_output([EXE, "--game", game, "--profile-info"], env=env, text=True)  # noqa: S603
    save = Path(re.search(r"^save=(.*)", info, re.M)[1])
    if code:
        save = Path(re.search(r"^pack=(.*)", info, re.M)[1]).parent / "random" / code / save.name
    save.parent.mkdir(parents=True, exist_ok=True)
    for place in (save, work / "earthbound.srm"):  # EarthBound's test build reads the working folder
        shutil.copyfile(playtest_saves() / SAVE / "earthbound.srm", place)
    script = work / "test.play"
    steps = [*LOAD, *setup, "wait 1" if wait % 2 else "state", "rewind", "record on", *stretch, "record off", *END]
    steps += [
        "rewind on",
        f"wait {back}",
        "rewind off",
        "rewind",
        "wait 1",
        "record on",
        *stretch,
        "record off",
        *END,
        "quit",
    ]
    script.write_text("\n".join([*steps, ""]), encoding="ascii")
    video = work / "video.rgb"
    pack = PACK if game == "redux" else os.environ["EB_PACK"]
    proc = subprocess.run(  # noqa: S603
        [
            EXE,
            *(["--random", code] if code else ["--game", game]),
            "--pack",
            pack,
            "--headless",
            "--no-mods",
            "--viewport",
            "400x224",
            "--record-video",
            video,
            "--record-paused",
            "--input",
            script,
        ],
        cwd=work,
        env=env,
        capture_output=True,
        text=True,
        timeout=120,
    )
    trace = proc.stdout + proc.stderr
    (work / "test.log").write_text(trace, encoding="utf-8")
    assert not proc.returncode and "FATAL" not in trace, (game, scene, trace[-3000:])
    return work, trace


def moments(trace):
    return [tuple(map(int, m)) for m in re.findall(r"^REWIND \S* ?steps=(\d+) bytes=(\d+) frame=(\d+)", trace, re.M)]


def check(folder, game, scene):
    """Find the hold that goes back to the exact frame, then compare the two takes."""
    tried = []
    # Only every second frame is kept, and a long hold goes back two of them at a time
    for wait in range(4):
        back, seen = 1, set()
        while back not in seen:
            seen.add(back)
            work, trace = play(folder, game, scene, wait, back)
            start, held, _, landed = moments(trace)[:4]
            if landed[2] == start[2]:
                return compare(work, trace, game, scene, start, held, back)
            (work / "video.rgb").unlink()
            tried.append((wait, back, start, held, landed))
            # One step a frame for three seconds, then two
            far = back if back <= FAST_AFTER else 2 * back - FAST_AFTER
            far += landed[0] - start[0]
            back = far if far <= FAST_AFTER else (far + FAST_AFTER) // 2
    raise AssertionError((game, scene, "never landed on the first frame", tried))


def compare(work, trace, game, scene, start, held, back):
    assert "ERR " not in trace, (game, scene, trace[-3000:])
    ends = re.findall(r"^STATE end .*?^DIGEST .*?$", trace, re.M | re.S)
    assert len(ends) == 2, (game, scene, "two takes", len(ends))
    data = (work / "video.rgb").read_bytes()
    (work / "video.rgb").unlink()
    frames = [hash(data[i : i + FRAME]) for i in range(0, len(data), FRAME)]
    half = len(frames) // 2
    first, second = frames[:half], frames[-half:]
    wrong = [i for i in range(half) if first[i] != second[i]]
    result = (
        f"{game} {scene}: {half} frames, {len(wrong)} differ {wrong[:6]}, end {'same' if ends[0] == ends[1] else 'DIFFERENT'}, "
        f"held {back}, {(held[1] - start[1]) / max(1, held[0] - start[0]):.0f} bytes a step"
    )
    return not wrong and ends[0] == ends[1] and len(set(first)) > 5, result


if __name__ == "__main__":
    folder = Path(tempfile.mkdtemp(prefix="rewind-"))
    only = os.environ.get("SCENES", "").split(",")
    jobs = [(g, s) for g in ("earthbound", "redux") for s in [*SCENES, *SHUFFLED] if only == [""] or s in only]
    with ThreadPoolExecutor(4) as pool:
        results = []
        for ok, line in pool.map(lambda job: check(folder, *job), jobs):
            print(line, flush=True)
            results.append(ok)
    if len(sys.argv) > 1:
        shutil.copytree(folder, sys.argv[1], dirs_exist_ok=True)
    shutil.rmtree(folder)
    assert all(results)
    print("rewind checks passed")
