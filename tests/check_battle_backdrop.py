"""The battle background sent to a second screen is the one on the main screen.

    python tests/check_battle_backdrop.py [SHOT_DIR]

Needs the same isolated build, REDUX_PACK, EB_PACK and SV_PLAYTEST_SAVES as
check_cheats.py. With SHOT_DIR it keeps both pictures of every fight.
"""

import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_cheats import FIELD, run, scratch_save
from PIL import Image, ImageChops

GROUPS = [369, 400, 442, 459, 461, 469, 470, 475, 478, 480]


def compare(folder, game, group, keep):
    steps = [*FIELD, f"egroup {group}", "until battle 90 LEFT", "wait 20", "until input 1500", "wait 40"]
    steps += ["shot top.png", "backdrop fight.png", "wait 60", "backdrop later.png"]
    run(folder, game, str(group), steps)
    work = folder / f"{game}-{group}"
    top, fight, later = (Image.open(work / name).convert("RGB") for name in ("top.png", "fight.png", "later.png"))
    left = (top.width - 256) // 2
    top = top.crop((left, 0, left + 256, 224))
    # Windows and enemies cover much of it, and bars the top and bottom.
    seen = (0, 80, 256, 150)
    apart = ImageChops.difference(top.crop(seen), fight.crop(seen)).get_flattened_data()
    same = sum(max(p) <= 16 for p in apart) / len(apart)
    moved = ImageChops.difference(fight, later).getbbox() is not None
    if keep:
        both = Image.new("RGB", (516, 224))
        both.paste(top, (0, 0))
        both.paste(fight, (260, 0))
        both.save(keep / f"{game}-{group}.png")
    return f"{game} {group}: {same:.0%} the same, {'moves' if moved else 'still'}", same


def main():
    keep = Path(sys.argv[1]) if len(sys.argv) > 1 else None
    if keep:
        keep.mkdir(parents=True, exist_ok=True)
    folder = Path(tempfile.mkdtemp(prefix="backdrop-"))
    jobs = [(game, group) for game in ("redux", "earthbound") for group in GROUPS]
    low = []
    with scratch_save(), ThreadPoolExecutor(8) as pool:
        for text, same in pool.map(lambda job: compare(folder, *job, keep), jobs):
            print(text)
            if same < 0.5 or "still" in text:
                low.append(text)
    if low:
        sys.exit("Not the background of the fight: " + ", ".join(low))
    print("battle backdrop check passed")


if __name__ == "__main__":
    main()
