"""Battle windows and attacks in the wide view: nothing cut off, nothing shown twice.

    python tests/check_wide_battle.py

Needs the same isolated build, REDUX_PACK, EB_PACK and SV_PLAYTEST_SAVES as
check_cheats.py. The windows are one 256-pixel picture that wraps around, and so is
an attack. While the screen sways the windows must stay whole, and an attack on one
enemy or one row must not appear again a screen width away. A full-screen flash still fills
the view.
"""

import sys
import tempfile
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_cheats import FIGHT, run, scratch_save
from PIL import Image

SWAY, THUNDER, FIRE = 46, 33, 6
TALL = 24
VIEWS = ["400x224", "320x240"]


def columns(path, wanted, tall=TALL):
    """The first and last column with a tall line of such pixels (not a star), and how many there are."""
    image = Image.open(path).convert("RGB")
    data, width = image.tobytes(), image.width
    seen = Counter(i // 3 % width for i in range(0, len(data), 3) if wanted(*data[i : i + 3]))
    found = [x for x, count in seen.items() if count >= tall]
    return (min(found), max(found), len(found)) if found else (0, 0, 0)


def white(red, green, blue):
    return red > 215 and green > 215 and blue > 200


def yellow(red, green, blue):
    return red > 200 and green > 200 and blue < 120


def red(red, green, blue):
    return red > 60 and green < 30 and blue < 30


def check(folder, game, view):
    width = int(view.split("x")[0])
    steps = [f"viewport {view}", *FIGHT, "wait 40", "snap menu", "shot rest.png", f"effect {SWAY}"]
    steps += [step for i in range(8) for step in ("wait 9", f"shot sway{i}.png")]
    steps += ["restore menu", "wait 2", f"effect {THUNDER}", "wait 3"]
    steps += [step for i in range(24) for step in ("wait 5", f"shot hit{i}.png")]
    steps += ["restore menu", "wait 2", f"effect {FIRE}", "wait 3"]
    steps += [step for i in range(8) for step in ("wait 3", f"shot fire{i}.png")]
    run(folder, game, view, steps)
    work = folder / f"{game}-{view}"
    left, right, _ = columns(work / "rest.png", white)
    places = [columns(work / f"sway{i}.png", white)[:2] for i in range(8)]
    bad = [f"windows from {a} to {b}, at rest {left} to {right}" for a, b in places if b - a != right - left]
    if max(a for a, _ in places) - min(a for a, _ in places) < 40:
        bad.append(f"no sway: {places}")
    bolts = [columns(work / f"hit{i}.png", yellow) for i in range(8, 24)]
    if not any(count for *_, count in bolts):
        bad.append("no lightning")
    bad += [f"lightning at {b} of {width}" for _, b, _ in bolts if b > width // 2 + 100]
    diamonds = [columns(work / f"fire{i}.png", red, 1) for i in range(5, 8)]
    if not any(count for *_, count in diamonds):
        bad.append("no fire")
    bad += [f"fire from {a} to {b} of {width}" for a, b, _ in diamonds if b - a >= 256]
    corners = [[Image.open(work / f"hit{i}.png").convert("RGB").getpixel((x, 100)) for x in (0, width - 1)]
               for i in range(24)]  # fmt: skip
    if not any(a == b and max(a) > 200 for a, b in corners):
        bad.append("no flash to the edges")
    return f"{game} {view}", bad


def main():
    folder = Path(tempfile.mkdtemp(prefix="wide-battle-"))
    jobs = [(game, view) for game in ("redux", "earthbound") for view in VIEWS]
    failed = False
    with scratch_save(), ThreadPoolExecutor(4) as pool:
        for name, bad in pool.map(lambda job: check(folder, *job), jobs):
            print(f"{'FAIL' if bad else 'ok  '} {name}", *bad, sep="\n     " if bad else "")
            failed |= bool(bad)
    if failed:
        sys.exit(f"pictures in {folder}")
    print("wide battle check passed")


if __name__ == "__main__":
    main()
