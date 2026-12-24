"""When the game rumbles, and when it doesn't.

    python tests/check_rumble.py

Needs the same isolated build, REDUX_PACK and SV_PLAYTEST_SAVES as check_cheats.py.
"""

import re
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_cheats import FIGHT, run, scratch_save

FIELD = ["flag 11 1", "teleport 416 10032 2", "wait 25", "until idle 600"]
STEPS = ["40 LEFT", "40 RIGHT", "20 UP", "20 DOWN", "7 LEFT", "7 RIGHT", "7 LEFT", "7 RIGHT"]
BASH = ["touch 1", "wait 12", "press A", "wait 12", "rumble now"]
STRONG = ["egroup 400" if step.startswith("egroup") else step for step in FIGHT]
WEAK = [f"hp {who} 2" for who in (1, 2, 3, 4)]
SEEDS = (11, 222, 3333)  # the dice decide when these two happen
CASES = {
    "walking": ([*FIELD, *STEPS * 3], lambda n, strength, ms: n == 0),
    "an earthquake": ([*FIELD, "say 14EBE2", "wait 300"], lambda n, strength, ms: n > 10 and strength == 60),
    "a light earthquake": (
        ["setting controls.rumble_strength 1", *FIELD, "say 14EBE2", "wait 300"],
        lambda n, strength, ms: strength == 24,
    ),
    "rumble off": (
        ["setting controls.rumble_strength 0", *FIELD, "say 14EBE2", "wait 300"],
        lambda n, strength, ms: strength == 0,
    ),
    "a SMAAAASH": (
        [*FIGHT, "ehp 0 9000", "ehp 1 9000", "rng SEED 7", *BASH * 140],
        lambda n, strength, ms: strength == 80,
    ),
    "a mortal blow": ([*STRONG, *WEAK, "rng SEED 7", *BASH * 60], lambda n, strength, ms: (strength, ms) == (100, 700)),
}


def main():
    folder = Path(tempfile.mkdtemp(prefix="rumble-"))
    failed = []
    with scratch_save(), ThreadPoolExecutor(8) as pool:
        jobs = {
            (g, n): [
                pool.submit(
                    run,
                    folder,
                    g,
                    f"{n.replace(' ', '-')}-{seed}",
                    [*(s.replace("SEED", str(seed)) for s in steps), "rumble end"],
                )
                for seed in (SEEDS if any("SEED" in s for s in steps) else (0,))
            ]
            for g in ("earthbound", "redux")
            for n, (steps, _) in CASES.items()
        }
        for (game, name), runs in jobs.items():
            lines = [re.findall(r"^RUMBLE \w+ (\d+) last (\d+)% (\d+)ms", job.result(), re.M) for job in runs]
            seen = sorted({tuple(map(int, line)) for found in lines for line in found})
            good = any(CASES[name][1](*one) for one in seen)
            print("ok  " if good else "FAIL", game, name, seen)
            if not good:
                failed.append((game, name))
    assert not failed, failed


if __name__ == "__main__":
    main()
