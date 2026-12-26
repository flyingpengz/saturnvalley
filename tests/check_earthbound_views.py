"""Run from the repo root with EB_BIN and EB_PACK as in check_smooth_camera.py.

Verify the original picture inside wider views and exercise early story and
battle paths without a debug save. All snapshots and saves stay in a temporary
directory. The asset pack must belong to the original EarthBound profile.
"""

import os
import re
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_smooth_camera import BOOT, EXE, ROOT
from PIL import Image

SIZES = ("256x224", "320x240", "384x240", "400x224", "432x240", "496x224")
LOCATIONS = {
    "scaraba": (140, 5600),
    "tenda": (4502, 7080),
    "fourside": (3040, 3400),
    "tunnel_mouth": (392, 10032),
    "onett": (2024, 1488),
}


def run(folder, viewport, steps):
    script = folder / "test.play"
    script.write_text("\n".join([*steps, "end", ""]), encoding="ascii")
    args = [
        str(EXE),
        "--headless",
        "--game",
        "earthbound",
        "--no-mods",
        "--viewport",
        viewport,
        "--save",
        "scratch.srm",
        "--input",
        str(script),
    ]
    if os.environ.get("EB_PACK"):
        args.extend(["--pack", os.environ["EB_PACK"]])
    result = subprocess.run(args, cwd=folder, capture_output=True, text=True, timeout=180)  # noqa: S603
    trace = result.stdout + result.stderr
    assert result.returncode == 0 and not re.search(r"ERR |TIMEOUT|FATAL|WARNING", trace), trace[-2000:]
    return trace


def check_intro(folder, viewport, original):
    """Compare title art before Start skips the intro. NPC timing varies in attract mode."""
    folder.mkdir()
    run(
        folder,
        viewport,
        [
            "wait 960",
            "shot static.png",
            "wait 1680",
            "shot title.png",
            "wait 1080",
            "shot spotlight.png",
        ],
    )
    width, height = map(int, viewport.split("x"))
    x, y = (width - 256) // 2, (height - 224) // 2
    for name in ("static", "title", "spotlight"):
        with Image.open(folder / f"{name}.png") as image:
            assert image.size == (width, height)
            frame = image.convert("RGB")
        center = frame.crop((x, y, x + 256, y + 224))
        if name == "spotlight":
            # Compare the aperture, not the moving actors inside it.
            assert frame.getbbox() == (x + 46, y + 47, x + 211, y + 178), viewport
        else:
            assert center.getbbox(), (viewport, name)
            if name == "static":
                assert center.crop((0, 0, 256, 1)).getbbox(), viewport
            pixels = center.tobytes()
            assert pixels == original.setdefault(name, pixels), (viewport, name)
    print(viewport, "intro static, title and spotlight passed")


def check_view(folder, viewport, original):
    folder.mkdir()
    # Split the final wait in the new-game route without changing its timing.
    assert BOOT[-1] == "wait 8300"
    steps = BOOT[:-1] + [
        "wait 400",
        "shot pan_town.png",
        "wait 1000",
        "shot pan_caption.png",
        "wait 600",
        "shot pan_hill.png",
        "wait 400",
        "shot exterior.png",
        "wait 400",
        "shot pan_bedroom.png",
        "wait 2600",
        "shot opening.png",
        "wait 2900",
        "shot bedroom.png",
        "snap room",
    ]
    # Follow the normal event through both doors and back upstairs.
    steps += [
        "until in:DOOR_TRANSITION 200 LEFT",
        "until idle 450 advance",
        "state hall",
        "shot hall.png",
        "until in:DOOR_TRANSITION 240 LEFT",
        "until idle 650 advance",
        "state stairs",
        "shot stairs.png",
        "31 DOWN+RIGHT",
        "200 RIGHT",
        "press A",
        "wait 30",
        "press A",
        "wait 130",
        "shot mom.png",
        "until idle 2500 advance",
        "state returned",
        "shot returned.png",
        "snap returned",
    ]
    expected = {"hall": (7656, 1000), "stairs": (7472, 336), "returned": (8120, 1104)}
    # After Mom sends Ness upstairs, walk outside and back without
    # teleporting or changing story flags. Sample both sides of each fade.
    steps += [
        "until in:DOOR_TRANSITION 200 LEFT",
        "until idle 450 advance",
        "until in:DOOR_TRANSITION 240 LEFT",
        "until idle 650 advance",
        "31 DOWN+RIGHT",
        "200 RIGHT",
        "36 UP+RIGHT",
    ]
    for label, direction, position in (("yard", "RIGHT", (2656, 344)), ("home", "UP", (7792, 336))):
        steps.append(f"until in:DOOR_TRANSITION 100 {direction}")
        for frame in range(5, 50, 5):
            steps += ["wait 5", f"shot {label}_{frame}.png"]
        steps += ["until idle 300", f"state {label}", f"shot {label}.png"]
        expected[label] = position
        if label == "yard":
            steps.append("snap yard")
    # Replay from the actual front door, before the re-entry above.
    route = ROOT / "playtest/scripts/onett-meteor.play"
    steps += ["restore yard", *route.read_text(encoding="ascii").splitlines()]
    expected["woke"] = (8120, 1104)
    # Preserve the original event state for the independent map probes.
    steps.append("restore returned")
    # X=384 is a door. Check the actual tunnel mouth and the interior separately.
    steps += ["teleport 384 10032 0", "wait 25", "until idle 600", "state inside", "shot inside.png"]
    expected["inside"] = (6880, 96)
    for name, (x, y) in LOCATIONS.items():
        steps.extend([f"teleport {x} {y} 0", "wait 25", "until idle 600", f"state {name}", f"shot {name}.png"])
    expected.update(LOCATIONS)
    # Sample movement across tile boundaries and into the western world limit.
    for name, x, y, direction, end in [
        ("west", 140, 5600, "LEFT", (8, 5599)),
        ("highway", 416, 10032, "RIGHT", (592, 10032)),
        ("street", 2024, 1488, "LEFT", (1848, 1488)),
    ]:
        steps += [f"teleport {x} {y} 0", "wait 25", "until idle 600"]
        for i in range(1, 9):
            steps += [f"16 {direction}", f"shot {name}{i}.png"]
        steps.append(f"state {name}8")
        expected[f"{name}8"] = end

    trace = run(folder, viewport, steps)
    assert "jammies before you go" in trace, viewport
    assert "Tomorrow I, Pokey" in trace and "meteorite." in trace, viewport
    assert re.search(r"STATE pokey .*modes=\[OVERWORLD\] idle=yes", trace), viewport
    assert "scoot off to bed" in trace, viewport
    # Offscreen spawns can leave the picture black but wrap the count
    # when the game clears the map before Ness wakes up.
    for label in ("night_early", "night_late", "woke"):
        assert re.search(rf"^STATE {label} .*ow_enemies=0\b", trace, re.M), (viewport, label, "unexpected enemy count")
    for name in ("night_early", "night_late"):
        with Image.open(folder / f"{name}.png") as night:
            assert night.convert("RGB").getbbox() is None, (viewport, name, "sprite during blackout")
    for label, (x, y) in expected.items():
        assert re.search(rf"STATE {label} .*pos=\({x},{y}\)", trace), (viewport, label, x, y)
    for step in steps:
        if not step.startswith("shot "):
            continue
        scene = Path(step.split()[1]).stem
        with Image.open(folder / f"{scene}.png") as frame:
            assert frame.size == tuple(map(int, viewport.split("x"))), (scene, frame.size)
            x, y = (frame.width - 256) // 2, (frame.height - 224) // 2
            # Left of the world the wide view has scenery where the original has a flat colour.
            left = 128 if scene.startswith("west") else 0
            center = frame.crop((x + left, y, x + 256, y + 224)).convert("RGB").tobytes()
            assert center == original.setdefault(scene, center), (viewport, scene)
            if scene.startswith(("yard_", "home_")) and not any(center):
                assert frame.convert("RGB").getbbox() is None, (viewport, scene, "visible edges during blackout")
            # Also compare the extra world tiles visible in both widest modes.
            if viewport == "496x224" and scene.startswith(("west", "street", "highway", "pan_", "exterior")):
                with Image.open(folder.parent / "432x240" / f"{scene}.png") as wide:
                    shared = wide.crop((0, 8, 432, 232)).convert("RGB")
                    assert frame.crop((32, 0, 464, 224)).convert("RGB").tobytes() == shared.tobytes(), scene
    print(viewport, "framing checks passed")


def check_switches(folder):
    # An F1 aspect request must wait for a map load, even with a room visible.
    for size in SIZES:
        run(
            folder,
            "496x224",
            [
                "restore room",
                "wait 10",
                f"viewport {size}",
                "wait 4",
                f"shot pending-{size}.png",
                "until in:DOOR_TRANSITION 200 LEFT",
                "until idle 450 advance",
                f"shot applied-{size}.png",
                "viewport 496x224",
                "until in:DOOR_TRANSITION 240 LEFT",
                "until idle 650 advance",
                f"shot back-{size}.png",
            ],
        )
        for name, target in [("pending", "496x224"), ("applied", size), ("back", "496x224")]:
            with Image.open(folder / f"{name}-{size}.png") as frame:
                assert frame.size == tuple(map(int, target.split("x"))), (size, name, frame.size)
                if name != "pending":
                    scene = "hall" if name == "applied" else "stairs"
                    with Image.open(folder.parent / target / f"{scene}.png") as fixed:
                        assert frame.convert("RGB").tobytes() == fixed.convert("RGB").tobytes(), (size, name)
    print("Doorway viewport switches passed")


def check_crow_fade(folder, viewport, reference):
    # The backdrop scrolls at a different phase after a surprise attack.
    # Isolate the neutral silhouette from the colored background.
    width, height = map(int, viewport.split("x"))
    x, y = width // 2, height // 2
    brightness = []
    for i in range(8):
        with Image.open(folder / f"crow-fade-{i}.png") as image:
            assert image.size == (width, height)
            sprite = image.convert("RGB").crop((x - 18, y, x + 18, y + 32))
        pixels = sprite.load()
        mask = {}
        for row in range(sprite.height):
            for col in range(sprite.width):
                rgb = pixels[col, row]
                if max(rgb) - min(rgb) < 10:
                    mask[col, row] = rgb
        assert mask == reference.setdefault(("crow-fade", i), mask), (viewport, i)
        if i == 7:
            assert not mask, (viewport, "crow still visible")
        else:
            assert len(mask) > 500, (viewport, i, len(mask))
            brightness.append(mask[18, 14][0])
    a, b, c, d, e, f, g = brightness
    assert a < b < c > d > e > f > g, (viewport, brightness)


def check_battles(folder, viewport, reference):
    for name in ("crow-victory", "snake-loss"):
        victory = name == "crow-victory"
        script = ROOT / "playtest/scripts" / f"{name}.play"
        route = script.read_text(encoding="utf-8").split("state loaded\n", 1)[1]
        # Wider maps can spawn different enemies and give them an opening
        # attack. Normalize at the first command, after real battle entry.
        setup = ["heal", "ehp 0 1"] if victory else ["hp 1 1"]
        steps = ["restore room", "wait 12"]
        for line in route.splitlines():
            if line == "state fight":
                steps.extend([*setup, "rng 123 456"])
            if line.startswith("teleport "):
                # Seed the crows, or one size can have none on the path.
                steps.append("rng 123 456")
            if line == "press A":
                steps.append(f"shot {name}-selected.png")
            if victory and line.startswith("until idle "):
                # This seed misses once. Advance the next attack and damage
                # prompts, then sample the crow turning white and fading out.
                steps += [
                    "until said:missed 900 advance",
                    "until said:attacks 900 advance",
                    "until in:TEXT_PROMPT 100",
                    "press A",
                    "until in:TEXT_PROMPT 150",
                    "press A",
                    "wait 56",
                ]
                for i in range(8):
                    steps += ["wait 4", f"shot crow-fade-{i}.png"]
            if line.startswith("shot "):
                line = f"shot {name}-{line.split()[1]}.png"
            steps.append(line)
            if line.startswith("until battle "):
                steps.append("state entry")
        if not victory:
            steps.extend(["press A", "until idle 5000 advance", "state retry", "shot retry.png"])
        trace = run(folder, viewport, steps)
        assert "STATE entry " in trace, (name, viewport)
        if victory:
            check_crow_fade(folder, viewport, reference)
        else:
            assert re.search(r"STATE retry .*modes=\[OVERWORLD\] idle=yes .*pos=\(8120,1104\)", trace), viewport
            with Image.open(folder / "retry.png") as retry:
                assert retry.size == tuple(map(int, viewport.split("x")))
                assert retry.convert("RGB").getbbox(), viewport
        assert re.search(r"STATE fight .*BATTLE_MENU>SELECTION_MENU", trace), (name, viewport)
        outcome = r"\[OVERWORLD\] idle=yes" if victory else r"\[OVERWORLD>GAME_OVER>DISPLAY_TEXT>SELECTION_MENU\]"
        assert re.search(rf"STATE after .*modes={outcome}", trace), (name, viewport)
        for phase in ("battle", "selected", "result"):
            with Image.open(folder / f"{name}-{phase}.png") as image:
                frame = image.convert("RGB")
            assert frame.size == tuple(map(int, viewport.split("x")))
            x, y = (frame.width - 256) // 2, (frame.height - 224) // 2
            center = frame.crop((x, y, x + 256, y + 224))
            if phase == "result":
                if victory:
                    # The camera follows the actual encounter location.
                    assert center.getbbox(), viewport
                    continue
                # Game Over uses one fixed illustration, never a tiled backdrop.
                sample = center.tobytes()
                frame.paste((0, 0, 0), (x, y, x + 256, y + 224))
                assert frame.getbbox() is None, (viewport, "Game Over outside original frame", frame.getbbox())
            else:
                # Compare the command box and rolling meter frame, excluding
                # the animated background and damage-dependent digits.
                sample = center.crop((0, 0, 256, 64)).tobytes() + center.crop((108, 182, 148, 207)).tobytes()
            assert sample == reference.setdefault((name, phase), sample), (viewport, name, phase)
    print(viewport, "battle checks passed")


def check_targeting(folder, viewport):
    width, height = map(int, viewport.split("x"))
    x, y = width // 2, height // 2
    # With this seed, a second Fobby joins the encounter at 400x224.
    pair = viewport == "400x224"
    target_x = x + 24 if pair else x
    setup = [
        "restore room",
        "wait 12",
        "heal",
        "until idle 300",
        "flag 11 0",
        "rng 123 456",
        "egroup 369",
        "teleport 5128 216 0",
        "wait 20",
        "until battle 600 LEFT",
        "wait 20",
        "until input 1500",
        "heal",
        "press A",
        "wait 22",
        "state target",
    ]
    # A click below the baseline must not confirm a target. Moving onto
    # the right sprite should select the same enemy as pressing Right.
    mouse = [
        f"mouse {target_x + 6} {y + 40} click",
        "wait 10",
        "state below",
        f"mouse {target_x} {y + 20} move",
        "wait 16",
        "text",
        f"mouse {target_x} {y + 20} click",
        "wait 12",
        "state confirmed",
    ]
    trace = run(folder, viewport, setup + mouse)
    assert re.search(r"STATE below .*BATTLE_ENEMY_SELECT\]", trace), viewport
    assert re.search(r"STATE confirmed .*BATTLE>BATTLE_WAIT\]", trace), viewport
    if pair:
        pad = run(folder, viewport, setup + ["press RIGHT", "wait 10", "text", "press A", "wait 6", "state confirmed"])
        for log in (trace, pad):
            assert "To Fobby A" in log and "To Fobby B" in log, log[-1200:]
            assert re.search(r"STATE confirmed .*BATTLE>BATTLE_WAIT\]", log), log[-1200:]
    print(viewport, "enemy targeting passed")


def check_allies(folder, viewport):
    width, height = map(int, viewport.split("x"))
    x, y = (width - 256) // 2, (height - 224) // 2
    setup = [
        "restore room",
        "wait 12",
        "join 2",
        "join 3",
        "join 4",
        "heal",
        "until idle 300",
        "teleport 7558 724 0",
        "wait 25",
        "until idle 600",
        "give 90 1",
        "give 88 2",
        "hp 2 5",
    ]

    def press(*buttons):
        return [cmd for button in buttons for cmd in (f"press {button}", "wait 25")]

    def click(px, py):
        return [f"mouse {x + px} {y + py} click", "wait 25"]

    paula = click(100, 179)
    goods = press("A", "RIGHT", "A")
    finish = ["until idle 900 advance", "state healed"]

    # A hover followed immediately by a click must select Paula's inventory
    # even while its title is being drawn. Consume the first item and reopen it.
    quick = [f"mouse {x + 100} {y + 179} move", "wait 1", *paula]
    trace = run(
        folder,
        viewport,
        setup + goods + quick + click(100, 24) + click(35, 26) + paula + finish + goods + paula + ["text"],
    )
    assert "Paula L1 HP 30/30" in trace and "[Paula]| Teddy bear  Cookie" in trace, trace[-1200:]

    # Crossing Jeff on the way to Paula must not lose the click during redraw.
    cross = [f"mouse {x + 156} {y + 179} move", "wait 1", *paula]
    trace = run(folder, viewport, setup + goods + cross + ["state picked", "text"])
    assert "WIN w2* [Paula]" in trace and "PAUSE_MENU>SELECTION_MENU]" in trace, trace[-1200:]

    # Give Ness's Hamburger to Paula. Check the actual recipient inventory.
    transfer = goods + press("A", "RIGHT", "A", "DOWN", "A") + paula
    trace = run(
        folder,
        viewport,
        setup + transfer + ["until in:SELECTION_MENU 900 advance", "wait 15"] + press("A") + paula + ["text"],
    )
    assert "[Paula]| Cookie  Hamburger" in trace, trace[-1200:]

    # Paula starts with three items. Fill all but the last slot, transfer
    # into it and use the item by clicking the bottom-right Goods cell.
    almost_full = setup + ["give 88 2"] * 10
    reopen = ["until in:SELECTION_MENU 900 advance", "wait 15"] + press("A")
    trace = run(
        folder,
        viewport,
        almost_full + transfer + reopen + paula + ["text"] + click(175, 119) + press("A") + paula + finish,
    )
    assert "[Cookie] " * 11 + "[Hamburger]" in trace, trace[-1600:]
    assert "the Hamburger." in trace and "Paula L1 HP 30/30" in trace.split("STATE healed")[-1], trace[-1200:]

    # With no room left, the sender must keep the item.
    trace = run(folder, viewport, almost_full + ["give 88 2"] + transfer + reopen + click(45, 179) + ["text"])
    assert "too much stuff." in trace and "[Ness]| ATM card  Hamburger" in trace, trace[-1200:]

    # Poo is the only available caster here. Adjacent Lifeup labels must
    # spend 5 and 8 PP respectively, with the same healed recipient.
    for px, remaining in [(185, 30), (200, 27)]:
        trace = run(folder, viewport, setup + press("A", "DOWN", "A") + click(px, 23) + paula + finish)
        assert "Paula L1 HP 30/30" in trace and f"Poo L15 HP 105/105 PP {remaining}/35" in trace, trace[-1200:]
    print(viewport, "Goods, Give and Lifeup checks passed")


def check_routes(folder, viewport):
    routes = {
        "crow-victory": ("after", "OVERWORLD", 1),
        "snake-loss": ("after", "OVERWORLD>GAME_OVER>DISPLAY_TEXT>SELECTION_MENU", 1),
        "onett-guard": ("repeated", "OVERWORLD", 1),
        "onett-family": ("finished", "OVERWORLD", 3),
    }
    for name, (label, modes, count) in routes.items():
        # The unseeded encounter routes rely on ultrawide enemy spawning.
        if viewport != "496x224" and name in ("crow-victory", "snake-loss"):
            continue
        path = ROOT / "playtest/scripts" / f"{name}.play"
        # Replace only the debug save's boot sequence with the bedroom snapshot.
        route = path.read_text(encoding="utf-8").split("state loaded\n", 1)[1]
        steps = ["restore room", "wait 12", *route.splitlines()]
        if name == "onett-family":
            # Declining storage should leave Tracy's gift in Ness's Goods.
            steps += ["press A", "wait 30", "press RIGHT", "wait 30", "press A", "wait 45", "text"]
        trace = run(folder, viewport, steps)
        if name == "onett-guard":
            assert trace.count("STATE question ") == 2, trace[-1500:]
            first, second = trace.split("STATE answer ", 1)
            assert "Just kidding." in first and "You're busy." in second, trace[-1500:]
        elif name == "onett-family":
            assert "Would you answer it?" in trace and "Be careful!" in trace, trace[-1500:]
            assert "MENU w2| >[ATM card] [Cookie]" in trace, trace[-1500:]
        pattern = rf"STATE {label} .*modes=\[{modes}\]"
        if modes == "OVERWORLD":
            pattern += " idle=yes"
        assert len(re.findall(pattern, trace)) == count, (name, trace[-1500:])
        print(viewport, name, "passed")


def check_services(folder, viewport):
    """Start each route from the same disposable bedroom snapshot."""

    def visit(x, y, facing=0):
        return [f"teleport {x} {y} {facing}", "wait 10", "until idle 300"]

    def press(*keys):
        return [step for key in keys for step in (f"press {key}", "wait 40")]

    def menu(mode="SELECTION_MENU"):
        return [f"until in:{mode} 900 advance", "wait 20"]

    start = ["restore room", "wait 12", "flag 11 1"]
    idle = ["until idle 900 advance"]
    party = start + ["join 2", "give 17 1"] + visit(7560, 472)
    equip = party + press("A", "RIGHT", "DOWN", "A", "A", "A")
    trace = run(
        folder,
        viewport,
        equip + ["text"] + press("A") + ["text"] + press("A", "DOWN") + ["text"] + press("A") + ["text"],
    )
    for label in ("Offense:  2  6", "Weapon: Cracked bat", "Offense:  6  2", "Weapon: (Nothing)"):
        assert label in trace, trace[-1600:]
        trace = trace.split(label, 1)[1]
    trace = run(folder, viewport, party + press("A", "RIGHT", "UP", "A", "RIGHT") + ["text"] + press("A") + ["text"])
    assert "[Paula]| Level:" in trace and "PSI Freeze" in trace, trace[-1200:]

    # Buy a Hamburger for $14 in Onett, then sell that same item for $7 in Dusty Dunes.
    purchase = start + visit(7560, 465) + press("A", "A") + menu("STORE_MENU")
    leave = press("RIGHT", "A") + idle
    purchase += press("DOWN", "DOWN", "DOWN", "A") + menu() + leave + ["state bought"]
    sale = visit(7792, 2152) + press("L") + menu() + press("RIGHT", "A") + menu() + ["text"]
    sale += press("RIGHT", "A") + menu() + press("A") + menu() + leave
    trace = run(folder, viewport, purchase + sale + ["state sold"] + press("A", "RIGHT", "A") + ["text"])
    assert re.search(r"STATE bought .*idle=yes .*money=6 ", trace), trace[-1500:]
    assert "ATM card  Hamburger" in trace and "for $7." in trace, trace[-1500:]
    assert re.search(r"STATE sold .*idle=yes .*money=13 ", trace), trace[-1500:]
    assert "MENU w2| >[ATM card]" in trace and "Hamburger" not in trace.split("STATE sold")[-1], trace[-1200:]

    atm = start + visit(7236, 1091, 6) + press("L") + menu()
    atm += press("RIGHT", "A") + menu("NUMBER_SELECT") + press("UP", "UP", "LEFT", "UP", "A") + idle
    atm += ["state deposited", "hpt"] + press("L") + menu() + press("A") + menu("NUMBER_SELECT")
    trace = run(folder, viewport, atm + press("UP", "UP", "UP", "A") + idle + ["state withdrawn", "hpt"])
    for name, cash, bank in (("deposited", 8, 12), ("withdrawn", 11, 9)):
        assert re.search(rf"STATE {name} .*idle=yes .*money={cash} ", trace), trace[-1500:]
        assert re.search(rf"HPT .* bank {bank}\b", trace.split(f"STATE {name} ")[1].split("STATE ")[0]), trace[-1500:]

    # Click Paula's meter in the hospital. The doctor must charge once and revive her.
    w, h = map(int, viewport.split("x"))
    hospital = start + ["join 2", "status 2 1 1", "money 1000"] + visit(6735, 9680)
    hospital += press("A", "A") + menu() + [f"mouse {w // 2 + 28} {h // 2 + 67} click", "wait 40"] + menu()
    trace = run(folder, viewport, hospital + ["state fee"] + press("A") + idle + ["state revived"])
    assert "st=1:unconscious" in trace and "Please pay $180" in trace, trace[-1200:]
    assert re.search(r"STATE revived .*idle=yes .*money=820 ", trace), trace[-1200:]
    after = trace.split("STATE revived ")[1]
    assert "2:Paula L1 HP 30/30" in after and "unconscious" not in after, after
    print(viewport, "Equip, Status, purchase, resale, ATM and hospital passed")


def check_teleport(folder, viewport, reference):
    """Stage only the unlocks and starting location, then cast through the PSI menu."""
    width, height = map(int, viewport.split("x"))
    x, y = (width - 256) // 2, (height - 224) // 2
    start = [
        "restore room",
        "wait 12",
        "flag 11 1",
        "flag 209 1",
        "flag 210 1",
        "learnpsi 1",
        "learnpsi 4",
        "teleport 4000 9300 6",
        "wait 10",
        "until idle 300",
        "press A",
        "wait 45",
        "press DOWN",
        "wait 45",
        "press A",
        "wait 45",
    ]
    alpha = f"mouse {x + 186} {y + 55}"
    beta = f"mouse {x + 202} {y + 55}"
    destination = ["wait 45", "state choosing", "text"]
    # Sample both casts through the fade and first visible arrival frame.
    # Keep the viewport fixed here. The arrival checks below exercise resizing.
    for spell, select, samples in [
        ("alpha", [], (48, 120, 180, 204, 228)),
        ("beta", ["press RIGHT", "wait 45"], (64, 208, 352, 416, 448, 464)),
    ]:
        steps = start + select + ["press A"] + destination + ["press DOWN", "wait 45", "press A"]
        previous = 0
        for frame in samples:
            steps += [f"wait {frame - previous}", f"shot {spell}-{frame}.png"]
            previous = frame
        run(folder, viewport, steps)
        for frame in samples:
            with Image.open(folder / f"{spell}-{frame}.png") as image:
                assert image.size == (width, height)
                center = image.crop((x, y, x + 256, y + 224)).convert("RGB")
            # The pedestrian at the right edge can already be walking on
            # arrival. Exclude just that sprite, keeping Ness and the fade.
            if frame == samples[-1]:
                center.paste((0, 0, 0), (236, 88, 254, 112))
            pixels = center.tobytes()
            assert pixels == reference.setdefault((spell, frame), pixels), (viewport, spell, frame)
            assert (center.getbbox() is None) == (frame == samples[-2]), (viewport, spell, frame)

    # Back out of destination, PSI and pause without charging PP.
    for delay in (1, 2):
        quick = [f"{beta} move", f"wait {delay}", f"{beta} click"]
        cancel = ["press B", "wait 45"] * 3 + ["until idle 300", "state cancelled"]
        trace = run(folder, viewport, start + quick + destination + cancel)
        assert "TELEPORT_MENU>SELECTION_MENU]" in trace and "PP Cost: 8" in trace, trace[-1200:]
        assert re.search(r"STATE cancelled .*idle=yes .*pos=\(4000,9300\)", trace), trace[-1200:]
        assert "PP 10/10" in trace.split("STATE cancelled")[1], trace[-1200:]

    # Compare keyboard, crossing beta to click alpha, and a direct beta click.
    # Request the next F1 size while choosing beta. Only the map load may apply it.
    next_size = SIZES[(SIZES.index(viewport) + 1) % len(SIZES)]
    for cost, select, travel in [
        (2, ["press A"], ["press DOWN", "wait 45", "press A"]),
        (2, [f"{beta} move", "wait 1", f"{alpha} click"], ["press DOWN", "wait 45", "press A"]),
        (
            8,
            ["press RIGHT", "wait 45", f"{alpha} move", "wait 2", f"{beta} click"],
            [f"viewport {next_size}", "shot choosing.png", f"mouse {x + 193} {y + 39} click"],
        ),
        (8, [f"{beta} click"], [f"viewport {next_size}", "shot choosing.png", f"mouse {x + 193} {y + 39} click"]),
    ]:
        arrival = ["wait 45", "state departing", "until idle 1200", "state landed", "shot landed.png"]
        trace = run(folder, viewport, start + select + destination + travel + arrival)
        assert "TELEPORT_MENU>SELECTION_MENU]" in trace and f"PP Cost: {cost}" in trace, trace[-1200:]
        assert "OVERWORLD>TELEPORT]" in trace, trace[-1200:]
        assert re.search(r"STATE landed .*idle=yes .*pos=\(1412,6560\)", trace), trace[-1200:]
        assert f"PP {10 - cost}/10" in trace.split("STATE landed")[1], trace[-1200:]
        if cost == 8:
            with Image.open(folder / "choosing.png") as frame:
                assert frame.size == (width, height), frame.size
        with Image.open(folder / "landed.png") as frame:
            expected = next_size if cost == 8 else viewport
            assert frame.size == tuple(map(int, expected.split("x"))), frame.size
    print(viewport, "Teleport alpha, beta, cancellation and arrival resize passed")


def main():
    with tempfile.TemporaryDirectory(prefix="earthbound-views-") as scratch:
        root = Path(scratch)
        original = {}
        battles = {}
        teleports = {}

        def check_size(viewport):
            check_intro(root / f"intro-{viewport}", viewport, original)
            check_view(root / viewport, viewport, original)
            check_battles(root / viewport, viewport, battles)
            check_targeting(root / viewport, viewport)
            check_allies(root / viewport, viewport)
            check_services(root / viewport, viewport)
            check_teleport(root / viewport, viewport, teleports)
            check_routes(root / viewport, viewport)

        # The sizes share only the pictures they are compared with. The last
        # one also reads the 432x240 files, so it waits for the others.
        with ThreadPoolExecutor(len(SIZES) - 1) as pool:
            list(pool.map(check_size, SIZES[:-1]))
        check_size(SIZES[-1])
        check_switches(root / "496x224")


if __name__ == "__main__":
    main()
