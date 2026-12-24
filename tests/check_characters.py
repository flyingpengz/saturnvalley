"""Characters of the randomizer: python tests/check_characters.py.

Sees that those that come with the game are all there and can be played, and that the
player's own come before them. Draws its own sheets, puts them in the characters folder and looks for their colors in
both games: walking, unconscious, in Magicant and in a Redux battle. Then it reads PNG
files of every kind it should know, and broken ones. Linux only, needs what
check_randomizer_play.py needs.
"""

import ctypes
import os
import random
import shutil
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from zipfile import ZipFile

from check_randomizer import ROOT, Game, build, options
from check_randomizer_play import ALL_FOUR, packs
from check_redux_dialogue import EXE, LOAD, playtest_saves
from PIL import Image

from ebtools.redux_preview import pack_assets

HEROES = ("Ness", "Paula", "Jeff", "Poo")
PALETTES = (5, 2, 0, 5)  # of each hero's sheets, among the game's eight


def color(game, palette, index):
    """One of the game's sprite colors, as (r, g, b) of 0 to 31."""
    data = game.palettes[palette * 32 + index * 2 :][:2]
    value = int.from_bytes(data, "little")
    return value & 31, value >> 5 & 31, value >> 10


def sheet(path, rgb, side=4, size=(16, 24)):
    """Sixteen frames in one color, each a bit different."""
    image = Image.new("P", (size[0] * side, size[1] * side), 0)
    image.putpalette([255, 0, 255, *(c << 3 for c in rgb)])
    for frame in range(side * side):
        x, y = frame % side * size[0], frame // side * size[1]
        image.paste(1, (x + 2, y + 2, x + size[0] - 2, y + size[1] - 1))
        image.paste(0, (x + 4, y + 4, x + 5 + frame % 8, y + 5))
    image.save(path)


def folder(launcher, game, nested, picks=None, own=None):
    """Four characters, picked for the four. Every sheet of one has its own color."""
    colors = {}
    for i, hero in enumerate(HEROES):
        home = launcher / "characters" / nested / f"Test{hero}"
        home.mkdir(parents=True)
        for n, number in enumerate((1, 8, 6)):
            colors[hero, number] = color(game, PALETTES[i], 3 + i + 4 * n)
            sheet(home / f"{number:03}.png", colors[hero, number])
    if own:
        (launcher / "characters" / "TestNess").rename(launcher / "characters" / own)
    names = picks or {hero: f"Test{hero}" for hero in HEROES}
    (launcher / "characters.txt").write_text("".join(f"{h}={n}\n" for h, n in names.items()), encoding="ascii")
    return colors


def play(name, game, save, lines, nested="", picks=None, own=None):
    """Run lines in an adventure with the four characters.

    Returns how often the picture has each color, and the colors of the sheets.
    """
    work = Path(tempfile.mkdtemp(prefix="characters-"))
    env = {**os.environ, "XDG_DATA_HOME": str(work)}
    text = ctypes.create_string_buffer(15)
    game.lib.randomizer_code(ctypes.byref(options(77, game.redux)), text)
    args = [str(EXE), "--random", text.value.decode()]
    info = subprocess.check_output([str(EXE), "--profile-info"], env=env, text=True)  # noqa: S603
    launcher = Path(dict(line.split("=", 1) for line in info.splitlines())["pack"]).parents[1] / "Launcher"
    colors = folder(launcher, game, nested, picks, own)
    info = subprocess.check_output([*args, "--profile-info"], env=env, text=True)  # noqa: S603
    saved = Path(dict(line.split("=", 1) for line in info.splitlines())["save"])
    shutil.copy(playtest_saves() / save / "earthbound.srm", saved)
    (launcher / "characters.txt").write_text("Ness=\n", encoding="ascii")  # this one keeps its own
    script = [*LOAD, "wait 30", *lines, "wait 5", "shot shot.png", "state end", "end", ""]
    (work / "t.play").write_text("\n".join(script), encoding="ascii")
    args += ["--headless", "--no-mods", "--pack", packs(name), "--input", "t.play"]
    proc = subprocess.run(args, cwd=work, env=env, capture_output=True, timeout=300)  # noqa: S603
    log = (proc.stdout + proc.stderr).decode("utf-8", "replace")
    assert proc.returncode == 0 and "STATE end" in log and "ERR" not in log, f"{name} {save}:\n{log[-2000:]}"
    hero, picked = next(iter((picks or {"Paula": "TestPaula"}).items()))
    assert f"{hero} -> {picked}\n" in (saved.parent / "spoilers.txt").read_text(encoding="ascii")
    picture = Image.open(work / "shot.png").convert("RGB")
    shutil.rmtree(work)
    counts = {}
    for n, rgb in picture.getcolors(1 << 24):
        key = tuple(c >> 3 for c in rgb)
        counts[key] = counts.get(key, 0) + n
    return counts, colors


def check_walk(name, game):
    lines = ["flag 11 1", "teleport 2700 3600 4", "wait 10", "status 2 1 1", "wait 5", "40 RIGHT"]
    seen, colors = play(name, game, ALL_FOUR, lines, "eb-randomizer-main/src/sprites")
    for hero, number in (("Ness", 1), ("Paula", 8), ("Jeff", 1), ("Poo", 1)):
        assert seen.get(colors[hero, number], 0) >= 60, f"{name}: no {hero} in sheet {number}"


def check_magicant(name, game):
    seen, colors = play(name, game, "earthbsave34-Magicant", ["wait 10", "20 LEFT"])
    assert seen.get(colors["Ness", 6], 0) >= 100, f"{name}: no Ness in Magicant"


def check_battle(name, game):
    """The party stands behind its HP boxes. This is Mondo Mole."""
    lines = [
        *(f"flag {f} 0" for f in range(190, 198)),
        "flag 11 1",
        "teleport 3984 1160 0",
        "wait 10",
        "until in:BATTLE 200 UP|L*",
    ]
    lines += ["until in:BATTLE_MENU 1500 advance", "wait 60"]
    seen, colors = play(name, game, ALL_FOUR, lines)
    assert seen.get(colors["Ness", 1], 0) >= 60, f"{name}: no Ness in battle"


def check_ours(name, game):
    """Somebody from characters.zip walks about in Ness's place, unless the folder has the same name."""
    sheets = ROOT / "third_party/eb-randomizer/sprites"
    packed = {n for n in ZipFile(EXE.parent / "characters.zip").namelist() if n.endswith(".png")}
    assert packed == {"sprites/" + p.relative_to(sheets).as_posix() for p in sheets.rglob("*.png")}
    lines = ["flag 11 1", "teleport 2700 3600 4", "wait 10", "40 RIGHT"]
    green = color(game, PALETTES[0], 3)
    plain, _ = play(name, game, ALL_FOUR, lines, picks={"Ness": "Mario"})
    other, _ = play(name, game, ALL_FOUR, lines, picks={"Ness": "Kirby"})
    assert plain != other, f"{name}: Mario and Kirby look the same"
    own, _ = play(name, game, ALL_FOUR, lines, picks={"Ness": "Mario"}, own="Mario")
    assert own.get(green, 0) >= plain.get(green, 0) + 60, f"{name}: the player's Mario is not used"


def check_png():
    """What the reader makes of a file is what Pillow makes of it. Broken files are refused."""
    work = Path(tempfile.mkdtemp(prefix="png-"))
    source = ROOT / "port/unix/platform/sdl2_png_read.c"
    command = [os.environ.get("CC", "cc"), "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
    (work / "main.c").write_text(
        '#include "sdl2_png.h"\n#include <stdio.h>\n#include <stdlib.h>\n'
        "int main(int c, char **v) {\n    for (int i = 1; i < c; i++) {\n        int w, h;\n"
        "        uint32_t *p = png_read(v[i], 512, &w, &h);\n"
        "        if (p && c == 2)\n            fwrite(p, 4, (size_t)(w * h), stdout);\n        free(p);\n    }\n}\n",
        encoding="ascii",
    )
    subprocess.run([*command, f"-I{source.parent}", source, work / "main.c", "-o", work / "read"], check=True)  # noqa: S603
    rng = random.Random(1)  # noqa: S311
    noise = Image.frombytes("RGB", (64, 96), bytes(rng.choice((0, 60, 200, 255)) for _ in range(64 * 96 * 3)))
    smooth = Image.linear_gradient("L").resize((77, 41)).convert("RGB")
    good = []
    for n, image in enumerate((noise, smooth)):
        kinds = [(image, {}), (image.convert("RGBA"), {}), (image.quantize(200), {}), (image, {"compress_level": 0})]
        kinds += [(image.quantize(2**bits), {"bits": bits}) for bits in (1, 2, 4)]
        for m, (each, how) in enumerate(kinds):
            good.append(work / f"{n}-{m}.png")
            each.save(good[-1], **how)
            raw = subprocess.check_output([work / "read", good[-1]])  # noqa: S603
            want = each.convert("RGB").tobytes()
            assert bytes(raw[i ^ 2 if i % 4 != 1 else i] for i in range(len(raw)) if i % 4 != 3) == want, (n, m)
    broken = []
    for n in range(2000):
        data = bytearray(rng.choice(good).read_bytes())
        if n % 3 == 0:
            del data[rng.randrange(len(data)) :]
        for _ in range(rng.randrange(1, 6)):
            if data:
                data[rng.randrange(len(data))] = rng.randrange(256)
        broken.append(work / f"broken-{n}.png")
        broken[-1].write_bytes(data)
    subprocess.run([work / "read", *broken], check=True)  # noqa: S603
    shutil.rmtree(work)


def main():
    library = build()
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        runs = [pool.submit(check_png)]
        for name in ("earthbound", "redux"):
            game = Game(library, name)
            game.palettes = bytes(pack_assets(Path(packs(name)).read_bytes())["sprite_group_palettes.pal"])
            runs += [pool.submit(check_walk, name, game), pool.submit(check_magicant, name, game)]
            runs.append(pool.submit(check_ours, name, game))
            if name == "redux":
                runs.append(pool.submit(check_battle, name, game))
        for run in runs:
            run.result()
    print("characters show up in both games")


if __name__ == "__main__":
    main()
