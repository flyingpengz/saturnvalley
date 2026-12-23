"""Run with Debug Saves/locations.srm after setting up the isolated Windows build.

Use --opening instead of a save to test the complete first night on both profiles.
Use --travel to test PSI Teleport without a seed save.
Use --sharks, --mayor, --giant-step, --strong, --twoson, --pencil, --carpainter
or --lilliput with REDUX_PACK for independent scenes. Save-based scenes
include --bus, --winters, --zombies, --underground, --belch,
--desert, --fourside, --dept-store, --moonside, --rama, --monotoly, --rainy-circle, --summers, --museum, --sewer, --pink-cloud, --kraken, --pyramid, --dungeon-man, --deep-darkness, --stonehenge, --tenda-book, --library, --lumine, --fire-spring, --magicant, --meteorite, --giygas, --ending, --unlocks, --return-bus, --book-return, --menus, --equip, --names, --running, --bicycle, --buffs, --teleport and --music.
Uses slot 1 of a scratch copy and the default speaker-label setting. Never
point this at a player profile. Dad's record command writes a real test save.
Set REDUX_PACK to a versioned pack (ebtools/redux_pack.py) to run the Redux
side against it instead of the installed preview.
"""

import array
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
EXE = Path(os.environ.get("REDUX_EXE", ROOT / "port/unix/build/isolated/earthbound.exe"))
LOAD = [
    "until in:SELECTION_MENU 2000 START|-",
    "wait 15",
    "press A",
    "wait 120",
    "press A",
    "wait 120",
    "until idle 1000",
    "wait 30",
    "state loaded",
]
# L talks or checks in both games. Redux (revision 18) also talks with A.
TALK = ["press L", "wait 36"]
# The opening route talks through EarthBound's menu.
MENU_TALK = ["press A", "wait 30", "press A"]
IDLE = ["until idle 2500 advance", "state finished"]
MENU = ["until in:SELECTION_MENU 2000 advance", "wait 15", "text"]
PHONE = ["flag 199 1", "flag 200 1", "flag 73 0", "teleport 664 384 0", "20 UP"] + TALK + MENU


PACK = os.environ.get("REDUX_PACK")
# RDX2 data revision of REDUX_PACK (0 for the installed preview).
REVISION = 0
if PACK:
    _tail = Path(PACK).read_bytes()[-16:]
    if _tail[:8] == b"SVRDX2\0\0":
        REVISION = int.from_bytes(_tail[8:12], "little")
# Upstream definitions/flags.ccs: key item and Tools menu flags that only the
# pinned Redux build sets (FLG_KEY_ITEMS 781 to FLG_POO_KI 787).
REDUX_ONLY_FLAGS = range(781, 788)


def story_flags(digests, game):
    """Digest hex with flags only Redux uses cleared, for comparing routes."""
    if game != "redux" or not PACK:
        return digests
    out = []
    for digest in digests:
        data = bytearray.fromhex(digest)
        for flag in REDUX_ONLY_FLAGS:
            data[(flag - 1) // 8] &= ~(1 << ((flag - 1) % 8))
        out.append(data.hex())
    return out


def run(folder, game, name, steps, titles=(), *, boot=LOAD, audio=None):
    script = folder / f"{game}-{name}.play"
    script.write_text("\n".join(boot + steps) + "\n", encoding="ascii")
    pack = ["--pack", PACK] if PACK and game == "redux" else []
    record = ["--record-paused", "--record-audio", audio] if audio else []
    proc = subprocess.run(  # noqa: S603
        [EXE, "--game", game, "--headless", "--no-mods", *pack, *record, "--input", script],
        cwd=folder,
        capture_output=True,
        text=True,
        timeout=120
        if "state ambush" in steps
        or name
        in (
            "lilliput",
            "pink-cloud",
            "kraken",
            "pyramid",
            "deep-darkness",
            "lumine",
            "fire-spring",
            "milky-well",
            "boss-loss",
            "magicant",
            "meteorite",
            "giygas",
            "ending",
            "book-return",
        )
        else 45,
    )
    trace = proc.stdout + proc.stderr
    script.with_suffix(".log").write_text(trace, encoding="utf-8")
    checked = trace
    if "state resume" in steps and "STATE resume" in trace:
        # From the Sound Stone on, Coil Snake battles and a wandering resident
        # (NPC 129) can stop a walk early; the walks resume and the states
        # below check the waypoints.
        head, tail = trace.split("STATE resume", 1)
        checked = head + re.sub(r"UNTIL TIMEOUT after \d+ frames.*", "", tail)
    assert not proc.returncode and not re.search(
        r"ERR |TIMEOUT|WARNING|FATAL|WARN: unknown (script ID|callroutine)", checked
    ), script
    assert len(re.findall(r"STATE finished .*idle=yes", trace)) == steps.count("state finished"), script
    labels = re.findall(r"WIN w1\*? \[(.*?)\]", trace)
    if "teleport 664 384 0" in steps:
        assert ("[Call]" if REVISION >= 17 else "[Call:]") in trace, script
    expected = list(titles) if game == "redux" or name.startswith("travel-") else []
    assert list(dict.fromkeys(labels)) == expected, (script, labels)
    print(game, name, "passed")
    return trace


def menu_key(game):
    """Redux opens the main menu with X from revision 18."""
    return "X" if game == "redux" and REVISION >= 18 else "A"


def name_all(steps):
    """Reach Don't Care on Redux's naming keyboard (revision 16), one row lower.

    Five cursor moves, as on EarthBound's, keep the random numbers in step.
    """
    if REVISION < 16:
        return list(steps)
    moves = ["press DOWN", "press UP 2", "press LEFT", "press RIGHT"]
    return [move for step in steps for move in (moves if step == "press DOWN 5" else [step])]


def opening_route(game, folder, save, first_fight=False, rescue=False):
    # Start at file select with empty SRAM, pick default names and walk
    # through both doors. The first conversation with Mom sends Ness upstairs.
    save.write_bytes(bytes(32768))
    source = (ROOT / "playtest/scripts/new-game.play").read_text(encoding="utf-8")
    naming = [
        cmd.strip()
        for line in source.split("---", 1)[1].splitlines()
        if line.strip() and not line.startswith("#")
        for cmd in line.split(";")
    ]
    if game == "redux":
        naming = name_all(naming)
    stairs = [
        "until in:DOOR_TRANSITION 200 LEFT",
        "until idle 450 advance",
        "state hall",
        "until in:DOOR_TRANSITION 240 LEFT",
        "until idle 650 advance",
        "state stairs",
        "31 DOWN+RIGHT",
        "200 RIGHT",
    ]
    talk = TALK if menu_key(game) == "X" else MENU_TALK
    opening = naming + ["state bedroom"] + stairs + talk + ["wait 130", "text"] + IDLE
    to_door = ["36 UP+RIGHT"]
    if talk is TALK:  # the shorter talk moves the family, who can block the hall
        to_door = ["until x>7757 900 RIGHT", "until y<337 200 UP+RIGHT"]
    opening += [*stairs, *to_door, "until in:DOOR_TRANSITION 100 RIGHT", "until idle 300", "state yard", "digest"]
    # Reuse the controller-only hill climb. Sample the active speaker at each
    # conversation before auto-advancing. Do not inject flags, items or teleports.
    route = ROOT / "playtest/scripts/onett-meteor.play"
    for line in route.read_text(encoding="ascii").splitlines():
        if line.startswith("shot "):
            continue
        opening.append(line)
        if opening[-len(MENU_TALK) :] == MENU_TALK:
            opening[-len(MENU_TALK) :] = [*talk, "wait 75", "text"]
        if line in ("state pokey", "state woke"):
            opening.append("digest")
    opening += stairs[:6] + ["digest", "31 DOWN+RIGHT", "200 RIGHT", "state knocking", "wait 215", "text"]
    opening += [
        "until in:SELECTION_MENU 2400 advance",
        "wait 15",
        "text",
        "state choice",
        "press A",
        "wait 100",
        "text",
        "until idle 3000 advance",
        "state accepted",
        "digest",
    ]
    titles = ["Mom", "Porky"]
    if first_fight:
        route = ROOT / "playtest/scripts/redux-first-fight.play"
        opening.extend(route.read_text(encoding="ascii").splitlines())
        titles.append("King")
    if rescue:
        route = ROOT / "playtest/scripts/redux-picky.play"
        opening.extend(route.read_text(encoding="ascii").splitlines())
    trace = run(folder, game, "opening", opening, titles, boot=LOAD[:2])
    if first_fight:
        journey = trace.split("STATE accepted", 1)[1]
        home, outside = journey.split("STATE departure", 1)
        assert "Weapon: Cracked bat" in home and "Offense:  6" in home
        assert "Porky joins you" in home and "deposited $30" in home
        approach, combat = outside.split("STATE fight", 1)
        assert "enemy Runaway Dog" in approach and "You engage the Runaway Dog" in approach
        battle, result = combat.split("STATE victory", 1)
        assert "BATTLE_MENU" in battle and "Runaway Dog hp=21/21" in battle
        for event in ("Ness attacks!", "King", "became tame!", "Ness gained 4 exp.", "Lifeup"):
            assert event in battle, event
        assert "modes=[OVERWORLD] idle=yes input=1" in result and "battle=0" in result
        assert re.search(r"PARTY 1:Ness L2 HP \d+/\d+ PP \d+/\d+", result)

    if rescue:
        climb, summit = trace.split("STATE summit", 1)
        assert "I'm outta here!" in climb
        reunion, meteor = summit.split("STATE rescued", 1)
        assert "Picky joins you." in reunion
        assert " | 6:" in meteor.split("NEAR", 1)[0]
        assert "Buzz Buzz now joins you." in meteor
        assert re.search(r"STATE descent .*idle=yes input=1 .*music=114 ", meteor)
        encounter, safe = meteor.split("STATE ambush", 1)[1].split("STATE safe", 1)
        assert "Starman Junior was defeated!" in encounter and "Ness gained 16 exp." in encounter
        assert "That Starman Junior was a" in encounter
        assert "unknown script ID 895 " not in trace
        assert "modes=[OVERWORLD] idle=yes input=1" in safe.splitlines()[0]
        assert " | 6:" in safe.splitlines()[1]
        arrival, family = safe.split("STATE returned", 1)[1].split("STATE family", 1)
        assert "pos=(7368,872)" in arrival.splitlines()[0]
        assert " | 5:" in arrival.splitlines()[1] and " | 6:" in arrival.splitlines()[1]
        assert "A pesky toilet fly!" in arrival
        assert "modes=[OVERWORLD] idle=yes input=1" in family.splitlines()[0]
        party = family.splitlines()[1]
        assert party.startswith("PARTY 1:Ness ") and " | " not in party
        farewell, morning = family.split("STATE dawn", 1)
        assert "Giant Step" in farewell and "to the Key items." in farewell
        assert "pos=(2400,352)" in morning.splitlines()[0] and "music=46 " in morning.splitlines()[0]
        keys, resumed = morning.split("STATE resume", 1)
        assert "| Key Items" in keys and "Ness touched the Sound" in keys
        assert re.search(r"STATE playing .*?>SOUND_STONE\]", keys)
        assert "modes=[OVERWORLD] idle=yes input=1 pos=(2400,352)" in resumed.splitlines()[0]
        trail, streets = resumed.split("STATE downtown", 1)
        assert "Coil Snake became tame!" in trail
        assert re.search(r"STATE library .*idle=yes input=1 pos=\(220[89],928\)", trail)
        assert "Here's a map." in trail and "Town map" in trail and "to the Key items." in trail
        assert re.search(r"STATE shortcut .*modes=\[OVERWORLD>TOWN_MAP\]", trail)
        assert re.search(r"STATE menu .*modes=\[OVERWORLD>PAUSE_MENU", trail)
        # Revision 12 NPC headers move the resident who used to stop Ness.
        outside, street = ("2144,9[0-9][0-9]", "224[0-9],117[0-9]") if REVISION >= 12 else ("2144,930", "2130,1174")
        for stage in ("closed", "mapped"):
            assert re.search(rf"STATE {stage} .*idle=yes input=1 pos=\({outside}\)", trail)
        assert re.search(rf"pos=\({street}\)", streets.splitlines()[0])
        assert "You look so helpless." in streets and "npc134 " in streets
        assert re.search(r"STATE onett .*idle=yes input=1 .*music=46 .*battle=0 ", streets)
    for stage, pos in (
        ("bedroom", "8120,1106"),
        ("finished", "8120,1104"),
        ("yard", "2656,344"),
        ("pokey", "2137,252"),
        ("woke", "8120,1104"),
        ("accepted", "7759,366"),
    ):
        assert re.search(rf"STATE {stage} .*idle=yes .*pos=\({pos}\)", trace), (game, stage)
    for stage, pos in (("hall", "7656,1000"), ("stairs", "7472,336")):
        assert len(re.findall(rf"STATE {stage} .*idle=yes .*pos=\({pos}\)", trace)) == 3, stage
    assert re.search(r"STATE knocking .*PROCESS_INTERACTION.*\nPARTY .*\nNEAR .*npc22 ", trace)
    assert re.search(r"STATE choice .*SELECTION_MENU.*\nPARTY .*\nNEAR .*npc17 ", trace)
    name = "Porky" if game == "redux" else "Pokey"
    assert f"Tomorrow I, {name}," in trace and "meteorite." in trace
    assert "MENU w1| >[Yes] [No]" in trace and "good buddy!" in trace
    if game == "redux":
        assert "WIN w1* [Mom]| @Welcome home" in trace
        assert "WIN w1* [Porky]| Won't YOU help me find" in trace
    flags = re.findall(r"^DIGEST flags=([0-9a-f]+)", trace, re.M)
    assert len(flags) == len(set(flags)) == 5
    return flags


def check_giant_step(trace):
    battle, victory = trace.split("STATE win ", 1)
    assert "NEAR npc209 " in battle and "You finally got here." in battle
    assert "ENEMIES [0] Titanic Ant hp=235/235 [1] Black Antoid hp=34/34 [2] Black Antoid hp=34/34" in battle
    assert "Titanic Ant became tame!" in battle and "Ness gained 685 exp." in battle
    cave, outside = victory.split("STATE entrance ", 1)
    assert "idle=yes input=1" in cave.splitlines()[0] and "npc209 " not in cave
    assert "FLAG 190 = 1" in cave
    recording, summit = outside.split("STATE summit ", 1)
    assert "Sound Stone recorded" in recording and "the melody of the Giant Step." in recording
    assert "idle=yes input=1" in summit.splitlines()[0]
    for flag in (182, 449, 450):
        assert f"FLAG {flag} = 0" in cave and f"FLAG {flag} = 1" in summit


def check_strong(trace):
    blocked, station = trace.split("STATE captain ", 1)
    for npc in (177, 178, 179, 180):
        assert f"npc{npc} " in blocked
    assert re.search(r"STATE stop .*idle=yes input=1 pos=\(1664,1992\)", blocked)

    offer, retry = station.split("STATE declined ", 1)
    assert "npc71 " in offer and "WIN w1* [Captain Strong]" in offer
    assert "want to go to Twoson?" in offer and "little mister." in offer
    assert "BATTLE_SCRIPTED" not in offer and "idle=yes input=1" in retry.splitlines()[0]
    declined, training = retry.split("STATE cop1 ", 1)
    assert "FLAG 105 = 0" in declined and "FLAG 449 = 1" in declined
    cops, boss = training.split("STATE strong ", 1)
    assert cops.count("ENEMIES [0] Cop hp=75/75") == 4
    assert cops.count("The Cop turned back to normal!") == 4
    assert "going to call for my boss!" in cops

    radio, exit_scene = boss.split("STATE released ", 1)
    assert "ENEMIES [0] Captain Strong hp=140/140" in radio
    assert "Captain Strong was defeated!" in radio and "Ness gained 492 exp." in radio
    assert "open the road to" in radio and "Strong out..." in radio
    assert "idle=yes input=1" in exit_scene.splitlines()[0]
    flags, road = exit_scene.split("STATE cleared ", 1)
    assert "FLAG 105 = 1" in flags
    for flag in (38, 39, 449, 450):
        assert f"FLAG {flag} = 0" in flags
    assert not re.search(r"npc(?:177|178|179|180) ", road)
    assert "pos=(1664,1960)" in road.splitlines()[0]
    end = re.search(r"STATE beyond .*idle=yes input=1 pos=\(\d+,(\d+)\)", road)
    assert end and int(end[1]) > 2008


def check_twoson(trace):
    entrance, apple = trace.split("STATE apple ", 1)
    before, arrival = entrance.split("STATE arrived ", 1)
    assert "FLAG 210 = 0" in before
    assert "pos=(1120,5936) dir=DOWN music=128 " in arrival.splitlines()[0]
    assert "FLAG 210 = 1" in arrival and "MENU w5| >[Twoson]" in arrival

    food, paid = apple.split("STATE invested ", 1)
    mouse, phone = paid.split("STATE phone ", 1)
    assert "MENU w2| >[Cookie] [Cookie]" in food
    assert "FLAG 551 = 1" in mouse and "FLAG 112 = 1" in mouse and "FLAG 294 = 1" in mouse
    receiver, orange = phone.split("STATE offer ", 1)
    assert "FLAG 82 = 1" in receiver and "FLAG 294 = 0" in receiver

    short, funded = orange.split("STATE orange ", 1)
    assert "FLAG 117 = 0" in short and "FLAG 550 = 0" in short
    assert "FLAG 117 = 1" in funded and "FLAG 550 = 1" in funded
    assert "MENU w2| [Cookie] >[Suporma]" in funded
    for name in ("invested", "phone", "short", "funded", "twice", "song"):
        cash = 199 if name == "short" else 100
        assert re.search(rf"STATE {name} .*idle=yes input=1 .*money={cash} ", trace), name

    card = "58" + "00" * 13
    gift = "58cc" + "00" * 12
    inventories = re.findall(r"^DIGEST .*?items=1:([0-9a-f]+)", trace, re.M)
    assert inventories == [card, card, card, gift, gift, card], inventories


def check_lilliput(trace):
    rescue, mole = trace.split("STATE mole ", 1)
    check_carpainter(rescue)
    assert "FLAG 191 = 0" in rescue and "FLAG 183 = 0" in rescue
    fight, victory = mole.split("STATE victory ", 1)
    assert "npc451 " in fight and "Mondo Mole hp=498/498" in fight
    assert "Mondo Mole became tame!" in fight
    exit_path, steps = victory.split("STATE steps ", 1)
    assert "FLAG 191 = 1" in exit_path and "FLAG 183 = 0" in exit_path
    recording, healed = steps.split("STATE melody ", 1)
    assert "pos=(3096,8104)" in recording and "FLAG 183 = 0" in recording
    assert "Sound Stone recorded" in recording and "the melody of the Lilliput" in recording
    recovery, gate = healed.split("STATE gate ", 1)
    assert "FLAG 183 = 1" in recovery
    for member in ("1:Ness", "2:Paula"):
        hp = rf"{member} L\d+ HP (\d+)/(\d+)"
        current, maximum = re.search(hp, recording).groups()
        assert int(current) < int(maximum)
        assert re.search(hp, recovery).groups() == (maximum, maximum)

    school, reunion = gate.split("STATE inside ", 1)
    assert "pos=(7720,7528)" in school and "FLAG 12 = 0" in school
    dialogue, home = reunion.split("STATE father ", 1)
    assert "npc217 " in dialogue and "Oh Paula!" in dialogue
    assert "Dad, don't worry about me." in dialogue
    assert "idle=yes input=1" in home and "2:Paula " in home
    assert "FLAG 12 = 1" in home and "FLAG 611 = 1" in home


def check_carpainter(trace):
    first, rejected = trace.split("STATE rejected ", 1)
    assert "FLAG 86 = 0" in first and "Mr. Carpainter attacked!" not in first
    assert "idle=yes input=1 pos=(3752,8120)" in rejected.splitlines()[0]
    cabin, badge = rejected.split("STATE badge ", 1)
    assert "FLAG 744 = 1" in cabin and "FLAG 68 = 0" in cabin
    assert re.search(r"STATE walked .*idle=yes", cabin) and not re.search(r"STATE walked .* bars=", cabin)
    assert "npc436 " in cabin and "this Franklin badge" in cabin
    challenge, fight = badge.split("STATE fight ", 1)
    assert "FLAG 86 = 1" in challenge and "FLAG 45 = 1" in challenge
    assert "reflected by the Franklin" in challenge and "Mr. Carpainter attacked!" in challenge
    victory, won = fight.split("STATE won ", 1)
    assert "Mr. Carpainter turned back to normal!" in victory and "Key to the cabin" in victory
    reward, door = won.split("STATE lock ", 1)
    assert "FLAG 68 = 1" in reward and "FLAG 44 = 1" in reward and "FLAG 45 = 0" in reward
    unlock, party = door.split("STATE rescued ", 1)
    assert ">[Key to the cabin]" in unlock and "Paula joined you." in unlock
    assert "idle=yes input=1" in party and "2:Paula L1 " in party
    for flag in (13, 198, 321, 689, 483):
        assert f"FLAG {flag} = 1" in party


def check_pencil(trace):
    setup, blocked = trace.split("STATE blocked ", 1)
    for flag in (743, 284, 111, 42):
        assert f"FLAG {flag} = 0" in setup
    call, town = blocked.split("STATE called ", 1)
    assert "pos=(4643,1408)" in call and "NEAR npc450 (+5,-8)" in call
    assert "FLAG 111 = 1" in call and "Hello... this is the Apple Kid." in call
    assert "pos=(3624,7104)" in town.splitlines()[0]
    park, keys = town.split("STATE eraser ", 1)
    for flag in (42, 339, 341):
        assert f"FLAG {flag} = 1" in park
    assert "npc336 " in park and "finally the Pencil eraser" in park
    use, cleared = keys.split("STATE erased ", 1)
    assert "FLAG 83 = 1" in use and ">[Key Items]" in use and ">[Pencil eraser]" in use
    assert "Ness used the Pencil eraser." in use and "was erased!" in use
    statue, path = cleared.split("STATE through ", 1)
    for flag in (284, 482, 83):
        assert f"FLAG {flag} = 1" in statue
    assert "pos=(4655,1373)" in path.splitlines()[0]
    cave, village = path.split("STATE village ", 1)
    assert "STATE cave " in cave and "pos=(4888,2504)" in cave
    assert "idle=yes input=1 pos=(3536,7584)" in village and "FLAG 743 = 1" in village


SCENE_TITLES = {
    "sharks": ["Frank Fly"],
    "mayor": ["B.H. Pirkle"],
    "giant-step": [],
    "strong": ["Captain Strong"],
    "lilliput": ["Mr. Carpainter", "Paula"],
    "carpainter": ["Mr. Carpainter", "Paula"],
    "pencil": ["Apple Kid"],
    "twoson": ["Ness", "Apple Kid", "Orange Kid"],
    "everdred": ["Everdred"],
    "bus": ["Nice"],
    "zombies": [],
    "underground": [],
    "winters": ["Dr. Andonuts", "Jeff"],
    "belch": [],
    "desert": ["Gerardo Montague"],
    "fourside": ["Miss Fake"],
    "dept-store": ["Dept. Store Spook", "Everdred"],
    "moonside": [],
    "rama": ["Talah Rama"],
    "rainy-circle": [],
    "museum": [],
    "kraken": [],
    "pyramid": [],
    "dungeon-man": [],
    "deep-darkness": [],
    "stonehenge": [],
    "tenda-book": [],
    "library": [],
    "menus": [],
    "equip": [],
    "names": [],
    "running": [],
    "bicycle": [],
    "buffs": [],
    "teleport": [],
    "music": [],
    "lumine": ["Mystery Rock"],
    "fire-spring": [],
    "magicant": [],
    "meteorite": ["Dr. Andonuts"],
    "giygas": ["Paula"],
    "ending": ["Paula", "Mom"],
    "book-return": ["Paula"],
    "return-bus": [],
    "unlocks": [],
    "pink-cloud": [],
    "sewer": [],
    "summers": ["Jill"],
    "monotoly": ["Electra", "Paula", "Geldegarde Monotoly"],
}


def check_everdred(trace):
    setup, house = trace.split("STATE house ", 1)
    for flag in (12, 611, 66, 612, 624):
        assert f"FLAG {flag} = 1" in setup
    assert "FLAG 749 = 0" in setup and "FLAG 85 = 0" in setup
    talk, rest = house.split("STATE suitcase ", 1)
    assert "NEAR npc254 " in talk and "2:Paula " in talk
    assert "give you this suitcase." in talk and "Suitcase of bills" in talk
    assert "FLAG 85 = 1" in rest.split("STATE lucky ", 1)[0]
    lucky, rest = rest.split("STATE lucky ", 1)[1].split("STATE pass ", 1)
    assert "npc329 " in lucky and "Hey, ya came with Paula!" in lucky
    assert "Backstage pass" in lucky
    passed, rest = rest.split("STATE ticket ", 1)
    assert "FLAG 553 = 1" in passed and "FLAG 484 = 1" in passed
    ticket, rest = rest.split("STATE lobby ", 1)
    assert "NEAR npc226 " in ticket and ">[Backstage pass]" in ticket
    assert "You're just in time to see the" in ticket
    assert "FLAG 549 = 1" in rest.split("STATE hall ", 1)[0]
    hall, rest = rest.split("STATE hall ", 1)[1].split("STATE show ", 1)
    assert "Theater's Soul Men comin' at" in hall and "the Runaway Brothers!" in hall
    show, rest = rest.split("STATE manager ", 1)
    assert re.match(r"frame=\d+ modes=\[OVERWORLD\] idle=yes input=1 pos=\(6752,8584\)", show)
    assert "FLAG 319 = 1" in show and "FLAG 751 = 0" in show
    manager, paid = rest.split("STATE paid ", 1)
    assert "NEAR npc253 " in manager and ">[Suitcase of bills]" in manager
    assert "Yipes!  You surprised me." in manager and "Brothers are free to leave." in manager
    assert "This little nipper took us from" in manager
    assert re.match(r"frame=\d+ modes=\[OVERWORLD\] idle=yes input=1 ", paid)
    for flag, value in ((119, 1), (309, 1), (624, 0)):
        assert f"FLAG {flag} = {value}" in paid


def playtest_saves():
    """The owner's 36 EarthBound playtest saves (git-ignored).

    SV_PLAYTEST_SAVES overrides; otherwise playtest/saves in this checkout or,
    from a worktree, in the main checkout beside the shared .git folder.
    """
    if os.environ.get("SV_PLAYTEST_SAVES"):
        return Path(os.environ["SV_PLAYTEST_SAVES"])
    here = ROOT / "playtest/saves"
    if here.is_dir():
        return here
    common = subprocess.check_output(["git", "rev-parse", "--git-common-dir"], cwd=ROOT, text=True).strip()  # noqa: S607
    return (ROOT / common).resolve().parent / "playtest/saves"


# Scenes that start from one of the owner's saves (slot 1) instead of a blank
# save with hand-set flags: real levels, items and story progress.
SCENE_SAVES = {
    "bus": "earthbsave10-ToThreed",
    "zombies": "earthbsave12-Zombies",
    "winters": "earthbsave11-Winters",
    "underground": "earthbsave13-Undergrnd",
    "belch": "earthbsave14-BelchBase",
    "desert": "earthbsave15-Desert",
    "fourside": "earthbsave16-Fourside",
    "dept-store": "earthbsave18-DeptStore",
    "moonside": "earthbsave19-Moonside",
    "rama": "earthbsave20-TarahRama",
    "kraken": "earthbsave27-Kraken",
    "pyramid": "earthbsave28-Scaraba",
    "dungeon-man": "earthbsave29-DungeonM",
    "deep-darkness": "earthbsave30-DeepDark",
    "stonehenge": "earthbsave31-StonehBase",
    "tenda-book": "earthbsave31-StonehBase",
    "library": "earthbsave31-StonehBase",
    "menus": "earthbsave31-StonehBase",
    "equip": "earthbsave32-LumineHall",
    "names": "earthbsave32-LumineHall",
    "running": "earthbsave32-LumineHall",
    "bicycle": "earthbsave32-LumineHall",
    "buffs": "earthbsave32-LumineHall",
    "teleport": "earthbsave32-LumineHall",
    "music": "earthbsave32-LumineHall",
    "lumine": "earthbsave32-LumineHall",
    "fire-spring": "earthbsave33-FireSpring",
    "magicant": "earthbsave34-Magicant",
    "meteorite": "earthbsave35-Onett",
    "giygas": "earthbsave36-CavePast",
    "ending": "earthbsave36-CavePast",
    "book-return": "earthbsave36-CavePast",
    "return-bus": "earthbsave16-Fourside",
    "unlocks": "earthbsave05-Twoson",
    "pink-cloud": "earthbsave26-Dalaam",
    "sewer": "earthbsave25-Sewer",
    "museum": "earthbsave24-Museum",
    "summers": "earthbsave23-Summers",
    "rainy-circle": "earthbsave22-RainyCircle",
    "monotoly": "earthbsave21-Monotoli",
}


def check_bus(trace):
    saved, rest = trace.split("STATE nice ", 1)
    # Debug save 10: real levels, Paula in the party, the band freed.
    assert "1:Ness L24 " in saved and "2:Paula L19 " in saved
    assert "FLAG 309 = 1" in saved and "FLAG 747 = 0" in saved
    # An EarthBound save: Redux's Key items menu is off (flag 781), so key
    # items stay in Goods as in EarthBound.
    assert "FLAG 781 = 0" in saved
    nice, rest = rest.split("STATE board ", 1)
    assert "npc320 " in nice and "Let's go to Threek!" in nice and ">[Yes]" in nice
    assert "Get on the bus!" in nice
    board, ride = rest.split("STATE ride ", 1)
    assert "Okay, guys, here we go!" in board and "Get out of my way!" in board
    assert "Look for us to be singing at" in board
    assert re.match(r"frame=\d+ modes=\[OVERWORLD\] idle=yes input=1 pos=\(5533,9388\)", ride)
    assert "FLAG 747 = 1" in ride and "FLAG 309 = 0" in ride
    # The arrival unlocks Threek for PSI Teleport.
    assert "FLAG 211 = 0" in saved and "FLAG 211 = 1" in ride


def check_zombies(trace):
    saved, rest = trace.split("STATE tent ", 1)
    # Debug save 12: out of the Threek prison with Jeff, Boogey Tent ahead.
    assert "1:Ness L26 " in saved and "2:Paula L21 " in saved and "3:Jeff L14 " in saved
    assert "FLAG 49 = 1" in saved and "FLAG 69 = 0" in saved
    battle, rest = rest.split("STATE won ", 1)
    assert "@Gaaoooorrgg!!!" in battle and "@Boogey Tent trapped you!" in battle
    assert "@Boogey Tent was defeated!" in battle
    won, rest = rest.split("STATE street ", 1)
    assert "FLAG 69 = 1" in won and "FLAG 675 = 0" in won and "FLAG 552 = 0" in won
    # Leaving the hotel onto the main street rings Apple Kid (hotspot 1).
    street, rest = rest.split("STATE called ", 1)
    assert "@Hello, this is Apple Kid." in street and "It's called <Zombie Paper,>" in street
    called, rest = rest.split("STATE paper ", 1)
    assert "FLAG 675 = 1" in called
    # The Mach Pizza man hands it over. EarthBound saves keep Key items off,
    # so this is the legacy give that cleared its receiver (see redux_give_char).
    assert "@(Ness got" in called and "the Zombie paper.)" in called
    paper, rest = rest.split("STATE tent_inside ", 1)
    assert "FLAG 552 = 1" in paper
    inside, rest = rest.split("STATE placed ", 1)
    assert re.match(r"frame=\d+ modes=\[OVERWORLD\] idle=yes input=1 pos=\(8125,10104\)", inside)
    assert "@Ness placed the Zombie paper" in inside
    placed, captured = rest.split("STATE captured ", 1)
    assert "FLAG 124 = 1" in placed
    assert "@Welcome to the Threek" in placed and "Yes  No" in placed and "@Have a nice stay." in placed
    # Overnight the zombies stick to the paper and leave Threek.
    assert re.match(r"frame=\d+ modes=\[OVERWORLD\] idle=yes input=1 pos=\(7496,9432\)", captured)
    for flag, value in ((124, 0), (125, 1), (780, 1)):
        assert f"FLAG {flag} = {value}" in captured, flag


def check_underground(trace):
    saved, ladder = trace.split("STATE ladder ", 1)
    assert "1:Ness L26 " in saved and "2:Paula L22 " in saved and "3:Jeff L16 " in saved
    for flag in (603, 213, 131):
        assert f"FLAG {flag} = 0" in saved
    fight, path = ladder.split("STATE won ", 1)
    assert "npc590 " in fight and "Mini Barf hp=616/616" in fight
    assert ">[Auto Fight]" in fight and "The Mini Barf was defeated!" in fight
    falls, valley = path.split("STATE valley ", 1)
    assert "FLAG 603 = 1" in falls and "pos=(6328,2344)" in falls
    arrival, saturn = valley.split("STATE password ", 1)
    assert "pos=(208,7952)" in arrival and "FLAG 213 = 1" in arrival
    talk, done = saturn.split("STATE informed ", 1)
    assert "npc739 " in talk and "@Password?" in talk and "stand still," in talk
    assert "idle=yes input=1" in done and "FLAG 131 = 1" in done


def check_winters(trace):
    saved, lab = trace.split("STATE lab ", 1)
    assert "PARTY 3:Jeff L7 " in saved and "FLAG 781 = 0" in saved
    assert "FLAG 127 = 0" in saved and "FLAG 14 = 0" in saved
    talk, flight = lab.split("STATE ready ", 1)
    assert "How about a donut?" in talk and "Stonehenge?" in talk and "Sky Walker." in talk
    reunion, joined = flight.split("STATE joined ", 1)
    assert "FLAG 127 = 1" in reunion and "your friend... okay?" in reunion
    assert "Jeff joined you." in reunion
    party, jail = joined.split("STATE door ", 1)
    assert "1:Ness L25 " in party and "2:Paula L21 " in party and "3:Jeff L7 " in party
    assert "FLAG 14 = 1" in party and "FLAG 47 = 1" in party
    goods, opened = jail.split("STATE open ", 1)
    assert "FLAG 541 = 0" in goods and ">[Bad key machine]" in goods
    assert "@Jeff used" in goods and "the Bad key machine." in goods
    assert "@The door opened." in goods and "FLAG 541 = 1" in opened
    assert "idle=yes input=1 pos=(6416,9704)" in opened.split("STATE beyond ", 1)[1]


def ness_inventory(trace):
    return [bytes.fromhex(items) for items in re.findall(r"^DIGEST .*?items=1:([0-9a-f]+)", trace, re.M)]


def check_desert(trace):
    saved, offer = trace.split("STATE gerardo ", 1)
    assert "FLAG 137 = 0" in saved and "FLAG 214 = 0" in saved
    talk, fed = offer.split("STATE fed ", 1)
    assert "npc760 " in talk and ">[Large pizza]" in talk and "If I find the gold" in talk
    before, after = ness_inventory(trace)
    assert before[3] == 0x61 and after == before[:3] + before[4:] + bytes(1)
    tunnel, arrival = fed.split("STATE fourside ", 1)
    for flag in (137, 54, 55):
        assert f"FLAG {flag} = 1" in tunnel
    assert "FLAG 608 = 0" in tunnel
    assert "idle=yes input=1 pos=(2240,5104)" in arrival and "FLAG 214 = 1" in arrival


def check_fourside(trace):
    saved, office = trace.split("STATE office ", 1)
    assert "FLAG 137 = 1" in saved and "FLAG 214 = 1" in saved
    for flag in (174, 607, 72):
        assert f"FLAG {flag} = 0" in saved
    debt, mine = office.split("STATE debt ", 1)
    assert "This band owes me a million" in debt
    setup, *encounters = mine.split("STATE mole")
    assert "FLAG 607 = 1" in setup and "FLAG 174 = 1" in setup
    assert len(encounters) == 5
    for index, npc in enumerate((831, 832, 833, 837, 838), 1):
        encounter, result = encounters[index - 1].split(f"STATE won{index} ", 1)
        assert f"npc{npc} " in encounter and "Guardian Digger hp=386/386" in encounter
        assert "The Guardian Digger became tame!" in encounter
        assert f"FLAG {276 + index} = 1" in result
        assert f"FLAG 72 = {int(index == 5)}" in result
    assert "advantage of being third!" in encounters[-1]
    cleared, bridge = mine.split("STATE bridge ", 1)
    for flag in (282, 492, 272):
        assert f"FLAG {flag} = 1" in cleared
    assert "FLAG 90 = 0" in cleared and "FLAG 54 = 0" in cleared and "FLAG 55 = 0" in cleared
    reward, desk = bridge.split("STATE pay ", 1)
    assert "Diamond instead." in reward and "FLAG 90 = 1" in reward and "FLAG 272 = 0" in reward
    refused, accepted = desk.split("STATE side ", 1)
    assert ">[Diamond]" in refused and "Bring it closer!" in refused and "FLAG 146 = 0" in refused
    payment, free = accepted.split("STATE free ", 1)
    assert ">[Diamond]" in payment and "rip up this contract" in payment and "are free!" in payment
    assert "idle=yes input=1" in free and "FLAG 146 = 1" in free and "FLAG 594 = 1" in free
    received, kept, paid = ness_inventory(trace)
    assert received == kept and kept[-1] == 0xB6 and paid == kept[:-1] + bytes(1)


def check_department_store(trace):
    saved, lobby = trace.split("STATE lobby ", 1)
    assert "2:Paula L35 " in saved and "FLAG 146 = 1" in saved
    for flag in (776, 57, 139):
        assert f"FLAG {flag} = 0" in saved
    shopping, dark = lobby.split("STATE dark ", 1)
    assert "pos=(4716,6704)" in shopping and "pos=(4940,6832)" in shopping
    assert "4th floor office..." in shopping
    fight, won = dark.split("STATE won ", 1)
    for flag in (57, 776, 555):
        assert f"FLAG {flag} = 1" in fight
    assert "1:Ness " in fight and "3:Jeff " in fight and "2:Paula " not in dark
    assert "Dept. Store Spook hp=610/610" in fight and ">[Auto Fight]" in fight
    assert "Dept. Store Spook was defeated!" in fight and "Monotoly..." in fight
    office, lit = won.split("STATE lit ", 1)
    assert "FLAG 57 = 0" in office and "FLAG 139 = 1" in office and "FLAG 776 = 1" in office
    assert "FLAG 556 = 1" in office and "FLAG 497 = 1" in office
    exit_path, street = lit.split("STATE street ", 1)
    assert "music=28 " in exit_path and "FLAG 555 = 0" in exit_path
    assert "FLAG 556 = 0" in street and "FLAG 145 = 0" in street
    check, bar = street.split("STATE bar ", 1)
    assert "@No problem here." in check and "music=57 " in check
    noise, thief = bar.split("STATE thief ", 1)
    assert "loud noise outside" in noise and "FLAG 60 = 1" in noise
    speech, clue = thief.split("STATE clue ", 1)
    assert "npc952 " in speech and "At the bar, check... behind..." in speech
    assert "idle=yes input=1" in clue and "FLAG 145 = 1" in clue and "FLAG 60 = 0" in clue


def check_moonside(trace):
    saved, cafe = trace.split("STATE cafe ", 1)
    assert "FLAG 139 = 1" in saved and "FLAG 776 = 1" in saved
    assert "FLAG 145 = 1" in saved and "FLAG 75 = 0" in saved
    bottles, warp = cafe.split("STATE checked ", 1)
    assert "music=57 " in bottles and "@???" in bottles
    inside, city = warp.split("STATE city ", 1)
    assert "pos=(6512,4920) dir=DOWN music=50 " in inside
    assert "idle=yes input=1 pos=(7352,3824)" in city
    assert "1:Ness " in city and "3:Jeff " in city and "2:Paula " not in city

    before, guard = city.split("STATE guard ", 1)
    for flag in (165, 63, 774):
        assert f"FLAG {flag} = 0" in before
    blocked, invisible = guard.split("STATE invisible ", 1)
    assert "gold tooth." in blocked and "FLAG 774 = 1" in blocked and "FLAG 63 = 0" in blocked
    refusal, acceptance = invisible.split("STATE refused ", 1)
    assert "Can ya'll see me?" in refusal and "Ya'll can't?" in refusal
    answer, partner = acceptance.split("STATE partner ", 1)
    assert "FLAG 165 = 0" in answer and "Moonsidian" in answer and "FLAG 165 = 1" in answer
    hotel, revisit = partner.split("STATE return ", 1)
    assert "pos=(6472,6480)" in hotel and "follow ya'll." in hotel
    allowed, impostor = revisit.split("STATE impostor ", 1)
    assert "Huzzah!" in allowed and "FLAG 63 = 1" in allowed
    revealed, statue = impostor.split("STATE statue ", 1)
    assert "I am not Monotoly!" in revealed and "FLAG 631 = 1" in revealed
    encounter, battle = statue.split("STATE fight ", 1)
    assert "golden statue" in encounter
    victory, room = battle.split("STATE returned ", 1)
    assert "Mani Mani Devil hp=860/860" in victory and ">[Auto Fight]" in victory
    assert "Mani Mani Devil stopped moving!" in victory and "illusion device was" in victory
    check_fourside_return(room)


def check_fourside_return(room):
    assert "idle=yes input=1 pos=(4848,5024)" in room and "2:Paula " not in room
    call, cafe = room.split("STATE cafeagain ", 1)
    for flag in (75, 59, 776):
        assert f"FLAG {flag} = 1" in call
    assert "Hello, this is Apple Kid." in call and "Gourmet Tofu" in call
    exit_path, street = cafe.split("STATE street ", 1)
    assert "FLAG 376 = 1" in exit_path and "FLAG 591 = 1" in exit_path
    assert "pos=(2584,3856)" in street and "npc968 " in street
    arrival, monkey = street.split("STATE monkey ", 1)
    assert "FLAG 591 = 0" in arrival and "FLAG 592 = 1" in arrival
    speech, done = monkey.split("STATE directions ", 1)
    assert "Talah Rama just finished" in speech and "It's Careless Express." in speech
    assert "Strawberry tofu" in speech and "FLAG 592 = 0" in done and "FLAG 745 = 1" in done
    assert "idle=yes input=1" in done and "1:Ness " in done and "3:Jeff " in done


def check_rama(trace):
    saved, first = trace.split("STATE first ", 1)
    assert "FLAG 451 = 0" in saved and "FLAG 452 = 0" in saved
    sandwich, second = first.split("STATE second ", 1)
    assert ">[Skip sandwich]" in sandwich and "FLAG 451 = 1" in sandwich
    lunch, pencil = second.split("STATE pencil ", 1)
    assert ">[Picnic lunch]" in lunch and "FLAG 452 = 1" in lunch
    assert "FLAG 516 = 0" in lunch and "FLAG 554 = 0" in lunch
    statue, rama = pencil.split("STATE rama ", 1)
    assert "Ness used the Pencil eraser." in statue and "FLAG 516 = 1" in statue
    gift, teacher = rama.split("STATE teacher ", 1)
    assert "the Tofu machine." in gift and "FLAG 554 = 1" in gift
    # Compare the two owners' actual inventory slots across both trades and the reward.
    before, traded, fed, reward = re.findall(r"^DIGEST .*?items=1:([0-9a-f]+),3:([0-9a-f]+)", trace, re.M)
    assert before[1].endswith("e0") and traded == (before[0], before[1][:-2] + "00")
    assert traded[0].endswith("b85d") and fed == (traded[0][:-2] + "00", traded[1])
    assert reward == (fed[0][:-2] + "8b", fed[1])
    cave, outside = teacher.split("STATE outside ", 1)
    assert "FLAG 614 = 1" in cave and "FLAG 764 = 1" in cave and "FLAG 275 = 0" in cave
    road, demo = outside.split("STATE demo ", 1)
    assert "FLAG 614 = 0" in road and "FLAG 615 = 1" in road
    lesson, learned = demo.split("STATE learned ", 1)
    assert "I went to Fourside" in lesson and "Ness learned how to use PSI" in lesson
    assert "going home now." in lesson
    assert "idle=yes input=1 pos=(1284,10008)" in learned
    assert "FLAG 275 = 1" in learned and "FLAG 615 = 0" in learned and "FLAG 613 = 0" in learned


def check_monotoly(trace):
    maid, access = trace.split("STATE access ", 1)
    assert "FLAG 59 = 1" in maid and "FLAG 142 = 0" in maid and "Tofu machine." in maid
    assert "FLAG 362 = 0" in maid and "FLAG 776 = 1" in maid
    elevator, robot = access.split("STATE robot ", 1)
    assert "FLAG 59 = 0" in elevator and "FLAG 142 = 1" in elevator
    before, after = re.findall(r"^DIGEST .*?items=1:([0-9a-f]+),3:([0-9a-f]+)", trace, re.M)
    assert before[1][16:18] == "8b"  # Jeff's ninth slot
    assert after == (before[0], before[1][:16] + before[1][18:] + "00")
    assert "office on the 48th floor." in elevator and "FLAG 350 = 1" in elevator
    battle, won = robot.split("STATE won ", 1)
    assert "Clumsy Robot hp=962/962" in battle and ">[Auto Fight]" in battle
    assert "It was the Runaway Five!" in battle and "Clumsy Robot stopped moving!" in battle
    hall, office = won.split("STATE office ", 1)
    assert "FLAG 362 = 1" in hall and "FLAG 318 = 1" in hall
    reunion, rescued = office.split("STATE rescued ", 1)
    assert "I give up!  I really do!" in reunion and "You finally made it here!" in reunion
    assert "FLAG 15 = 0" in reunion and "I'm sorry I kidnapped Paula." in reunion
    party, stolen = rescued.split("STATE stolen ", 1)
    assert "2:Paula L35 HP 134/134 PP 125/125 | 3:Jeff L38" in party
    assert "FLAG 15 = 1" in party and "FLAG 776 = 0" in party and "FLAG 672 = 0" in party
    assert "Spankety-spankety!" in party
    offer, rest = stolen.split("STATE prayer ", 1)
    prayer, bus = rest.split("STATE curb ", 1)
    assert "FLAG 672 = 1" in offer and "We can take you to Threek in" in offer
    assert "idle=yes input=1 pos=(5912,5992)" in prayer
    assert "FLAG 318 = 0" in prayer and "FLAG 317 = 1" in prayer and "FLAG 143 = 1" in prayer
    boarding, arrival = bus.split("STATE threek ", 1)
    assert "npc960 " in boarding and "npc994 " in boarding
    assert "on to Threek!" in boarding and "See you later and good luck!" in boarding
    stop, flight = arrival.split("STATE ship ", 1)
    assert "idle=yes input=1 pos=(5446,9436)" in stop
    assert "FLAG 317 = 0" in stop and "FLAG 48 = 1" in stop and "FLAG 11 = 0" in stop
    repair, lab = flight.split("STATE lab ", 1)
    assert "npc482 " in repair and "not too tough to fix." in repair and "lab in Winters." in repair
    assert "idle=yes input=1 pos=(7824,2888)" in lab and "3:Jeff L38" in lab
    assert "FLAG 48 = 0" in lab and "FLAG 630 = 1" in lab and "FLAG 748 = 0" in lab


def check_rainy_circle(trace):
    loaded, boss = trace.split("STATE boss ", 1)
    assert "FLAG 192 = 0" in loaded and "FLAG 184 = 0" in loaded
    challenge, battle = boss.split("STATE battle ", 1)
    assert "npc676 " in challenge and "This is the fourth" in challenge
    fight, victory = battle.split("STATE victory ", 1)
    assert "Shrooom! hp=1700/1700" in fight and "Shrooom! became tame!" in fight
    cave, sanctuary = victory.split("STATE beyond ", 1)
    assert "FLAG 192 = 1" in cave and "FLAG 184 = 0" in cave
    recording, rest = sanctuary.split("STATE melody ", 1)
    healed, doctor = rest.split("STATE doctor ", 1)
    assert "idle=yes input=1 pos=(208,3848)" in recording and "FLAG 184 = 0" in recording
    assert "Sound Stone recorded" in recording and "the melody of the Rainy" in recording
    assert "idle=yes input=1" in healed and "FLAG 184 = 1" in healed
    injured = recording.split("STATE injured ", 1)[1]
    assert re.findall(r"HP (\d+)/", injured) == ["50", "40", "30"]
    party = re.findall(r"(\d+):\w+ L\d+ HP (\d+)/(\d+) PP \d+/(\d+)", healed)
    assert [member[0] for member in party] == ["1", "2", "3"]
    targets = " ".join(f"{who}:{maximum}/{pp}" for who, _, maximum, pp in party)
    assert f"HPT {targets} exp" in recording
    assert all(current == maximum for _, current, maximum, _ in party), party
    assert "FLAG 215 = 0" in healed and "FLAG 748 = 0" in healed
    talk, ready = doctor.split("STATE ready ", 1)
    assert "npc615 " in talk and "I finished remodeling the Sky" in talk
    assert "You can leave for Summers" in talk
    approach, launch = ready.split("STATE launch ", 1)
    assert "idle=yes input=1" in approach
    ship, beach = launch.split("STATE beach ", 1)
    assert "npc623 " in ship and "npc621 " in ship
    assert "idle=yes input=1 pos=(5056,3152)" in beach
    assert "FLAG 748 = 1" in beach and "FLAG 215 = 1" in beach and "FLAG 11 = 0" in beach


def check_sewer(trace):
    saved, rest = trace.split("STATE lobby ", 1)
    assert "FLAG 58 = 1" in saved and "FLAG 140 = 1" in saved
    assert all(f"FLAG {flag} = 0" in saved for flag in (194, 186, 768))
    lobby, rest = rest.split("STATE admitted ", 1)
    assert "money=56255 " in lobby and "pay 5 dollars each" in lobby
    admitted, gallery = rest.split("STATE dinosaur ", 1)
    assert "money=56235 " in admitted and "FLAG 768 = 1" in admitted
    talk, rest = gallery.split("STATE spoon ", 1)
    assert "Please come back again to" in talk and "alone..." in talk
    spoon, rest = rest.split("STATE manhole ", 1)
    assert "npc909 " in spoon
    manhole, rest = rest.split("STATE sewer ", 1)
    assert "idle=yes input=1 pos=(5608,6888)" in manhole
    ladder, rest = rest.split("STATE bottom ", 1)
    assert "pos=(5152,544)" in ladder and "ladder-stairs" in ladder
    bottom, rest = rest.split("STATE boss ", 1)
    assert "idle=yes input=1 pos=(5152,647)" in bottom
    challenge, rest = rest.split("STATE fight ", 1)
    assert "npc995 " in challenge and "This is the fifth" in challenge
    battle, rest = rest.split("STATE victory ", 1)
    assert "Plague Rat of Doom hp=1827/1827" in battle and "Plague Rat of Doom became tame!" in battle
    victory, rest = rest.split("STATE hill ", 1)
    assert "FLAG 194 = 1" in victory and "FLAG 186 = 0" in victory
    hill, melody = rest.split("STATE melody ", 1)
    assert "idle=yes input=1 pos=(3952,4096)" in hill and "FLAG 904 = 0" in hill
    assert "Sound Stone recorded" in hill and "the melody of Magnet Hill." in hill
    assert "idle=yes input=1" in melody and "FLAG 186 = 1" in melody

    chest, rest = melody.split("STATE carrot ", 1)
    received, reopened = rest.split("STATE reopened ", 1)
    assert "FLAG 781 = 0" in chest and "Rabbits'" in chest and "carrot" in chest
    expected = [bytearray(items) for items in scene_inventory(chest)]
    recipient = next(items for items in expected if 0 in items)
    recipient[recipient.index(0)] = 0xFD
    assert "empty" in received
    for segment in (received, reopened):
        assert "FLAG 904 = 1" in segment and "idle=yes input=1" in segment
        assert scene_inventory(segment) == expected

    before, gate = reopened.split("STATE rabbits ", 1)
    assert "FLAG 652 = 0" in before
    refusal, rest = gate.split("STATE wrong ", 1)
    assert "rabbits blocking your way." in refusal and ">[Hieroglyph copy]" in refusal
    assert "That won't move the rabbits." in refusal
    use, rest = rest.split("STATE used ", 1)
    assert "FLAG 652 = 0" in use and scene_inventory(use) == expected
    assert ">[Rabbits' carrot]" in use and "@Ness used" in use and "the Rabbits' carrot." in use
    assert "disappeared all at once!" in use
    opened, rest = rest.split("STATE clear ", 1)
    assert "FLAG 652 = 1" in opened
    clear, cave = rest.split("STATE cave ", 1)
    for statue in ("npc1107", "npc1108", "npc1109"):
        assert statue in refusal and statue in use and statue not in clear
    assert scene_inventory(clear) == scene_inventory(chest)
    assert "idle=yes input=1 pos=(4328,7344)" in cave


def scene_states(trace):
    parts = re.split(r"^STATE (\w+) ", trace, flags=re.M)
    return dict(zip(parts[1::2], parts[2::2]))


def check_stonehenge(trace):
    states = scene_states(trace)
    loaded = states["loaded"]
    assert "pos=(8026,2912)" in loaded
    for flag in (379, 154, 52, 219):
        assert f"FLAG {flag} = 1" in loaded
    assert "FLAG 155 = 0" in loaded and "FLAG 299 = 0" in loaded
    statue = states["statue"]
    assert "npc671 " in statue and "very large iron eraser" in statue
    assert ">[Eraser eraser]" in statue and "@Ness used" in statue
    assert "the Eraser eraser." in statue and "eraser statue disappeared" in statue
    assert "FLAG 299 = 1" in states["erased"] and "npc671 " not in states["erased"]
    before = scene_inventory(loaded)
    assert 0xD2 in before[0] and scene_inventory(states["erased"]) == before
    assert "pos=(6488,6062)" in states["beyond"] and "surface=0x00" in states["beyond"]

    assert "npc670 " in states["capsules"] and "npc658 " not in states["capsules"]
    assert "pos=(7960,4744)" in states["chamber"]
    assert "npc672 " in states["boss"] and "UNDERESTIMATE US." in states["boss"]
    battle = states["battle"]
    assert "Starman Deluxe hp=1400/1400" in battle
    assert ">[Pencil rocket x20]" in battle and "20 Pencil rockets!" in battle
    assert "Starman Deluxe was defeated!" in battle and "base ceased functioning." in battle
    for flag in (434, 70, 126, 51, 55, 766, 538):
        assert f"FLAG {flag} = 0" in loaded and f"FLAG {flag} = 1" in states["won"]
    assert "npc672 " not in states["clear"]
    assert "pos=(7912,6120)" in states["rescued"] and "npc670 " not in states["rescued"]
    assert "npc658 " in states["rescued"] and "npc668 " in states["rescued"]
    assert "<Overcoming Shyness>" in states["apple"] and "returned it to the Onett" in states["apple"]
    assert "library." in states["apple"] and "FLAG 766 = 0" in states["library"]
    assert "start on the Phase" in states["doctor"] and "Distorter" in states["doctor"]

    saturn = states["saturn"]
    assert "FLAG 644 = 0" in saturn and "a Saturn ribbon." in saturn
    expected = [bytearray(items) for items in scene_inventory(saturn)]
    expected[0][expected[0].index(0)] = 0xDC
    for stop in ("ribbon", "repeat"):
        assert "FLAG 644 = 1" in states[stop] and scene_inventory(states[stop]) == expected
    assert "Rescued." in states["ribbon"] and "Saturn ribbon" not in states["ribbon"]
    assert "idle=yes input=1" in states["repeat"]


def check_tenda_book(trace, owner, name):
    states = scene_states(trace)
    before = scene_inventory(trace.split("STATE elder ", 1)[0])
    assert before[owner].count(0xA4) == 1 and 0xD3 not in before[owner]
    elder = states["elder"]
    assert ">[Shyness book]" in elder and "Everyone talks much now." in elder
    # The give text reads the owner and slot that the trade left in memory.
    assert f"@({name} got" in elder and "the Tendakraut.)" in elder
    assert "Null" not in elder
    traded = states["traded"]
    assert "FLAG 155 = 1" in traded and "FLAG 92 = 0" in traded and "FLAG 728 = 1" in traded
    expected = [bytearray(items) for items in before]
    expected[owner].remove(0xA4)
    expected[owner].insert(13, 0xD3)
    assert scene_inventory(traded) == expected
    assert "idle=yes input=1" in states["free"]


def check_menus(trace):
    """Main menu, Key Items, Tools, the field buttons and all of Jeff's battle tools."""

    def part(start, end):
        return trace.split(f"STATE {start} ", 1)[1].split(f"STATE {end} ", 1)[0]

    # An EarthBound save keeps its key items and tools in Goods.
    assert "MENU w0| >[Goods] [Equip] [PSI] [Status]\n" in trace.split("STATE flagged ", 1)[0]
    menus = part("flagged", "left")
    assert "MENU w0| >[Goods] [Equip] [PSI] [Status] [Key Items] [Tools]" in menus
    assert "WIN w2* [Key items]| ATM card  Sound Stone" in menus and "MENU w61| >[Use] [Help!]" in menus
    assert "TEXT w1|  <ATM card>" in menus and "[Status] >[Key Items] [Tools]" in menus
    assert "MENU w2| >[Spy kit] [Slime generator]" in menus and "TEXT w1|  <Shield killer>" in menus
    assert "[Status] [Key Items] >[Tools]" in menus
    assert "modes=[OVERWORLD] idle=yes" in trace.split("STATE left ", 1)[1].splitlines()[0]
    # Using a key item leaves the menu.
    assert "machine and insert the card." in part("left", "used")
    assert "modes=[OVERWORLD] idle=yes" in trace.split("STATE used ", 1)[1].splitlines()[0]
    # A with nothing in front is silent; Start shows HP/PP and Select the map.
    assert "TEXT " not in part("used", "nothing")
    assert "modes=[OVERWORLD] idle=yes" in trace.split("STATE nothing ", 1)[1].splitlines()[0]
    assert "OVERWORLD>HPPP_DISPLAY" in trace.split("STATE hppp ", 1)[1].splitlines()[0]
    assert "modes=[OVERWORLD] idle=yes" in trace.split("STATE closed ", 1)[1].splitlines()[0]
    assert "OVERWORLD>TOWN_MAP" in trace.split("STATE map ", 1)[1].splitlines()[0]
    battle = trace.split("STATE fight ", 1)[1]
    assert "MENU w2| >[Spy kit]" in part("paralyzed", "able") and "Slime" not in part("paralyzed", "able")
    for tool, text in {
        "Spy kit": "@Jeff spies on",
        "Slime generator": "the Slime generator!",
        "Shield killer": "Shield killer!",
        "Counter-PSI unit": "Counter-PSI unit!",
        "Neutralizer": "@The effects of PSI on",
        "Defense shower": "@Poo's defense",
        "HP-sucker": "@Drained",
        "Hungry HP-sucker": "Hungry HP-sucker!",
        "Bazooka": "the Bazooka!",
        "Heavy bazooka": "the Heavy bazooka!",
        "Tofu machine": "the Tofu machine!",
    }.items():
        turn = battle.split(f"> {tool}\n", 1)[1].split("STATE turn ", 1)[0]
        assert text in turn, tool
    assert "[Heavy bazooka]\n" in battle.split("> delivered\n", 1)[1]


# Where Redux's save keeps the names: 7 bytes each, in the padding of a block.
SAVE_NAMES = 1203 + 0x30


def saved_names(block):
    fields = [block[SAVE_NAMES + 7 * i :][:7].split(b"\0")[0] for i in range(4)]
    return ["".join(chr(c - 0x30) for c in field) for field in fields]


def saved_food(block):
    """Letters 7-10 are byte 93 of the first four characters."""
    return "".join(chr(c - 0x30) for c in (*block[74:80], *block[598 : 598 + 4 * 95 : 95]) if c not in (0, 0xFF))


def name_party(data, names, food):
    """Write names into both copies of file 1 as upstream's save does, and a food."""
    data = bytearray(data)
    for at in (0, 1280):
        block = data[at : at + 1280]
        for i, name in enumerate(names):
            block[SAVE_NAMES + 7 * i : SAVE_NAMES + 7 * i + 7] = bytes(ord(c) + 0x30 for c in name).ljust(7, b"\0")
        letters = bytes(ord(c) + 0x30 for c in food).ljust(10, b"\0")
        block[74:80] = letters[:6]
        block[598 : 598 + 4 * 95 : 95] = letters[6:]
        words = [int.from_bytes(block[i : i + 2], "little") for i in range(32, 1280, 2)]
        xor = 0
        for word in words:
            xor ^= word
        block[28:32] = (sum(block[32:]) & 0xFFFF).to_bytes(2, "little") + xor.to_bytes(2, "little")
        data[at : at + 1280] = block
    return bytes(data)


def check_bicycle(folder, boot):
    """multichar_bike.ccs: a full party rides, and the next member takes over from an unconscious leader."""
    # The bicycle is the 13th item in Ness's bag.
    ride = ["aux GOODS", "wait 30", "press A", "wait 15"]
    ride += ["press DOWN", "wait 6"] * 6
    ride += ["press A", "wait 20", "press A", "until idle 600 advance", "wait 20"]
    # Mushroomized in a battle on the bicycle: everyone gets off afterwards.
    steps = ["flag 11 0", "heal", "teleport 864 8480 4", "wait 30", "give 176 1", *ride, "state ride", "ents"]
    steps += ["egroup 369", "until battle 90 LEFT", "wait 20", "until input 1500", "status 1 2 1"]
    steps += ["ehp 0 1", "ehp 1 1", "ehp 2 1", "press RIGHT 2", "wait 5", "press A", "until idle 9000 advance"]
    steps += ["state mushroom", "ents", "status 1 2 0", "egroup off", "flag 11 1"]
    # Poison takes the first three leaders in turn. Then Poo gets off.
    steps += ["teleport 2024 1488 6", "wait 60", *ride, "wait 60", "state still", "60 RIGHT", "state sped"]
    for char in (1, 2, 3):
        steps += [f"hp {char} 5", f"status {char} 1 5", "wait 260", "until idle 900 advance", "wait 20"]
        steps += [f"state leader{char}", "ents"]
    steps += ["press A", "until in:BICYCLE_DISMOUNT 60 -", "until idle 600 advance", "wait 20", "state off", "ents"]
    steps += ["40 LEFT", "state walking"]
    trace = run(folder, "redux", "bicycle", steps, boot=boot)
    states = dict(re.findall(r"^STATE (\w+) (.*)$", trace, re.M))

    def sprites(name):
        after = trace.split(f"STATE {name} ", 1)[1].split("STATE ", 1)[0]
        return [int(n) for n in re.findall(r"^ENT 2[4-7] script=2 sprite=(\d+) ", after, re.M)]

    # Sprites 477 to 480 are the bicycle with a sidecar, one for each leader.
    assert sprites("ride") == [477, 2, 3, 4] and "walk=3" in states["ride"], trace[-3000:]
    assert sprites("mushroom") == [1, 2, 3, 4] and "walk=3" not in states["mushroom"], trace[-3000:]
    assert sprites("leader1") == [1, 478, 3, 4], trace[-3000:]
    assert sprites("leader2") == [1, 2, 479, 4], trace[-3000:]
    assert sprites("leader3") == [1, 2, 3, 480], trace[-3000:]
    assert sprites("off") == [1, 2, 3, 4] and "walk=3" not in states["off"], trace[-3000:]
    assert "Poo got off the bike" in trace, trace[-3000:]
    x = {name: int(re.search(r"pos=\((\d+),", line)[1]) for name, line in states.items()}
    # 60 frames at 1.93 pixels; EarthBound's bicycle covers 108.
    assert 112 <= x["sped"] - x["still"] <= 118, x
    assert x["walking"] < x["off"], x


def check_buffs(folder, boot):
    """offense_defense_psi_buff.ccs, expanded_spy_action.ccs and better_condiment_search.ccs."""

    def keys(*names):
        return [step for name in names for step in (f"press {name}", "wait 12")]

    defend = [*keys("RIGHT", "DOWN", "A"), "wait 25"]
    steps = ["flag 11 0", "heal", "teleport 864 8480 4", "wait 30", "egroup 369", "until battle 90 LEFT"]
    steps += ["wait 20", "until input 1500", "ehp 0 240"]
    for row in (1, 2):  # Paula: PSI, Assist, then Offense up or Defense down. Jeff: Spy kit.
        steps += [f"state round{row}", *defend, *keys("DOWN", "A", "DOWN", "DOWN", "A"), *keys("DOWN") * row]
        steps += [*keys("A"), "wait 10", *keys("A"), "wait 20", *keys("DOWN", "A", "A"), "wait 20"]
        steps += [*keys("A"), "wait 20", *defend, "until input 3000 A*|-", "wait 20"]
    trace = run(folder, "redux", "buffs", steps, boot=boot)
    up, down = trace.split("STATE round1 ", 1)[1].split("STATE round2 ", 1)
    # Fobby has 98 offense, 84 defense and 5 speed. One step is an eighth.
    assert "Offense up" in up and "went up by 30!" in up, up[-3000:]
    assert re.search(r"@Offense is 98!|Offense is 98!", up) and "@Defense is 84!" in up, up[-3000:]
    assert up.index("@Defense is 84!") < up.index("@Speed is 5!"), up[-3000:]
    assert "went down by 10!" in down and "@Defense is 74!" in down and "@Speed is 5!" in down, down[-3000:]

    # Extended_PSI_Animations.ccs: Ness's Lifeup draws green rings after the usual flash.
    steps = ["flag 11 0", "heal", "teleport 864 8480 4", "wait 30", "egroup 369", "until battle 90 LEFT", "wait 20"]
    steps += ["until input 1500", "hp 1 50", *keys("DOWN", "A", "DOWN", "A", "A", "A", "A"), "wait 20"]
    steps += [*defend * 3, "until said:Lifeup 3000 A*|-", "wait 30"]
    for i in range(12):
        steps += [f"shot rings{i}.png", "wait 8"]
    trace = run(folder, "redux", "rings", steps, boot=boot)
    green = []
    for i in range(12):
        with Image.open(folder / f"rings{i}.png") as image:
            colors = image.convert("RGB").getcolors(1 << 24)
        green.append(sum(count for count, (r, g, b) in colors if g > 120 and g > 2 * r and g > 3 * b / 2))
    assert sum(500 < count < 20000 for count in green) >= 3, (green, trace[-2000:])

    # PSI caramel with a salt packet first in the bag: sugar suits it, delisauce suits
    # everything, and without either of them the salt is used.
    for second, used, taste in (
        (119, "Sugar packet", "It was pretty good."),
        (126, "Jar of delisauce", "It was pretty good."),
        (118, "Salt packet", "It didn't taste very good."),
    ):
        steps = ["flag 11 1", "teleport 2024 1488 6", "wait 60", "pp 1 20", "give 124 1", f"give {second} 1"]
        steps += ["aux GOODS", "wait 40", "press A", "wait 15", *["press DOWN", "wait 10"] * 2, "press A"]
        steps += ["wait 25", "press A", "wait 30", "press A", "until idle 1500 advance"]
        trace = run(folder, "redux", f"condiment{second}", steps, boot=boot)
        assert f"the {used}" in trace and "the PSI caramel." in trace and taste in trace, trace[-3000:]

    # The last item in the bag: a Lucky sandwich, then the Piggy nose below a truffle.
    last = ["aux GOODS", "wait 40", "press A", "wait 15", *["press DOWN", "wait 10"] * 6, "press A", "wait 25"]
    last += ["press A", "wait 30"]
    for a, b, effect in (
        (1107, 2511, r"recovered\s+2\d PP!|recovered\s+1\d PP!"),
        (13437, 30681, "168 PP!"),
        (37, 96, "HP"),
    ):
        steps = ["flag 11 1", "teleport 2024 1488 6", "wait 60", f"rng {a} {b}", "hp 1 100", "pp 1 20"]
        steps += ["give 226 1", *last, "press A", "until idle 1500 advance"]
        trace = run(folder, "redux", f"sandwich{a}", steps, boot=boot)
        eaten = " ".join(re.findall(r"^TEXT w1\| (.*)$", trace, re.M))
        assert "the Lucky sandwich." in eaten and re.search(effect, eaten), trace[-3000:]
    steps = ["flag 11 1", "teleport 5088 7090 0", "wait 60", "give 162 1", *last, "until idle 900 advance"]
    trace = run(folder, "redux", "truffle", steps, boot=boot)
    assert "smell of the Magic truffle." in trace and "It must be right" in trace, trace[-3000:]


def check_teleport(folder, boot):
    """The whole party teleports, also led by Paula, out of a crowd, into a wall or not at all."""
    field = "teleport 4000 9300 6"
    park = "teleport 1312 7104 2"  # Burglin Park froze upstream before teleport_hardlock_fix.ccs
    for name, start, leave, page, choice, landing, order in (
        ("alpha", field, [], 0, "A", "2028,1488", "2:.* 3:.* 4:"),
        ("beta", field, ["status 1 1 1", "hp 1 0"], 2, "A", "2027,1488", "3:.* 4:.* 1:"),
        ("diamond", field, ["status 1 1 2"], 2, "A", "2027,1488", "3:.* 4:.* 1:"),
        ("wall", "teleport 2024 1488 0", [], 0, "A", "2024,1425", "2:.* 3:.* 4:"),
        ("park", park, ["status 1 1 1", "hp 1 0"], 2, "A", "1273,7112", "3:.* 4:.* 1:"),
        ("cancel", field, [], 0, "B", "4000,9300", "2:.* 3:.* 4:"),
    ):
        steps = ["flag 11 1", start, "wait 60", *leave, *(["30 LEFT"] if leave else [])]
        steps += ["press X", "wait 50", "press DOWN", "wait 15", "press A", "wait 50"]
        steps += ["press RIGHT", "wait 40"] * page + (["press A", "wait 45"] if not page else [])
        steps += ["press DOWN", "wait 15"] * 2 + ["press A", "wait 45", "text", f"press {choice}", "wait 45"]
        steps += ["press B", "wait 30"] * 3 if choice == "B" else []
        steps += ["until idle 1500", "state landed", "20 UP", "20 LEFT", "state walked"]
        titles = ["Poo"] if page else ["Ness"]
        trace = run(folder, "redux", "teleport-" + name, steps, titles, boot=boot)
        assert "MENU w5| >[Onett] [Twoson]" in trace, trace[-3000:]
        landed, walked = trace.split("STATE landed ", 1)[1].split("STATE walked ", 1)
        assert f"idle=yes input=1 pos=({landing})" in landed and "party_status=" not in landed, (name, landed)
        assert re.search("FOLLOW " + order, landed), (name, landed)
        assert f"pos=({landing})" not in walked, (name, walked)


def loudness(path):
    """Peak level of each second of a 60 fps, 534 samples per frame recording."""
    data = path.read_bytes()
    samples = array.array("h", data[44:] if data[:4] == b"RIFF" else data)
    second = 60 * 534 * 2
    return [max(map(abs, samples[i : i + second])) for i in range(0, len(samples) - second + 1, second)]


def check_music(folder, boot):
    """Songs loop, return after a battle, and still play after the final battle's static."""
    # The order of the final battle: death, static, silence, then a new song.
    songs = ((190, 300), (75, 300), (182, 600), (0, 120), (1, 600))
    steps = ["wait 60", "record on"]
    for song, frames in songs:
        steps += [f"music {song}", f"wait {frames}"]
    wav = folder / "static.wav"
    trace = run(folder, "redux", "static", steps, boot=boot, audio=wav)
    level = loudness(wav)
    assert "SPC700" not in trace, trace[-1000:]
    assert level[21] < 50 and min(level[27:]) > 1000, level

    # Sound 127 is Redux's own, for its extra PSI animations. EarthBound's is empty.
    wav = folder / "sound.wav"
    steps = ["wait 60", "music 61", "wait 60", "music 0", "wait 120", "record on", "wait 60", "sfx 127", "wait 120"]
    run(folder, "redux", "sound", steps, boot=boot, audio=wav)
    level = loudness(wav)
    assert level[0] < 50 and max(level[1:]) > 1000, level

    # This song is far shorter than this, so it has to loop.
    wav = folder / "loop.wav"
    trace = run(folder, "redux", "loop", ["record on", "music 61", "wait 10800"], boot=boot, audio=wav)
    level = loudness(wav)
    assert "SPC700" not in trace and min(level[5:]) > 300, (level, trace[-1000:])

    # Battle music starts, and the map's song returns after winning.
    steps = ["flag 11 0", "heal", "teleport 864 8480 4", "wait 60", "note map", "music", "record on"]
    steps += ["egroup 369", "until battle 90 LEFT", "wait 20", "until input 1500", "note fight", "music"]
    steps += [
        "ehp 0 1",
        *["press A", "wait 12"] * 12,
        "until idle 6000 advance",
        "wait 240",
        "note after",
        "music",
        "wait 120",
    ]
    wav = folder / "battle.wav"
    trace = run(folder, "redux", "battle", steps, boot=boot, audio=wav)
    before, fight, after = re.findall(r"^MUSIC (\d+)$", trace, re.M)
    assert "SPC700" not in trace and before == after != fight and before != "0", (before, fight, after)
    assert min(loudness(wav)[-2:]) > 300, loudness(wav)


def check_running(folder, boot):
    """Hold Y on Onett's main street until the party is out of breath, then recover."""
    lap = ["60 LEFT+Y", "60 RIGHT+Y"]
    start = ["until idle 600", "teleport 2024 1488 6", "wait 60"]
    walks = ["60 LEFT", "stamina", "60 RIGHT"] + lap + ["stamina", "wait 240"] + lap[:1] + ["stamina"] + lap[1:]
    tire = lap * 8 + ["60 LEFT", "60 RIGHT", "stamina", "60 LEFT+Y", "stamina", "60 RIGHT"]
    # The Skip sandwich lands in Ness's 13th slot.
    eat = ["give 224 1", "press X", "wait 56", "press A", "wait 25", "press A", "wait 30"]
    eat += ["press DOWN", "wait 25"] * 6 + (["press A", "wait 50"] * 3)
    steps = start + walks + ["until idle 900"] + tire + ["wait 600", "stamina"] + tire
    steps += eat + ["until idle 1500 advance", "stamina"]
    steps += lap * 8 + ["stamina", "say C9162C", "wait 30", "until idle 900 advance", "stamina"]
    # The run button and context action options do nothing here, and Y does not open the menu.
    steps += start[1:] + ["setting gameplay.run_button 1", "run on", "60 LEFT", "stamina", "run off"]
    steps += ["setting gameplay.context_action 1", "press Y", "wait 30", "state y", "press X", "wait 50", "state x"]
    trace = run(folder, "redux", "running", steps, boot=boot)
    seen = [dict(re.findall(r"(\w+)=(\([^)]*\)|\S+)", line)) for line in re.findall(r"^STAMINA (.*)$", trace, re.M)]
    walk, back, ran, tired, held, rested, tired_again, _, ate, tired_last, healed, option = seen
    assert walk["pos"] == "(1942,1488)" and walk["anim"] == "8", walk
    assert ran["pos"] == "(1900,1488)" and ran["anim"] == "5" and ran["gfx"] != walk["gfx"], ran
    assert back["run"] == "1" and int(back["seconds"]) < 15, back
    for state in (tired, held, tired_again, tired_last):
        assert (state["tired"], state["run"], state["sweat"]) == ("1", "0", "1"), state
    assert held["gfx"] == walk["gfx"] and held["anim"] == "8", held
    for state in (rested, ate, healed):
        assert (state["tired"], state["seconds"], state["sweat"]) == ("0", "15", "0"), state
    assert "the Skip sandwich." in trace
    walked = int(walk["pos"][1:5]) - int(option["pos"][1:5])
    assert abs(walked) < 2 and option["seconds"] == "15", option  # a doubled step would end 42 pixels on
    assert "idle=yes" in trace.split("STATE y ", 1)[1].splitlines()[0]
    assert "SELECTION_MENU" in trace.split("STATE x ", 1)[1].splitlines()[0]


def check_names(folder, save):
    """Six letters from the keyboard, in the save, and in the menus and battle."""

    def keys(*buttons):
        return [step for button in buttons for step in (f"press {button}", "wait 45")]

    # An EarthBound save keeps its names, and saving stores them Redux's way.
    set_up = ["until in:SELECTION_MENU 3000 START|-", "wait 20"]
    set_up += ["text"] + keys("A", "RIGHT", "RIGHT", "RIGHT", "A", "A", "A", "A", "A")
    source = save.read_bytes()
    assert not any(source[SAVE_NAMES : SAVE_NAMES + 28])
    run(folder, "redux", "names-import", [], boot=set_up)
    assert saved_names(save.read_bytes()) == ["Ness", "Paula", "Jeff", "Poo"]

    party = ["Nestor", "Paulie", "Jeffry", "Prince"]
    save.write_bytes(name_party(source, party, "Tortillini"))
    trace = run(folder, "redux", "names-setup", [], boot=set_up)
    assert "WIN w19*| 1: Nestor " in trace
    written = save.read_bytes()
    assert saved_names(written) == saved_names(written[1280:]) == party

    steps = ["note status"] + keys("X", "DOWN", "RIGHT", "A") + ["text"] + keys("RIGHT") + ["text", "note goods"]
    steps += keys("B", "UP", "LEFT", "A") + ["text", "until idle 900 B|-", "wait 20"]
    # A newspaper headline with the favorite food, past its sixth letter.
    steps += ["say C8474D"] + IDLE + ["note call"] + TALK + MENU + (["press A"] + MENU) * 2 + ["press A"] + IDLE
    steps += ["note battle", "flag 11 0", "rng 123 456", "egroup 369", "teleport 5128 216 0", "wait 20"]
    steps += ["until battle 600 LEFT", "wait 20", "until input 1500", "ehp 0 9000", "ehp 1 9000", "text"]
    for _ in party:
        steps += ["until in:BATTLE_MENU 900 -", "wait 35", "text"] + keys("A", "A")
    steps += ["until said:attacks 3000 advance"]
    trace = run(folder, "redux", "names-party", steps, ["Dad"])
    for name in party:
        assert re.search(rf"PARTY .*\d:{name} L", trace) and re.search(rf"WIN w1[58]\* \[{name}\]", trace), name
    assert "WIN w8* [Nestor]" in trace and "WIN w8* [Paulie]" in trace and "WIN w2* [Nestor]" in trace
    assert re.search(r"@(Nestor|Paulie|Jeffry|Prince) attacks!", trace)
    assert "It's your dad." in trace and saved_names(save.read_bytes()) == party
    assert "Tortillini found to be" in " ".join(trace.split()) and saved_food(save.read_bytes()) == "Tortillini"

    # The sixth letter goes in only while the name stays within 40 pixels.
    save.write_bytes(bytes(32768))
    naming = ["until in:SELECTION_MENU 3000 START|-", "wait 20"] + keys("A", "A", "A", "A")
    for name in (*party[:2], "WWWWWW", "Geor", "Rockin", "Tortillini", "Rockin"):
        naming += ["until in:TEXT_INPUT 3000 A|-", "wait 20", f"type {name}", "wait 60"]
        if name == "Geor":
            naming += ["press B", "wait 20", "type rge", "wait 40"]
        naming += ["press START", "wait 20"]
    trace = run(folder, "redux", "names-new", [], boot=naming + ["wait 300", "state named"])
    shown = re.findall(r"^TEXT w(?:29|3[0-5])\| (.*)$", trace, re.M)
    assert shown == [
        "Nestor",
        "Paulie",
        "WWWWW",
        "George",
        "Rockin",
        "Favorite food:",
        "Tortillini",
        "Coolest thing:",
        "Rockin",
    ], shown


def check_equip(trace):
    """The stats match the Status screen, the resistances the item table."""

    def note(name):
        part = trace.split(f"> {name}\n", 1)[1]
        return re.split(r"^(?:> |STATE )", part, maxsplit=1, flags=re.M)[0]

    def rows(name, window):
        found = re.findall(rf"^WIN w{window}\*?(?: \[[^\]]*\])?\| *([A-Za-z]+): *(.*)", note(name), re.M)
        return {label: value.split() for label, value in found}

    stats = ("Offense", "Defense", "Speed", "Guts", "Luck")
    kinds = ("Fire", "Freeze", "Flash", "Paralysis", "Hypnosis", "Brainshock")
    # Night pendant 48; Rain pendant 12; Flame pendant 3 with a Fairy bracelet 1;
    # Bracer of kings 2. Fire and freeze go 0, 30, 60, 95, the others 0, 50, 90,
    # 100, and brainshock runs against hypnosis.
    resist = {1: (0, 0, 100, 0, 0, 100), 2: (0, 95, 0, 0, 0, 100), 3: (95, 0, 0, 0, 50, 90), 4: (0, 0, 0, 0, 90, 50)}
    for char, expected in resist.items():
        status = note(f"status {char}")
        shown = rows(f"equip {char}", 45)
        for stat in stats:
            value = re.search(rf"{stat}: *(\d+)", status)
            assert value and shown[stat] == [value[1]], (char, stat, shown, status)
        assert rows(f"equip {char}", 52) == {k: [f"{v}%"] for k, v in zip(kinds, expected)}, char
    # The HP/PP and money windows make room; the list empties the window behind it.
    assert "WIN w10" not in note("equip 1") and "WIN w10" in note("menu") and "WIN w45" not in note("menu")
    assert 'MENU w7| >["Night pendant]' in note("worn") and "Weapon:" not in note("worn")
    assert rows("worn", 45) == rows("equip 1", 45) == rows("kept", 45)
    assert rows("worn", 52) == rows("equip 1", 52) == rows("kept", 52)
    before, bare = rows("worn", 45), rows("bare", 45)
    assert bare == {**before, "Defense": [before["Defense"][0], str(int(before["Defense"][0]) - 15)]}, bare
    assert rows("bare", 52) == {**rows("worn", 52), "Flash": ["100%", "0%"]}
    assert "Body: Night pendant" in note("kept")
    assert "MENU w0| [Goods] >[Equip]" in note("menu")
    assert "modes=[OVERWORLD] idle=yes" in trace.split("STATE left ", 1)[1].splitlines()[0]


def check_library_blocked(trace):
    states = scene_states(trace)
    assert "FLAG 126 = 0" in states["loaded"]
    assert "man of few words" in " ".join(states["man"].split()).replace("TEXT w1| ", "")
    assert re.search(r"pos=\(69\d\d,135\d\) dir=UP", states["early"]) and "Overcoming" not in states["early"]
    nothing = states["nothing"]
    assert "FLAG 89 = 0" in nothing and "FLAG 102 = 0" in nothing
    before, full = [scene_inventory(part) for part in re.split(r"^FLAG 126 = 1", nothing, flags=re.M)]
    assert sum(items.count(0) for items in before) == 9 and not any(0 in items for items in full)
    refused = states["full"]
    assert "You found the book" in refused and "you have no" in refused and "got" not in refused
    assert "FLAG 89 = 0" in states["refused"] and scene_inventory(states["refused"]) == full


def check_library(trace):
    states = scene_states(trace)
    # The last stop of the Stonehenge route sets up this one.
    ready = states["repeat"]
    for flag, value in ((126, 1), (89, 0), (102, 0)):
        assert f"FLAG {flag} = {value}" in ready
    before = scene_inventory(ready[ready.index("FLAG 102") :])
    assert 0 not in before[0] and before[1].index(0) == 13 and all(0xA4 not in items for items in before)
    assert "pos=(8104,488)" in states["foyer"]
    assert "npc100 " in states["man"]
    assert "Oh, hi Ness." in states["man"] and "the bookcases." in states["man"]
    assert "FLAG 102 = 1" in states["hint"]
    shelf = states["shelf"]
    assert re.search(r"pos=\(69\d\d,135\d\) dir=UP", shelf) and "You found the book" in shelf
    # Ness's bag is full, so Paula takes the book.
    assert "@(Paula got" in shelf and "the Shyness book.)" in shelf and "Null" not in shelf
    found = states["found"]
    for flag, value in ((89, 1), (766, 0), (51, 0)):
        assert f"FLAG {flag} = {value}" in found
    expected = [bytearray(items) for items in before]
    expected[1][13] = 0xA4
    assert scene_inventory(found) == expected == scene_inventory(states["again"])
    assert "You found" not in found
    assert "npc98 " in states["desk"] and "Please return our book" in states["desk"]
    # Trade that same book with the elder, then collect the Bag of Dragonite.
    check_tenda_book(trace[trace.index("STATE asked ") :], 1, "Paula")
    gift = states["gift"]
    assert "Since we overcame our" in gift and "Dragonite" in gift and "Null" not in gift
    assert "FLAG 92 = 1" in states["given"]
    expected[1][13] = 0xD3
    expected[2][expected[2].index(0)] = 0xA0
    assert scene_inventory(states["given"]) == expected == scene_inventory(states["goodbye"])
    assert "So long." in states["given"] and "idle=yes input=1" in states["goodbye"]
    strong = states["strong"]
    assert "npc1263 " in strong and "FLAG 153 = 0" in strong and "I got it!" in strong
    assert "FLAG 153 = 1" in states["lifted"] and "npc1263 " not in states["lifted"]
    assert "pos=(1184,2576)" in states["below"]
    assert "I'm a talking rock." in states["talker"] and "<Lost Underworld.>" in states["talker"]
    assert "FLAG 649 = 1" in states["directed"]


def check_lumine(trace):
    assert "WARN: WRITE_WORD_WRAM" not in trace
    states = scene_states(trace)
    loaded = states["loaded"]
    assert "FLAG 153 = 1" in loaded and "awe-inspiring!" in loaded
    for flag in (196, 188, 220, 616, 651):
        assert f"FLAG {flag} = 0" in loaded
    before = scene_inventory(loaded)
    assert "npc1246 " in states["boss"] and "This is the seventh" in states["boss"]
    battle = states["battle"]
    assert "Electro Specter hp=3092/3092" in battle and ">[Auto Fight]" in battle
    assert "Electro Specter became tame!" in battle
    victory = states["victory"]
    assert "FLAG 196 = 1" in victory and "FLAG 188 = 0" in victory and "npc1246 " not in victory
    assert "pos=(7320,4792)" in states["hall"] and "music=30 " in states["glow"]
    assert "father holding him." in states["glow"] and "the melody of Lumine Hall." in states["glow"]
    # The vision holds for the wall text, over 4,000 frames in all, before the melody.
    start, end = (int(re.match(r"frame=(\d+)", states[name])[1]) for name in ("glow", "melody"))
    assert end - start > 4000
    assert "FLAG 188 = 1" in states["melody"] and "music=31 " in states["melody"]
    stats = re.findall(r"HP (\d+)/(\d+) PP (\d+)/(\d+)", states["healed"])
    assert len(stats) == 4 and all(h == mh and p == mp for h, mh, p, mp in stats), stats
    assert "unconscious" not in states["healed"]
    assert "pos=(2864,3080)" in states["fallen"] and "FLAG 220 = 1" in states["fallen"]
    assert "npc1299 " in states["cage"] and "Tendakraut" in states["cage"]
    freed = states["freed"]
    assert "FLAG 616 = 1" in freed and "FLAG 651 = 1" in freed and "npc1299 " not in freed
    expected = [bytearray(items) for items in before]
    expected[1].remove(0xD3)
    expected[1].append(0)
    assert scene_inventory(freed) == expected
    assert "idle=yes input=1" in states["inside"]
    # Every power spot is named, with the party's own names filled in.
    stone = " ".join(re.sub(r"^TEXT w\d+\| ", "", states["stone"], flags=re.M).split())
    assert "finally came, Ness." in stone and "found by Jeff in Winters." in stone
    assert "<Pink Cloud> which Poo knows." in stone and "<Fire Spring,> located" in stone
    assert "FLAG 423 = 0" in states["told"] and "idle=yes input=1" in states["told"]


def check_deep_darkness(trace):
    states = scene_states(trace)
    loaded = states["loaded"]
    assert "pos=(4154,288)" in loaded and "Jeff checked the broken" in loaded
    for flag in (151, 762, 17):
        assert f"FLAG {flag} = 1" in loaded
    for flag in (218, 276, 288, 508):
        assert f"FLAG {flag} = 0" in loaded
    landed = states["landed"]
    assert "pos=(5560,7172)" in landed and "FLAG 218 = 1" in landed
    for flag in (762, 542, 11):
        assert f"FLAG {flag} = 0" in landed

    # Paula keeps the Hawk eye at the landing and consumes it in the dark.
    assert ">[Hawk eye]" in landed and "The Hawk eye can't be used" in landed
    before = scene_inventory(loaded)
    assert scene_inventory(landed) == scene_inventory(states["early"]) == before
    assert "eye here, you're helpless." in states["hint"]
    assert "npc1231 " in states["dark"] and "npc1231 " not in states["used"]
    assert "Paula used the Hawk eye!" in states["dark"]
    for flag in (288, 508):
        assert f"FLAG {flag} = 0" in states["early"]
        assert f"FLAG {flag} = 1" in states["used"]
    expected = [bytearray(items) for items in before]
    expected[1].remove(0xAF)
    expected[1].append(0)
    assert scene_inventory(states["used"]) == expected
    assert "I was born in this dark," in states["after"]

    assert "npc1229 " in states["boss"] and "4:Poo" not in states["boss"]
    assert "changed his name to Barf!" in states["boss"]
    fight = states["fight"]
    assert "Master Barf hp=1319/1319" in fight and ">[Auto Fight]" in fight
    assert "Suddenly, Poo swooped down" in fight and "PK Starstorm!" in fight
    assert "Master Barf was defeated!" in fight
    assert "FLAG 276 = 1" in states["win"] and "4:Poo" in states["win"]
    assert "npc1229 " not in states["path"] and "pos=(5088,7611)" in states["path"]
    assert "FLAG 219 = 0" in states["path"]
    assert "FLAG 219 = 1" in states["tenda"] and "pos=(680,112)" in states["tenda"]
    assert "idle=yes input=1" in states["moved"] and "pos=(658,112)" in states["moved"]
    assert "4:Poo" in states["moved"]
    check_tenda_departure(states)


def check_tenda_departure(states):
    entrance = states["moved"]
    for flag in (154, 155, 379, 52):
        assert f"FLAG {flag} = 0" in entrance
    assert "npc1253 " in entrance and "We're shy..." in entrance
    elder = states["elder"]
    assert "npc1252 " in elder and "We're all shy." in elder
    assert "a book to fix" in elder and "Just a rumor." in elder

    # The rumor and the book hand-in are distinct. The door queues both calls.
    departure = states["rumor"]
    assert "FLAG 154 = 1" in departure and "FLAG 155 = 0" in departure
    assert "FLAG 379 = 0" in departure
    apple, orange, tail = departure.split("*Click*")
    assert "this is Apple Kid." in apple and "Dr. Andonuts' lab" in apple
    assert "in Winters." in apple and "Eraser eraser machine" in apple
    assert "doing to me?" in apple
    assert "This is Orange" in orange and "Apple Kid is" in orange
    assert "missing." in orange and "<Overcoming Shyness>" in orange
    assert "TEXT w1|" not in tail

    for stop in ("calls", "departed"):
        assert "pos=(4504,7048)" in states[stop] and "idle=yes input=1" in states[stop]
        assert "FLAG 379 = 1" in states[stop] and "FLAG 52 = 1" in states[stop]
    assert "FLAG 383 = 0" in states["calls"]
    assert "pos=(680,112)" in states["revisit"]
    for stop in ("revisit", "departed", "free"):
        assert "TEXT w1|" not in states[stop], stop
    assert "FLAG 154 = 1" in states["departed"] and "FLAG 155 = 0" in states["departed"]
    for stop in ("outside", "free"):
        assert "pos=(4504,7072)" in states[stop] and "idle=yes input=1" in states[stop]
        assert "4:Poo" in states[stop]


def check_dungeon_man(trace):
    states = scene_states(trace)
    assert "pos=(4304,688)" in states["loaded"] and "FLAG 606 = 1" in states["loaded"]
    for flag in (24, 151, 218, 274, 756):
        assert f"FLAG {flag} = 0" in states["loaded"]
    assert "I'm Brickroad." in states["face"] and "<Return Hole>" in states["face"]
    for flag in (24, 445, 507):
        assert f"FLAG {flag} = 1" in states["offer"]
    assert "pos=(4056,6464)" in states["hole"]
    assert "pos=(1344,4992)" in states["outside"] and " 10:(" in states["outside"]
    assert "getting caught in the palm" in states["outside"]
    assert " 10:(" not in states["trees"] and "FLAG 274 = 1" in states["trees"]
    for flag in (756, 662):
        assert f"FLAG {flag} = 1" in states["outside"]
        assert f"FLAG {flag} = 0" in states["trees"]

    assert "Do not worry about me" in states["trees"]
    assert "pos=(1488,5700)" in states["stuck"] and "FLAG 151 = 0" in states["stuck"]
    assert "It was stupid of me to ask." in states["warrior"]
    assert "have a submarine." in states["no"]
    for flag in (151, 762):
        assert f"FLAG {flag} = 0" in states["no"]
        assert f"FLAG {flag} = 1" in states["yes"]
    assert "my old vehicle collection." in states["yes"]
    assert "pos=(4552,912)" in states["return"] and "<Goodbye Exit>" in states["return"]
    assert "pos=(4184,6432)" in states["goodbye"]
    assert "Jeff checked the broken" in states["sub"]
    assert "out the submarine that Jeff" in states["sub"]
    assert "pos=(5560,7172)" in states["landed"] and "FLAG 218 = 1" in states["landed"]
    for flag in (542, 762, 11):
        assert f"FLAG {flag} = 0" in states["landed"]
    assert "idle=yes input=1" in states["moved"] and "pos=(5560,7194)" in states["moved"]


def check_pyramid(trace):
    states = scene_states(trace)
    for flag in (152, 342, 347, 348, 435):
        assert f"FLAG {flag} = 0" in states["loaded"]
    assert "FLAG 217 = 1" in states["loaded"]
    assert "firmly sealed" in states["loaded"]
    assert "Are you a thief, a warrior" in states["door"]
    assert "FLAG 152 = 1" in states["first"] and "FLAG 2 = 1" in states["first"]
    assert "FLAG 2 = 0" in states["wrong"] and "FLAG 342 = 0" in states["wrong"]
    for flag, step in enumerate(("restart", "second", "third", "fourth", "fifth"), 2):
        assert f"FLAG {flag} = 1" in states[step], step
    assert "Warriors, enter now." in states["fifth"]
    assert "Search for the Hawk eye." in states["fifth"]
    assert "FLAG 342 = 1" in states["open"]
    assert "pos=(5688,2504)" in states["inside"]

    assert "Guardian General hp=831/831" in states["battle"]
    assert "Guardian General stopped moving!" in states["battle"]
    assert "FLAG 435 = 1" in states["won"]
    assert "on a switch of some sort" in states["corridor"]
    assert "above is moving" in states["corridor"]
    assert "FLAG 347 = 1" in states["switch"]
    assert "pos=(4152,5616)" in states["below"]

    before = scene_inventory(states["platform"])
    assert "Do you want to get it?" in states["platform"]
    assert "FLAG 348 = 0" in states["declined"]
    assert scene_inventory(states["declined"]) == before
    assert "Paula got" in states["declined"] and "the Hawk eye." in states["declined"]
    expected = [bytearray(items) for items in before]
    expected[1][expected[1].index(0)] = 0xAF
    assert "FLAG 348 = 1" in states["eye"]
    assert scene_inventory(states["eye"]) == expected
    assert "pos=(1728,5472)" in states["desert"] and "4:Poo" in states["desert"]
    assert "stars to rain down" in states["desert"]
    assert "FLAG 17 = 1" in states["master"] and "FLAG 11 = 0" in states["master"]
    assert "idle=yes input=1" in states["master"] and "4:Poo" not in states["master"]
    assert scene_inventory(states["master"]) == expected[:3]


def check_kraken(trace):
    saved, rest = trace.split("STATE dock ", 1)
    assert "FLAG 16 = 1" in saved and "FLAG 187 = 1" in saved
    assert "FLAG 217 = 0" in saved and "FLAG 557 = 0" in saved
    first, rest = rest.split("STATE declined ", 1)
    assert "npc1065 " in first and "You made my wife wake up." in first
    assert "Twenty bucks per person" in first and "[Yes] >[No]" in first
    assert "shiver in fear" in first and "money=98442 " in first
    departure, rest = rest.split("STATE kraken ", 1)
    assert "idle=yes input=1 pos=(7264,2920)" in departure and "money=98442 " in departure
    assert "FLAG 557 = 1" in departure and "FLAG 217 = 0" in departure
    assert "You made my wife wake up." not in departure and ">[Yes] [No]" in departure
    assert "Bon Voyage!" in departure and "feel seasick" in departure
    assert "He came from Dalaam?" in departure and "Anchors aweigh!" in departure
    assert "Kraken blocked the way!" in departure
    battle, rest = rest.split("STATE landed ", 1)
    assert "money=98362 " in battle and "Kraken hp=1097/1097" in battle
    assert "FLAG 217 = 0" in battle and "FLAG 543 = 1" in battle and "FLAG 11 = 1" in battle
    assert ">[Auto Fight]" in battle and "Kraken was defeated!" in battle
    assert "but you defeated the Kraken!" in battle and "I threw my slippers" in battle
    arrival, shore = rest.split("STATE shore ", 1)
    assert "idle=yes input=1 pos=(1460,3912)" in arrival and "music=61 " in arrival
    assert "FLAG 217 = 1" in arrival and "money=98362 " in arrival
    assert all(f"FLAG {flag} = 0" in arrival for flag in (11, 542, 543))
    assert "npc1134 " in arrival and "idle=yes input=1" in shore
    assert "pos=(1444,3912)" in shore and "sunstroke" in shore
    assert all(name in shore for name in ("1:Ness", "2:Paula", "3:Jeff", "4:Poo"))


def check_pink_cloud(trace):
    saved, rest = trace.split("STATE entered ", 1)
    assert "FLAG 652 = 1" in saved and "FLAG 195 = 0" in saved and "FLAG 187 = 0" in saved
    cave, rest = rest.split("STATE boss ", 1)
    assert "idle=yes input=1 pos=(4328,7344)" in cave
    challenge, rest = rest.split("STATE battle ", 1)
    assert "npc1118 " in challenge and "This is the sixth" in challenge
    battle, rest = rest.split("STATE victory ", 1)
    assert "Thunder and Storm hp=2065/2065" in battle and ">[Auto Fight]" in battle
    assert "Thunder and Storm became tame!" in battle
    victory, rest = rest.split("STATE beyond ", 1)
    assert "FLAG 195 = 1" in victory and "FLAG 187 = 0" in victory
    vision, rest = rest.split("STATE melody ", 1)
    assert "idle=yes input=1 pos=(3632,6192)" in vision and "music=30 " in vision
    assert "short vision" in vision and "seeing his mother" in vision
    assert "Sound Stone recorded" in vision and "the melody of the Pink Cloud." in vision
    melody, healed = rest.split("STATE healed ", 1)
    assert "FLAG 187 = 1" in melody and "music=31 " in melody
    assert "idle=yes input=1" in healed and "unconscious" not in healed
    stats = re.findall(r"HP (\d+)/(\d+) PP (\d+)/(\d+)", healed)
    assert len(stats) == 4 and all(h == mh and p == mp for h, mh, p, mp in stats), stats


def scene_inventory(segment):
    items = re.search(r"^DIGEST .*? items=(\S+)", segment, re.M).group(1)
    return [bytes.fromhex(pair.split(":")[1]) for pair in items.split(",")]


def check_museum_entry(trace, refused=False):
    lobby, rest = trace.split("STATE admitted ", 1)
    assert "FLAG 768 = 0" in lobby and "Three dollars per person." in lobby
    assert "money=46630 " in lobby
    before, offer = rest.split("STATE omar ", 1)
    assert "money=46618 " in before and "FLAG 768 = 1" in before and "FLAG 16 = 1" in before
    assert all(f"FLAG {flag} = 0" in before for flag in (346, 148, 343, 687))
    answer, rest = offer.split("STATE paid ", 1)
    assert "npc1037 " in answer and "gem?" in answer
    if refused:
        assert "[Yes] >[No]" in answer and "<cookie>" in answer
    else:
        assert ">[Yes] [No]" in answer and "such a good student" in answer
    paid, exhibit = rest.split("STATE exhibit ", 1)
    assert "FLAG 346 = 1" in paid and "idle=yes input=1 pos=(7960,9576)" in exhibit
    original, exchanged = scene_inventory(before), scene_inventory(paid)
    assert original[3][0] == 0xD0  # Tiny ruby
    assert exchanged == original[:3] + [original[3][1:] + bytes(1)]
    return exhibit


def check_museum(trace):
    exhibit = check_museum_entry(trace)
    first, rest = exhibit.split("STATE won ", 1)
    second, rest = rest.split("STATE cleared ", 1)
    cleared, room = rest.split("STATE room ", 1)
    assert "FLAG 601 = 0" in first and "FLAG 602 = 0" in first
    assert "FLAG 601 = 1" in second and "FLAG 602 = 0" in second
    assert "FLAG 601 = 1" in cleared and "FLAG 602 = 1" in cleared
    for fight in (first, second):
        assert "Shattered Man hp=694/694" in fight and "Shattered Man was defeated!" in fight
    tablet, rest = room.split("STATE read ", 1)
    assert "npc1039 " not in tablet and "npc1040 " not in tablet
    assert "Let's go to Scarabia." in tablet and "The pyramid is the key!" in tablet
    reward, rest = rest.split("STATE copy ", 1)
    assert "FLAG 148 = 1" in reward and "the Hieroglyph copy." in reward
    copy, phone = rest.split("STATE outside ", 1)
    assert "FLAG 343 = 1" in copy and "FLAG 687 = 1" in copy
    # Battle drops can fill Ness's last slots, moving the copy to Paula.
    expected = [bytearray(items) for items in scene_inventory(tablet)]
    recipient = next(items for items in expected if 0 in items)
    recipient[recipient.index(0)] = 0xB9
    assert scene_inventory(copy) == expected
    call, finished = phone.split("STATE called ", 1)
    assert "npc1034 " in call and "Mr. Spoon from the" in call and "Fourside Museum" in call
    assert "idle=yes input=1" in finished and "FLAG 687 = 0" in finished


def check_summers(trace):
    entrance, refused = trace.split("STATE refused ", 1)
    assert "FLAG 203 = 0" in entrance and "FLAG 337 = 0" in entrance
    assert "This is not the Stoic Club." in entrance
    outside, contact = refused.split("STATE contact ", 1)
    assert "idle=yes input=1 pos=(5656,2728)" in outside
    talks, phone = contact.split("STATE number ", 1)
    first, repeat = talks.split("FLAG 203 = 1", 1)
    assert "npc1005 " in first and "I'll give you the secret" in first
    assert "Did you call that secret" in repeat
    call, reserved = phone.split("STATE reserved ", 1)
    assert ">[Stoic Club]" in call and "Hello, this is the Stoic Club." in call
    assert "having you here." in call
    admitted, club = reserved.split("STATE inside ", 1)
    assert "FLAG 337 = 1" in admitted and "This is not the Stoic Club." not in admitted
    assert "idle=yes input=1 pos=(7888,9168)" in club and "npc996 " in club
    clue, jill = club.split("FLAG 61 = 1", 1)
    assert "FLAG 61 = 0" in clue and "FLAG 617 = 0" in clue and "can make Magic cake" in clue
    choice, rest = jill.split("STATE invited ", 1)
    invited, cart = rest.split("STATE cart ", 1)
    assert "eat my Magic cake?" in choice and ">[Yes] [No]" in choice
    assert "cart out on the beach later?" in choice
    assert "FLAG 617 = 1" in invited and "idle=yes input=1" in invited and "npc1002 " not in invited
    assert "FLAG 149 = 0" in invited and "FLAG 16 = 0" in invited
    check_dalaam(cart)


def check_dalaam(cart):
    dream, rest = cart.split("STATE palace ", 1)
    assert "npc1069 " in dream and "special Magic cake!" in dream
    assert "Ness had a dream" in dream and "Go to Mu" in dream
    palace, rest = rest.split("STATE hall ", 1)
    assert "idle=yes input=1 pos=(6848,8288)" in palace and "money=0 " in palace
    assert "PARTY 4:Poo L15 HP 105/105 PP 39/39\n" in palace
    assert all(f"FLAG {flag} = 1" in palace for flag in (149, 150, 216))
    assert "FLAG 273 = 0" in palace and "FLAG 16 = 0" in palace
    hall, first = rest.split("STATE mu ", 1)
    assert "FLAG 10 = 0" in hall
    offer, rest = first.split("STATE declined ", 1)
    assert "spirit of your ancient" in offer and "MENU w1| [Yes] >[No]" in offer
    refused, rest = rest.split("STATE retry ", 1)
    assert "FLAG 273 = 0" in refused and "FLAG 16 = 0" in refused
    assert "Emptiness again." in refused
    trial, rest = rest.split("STATE trained ", 1)
    *questions, ending = trial.split("MENU w1| >[Yes] [No]")
    assert len(questions) == 4
    for question, phrase in zip(questions, ("break your legs", "your arms", "hearing away", "eyeballs")):
        assert phrase in question
    assert "take your mind" in ending and "You have now completed" in ending
    trained, rest = rest.split("STATE master ", 1)
    assert "idle=yes input=1" in trained and "FLAG 273 = 1" in trained
    assert "FLAG 16 = 0" in trained and "FLAG 498 = 0" in trained
    master, reunion = rest.split("STATE reunion ", 1)
    assert "npc1089 " in master and "Poo joined you." in master
    assert "idle=yes input=1 pos=(5168,2952)" in reunion
    assert "FLAG 16 = 1" in reunion and "FLAG 498 = 1" in reunion and "FLAG 11 = 0" in reunion
    # Preserve the original three members, cash and temporary follower.
    assert dream.split("money=", 1)[1].split()[0] == reunion.split("money=", 1)[1].split()[0]
    original = dream.split("PARTY ", 1)[1].splitlines()[0]
    assert f"PARTY {original} | 4:Poo L18 " in reunion
    assert " 17:(" in dream and " 17:(" in reunion


def check_belch(trace):
    saved, rest = trace.split("STATE waterfall ", 1)
    # Debug save 14: Saturn Valley with the secret code, the base unopened.
    assert "1:Ness L31 " in saved and "2:Paula L28 " in saved and "3:Jeff L26 " in saved
    assert "FLAG 131 = 1" in saved and "FLAG 369 = 0" in saved and "FLAG 71 = 0" in saved
    waterfall, rest = rest.split("STATE password ", 1)
    assert "@Say the password!" in waterfall
    password, rest = rest.split("STATE inside ", 1)
    assert "@Okay... you may enter." in password
    inside, rest = rest.split("STATE belch ", 1)
    assert re.match(r"frame=\d+ modes=\[OVERWORLD\] idle=yes input=1 pos=\(3104,5448\)", inside)
    assert "FLAG 369 = 1" in inside
    talk, rest = rest.split("STATE battle ", 1)
    assert "@So you are Ness?" in talk and "Come on, let's go!" in talk
    assert "@Master Belch attacked!" in talk
    battle, won = rest.split("STATE won ", 1)
    assert "the <Jar of Fly Honey>!" in battle and "his mind by wolfing down <Fly Honey>!" in battle
    assert "@Master Belch was defeated!" in battle and "statue into Fourside." in battle
    assert re.match(r"frame=\d+ modes=\[OVERWORLD\] idle=yes input=1 pos=\(4464,4753\)", won)
    assert "FLAG 71 = 1" in won and "FLAG 125 = 0" in won


def check_healed(state):
    # The rolling HP windows lag, so read the targets.
    stats = re.search(r"^HPT (.*?) exp", state, re.M)[1].split()
    maxima = re.findall(r"HP \d+/(\d+) PP \d+/(\d+)", state)
    assert [s.split(":")[1] for s in stats] == [f"{h}/{p}" for h, p in maxima], stats


def check_milky_well(trace):
    states = scene_states(trace)
    assert "FLAG 193 = 0" in states["loaded"] and "FLAG 185 = 0" in states["loaded"]
    battle = states["sproutfight"]
    assert "Trillion Year Sprout hp=1048/1048" in battle and ">[Auto Fight]" in battle
    assert "Trillion Year Sprout became tame!" in battle and "FLAG 193 = 1" in states["cleared"]
    assert "pos=(632,5288)" in states["well"]
    assert "strong" in states["wellvision"] and "the melody of the Milky Well." in states["wellvision"]
    # Seven melodies: no flashback yet.
    melody = states["wellmelody"]
    assert "FLAG 185 = 1" in melody and "FLAG 384 = 0" in melody and "idle=yes input=1" in melody
    check_healed(melody)


def check_fire_spring(trace):
    states = scene_states(trace)
    for flag in (197, 189, 384):
        assert f"FLAG {flag} = 0" in states["loaded"]
    assert "This is the eighth" in states["dog"]
    battle = states["dogfight"]
    assert "Carbon Dog hp=1672/1672" in battle and ">[Auto Fight]" in battle
    assert "a rainbow of colors!" in battle and "Diamond Dog became tame!" in battle
    assert "FLAG 197 = 1" in states["tamed"] and "FLAG 189 = 0" in states["tamed"]
    assert "pos=(6352,9880)" in states["spring"]
    vision = " ".join(re.sub(r"^TEXT w\d+\| ", "", states["vision"], flags=re.M).split())
    assert "watched by himself as a baby." in vision and "the melody of the Fire Spring." in vision
    assert "I think Ness is the right name for him." in vision and "I hope King won't be jealous" in vision
    assert "celebrate with some Pizza." in vision and "move a little bit..." in vision
    magicant = states["magicant"]
    for flag, value in ((189, 1), (384, 1), (548, 1), (11, 0)):
        assert f"FLAG {flag} = {value}" in magicant
    # Ness arrives alone, healed, and can walk.
    assert "pos=(6000,4440)" in magicant and "2:Paula" not in magicant and "music=66 " in magicant
    check_healed(magicant)
    assert re.search(r"idle=yes input=1 pos=\(6008,45\d\d\)", states["free"]), states["free"]


def check_boss_loss(trace):
    states = scene_states(trace)
    # The loss used to leave a black screen: the letterbox kept the KO check off.
    assert "GAME_OVER" in states["lost"] and states["lost"].count("st=1:unconscious") == 4
    assert "FLAG 197 = 0" in states["lost"] and ">[Yes] [No]" in states["asked"]
    back = states["back"]
    assert "idle=yes input=1 pos=(2072,3222)" in back and "money=47377" in back
    assert "1:Ness L74 HP 603/603 PP 0/207 |" in back and "FLAG 197 = 0" in back
    # fast_terrain.ccs: walking style 6 in the Lost Underworld, as far as the wall.
    assert "idle=yes input=1 pos=(2072,3256)" in states["free"] and "walk=6" in states["free"]


def check_magicant(trace):
    assert "WARN: WRITE_WORD_WRAM" not in trace
    states = scene_states(trace)
    loaded = states["loaded"]
    for flag in (74, 25, 382):
        assert f"FLAG {flag} = 0" in loaded
    assert "2:Paula" not in loaded and 0xC4 in scene_inventory(loaded)[0]
    assert "I am your courage." in states["flyer"] and "(The Flying Man joins you.)" in states["flyer"]
    assert "FOLLOW 11:" in states["joined"] and "FLAG 25 = 1" in states["joined"]
    assert "npc1353 " in states["tree"]
    assert "pos=(432,9584)" in states["eden"] and "FOLLOW 11:" in states["eden"]
    assert "I am the evil in your heart." in states["demon"]
    fight = states["fight"]
    assert "'s Demon hp=1654/1654" in fight and "@Flying Man" in fight and "Demon stopped moving!" in fight
    words = " ".join(re.sub(r"^TEXT w\d+\| ", "", fight, flags=re.M).split())
    for spot in (
        "Giant Step",
        "Lilliput Steps",
        "Milky Well",
        "Magnet Hill",
        "Rainy Circle",
        "Pink Cloud",
        "Lumine Hall",
        "Fire Spring",
    ):
        assert f"Power of the {spot}!" in words, spot
    assert "@Ness gained 200,000 exp." in words and "the power of Teleport ^." in words
    assert "Go to Saturn Valley now!)" in words and "What's waiting for us there?" in words
    # Redux renumbers teleport destinations: 6 is Saturn Valley, not Winters.
    valley = states["valley"]
    assert "idle=yes input=1 pos=(276,7776)" in valley and "music=48 " in valley
    assert "FLAG 74 = 1" in valley and "FLAG 11 = 0" in valley
    assert "FLAG 349 = 0" in valley and "FLAG 382 = 1" in valley
    # The friends are back, the Flying Man and the Sound Stone are gone.
    assert all(name in valley for name in ("2:Paula", "3:Jeff", "4:Poo")) and "11:(" not in valley
    assert 0xC4 not in scene_inventory(valley)[0]
    assert re.search(r"idle=yes input=1 pos=\(276,778[2-6]\)", states["free"])


def check_meteorite(trace):
    states = scene_states(trace)
    loaded = states["loaded"]
    for flag in (79, 134, 133):
        assert f"FLAG {flag} = 0" in loaded
    before = scene_inventory(loaded)
    assert "something shiny" in states["crater"] and "the Meteorite piece.)" in states["crater"]
    # Ness has room, so the piece lands in his first free slot.
    expected = [bytearray(items) for items in before]
    expected[0][expected[0].index(0)] = 0xC1
    piece = states["piece"]
    assert "FLAG 79 = 1" in piece and scene_inventory(piece) == expected
    assert "I might be able to make some" in piece
    needs = states["needs"]
    assert ">[Meteorite piece]" in needs and ">[Use]" in needs and "This is fantastic!" in needs
    handed = states["handed"]
    assert "FLAG 134 = 1" in handed and "FLAG 169 = 1" in handed
    assert scene_inventory(handed) == before and "Most intriguing..." in handed
    assert ">[Yes] [No]" in states["inn"]
    assert "FLAG 169 = 0" in states["rested"] and "Finally, it's complete!" in states["rested"]
    assert "FLAG 765 = 1" in states["complete"] and "the time has" in states["complete"]
    assert "FLAG 133 = 1" in states["ready"]
    assert "PROCESS_INTERACTION" in states["boarding"]
    cave = states["cave"]
    assert "idle=yes input=1 pos=(5488,340)" in cave and "music=69 " in cave and "npc1274 " in cave
    assert "FLAG 332 = 1" in cave and "FLAG 775 = 1" in cave
    assert all(name in cave for name in ("1:Ness", "2:Paula", "3:Jeff", "4:Poo"))
    camp = states["camp"]
    assert "from this" in states["h8"] and "npc1269 " in camp
    for flag in (327, 328, 329, 330):
        assert f"FLAG {flag} = 1" in camp
    assert "FLAG 285 = 1" in states["apple"] and "This is very hard" in states["apple"]
    assert "FLAG 331 = 1" in states["doc"] and "FLAG 328 = 0" in states["doc"]
    assert "npc1270 " in states["near"] and "Do you still wish to face" in states["near"]
    assert "Will you do so?" in states["near"] and "SELECTION_MENU" in states["surgery"]
    # The robots arrive where save 36 begins, with enemies back on.
    past = states["past"]
    assert "idle=yes input=1 pos=(592,6964)" in past and "music=70 " in past
    assert "FLAG 372 = 1" in past and "FLAG 332 = 0" in past and "FLAG 11 = 0" in past
    assert all(name in past for name in ("1:Ness", "2:Paula", "3:Jeff", "4:Poo"))


def check_giygas(trace):
    states = scene_states(trace)
    assert "It's me, Porky." in trace and "Giygas and his cohort attacked!" in trace
    # Porky, then Giygas's second form, fall on the first two rounds.
    assert "Giygas hp=2000/2000" in states["r1"] and "Porky" not in states["r1"].split("MENU")[0]
    assert "Giygas hp=9999/9999" in states["r2"]
    # Paula prays nine times. The first weakens Giygas, the eighth finds no one, and the
    # others hurt more each time. The last one lands four times.
    assert trace.count("@Paula prayed") == 9
    if REVISION >= 17:
        assert "TEXT w15| Transform" in trace and "Mirror" not in trace and "TEXT w18| Tools" in trace
    assert "Giygas' defenses became" in states["r2"]
    damage = [int(n) for n in re.findall(r"@(\d+) HP of damage\nTEXT w14\|   to Giygas!", trace.split("STATE r2 ")[1])]
    assert len(damage) == 10 and damage == sorted(damage), damage
    assert trace.count(" kept praying.") == 3 and "having never even met them" in trace
    assert "I'll be seeing you!" in trace and "The battle against Giygas is over..." in trace
    assert "PSI Farewell!" in trace and "from my dad." in trace and "Ness, will you escort me" in trace
    escort = states["escort"]
    assert "SELECTION_MENU" in escort and "pos=(384,7624)" in escort and "music=93 " in escort
    assert "1:Ness" in escort and "2:Paula" in escort and "3:Jeff" not in escort and "4:Poo" not in escort
    for flag, value in ((73, 1), (372, 0), (11, 1), (628, 1)):
        assert f"FLAG {flag} = {value}" in escort


def check_ending(trace):
    states = scene_states(trace)
    assert "Well, I gotta get going..." in states["escort"]
    assert "idle=yes input=1 pos=(384,7624)" in states["free"] and "2:Paula" in states["free"]
    assert "@Good-bye." in states["gate"]
    alone = states["alone"]
    assert "FLAG 638 = 1" in alone and "1:Ness" in alone and "2:Paula" not in alone
    # Without Paula, Mom leaves out her line about Ness's girlfriend.
    assert "The photo-man brought an" in states["home"] and "girlfriend" not in states["home"]
    assert "FLAG 643 = 1" in states["mom"] and "You did so well!" in states["mom"]
    post = states["post"]
    assert "idle=yes input=1 pos=(8120,1104)" in post and "music=150 " in post
    for flag in (295, 763, 781):
        assert f"FLAG {flag} = 1" in post
    assert "come and get me," in states["down"] and "I wonder where he is?" in states["down"]
    assert "ACTIONSCRIPT_WAIT" in states["final"] and "pos=(3200,1136)" in states["final"]


# Teleport unlocks that no other scene sees happen: save, flag, arrival.
UNLOCKS = {
    "onett": ("earthbsave05-Twoson", 209, "(2656,344)"),
    "winters": ("earthbsave10-ToThreed", 212, "(7232,1880)"),
    "desert": ("earthbsave15-Desert", 136, None),
}


def check_unlock(name, trace):
    _, flag, spot = UNLOCKS[name]
    states = scene_states(trace)
    arrived = states["arrived"]
    assert f"FLAG {flag} = 0" in states["start"] and f"FLAG {flag} = 1" in arrived, name
    assert "idle=yes input=1" in arrived and (spot is None or f"pos={spot}" in arrived), name
    if name == "onett":
        # Dad's first call (98) comes before the unlock.
        assert "FLAG 98 = 1" in states["loaded"]
    if name == "winters":
        assert "FLAG 128 = 0" in states["start"] and "FLAG 128 = 1" in arrived and "FLAG 11 = 0" in arrived
        assert "The door is locked." in states["start"] and "head south!" in states["start"]
        assert "PARTY 3:Jeff L1 " in arrived


def check_return_bus(trace):
    states = scene_states(trace)
    assert "money=9105 " in states["loaded"]
    assert "checked the bus" in states["loaded"]
    assert "To Threek, it's going to cost" in states["schedule"] and "$6 for the lot of you." in states["schedule"]
    assert "This bus continues on to" in states["board"] and ">[Yes] [No]" in states["board"]
    assert "money=9099 " in states["threek"]
    twoson = states["twoson"]
    assert "idle=yes input=1 pos=(2440,7160)" in twoson and "money=9099 " in twoson
    assert all(f"FLAG {flag} = 0" in twoson for flag in (11, 534, 316))
    assert "pos=(2399,7160)" in states["walk"]
    assert "This bus goes to Fourside." in states["stop"] and "pay $6 for the fare." in states["stop"]
    fourside = states["fourside"]
    assert "idle=yes input=1 pos=(2511,5128)" in fourside and "money=9093 " in fourside
    assert "FLAG 11 = 0" in fourside and "FLAG 534 = 0" in fourside
    assert "This bus goes to Twoson via" in states["sign"]
    assert "Do you want to get off here?" in states["home"]
    off = states["off"]
    assert "idle=yes input=1" in off and "FLAG 11 = 0" in off and "FLAG 534 = 0" in off
    x = [int(re.search(r"pos=\((\d+),", states[name])[1]) for name in ("off", "end")]
    assert x[1] < x[0] - 20


def check_book_return(trace):
    states = scene_states(trace)
    alone = states["alone"]
    for flag, value in ((73, 1), (155, 1), (777, 0), (663, 0)):
        assert f"FLAG {flag} = {value}" in alone
    before = scene_inventory(alone)
    assert "was very helpful to" in states["elder"] and "but I'll return it now." in states["elder"]
    assert "the Shyness book.)" in states["elder"] and "Null" not in states["elder"]
    held = [bytearray(items) for items in before]
    held[0][held[0].index(0)] = 0xA4
    assert "FLAG 777 = 1" in states["returned"] and scene_inventory(states["returned"]) == held
    assert "npc98 " in states["desk"] and "Please return our book" in states["desk"]
    asked = states["asked"]
    assert "you've come to" in asked and "return the book." in asked and "Smooch!" in asked
    assert "FLAG 663 = 1" in states["kissed"] and scene_inventory(states["kissed"]) == before
    assert "Please return our book" not in states["kissed"] and "idle=yes input=1" in states["after"]


def story_scene(scene, folder, save):
    from check_smooth_camera import BOOT

    if scene in SCENE_SAVES:
        source = playtest_saves() / SCENE_SAVES[scene] / "earthbound.srm"
        if not source.is_file():
            raise SystemExit(f"{scene} needs the playtest saves: {source} (set SV_PLAYTEST_SAVES)")
        save.write_bytes(source.read_bytes())
        boot = list(LOAD)
        steps = ["until idle 600"]
    else:
        save.write_bytes(bytes(32768))
        boot = name_all(BOOT)
        # Daytime Onett with key items, Sound Stone and Town Map.
        steps = [
            "until idle 600",
            "flag 11 1",
            "flag 469 1",
            "flag 531 1",
            "flag 304 1",
            "flag 781 1",
            "flag 34 1",
            "flag 511 1",
            "flag 73 0",
        ]
    if scene == "names":
        return check_names(folder, save)
    if scene == "running":
        return check_running(folder, boot)
    if scene == "bicycle":
        return check_bicycle(folder, boot)
    if scene == "buffs":
        return check_buffs(folder, boot)
    if scene == "teleport":
        return check_teleport(folder, boot)
    if scene == "music":
        return check_music(folder, boot)
    routes = {
        "lilliput": ["carpainter", scene],
        "dept-store": [scene, "cafe-check", "everdred-clue"],
        "moonside": ["cafe-check", scene],
        "book-return": ["ending", scene],
        "library": ["stonehenge", scene, "tenda-book", "tenda-gift", "tenda-rock"],
    }.get(scene, [scene])
    if scene == "unlocks":
        for name, (folder_name, *_) in UNLOCKS.items():
            save.write_bytes((playtest_saves() / folder_name / "earthbound.srm").read_bytes())
            lines = (ROOT / f"playtest/scripts/redux-unlock-{name}.play").read_text(encoding="ascii").splitlines()
            check_unlock(name, run(folder, "redux", f"unlock-{name}", ["until idle 600"] + lines, boot=boot))
        return
    for name in routes:
        route = ROOT / f"playtest/scripts/redux-{name}.play"
        steps.extend(route.read_text(encoding="ascii").splitlines())
    if scene == "book-return":
        # Skip the credits: branch off once Paula is home.
        steps = (
            steps[: steps.index("# Mom, the album, the cast and the credits.")]
            + steps[steps.index("state final") + 1 :]
        )
    if scene == "library":
        # The book lands in Paula's bag; pick it from there for the trade.
        at = steps.index("note owner")
        steps[at : at + 1] = ["press RIGHT", "wait 25"]
    trace = "" if scene == "tenda-book" else run(folder, "redux", scene, steps, SCENE_TITLES[scene], boot=boot)
    if scene == "return-bus":
        return check_return_bus(trace)
    if scene == "book-return":
        return check_book_return(trace)
    if scene == "bus":
        return check_bus(trace)
    if scene == "zombies":
        return check_zombies(trace)
    if scene == "underground":
        return check_underground(trace)
    if scene == "winters":
        return check_winters(trace)
    if scene == "desert":
        return check_desert(trace)
    if scene == "fourside":
        return check_fourside(trace)
    if scene == "dept-store":
        return check_department_store(trace)
    if scene == "moonside":
        return check_moonside(trace)
    if scene == "stonehenge":
        return check_stonehenge(trace)
    if scene == "lumine":
        return check_lumine(trace)
    if scene == "giygas":
        return check_giygas(trace)
    if scene == "ending":
        return check_ending(trace)
    if scene == "meteorite":
        return check_meteorite(trace)
    if scene == "magicant":
        return check_magicant(trace)
    if scene == "fire-spring":
        check_fire_spring(trace)
        # Reload the same save for each: the seventh melody, then a lost boss fight.
        for name, check in (("milky-well", check_milky_well), ("boss-loss", check_boss_loss)):
            save.write_bytes(source.read_bytes())
            other = (ROOT / f"playtest/scripts/redux-{name}.play").read_text(encoding="ascii").splitlines()
            check(run(folder, "redux", name, ["until idle 600"] + other, boot=boot))
        return
    if scene == "menus":
        check_menus(trace)
        return
    if scene == "equip":
        return check_equip(trace)
    if scene == "library":
        check_library(trace)
        save.write_bytes(source.read_bytes())
        blocked = (ROOT / "playtest/scripts/redux-library-blocked.play").read_text(encoding="ascii").splitlines()
        return check_library_blocked(run(folder, "redux", "library-blocked", ["until idle 600"] + blocked, boot=boot))
    if scene == "tenda-book":
        # Run it with the book in Ness's bag, then in Paula's.
        for owner, name in enumerate(("Ness", "Paula")):
            save.write_bytes(source.read_bytes())
            pick = ["press RIGHT", "wait 25"] * owner
            at = steps.index("note owner")
            trade = [f"give 164 {owner + 1}"] + steps[:at] + pick + steps[at + 1 :]
            check_tenda_book(run(folder, "redux", f"tenda-book-{name}", trade, boot=boot), owner, name)
        return
    if scene == "deep-darkness":
        return check_deep_darkness(trace)
    if scene == "dungeon-man":
        return check_dungeon_man(trace)
    if scene == "pyramid":
        return check_pyramid(trace)
    if scene == "kraken":
        check_kraken(trace)
        # Reload the same save and try one dollar short, then exact fare.
        save.write_bytes(source.read_bytes())
        decline = steps.index("state offer")
        retry = steps.index("state retry")
        fare = (
            ["money 79"]
            + steps[:decline]
            + [
                "press A",
                "until idle 1900 advance",
                "state short",
                "flag 217",
                "flag 11",
                "money 80",
            ]
            + steps[retry : steps.index("state boarding_complete")]
        )
        boundary = run(folder, "redux", "kraken-fare", fare, boot=boot)
        denied, rest = boundary.split("STATE short ", 1)
        assert "You have no money?!" in denied
        dock, battle = rest.split("STATE kraken ", 1)
        assert "idle=yes input=1 pos=(7264,2920)" in dock and "money=79 " in dock
        assert "FLAG 217 = 0" in dock and "FLAG 11 = 0" in dock and "Bon Voyage!" in dock
        assert "money=0 " in battle and "Kraken hp=1097/1097" in battle
        return
    if scene == "pink-cloud":
        return check_pink_cloud(trace)
    if scene == "sewer":
        check_sewer(trace)
        # Replay just the chest with the Redux Key Items menu enabled.
        save.write_bytes(source.read_bytes())
        key_steps = ["until idle 600", "flag 781 1", "flag 904"] + steps[
            steps.index("flag 781") + 1 : steps.index("flag 652")
        ]
        key_trace = run(folder, "redux", "sewer-key", key_steps, boot=boot)
        before, rest = key_trace.split("STATE carrot ", 1)
        received, reopened = rest.split("STATE reopened ", 1)
        assert "FLAG 904 = 0" in before and "Rabbits' carrot" in before and "to the Key items." in before
        assert "FLAG 904 = 1" in received and "empty" in received and "FLAG 904 = 1" in reopened
        assert scene_inventory(before) == scene_inventory(received) == scene_inventory(reopened)
        return
    if scene == "museum":
        check_museum(trace)
        # Both answers consume the ruby. Replay only through the exhibit door.
        save.write_bytes(source.read_bytes())
        alternate = steps[: steps.index("state exhibit") + 1]
        choice = alternate.index("press A", alternate.index("state omar"))
        alternate[choice:choice] = ["press RIGHT", "wait 25", "text"]
        refusal = run(folder, "redux", "museum-no", alternate, boot=boot)
        check_museum_entry(refusal, refused=True)
        return
    if scene == "summers":
        return check_summers(trace)
    if scene == "rainy-circle":
        return check_rainy_circle(trace)
    if scene == "monotoly":
        return check_monotoly(trace)
    if scene == "rama":
        return check_rama(trace)
    if scene == "belch":
        return check_belch(trace)
    if scene == "everdred":
        return check_everdred(trace)
    if scene == "lilliput":
        return check_lilliput(trace)
    if scene == "carpainter":
        return check_carpainter(trace)
    if scene == "pencil":
        return check_pencil(trace)
    if scene == "twoson":
        return check_twoson(trace)
    if scene == "giant-step":
        return check_giant_step(trace)
    if scene == "strong":
        return check_strong(trace)
    if scene == "sharks":
        _, arcade = trace.split("STATE arcade", 1)
        assert re.search(r"STATE arcade .*idle=yes .*pos=\(1579,175[0-9]\)", "STATE arcade" + arcade)
        inside, punk = arcade.split("STATE punk", 1)
        assert "pos=(7976,712)" in inside.split("STATE inside", 1)[1].splitlines()[0]
        assert "You engage the Pogo Punk." in inside and "The Pogo Punk became tame!" in inside
        guard, staged = punk.split("STATE guard", 1)
        assert "Do you wanna" in guard and "The Yes Man Junior became tame!" in guard
        assert "FLAG 40 = 1" in staged.split("STATE backyard", 1)[0]
        # Staged fights (1 HP enemies), then Frank and Frankystein Mark II.
        frank = staged.split("STATE backyard", 1)[1]
        assert "WIN w1* [Frank Fly]| @...I'm Frank Fly.  You are?" in frank
        assert "Frank became tame!" in frank and "Frankystein Mark II was destroyed!" in frank
        assert "This is my first defeat." in frank and "behind the touring" in frank
        assert re.search(r"STATE frank .*idle=yes input=1 ", frank)
        assert "FLAG 64 = 1" in frank and "FLAG 515 = 1" in frank
    else:
        hall = trace.split("STATE cityhall", 1)[1]
        assert "music=28" in hall.splitlines()[0]
        office, rest = hall.split("STATE key", 1)
        assert "WIN w1* [B.H. Pirkle]| @I'll be able to avoid any" in office
        assert "Here's the key to the shack." in office and "Key to the shack" in office
        assert "FLAG 80 = 1" in rest.split("STATE shack", 1)[0]
        shack = rest.split("STATE shack", 1)[1]
        assert ">[Key to the shack]" in shack and ">[Use]" in shack
        assert "The door opened." in shack and "FLAG 108 = 1" in shack
        assert re.search(r"STATE cave .*idle=yes input=1 .*music=132 ", shack)


def check(game, folder, save, seed):
    def reset():
        save.write_bytes(seed)

    for name, flags, pos, walk in [
        ("Ness", [], "6032 4096", 20),
        ("Paula", [13], "6984 9816", 20),
        ("Jeff", [73, 628], "400 7672", 12),
        ("Poo", [637], "6848 8328", 20),
    ]:
        reset()
        setup = ["flag 11 1"] + [f"flag {flag} {int(flag != 13)}" for flag in flags]
        steps = setup + [f"teleport {pos} 0", f"{walk} UP"] + TALK + ["wait 115", "text"] + IDLE
        run(folder, game, name, steps, [name])

    reset()
    run(
        folder,
        game,
        "mom-tracy",
        PHONE + ["press DOWN", "wait 10", "press A", "wait 180", "text"] + MENU + ["press B"] + IDLE,
        ["Mom", "Tracy"],
    )
    # Postgame phone branches must hang up without showing the save or delivery menu.
    for parent in ("Mom", "Dad"):
        reset()
        postgame = ["flag 73 1" if step == "flag 73 0" else step for step in PHONE]
        choose = ["press DOWN", "wait 10"] if parent == "Mom" else []
        trace = run(
            folder, game, "postgame-" + parent, postgame + choose + ["press A", "wait 180", "text"] + IDLE, [parent]
        )
        assert "Record  " not in trace and "Pick-up  Delivery" not in trace
        assert save.read_bytes() == seed

    # Real Paula conversation, badge handoff and repeat interaction. Stage
    # Carpainter's defeat and cabin key, then use the key through Goods.
    reset()
    meet = ["flag 11 1", "flag 73 0", "flag 13 0", "flag 68 0", "flag 86 0", "teleport 6984 9816 0", "20 UP"]
    speak = TALK + ["wait 120", "text"] + IDLE + ["flag 86", "flag 13"]
    key = ["flag 68 1", "give 171"] + TALK + MENU + ["press A"] + IDLE
    goods = [
        "teleport 7000 9832 0",
        "16 UP",
        "press A",
        "wait 25",
        "press RIGHT",
        "wait 10",
        "press A",
        "wait 35",
        "text",
        "press DOWN",
        "wait 10",
        "press A",
        "wait 25",
        "press A",
        "wait 160",
        "text",
    ]
    recruit = meet + speak * 2 + key + goods + IDLE + ["flag 13"]
    dad = PHONE + ["press A"] + MENU + ["press A"] + MENU + ["press A"] + IDLE
    trace = run(folder, game, "rescue-record", recruit + dad, ["Paula", "Dad"])
    assert trace.count("FLAG 86 = 1") == 2 and trace.count("FLAG 13 = 0") >= 2
    assert "FLAG 13 = 1" in trace and "2:Paula" in trace
    assert trace.count("Franklin badge]") == 1
    assert save.read_bytes() != seed
    trace = run(folder, game, "reload", ["state finished", "flag 13", "flag 86"])
    assert "2:Paula" in trace and "FLAG 13 = 1" in trace and "FLAG 86 = 1" in trace
    assert "pos=(664,368)" in trace, trace[-400:]


def travel(game, folder, save):
    from check_smooth_camera import BOOT

    # Stage only the spell, progress flags and a clear runway. Cast via the
    # actual PSI menu, checking the menu labels, PP cost and actual arrival.
    redux = game == "redux"
    flags = [68, 136, *range(209, 221)]
    cases = [
        (
            "happy",
            [209, 68, 211],
            "[Happy Happy] [Threek]" if redux else "[Threed]",
            "3804,7992" if redux else "5540,9008",
        ),
        (
            "dust",
            [209, 136, 217],
            "[Dusty Dunes] [Scarabia]" if redux else "[Scaraba]",
            "1284,10008" if redux else "1220,4208",
        ),
        # Redux (revision 12 headers) gives NPC 191 sprite 216, a smaller
        # sign than US sprite 442, so the run-up stops 24 pixels further on.
        ("collision", [209, 210], "[Twoson]", "2024,1425" if redux and REVISION >= 12 else "2024,1449"),
    ]
    for name, unlocked, choices, landing in cases:
        save.write_bytes(bytes(32768))
        steps = ["warps", "wait 12", "flag 11 1"]
        steps += [f"flag {flag} {int(flag in unlocked)}" for flag in flags]
        start = "2024 1488 0" if name == "collision" else "4000 9300 6"
        steps += ["learnpsi 1", "learnpsi 4", f"teleport {start}", "wait 10", "until idle 300"]
        for key in (menu_key(game), "DOWN", "A", "A"):
            steps += [f"press {key}", "wait 45"]
        steps += ["text", "press DOWN", "wait 45", "press A", "wait 45"]
        steps += ["state departing", "until idle 1200", "state landed"]
        trace = run(folder, game, "travel-" + name, steps, ["Ness"], boot=name_all(BOOT) if redux else list(BOOT))
        assert len(re.findall(r"^WARP ", trace, re.M)) == (14 if redux else 12)
        assert f"MENU w5| >[Onett] {choices}\n" in trace
        assert "modes=[OVERWORLD>TELEPORT]" in trace
        if name == "collision":
            assert "party_status=1" in trace.split("STATE departing ")[1]
            frames = (179 if REVISION >= 12 else 171) if redux else 180
            assert f"UNTIL met after {frames} frames" in trace.split("STATE departing ")[1]
        arrival = trace.split("STATE landed ")[1]
        assert "party_status=" not in arrival
        assert f"idle=yes input=1 pos=({landing})" in arrival and "PP 8/10" in arrival, arrival


if __name__ == "__main__":
    scene = sys.argv[1].startswith("--") and sys.argv[1][2:] in SCENE_TITLES
    seed = (
        None
        if scene or sys.argv[1] in ("--opening", "--travel", "--first-fight", "--picky")
        else Path(sys.argv[1]).read_bytes()
    )
    fight = sys.argv[1] in ("--first-fight", "--picky")
    if (fight or scene) and not PACK:
        raise SystemExit("Redux scenes require REDUX_PACK")
    baseline = None
    folder = Path(tempfile.mkdtemp(dir=EXE.parent, prefix="dialogue-"))
    print(folder)
    for game in ("redux",) if scene else ("earthbound", "redux"):
        info = subprocess.check_output([EXE, "--game", game, "--profile-info"], cwd=folder, text=True)  # noqa: S603
        paths = dict(line.split("=", 1) for line in info.splitlines())
        if not Path(paths["pack"]).resolve().parent.parent.name.startswith("SaturnValleyQA"):
            raise RuntimeError("Requires the SV_ISOLATED_TEST build")
        save = (folder / paths["save"]).resolve()
        if save.parent not in (folder, Path(paths["pack"]).resolve().parent):
            raise RuntimeError("Unexpected scratch save location")
        if game == "redux" and seed is not None:
            # Run the dispatcher-level tests with synthetic commands as well.
            build = ROOT / "tests/c/build/runtime"
            subprocess.run(  # noqa: S603
                ["cmake", "-S", ROOT / "tests/c", "-B", build, "-DEB_RUNTIME_ASSETS=ON", "-DCMAKE_BUILD_TYPE=Release"],  # noqa: S607
                check=True,
                stdout=subprocess.DEVNULL,
            )
            subprocess.run(  # noqa: S603
                ["cmake", "--build", build, "--target", "redux_commands_test"],  # noqa: S607
                check=True,
                stdout=subprocess.DEVNULL,
            )
            subprocess.run([build / "redux_commands_test.exe", paths["pack"]], cwd=folder, check=True)  # noqa: S603
        original = save.read_bytes() if save.exists() else None
        try:
            if scene:
                story_scene(sys.argv[1][2:], folder, save)
                continue
            if sys.argv[1] == "--travel":
                travel(game, folder, save)
                continue
            flags = opening_route(
                game,
                folder,
                save,
                first_fight=fight and game == "redux",
                rescue=sys.argv[1] == "--picky" and game == "redux",
            )
            flags = story_flags(flags, game)
            if baseline is None:
                baseline = flags
            else:
                assert flags == baseline, "Redux diverged from EarthBound story flags"
            if seed is not None:
                check(game, folder, save, seed)
        finally:
            if original is not None:
                save.write_bytes(original)
            else:
                save.unlink(missing_ok=True)
