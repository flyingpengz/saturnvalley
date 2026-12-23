"""Try every cheat in EarthBound and native Redux, on and off.

    python tests/check_cheats.py

Needs the isolated build, REDUX_PACK and SV_PLAYTEST_SAVES, like
check_redux_dialogue.py. The scripts never save, so
they run side by side. EarthBound reads its save from the run's own folder and
Redux from the scratch profile, which gets its own save back.
"""

import contextlib
import os
import re
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_redux_dialogue import EXE, LOAD, PACK, playtest_saves

SAVE = "earthbsave32-LumineHall"  # all four, with PSI
FIELD = ["flag 11 0", "heal", "teleport 864 8480 4", "wait 30"]
FIGHT = [*FIELD, "egroup 369", "until battle 90 LEFT", "wait 20", "until input 1500"]
WIN = ["ehp 0 1", "ehp 1 1", "ehp 2 1", "until idle 9000 A*|-", "wait 30"]
WALLS = ["flag 11 1", "teleport 2024 1488 4", "wait 60", "until idle 600", "state start"]
WALLS += [step for way in ("UP", "RIGHT", "DOWN", "LEFT") for step in (f"200 {way}", f"state {way}")]


def on(*names):
    return [f"setting cheats.{name} 1" for name in names]


def run(folder, game, name, steps):
    work = folder / f"{game}-{name}"
    work.mkdir()
    (work / "earthbound.srm").write_bytes((playtest_saves() / SAVE / "earthbound.srm").read_bytes())
    script = work / "test.play"
    script.write_text("\n".join([*LOAD, *steps, "quit", ""]), encoding="ascii")
    pack = PACK if game == "redux" else os.environ.get("EB_PACK")
    proc = subprocess.run(  # noqa: S603
        [EXE, "--game", game, "--headless", "--no-mods", *(["--pack", pack] if pack else []), "--input", script],
        cwd=work,
        capture_output=True,
        text=True,
        timeout=60,
    )
    trace = proc.stdout + proc.stderr
    (work / "test.log").write_text(trace, encoding="utf-8")
    assert not proc.returncode and not re.search(r"ERR |TIMEOUT|WARNING|FATAL", trace), (game, name, trace[-3000:])
    return trace


def targets(trace):
    """Each hpt line: [(hp, pp) of every member], [exp of every member]."""
    lines = re.findall(r"^HPT (.*) exp (.*) bank", trace, re.M)
    return [
        ([tuple(map(int, p)) for p in re.findall(r":(\d+)/(\d+)", hp)], list(map(int, exp.split())))
        for hp, exp in lines
    ]


def positions(trace):
    return {name: (int(x), int(y)) for name, x, y in re.findall(r"^STATE (\w+) .*?pos=\((\d+),(\d+)\)", trace, re.M)}


LOW = [step for c in (1, 2, 3, 4) for step in (f"hp {c} 9", f"pp {c} 1")]
ROUNDS = ["press A", "wait 20"] * 35
CASES = {
    # Nearly out of HP and PP, then a member at 0 HP, then rounds of attacks.
    "hp-on": [
        "heal",
        "hpt",
        *FIGHT,
        *LOW,
        *on("infinite_hp", "infinite_pp"),
        "wait 60",
        "hpt",
        "hp 1 0",
        *ROUNDS,
        "hpt",
        "state end",
    ],
    "hp-off": ["heal", "hpt", *FIGHT, *LOW, "wait 60", "hpt", "heal", "hp 1 0", *ROUNDS, "hpt", "state end"],
    "poison-on": ["flag 11 1", "status 1 1 5", *on("infinite_hp"), "hp 1 5", "wait 600", "hpt", "state end"],
    "poison-off": ["flag 11 1", "status 1 1 5", "hp 1 25", "wait 200", "hpt"],
    "walls-on": [*on("walk_through_walls"), *WALLS],
    "walls-off": WALLS,
    "enemies-off": [*FIELD, *["120 LEFT", "120 RIGHT"] * 3, "state end"],
    "enemies-on": [*on("no_enemies"), *FIELD, *["120 LEFT", "120 RIGHT"] * 6, "state end"],
    "exp1": ["hpt", *FIGHT, *WIN, "hpt"],
    "exp8": ["setting cheats.battle_exp 3", "hpt", *FIGHT, *WIN, "hpt"],
}


@contextlib.contextmanager
def scratch_save():
    """Lend Redux's scratch profile the playtest save."""
    info = subprocess.check_output([EXE, "--game", "redux", "--profile-info"], text=True)  # noqa: S603
    save = Path(dict(line.split("=", 1) for line in info.splitlines())["save"])
    if not save.resolve().parent.parent.name.startswith("SaturnValleyQA"):
        raise RuntimeError("Requires the SV_ISOLATED_TEST build")
    original = save.read_bytes() if save.exists() else None
    try:
        save.write_bytes((playtest_saves() / SAVE / "earthbound.srm").read_bytes())
        yield
    finally:
        if original is None:
            save.unlink()
        else:
            save.write_bytes(original)


def main():
    with scratch_save():
        check_all()


def check_all():
    folder = Path(tempfile.mkdtemp(prefix="cheats-"))
    print("logs in", folder)
    failed = []
    with ThreadPoolExecutor(6) as pool:
        jobs = {(g, n): pool.submit(run, folder, g, n, s) for g in ("earthbound", "redux") for n, s in CASES.items()}
        traces = {}
        for key, job in jobs.items():
            try:
                traces[key] = job.result()
            except (AssertionError, subprocess.TimeoutExpired) as e:
                failed.append(key)
                print("FAIL", key, str(e)[-1500:])

    def check(game, name, good, detail):
        print("ok  " if good else "FAIL", game, name, detail)
        if not good:
            failed.append((game, name))

    for game in ("earthbound", "redux"):
        t = {name: traces.get((game, name), "") for name in CASES}
        if any(not trace for trace in t.values()):
            continue
        full, soon, later = (h for h, _ in targets(t["hp-on"]))
        check(game, "infinite HP and PP", full == soon == later, (full, soon, later))
        _, low, later = (h for h, _ in targets(t["hp-off"]))
        check(game, "HP and PP stay low without it", all(hp <= 9 for hp, _ in low), low)
        check(game, "the same attacks hurt without it", later != full and later[0][0] == 0, later)
        hp = targets(t["poison-on"])[-1][0][0][0]
        check(game, "poison with infinite HP", hp == full[0][0], hp)
        hp = targets(t["poison-off"])[-1][0][0][0]
        check(game, "poison without it", hp < 25, hp)
        a, b = positions(t["walls-on"]), positions(t["walls-off"])

        def steps(p):
            names = ["start", "UP", "RIGHT", "DOWN", "LEFT"]
            return [abs(p[n][0] - p[m][0]) + abs(p[n][1] - p[m][1]) for m, n in zip(names, names[1:])]

        check(game, "walk through walls", min(steps(a)) > 200 and a["LEFT"] == a["start"], steps(a))
        check(game, "walls stop you without it", min(steps(b)) < 200, steps(b))
        met = "battle=yes" in t["enemies-off"] or " enemy " in t["enemies-off"] or "ENEMIES" in t["enemies-off"]
        check(game, "enemies without the cheat", met, "")
        end = t["enemies-on"].split("STATE end", 1)[1]
        check(game, "no wild enemies", " enemy " not in end and "ENEMIES" not in end, "")
        gains = []
        for name in ("exp1", "exp8"):
            (_, before), (_, after) = targets(t[name])
            gains.append([y - x for x, y in zip(before, after)])
        check(game, "8x EXP", all(x > 0 and y == 8 * x for x, y in zip(*gains)), gains)
    if failed:
        raise SystemExit(f"{len(failed)} failed: {failed}")
    print("cheats check passed")


if __name__ == "__main__":
    main()
