"""The second screen's copy of the game's menus, and taps on it.

    python tests/check_touch_menu.py

Needs the same isolated build, REDUX_PACK and SV_PLAYTEST_SAVES as check_cheats.py.
"""

import re
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_cheats import FIGHT, run, scratch_save


def tap(what, wait=45):
    return [f"touch {what}", f"wait {wait}", "touch"]


FIELD = ["flag 11 1", "teleport 416 10032 2", "wait 25", "until idle 600", "heal"]
CASES = {
    "goods": [*FIELD, "aux GOODS", "wait 45", "touch", *tap(1), *tap(4), *tap(2), *tap("back"), *tap("back"), *tap("back")]
    + [*tap("back"), *tap("back"), "state end"],
    "give": [*FIELD, "goods", "aux GOODS", "wait 45", *tap(1), *tap(4), *tap(2), *tap(3, 90), *tap("next", 90), *tap("next", 90), "goods"],
    "equip": [*FIELD, "aux EQUIP", "wait 45", "touch", *tap(1), *tap(1), *tap(2), *tap("back"), *tap("back"), *tap("back")]
    + ["state end"],
    "psi": [*FIELD, "hp 1 20", "aux PSI", "wait 45", "touch", *tap(1), *tap(1), *tap(1, 90), *tap("next", 90), "hpt"],
    "fight": [*FIGHT, "touch", *tap(6), *tap(1), *tap(2), *tap(1), *tap("back"), "touch back", "wait 45", "touch"],
}  # fmt: skip
WANT = {
    "goods": [
        "who back .*>[Ness] [Paula] [Jeff] [Poo]",
        'list back "Ness" >[ATM card] .*[Large pizza] .*[*Casey bat]',
        "list back .*>[Use] [Give] [Drop] [Help!]",
        "who back .*[Ness] [Paula] [Jeff] [Poo]",
        "list back .*[Use] >[Give] [Drop] [Help!]",
        'list back "Ness" .*[Large pizza]',
        "who back ",
        "list back .*[Goods]",
        'none ""',
    ],
    "equip": [
        "who back .*>[Ness] [Paula] [Jeff] [Poo]",
        'list back "Ness" >[Weapon: Casey bat] [Body: Night pendant] [Arms: -] [Other: Lucky coin]',
        "list back .*>[*Casey bat] [None]",
        'list back "Ness" >[Weapon: -] [Body: Night pendant]',
        "who back ",
        "list back .*[Equip]",
        'none ""',
    ],
    "psi": [
        "who back .*>[Ness] [Poo]",
        r'list back "Ness" >[Lifeup []',
        "list back .*[Ness] [Paula] [Jeff] [Poo]",
        "text",
        "text",
    ],
    "fight": [
        'list back "Ness" >[Bash] .*[PSI]',
        "list back .*>[Offense] [Recover] [Assist]",
        "list back .* Rockin []",
        'list back "Paula"',
        "foe back .*>[Fobby A] [Fobby B]",
        'list back "Paula"',
        'list back "Ness"',
    ],
}


def matches(want, line):
    """`want` is plain text with .* for anything."""
    return re.search(".*".join(re.escape(part) for part in want.split(".*")), line)


def main():
    folder = Path(tempfile.mkdtemp(prefix="touch-"))
    with scratch_save(), ThreadPoolExecutor(6) as pool:
        jobs = {(g, n): pool.submit(run, folder, g, n, s) for g in ("earthbound", "redux") for n, s in CASES.items()}
        traces = {key: job.result() for key, job in jobs.items()}
    failed = []
    for (game, name), trace in traces.items():
        lines = [line for line in trace.splitlines() if line.startswith("TOUCH")]
        good = len(lines) == len(WANT.get(name, lines)) and all(map(matches, WANT.get(name, []), lines))
        if name == "give":  # a pizza moves from Ness to Jeff
            packs = [list(map(int, items.split())) for items in re.findall(r"^GOODS \d: (.*)", trace, re.M)]
            good = [p.count(97) for p in packs[4:]] == [p.count(97) + d for p, d in zip(packs, (-1, 0, 1, 0))]
        if name == "psi":
            good = good and int(re.search(r"^HPT 1:(\d+)", trace, re.M)[1]) > 20
        print("ok  " if good else "FAIL", game, name)
        if not good:
            failed.append((game, name))
            print(*lines, *re.findall(r"^(?:GOODS|HPT) .*", trace, re.M), sep="\n    ")
    assert not failed, failed


if __name__ == "__main__":
    main()
