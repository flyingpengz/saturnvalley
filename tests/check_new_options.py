"""The settings and cheats new in 1.1, in both games.

    python tests/check_new_options.py

Fast-forward speed and hold, No homesickness, Autosave, Always drop items, Win on
touch, Heal party and Set level, each on and off. Needs the isolated build, EB_PACK,
REDUX_PACK and SV_PLAYTEST_SAVES, like check_cheats.py. Don't run the two side by side.
"""

import os
import re
import subprocess
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_cheats import FIELD, FIGHT, SAVE, WIN, run, scratch_save
from check_redux_dialogue import EXE, LOAD, PACK, playtest_saves

GAMES = ("earthbound", "redux")
ROOM = ["flag 11 1", "teleport 2024 1488 4", "wait 60", "until idle 600"]
DOOR = ["flag 11 1", "teleport 2648 399 0", "wait 30"]
THROUGH = ["until in:DOOR_TRANSITION 200 UP", "until idle 600", "wait 60"]
SEEDS = range(6)
# Insane Cultist and Slimy Little Piles, wild enemies that have the boss flag, and Pit Bull Slugs, which do not
WILD = (55, 233, 167)
# At rest a virtual trigger is at the far end, and SDL ignores its first move
REST = ["vpad righttrigger -32768", "wait 3"]
SQUEEZE = [*REST, "vpad righttrigger 32767", "wait 3"]


def on(name, value=1):
    return f"setting {name} {value}"


def touch(*first, group=369):
    """Walk into wild enemies with a party too weak to beat them at once.

    The group is set before going there, because they chase a weak party straight away.
    """
    return [*first, *(f"party level {c} 5" for c in (1, 2, 3, 4)), "hpt", f"egroup {group}", *FIELD]


CASES = {
    "homesick-off": [*ROOM, "status 1 6 1", "wait 10", "party"],
    "homesick-on": [*ROOM, "status 1 6 1", on("gameplay.no_homesickness"), "wait 10", "party"],
    "touch-on": [*touch(on("cheats.win_on_touch")), "until in:INSTANT_WIN 400 LEFT", "until idle 30000 A*|-", "hpt"],
    **{
        f"touch-{g}": [
            *touch(on("cheats.win_on_touch"), group=g),
            "until in:INSTANT_WIN 400 LEFT",
            "until idle 30000 A*|-",
            "hpt",
        ]
        for g in WILD
    },
    "touch-off": [*touch(), "until battle 400 LEFT", "wait 20", "until input 1500", "state fight"],
    # Two are down and one is poisoned. Then everyone walks.
    "heal": [
        *ROOM,
        *(s for c in (2, 3) for s in (f"hp {c} 0", f"status {c} 1 1")),
        "status 1 1 5",
        "status 4 6 1",
        "hp 1 7",
        "pp 1 0",
        "wait 5",
        "party heal",
        "60 LEFT",
        "60 RIGHT",
        "party",
        "state end",
    ],
    "heal-battle": [*FIGHT, "party heal", "party level 1 50"],
    "level": [
        *ROOM,
        "party",
        *(f"party level {c} 80" for c in (1, 2, 3, 4)),
        *(f"party level {c} 80" for c in (1, 2, 3, 4)),
        *(f"party level {c} 10" for c in (1, 2, 3, 4)),
        "party level 1 99",
        "party level 1 1",
        "party level 1 0",
        "60 LEFT",
        "state end",
    ],
    "auto-off": [*DOOR, *THROUGH, "autosave"],
    # Loading the file is no trip. The door is, and the way back comes too soon.
    "auto-on": [
        on("gameplay.autosave"),
        "wait 60",
        "autosave",
        *DOOR,
        "wait 1900",
        "autosave",
        *THROUGH,
        "autosave",
        "state inside",
        "40 LEFT",
        "state walked",
        "autosave load",
        "wait 60",
        "state back",
        "autosave",
        "20 LEFT",
        "until idle 600",
        "state end",
    ],
    **{
        f"drop-{s}": ["goods", on("cheats.always_drop"), *FIGHT, f"rng {s * 7919 + 5} {s * 31 + 3}", *WIN, "goods"]
        for s in SEEDS
    },
    **{f"nodrop-{s}": ["goods", *FIGHT, f"rng {s * 7919 + 5} {s * 31 + 3}", *WIN, "goods"] for s in SEEDS},
}


def parties(trace):
    """Each time the party is printed: {member: numbers}."""
    out = []
    line = re.compile(
        r"^PARTY (\d) in=\d level (\d+) exp (\d+) hp (\d+)/(\d+) pp (\d+)/(\d+) stats ([\d ]+) afflictions ([\d ]+)$",
        re.M,
    )
    for m in line.finditer(trace):
        if m[1] == "1":
            out.append({})
        out[-1][int(m[1])] = {
            "level": int(m[2]),
            "exp": int(m[3]),
            "hp": (int(m[4]), int(m[5])),
            "pp": (int(m[6]), int(m[7])),
            "stats": list(map(int, m[8].split())),
            "sick": list(map(int, m[9].split())),
        }
    return out


def place(trace, name):
    return re.search(rf"^STATE {name} .*?pos=\((\d+),(\d+)\)", trace, re.M).groups()


def experience(trace):
    return [sum(map(int, e.split())) for e in re.findall(r"^HPT .* exp ([\d ]+) bank", trace, re.M)]


def seconds(folder, game, name, steps):
    """Real time for a stretch of play, in a run with a (hidden) window."""
    work = folder / f"{game}-{name}"
    work.mkdir()
    (work / "earthbound.srm").write_bytes((playtest_saves() / SAVE / "earthbound.srm").read_bytes())
    script = work / "test.play"
    script.write_text("\n".join([*LOAD, "vpad add xbox", *steps, "state begin", "wait 1200", "state done", "quit", ""]))
    pack = PACK if game == "redux" else os.environ.get("EB_PACK")
    env = {
        **os.environ,
        "XDG_DATA_HOME": str(work),  # its own settings.ini, so these can run side by side
        "SDL_VIDEODRIVER": "dummy",
        "SDL_AUDIODRIVER": "dummy",
        "SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS": "1",
    }
    began = None
    with subprocess.Popen(  # noqa: S603
        [EXE, "--game", game, "--no-mods", *(["--pack", pack] if pack else []), "--input", script],
        cwd=work, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
    ) as proc:  # fmt: skip
        for line in proc.stdout:
            if line.startswith("STATE begin"):
                began = time.monotonic()
            elif line.startswith("STATE done"):
                return time.monotonic() - began
    raise AssertionError((game, name, "ended early"))


def main():
    folder = Path(tempfile.mkdtemp(prefix="new-options-"))
    print("logs in", folder)
    failed = []

    def check(game, name, good, detail=""):
        print("ok  " if good else "FAIL", game, name, detail)
        if not good:
            failed.append((game, name))

    speed = "controls.fast_forward_speed"
    hold = "controls.fast_forward_button"
    normal = [on(speed), on(hold, 0)]
    fast = {
        "speed-normal": normal,
        "speed-3x": [*normal, "aux TAB"],
        "speed-6x": [*normal, on(speed, 3), "aux TAB"],
        "speed-held": [*normal, on(hold), *SQUEEZE],
        "speed-let-go": [*normal, on(hold), *SQUEEZE, *REST],
    }
    with scratch_save(), ThreadPoolExecutor(6) as pool:
        jobs = {(g, n): pool.submit(run, folder, g, n, s) for g in GAMES for n, s in CASES.items()}
        traces = {}
        for key, job in jobs.items():
            try:
                traces[key] = job.result()
            except (AssertionError, subprocess.TimeoutExpired) as e:
                check(*key, False, str(e)[-1500:])
        # After the others, because this measures time
        clocks = {name: pool.submit(seconds, folder, "earthbound", name, steps) for name, steps in fast.items()}
        times = {name: clock.result() for name, clock in clocks.items()}

    whole = times["speed-normal"]
    want = {"speed-3x": 3, "speed-6x": 6, "speed-held": 3, "speed-let-go": 1}
    for name, factor in want.items():
        check("earthbound", name, abs(whole / times[name] / factor - 1) < 0.2, f"{whole / times[name]:.2f}x")

    for game in GAMES:
        t = {name: traces.get((game, name)) for name in CASES}
        if not all(t.values()):
            continue
        check(game, "homesick without it", parties(t["homesick-off"])[-1][1]["sick"][5] == 1)
        check(game, "no homesickness", parties(t["homesick-on"])[-1][1]["sick"][5] == 0)
        gained = experience(t["touch-on"])
        check(game, "win on touch", gained[-1] > gained[0], gained)
        won = {gained[-1] - gained[0]}
        for g in WILD:
            gained = experience(t[f"touch-{g}"])
            check(game, f"win on touch, group {g}", gained[-1] > gained[0], gained)
            won.add(gained[-1] - gained[0])
        check(game, "four different groups", len(won) == 1 + len(WILD), won)
        check(game, "a battle without it", "STATE fight" in t["touch-off"])
        healed = parties(t["heal"])[-1]
        check(
            game,
            "heal party",
            all(m["hp"][0] == m["hp"][1] and m["pp"][0] == m["pp"][1] and not any(m["sick"]) for m in healed.values()),
            healed,
        )
        check(game, "walking after it", "idle=yes" in t["heal"].split("STATE end")[1])
        refused = t["heal-battle"]
        check(game, "not in a battle", "PARTY heal refused" in refused and "PARTY level refused" in refused)
        p = parties(t["level"])
        up, again, down = p[4], p[8], p[12]
        check(
            game, "level 80", all(m["level"] == 80 and m["stats"][0] > p[0][c]["stats"][0] for c, m in up.items()), up
        )
        check(game, "the same level changes nothing", again == up)
        check(game, "level 10", all(m["level"] == 10 and m["hp"][1] < up[c]["hp"][1] for c, m in down.items()), down)
        check(
            game,
            "99 and 1",
            [p[13][1]["level"], p[14][1]["level"]] == [99, 1] and max(p[13][1]["hp"]) <= 999,
            (p[13][1], p[14][1]),
        )
        check(game, "no level 0", "PARTY level refused" in t["level"] and p[15][1]["level"] == 1)
        made = [int(n) for n in re.findall(r"^AUTOSAVE \w+ made=(\d+)", t["auto-on"], re.M)]
        check(game, "autosaves", made[0] == 0 and made[1] == 1 and made[2] == 2 and made[3] == 2, made)
        check(game, "none without it", "made=0" in t["auto-off"])
        inside, walked, back = (place(t["auto-on"], n) for n in ("inside", "walked", "back"))
        check(game, "loading it", inside == back != walked, (inside, walked, back))
        check(game, "playing on", "idle=yes" in t["auto-on"].split("STATE end")[1])

        def drops(kind, t=t):
            pairs = [re.findall(r"^GOODS (.*)", t[f"{kind}-{s}"], re.M) for s in SEEDS]
            return sum(1 for lines in pairs if lines[: len(lines) // 2] != lines[len(lines) // 2 :])

        check(game, "always drop items", drops("drop") > drops("nodrop"), (drops("drop"), drops("nodrop")))
    if failed:
        raise SystemExit(f"{len(failed)} failed: {failed}")
    print("new options check passed")


if __name__ == "__main__":
    main()
