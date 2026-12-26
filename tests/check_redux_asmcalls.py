"""Run Redux scripts that call native ports of its 65816 text routines.

    REDUX_PACK=pack.svpack python tests/check_redux_asmcalls.py

Needs the SV_ISOLATED_TEST build and a pack from ebtools/redux_pack.py (data
revision 18 or later). Each case starts a new game in slot 1 of a scratch save,
runs one upstream script by its address with the input script's `say`, and
fails on any WARNING (a call with no native port). Label addresses are the
pinned ee106660 build's (Project/ccscript/summary.txt).
"""

import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

from check_redux_dialogue import MENU, PHONE, name_all
from check_smooth_camera import BOOT, CALL, DELIVERY, presses
from check_smooth_camera import PHONE as HOUSE_PHONE

ROOT = Path(__file__).resolve().parents[1]
EXE = Path(os.environ.get("REDUX_EXE", ROOT / "port/unix/build/isolated/earthbound.exe"))
PACK = os.environ.get("REDUX_PACK")
FIRST_ITEM = "58"  # the Cookie of Redux's initial_stats.yml; EarthBound has the ATM card
FINISH = ["until idle 3000 advance", "state finished"]

# ShopMain.ccs Onett drugstore (BuySell_Shop) and a menu pause.
SHOP = ["say F5B73E", "until in:SELECTION_MENU 900 advance"]
PICK = ["until in:SELECTION_MENU 600 advance", "wait 20"]
# "Do you need anything else from me?" No, then the goodbye.
LEAVE = ["press RIGHT", "wait 20", "press A", "wait 30", "until idle 3000 B|-", "state finished"]

# Use the same house phone and unlock flags as the camera tests. After
# staging a Hamburger, use the actual menus, timer, pathfinding and handoff.
SETUP = ["money 100", "flag 11 1"] + HOUSE_PHONE
CHOOSE = ["until in:SELECTION_MENU 1000 advance", "wait 25"]
YES = ["press A", "wait 30"]
NO = ["press RIGHT", "wait 30"] + YES
PICKUP = (
    ["give 90"]
    + SETUP
    + CALL
    + presses("DOWN", "DOWN")
    + YES
    + CHOOSE
    + ["press A", "wait 35", "until idle 1600 advance", "flag 645"]
    + ["until in:SELECTION_MENU 1800 advance", "wait 30", "state pickup"]
    + YES
    + ["until in:SELECTION_MENU 1200 advance", "wait 30"]
    + NO
    + CHOOSE
    + NO
    + CHOOSE
    + YES
    + ["until idle 1600 advance", "flag 645", "digest", "state stored", "wait 240", "20 UP", "wait 20"]
)
ORDER = (
    DELIVERY + ["text"] + YES + CHOOSE + NO + CHOOSE + YES + ["until idle 1800 advance", "flag 181", "state ordered"]
)
RECEIPT = FINISH + ["flag 181", "digest"]


def pizza(large):
    """Order from Mach Pizza (contact flag 202); the driver leaves after 3 minutes."""
    return (
        ["money 500", "flag 202 1"]
        + SETUP[1:]
        + CALL
        + ["press DOWN 3", "wait 20", "press A", "wait 60"]
        + PICK
        + ["press DOWN 2", "wait 20"] * large
        + ["press A", "wait 40", "until idle 2500 advance", "flag 180", "flag 179"]
    )


HANDOFF = (
    ["until in:SELECTION_MENU 14000 advance", "wait 25", "text", "state charge"]
    + YES
    + [FINISH[0], "wait 20", "state finished", "flag 180", "flag 179", "digest"]
)

# Approach the same Monotoli double door with and without the Fourside flag.
LOBBY = ["teleport 5656 5984 0", "40 UP", "state entering", "until idle 2000 advance"]

# Keep normal spawning and battle entry. Stage HP only once the menu
# opens so level-one Ness can finish these late-game encounters.
WIN = ["hp 1 999", "ehp 0 1", "rng 123 456", "press A", "wait 35", "press A", "until idle 38000 A|-", "state returned"]


def goods_use(slot):
    """Goods > the item in this slot (0 to 13, two to a row) > Use."""
    move = ["press DOWN", "wait 25"] * (slot // 2) + ["press RIGHT", "wait 25"] * (slot % 2)
    return (
        ["press X", "wait 56", "press A", "wait 25"]
        + move
        + ["press A", "wait 40", "press A", "wait 60", "until idle 1500 advance"]
    )


CASES = {
    # No group override. The normal map loader rolls these encounters.
    "magikraken": (
        [
            "flag 11 0",
            "teleport 544 9184 4",
            "wait 12",
            "state spawned",
            "until battle 650 RIGHT",
            "until in:BATTLE_MENU 1500 advance",
            "state fight",
        ]
        + WIN,
        ["enemy Magikraken", "ENEMIES [0] Magikraken", "BATTLE_MENU"],
    ),
    "cop": (
        [
            "flag 11 0",
            "snap start",
            "restore start",
            "teleport 864 8480 4",
            "wait 12",
            "state spawned",
            "200 DOWN",
            "140 RIGHT",
            "180 UP",
            "until battle 120 RIGHT",
            "wait 280",
            "state fight",
        ]
        + WIN,
        ["enemy Crooked Cop", "ENEMIES [0] Crooked Cop", "BATTLE_MENU"],
    ),
    "event_tile": (
        [
            "flag 11 1",
            "flag 104 0",
            "teleport 2768 624 4",
            "wait 12",
            "state before",
            "flag 104 1",
            "teleport 2768 624 4",
            "wait 12",
            "state after",
        ],
        ["STATE before", "STATE after"],
    ),
    # At this coordinate revision 7 reports clear ground. Check the
    # collision ring after map loading, independently of the pack decoder.
    "terrain": (["teleport 1768 336 4", "wait 10", "state finished"], ["surface=0x80(solid)"]),
    "lobby": (
        ["flag 11 1", "flag 143 0"] + LOBBY + ["state locked", "flag 143 1"] + LOBBY + ["state finished"],
        ["DOOR_TRANSITION>TEXT_WAIT_FADE", "DOOR_TRANSITION>SCREEN_TRANSITION"],
    ),
    # Check NPC 1523 twice with A, which talks and checks.
    # The second search must leave the inventory alone.
    "trash": (
        ["flag 11 1", "flag 916 0", "teleport 5736 3576 0", "wait 20", "15 UP"]
        + (["press A", "wait 106"] + FINISH + ["flag 916", "digest"]) * 2,
        ["Ness dug around in the trash", "There is a Broken gadget", "Ness takes it."],
    ),
    "courier": (
        PICKUP + ORDER + ["until in:SELECTION_MENU 2400 advance", "wait 25", "text", "state charge"] + YES + RECEIPT,
        ["[Stored Goods(1)]| Hamburger", "I'm here to deliver your", "Your charge is $18."],
    ),
    # A solid tile forces the real courier to exhaust its route attempts.
    "unreachable": (
        ["store 90"] + SETUP + ORDER + ["teleport 32 32 4", "until in:TEXT_PROMPT 9500 -"] + RECEIPT,
        ["couldn't find your location", "I should give up."],
    ),
    "pizza-small": (pizza(False) + HANDOFF, ["one small pizza?", "Here is your pizza pie", "That'll be $48."]),
    "pizza-large": (pizza(True) + HANDOFF, ["one large pizza?", "Here is your pizza pie", "That'll be $238."]),
    "pizza-lost": (
        pizza(False)
        + ["teleport 32 32 4", "until in:TEXT_PROMPT 20000 -"]
        + FINISH
        + ["flag 180", "flag 179", "digest"],
        ["I couldn't deliver the pizza.", "I am going to give up and go"],
    ),
    # Walk up to the phone, choose Mom and back out of Tracy's menu.
    "phone": (
        PHONE + ["press DOWN", "wait 25", "press A", "wait 180", "text"] + MENU + ["press B"] + FINISH,
        ["[Call", "[Mom]", "[Tracy]"],
    ),
    # Unlock the two optional services and call both from the same phone.
    "contacts": (
        ["flag 202 1", "flag 203 1"]
        + SETUP
        + CALL
        + ["text", "snap contacts"]
        + ["press DOWN 3", "wait 20", "press A", "wait 110", "text"]
        + PICK
        + ["text", "press B", "wait 40"]
        + FINISH
        + ["restore contacts", "press DOWN 4", "wait 20", "press A", "wait 110", "text"]
        + FINISH,
        [
            "[Escargo Express] [Mach Pizza] [Stoic Club]",
            "[Mach Pizza]| @Hello!",
            "[Small] [Medium] [Large]",
            "Call again!",
            "[Stoic Club]| @Hello,",
            "having you here.",
        ],
    ),
    # ShopSys Saturn_Font_Check runs on the quantity question.
    "saturn-quantity": (
        ["money 900", "say F5B870"] + PICK + YES + PICK + YES + PICK + ["text", "press B", "wait 35"] + PICK + LEAVE,
        ["MENU_FONT w1=1", "MENU w1| >[one] [many]"],
    ),
    # data_24.ccs Ruffini: HP window blink, normal and black (_enable_blink,
    # _disable_blink, _black_box).
    "ruffini": (
        ["say F4567C", "until in:TEXT_PROMPT 600 -", "wait 20", "text"] + FINISH,
        ["Ruff!", "the window will flash."],
    ),
    # data_53.ccs Moonside: Store_HP, HP_Red_Box, close_hp, Restore_HP and
    # Restore_HP_Box_Palette. Upstream's Restore_HP puts back only the HP
    # targets after close_hp snapped current HP to 0, which ends in a game
    # over; the native fix (owner approved) restores current HP too, so the
    # party walks on with its HP back.
    "moonside": (
        ["join 3", "wait 5", "hpt", "say F930C7", "until idle 3000 advance", "wait 120", "state over", "hpt"],
        ["HP drops to 0!", "got hurt and collapsed...", "lost the battle..."],
    ),
    # data_19.ccs Dad's "turn the power OFF" call: doFadeOut, then Reset
    # reboots to the start of the game.
    "reset": (
        [
            "say F88A72",
            "until in:FADE_WAIT 900 advance",
            "state fading",
            "wait 150",
            "until in:SELECTION_MENU 2500 START|-",
            "state rebooted",
        ],
        ["We're a great team", "pressing RESET."],
    ),
    # Not an asmcall: the Toto sailor's US line runs on into a label Redux
    # relocated, so his wife's name only appears through the written jump.
    "runon": (["say 12DC01", "until idle 900 advance"] + FINISH, ["my wife,", "Jill...", "Is our relationship over?"]),
    # Not an asmcall: Goods > ATM card > Help! reads the item's help text
    # pointer, which the pack now takes from Redux.
    "help": (
        [
            "give 177",
            "press X",
            "wait 56",
            "press A",
            "wait 25",
            "press RIGHT",
            "wait 25",
            "press A",
            "wait 25",
            "press DOWN",
            "wait 25",
            "press DOWN",
            "wait 25",
            "press DOWN",
            "wait 25",
            "press A",
            "wait 60",
            "until idle 3000 B|-",
            "state finished",
        ],
        ["<ATM card>", "don't leave home", "without it..."],
    ),
    # goods_menu_equip.ccs: Use equips, takes off again, swaps one bat for
    # another and refuses what Ness can't wear. Item 1 is the Cookie he starts with.
    "goods-equip": (
        ["give 17"] + goods_use(1) + ["digest"] + goods_use(1) + ["state finished"],
        ["TEXT w1| @(Ness's offense", "changed from 2 to 6)", "@Ness unequipped the Cracked"],
    ),
    "goods-swap": (
        ["give 17", "give 18"]
        + goods_use(1)
        + goods_use(2)
        + [
            "flag 1008",
            "press X",
            "wait 56",
            "press RIGHT",
            "wait 25",
            "press A",
            "wait 80",
            "text",
            "press B",
            "wait 60",
            "press B",
            "wait 60",
            "state finished",
        ],
        ["changed from 2 to 6)", "changed from 6 to 10)", "FLAG 1008 = 0", "Weapon: Tee ball bat", "Offense:10"],
    ),
    "goods-refuse": (["give 28"] + goods_use(1) + ["state finished"], ["@Ness can't equip the Fry pan."]),
    # psi_battle_anims.ccs Lifeup outside battle: In_Battle_Check returns 0.
    "lifeup": (["say FBB3BB"] + FINISH, []),
    # keyitems.ccs open_which_window: SET/CLEAR_INSTANT_PRINTING around "Which?".
    "which": (["say FA288B", "wait 30", "text"], ["Which?"]),
    # keyitems.ccs ATM card, Use: CCUseItem runs the item through
    # OVERWORLD_USE_ITEM for the party leader.
    "use-item": (
        ["say FA1B4D", "until in:SELECTION_MENU 300 -", "wait 15", "text", "press A", "wait 30", "text"] + FINISH,
        ["Use", "Help!", "machine and insert the card."],
    ),
    # ShopMain.ccs: the Onett drugstore entry (l_0xc5d24b) runs ShopSys
    # BuySell_Shop, whose Selected_Item_String calls the US price check by its
    # raw address (call(0xc5e24b)). Buy one, buy two through the bulk picker,
    # and sell the Cookie for $3.
    "shop-buy": (
        ["money 900"]
        + SHOP
        + ["press A", "wait 40"]
        + PICK
        + ["press A", "wait 40"]
        + PICK
        + ["press A", "wait 40", "until in:SELECTION_MENU 1500 advance", "state bought", "press B", "wait 30"]
        + PICK
        + LEAVE,
        ["@Cracked bat?", "@How many?", "<equip>"],
    ),
    "shop-bulk": (
        ["money 900"]
        + SHOP
        + ["press A", "wait 40"]
        + PICK
        + ["press DOWN", "wait 15", "press DOWN", "wait 15", "press A", "wait 40"]
        + PICK
        + [
            "press RIGHT",
            "wait 20",
            "press A",
            "wait 60",
            "press UP",
            "wait 10",
            "press UP",
            "wait 30",
            "press A",
            "wait 60",
            "until in:SELECTION_MENU 900 advance",
            "state bought",
        ]
        + LEAVE,
        ["@Yo-yo?", "@Thanks a bunch!"],
    ),
    "shop-sell": (
        ["money 100", "give 88"]
        + SHOP
        + ["press RIGHT", "wait 20", "press A", "wait 40"]
        + PICK
        + ["text", "press RIGHT", "wait 15", "press A", "wait 40"]
        + PICK
        + ["press A", "wait 40", "until in:SELECTION_MENU 900 advance", "state sold"]
        + LEAVE,
        ["@The Cookie?", "I'll buy it for $3."],
    ),
    # expand_shops.ccs shops 66-68 replace 51, 11 and 35 once their flags are set.
    "shop-66": (
        ["flag 982 1", "say F5BD36"] + PICK + ["text", "press B", "wait 30"] + FINISH,
        ["[French fry pan] [Crusher beam] [Pencil rocket x20] [Bottled water DX] [Beef jerky] [Secret herb]"],
    ),
    "shop-67": (
        ["flag 985 1", "say F5BC59"] + PICK + ["text", "press B", "wait 30"] + FINISH,
        ["[Defense spray] [Rust promoter] [Travel charm] [Copper bracelet] [Broken spray can]\n"],
    ),
    "shop-68": (
        ["flag 985 1", "say F5BCEB"] + PICK + ["text", "press B", "wait 30"] + FINISH,
        ["[Broken gadget] [Defense spray] [Rust promoter]\n"],
    ),
}


# ShopMain.ccs BuySell_Shop entries in ee106660. The Saturn greeting
# keeps its own lettering for Buy/Sell, then stock uses the regular font.
for shop, address, greeting, stock in (
    (8, "F5B792", "How may I help you?", "Tee ball bat"),
    (14, "F5B7F2", "How may I help you?", "Cold remedy"),
    (20, "F5B840", "How may I help you?", "T-rex's bat"),
    (23, "F5B870", "want zoom", "Bionic slingshot"),
    (24, "F5B87C", "want zoom", "Flame pendant"),
    (25, "F5B888", "want zoom", "Insecticide spray"),
    (35, "F5B90C", "Time for sports", "Sand lot bat"),
    (40, "F5B954", "What do you need?", "Big league bat"),
):
    font = 1 if shop in (23, 24, 25) else 0
    CASES[f"shop-{shop}"] = (
        [f"say {address}"]
        + PICK
        + ["text", "press A", "wait 40"]
        + PICK
        + ["text", "press B", "wait 30"]
        + PICK
        + LEAVE,
        [greeting, f"MENU_FONT w1={font}", "MENU_FONT w12=0", f"MENU w12| >[{stock}]"],
    )


def run(folder, name, steps):
    script = folder / f"{name}.play"
    script.write_text("\n".join(name_all(BOOT) + ["until idle 600"] + steps) + "\n", encoding="ascii")
    proc = subprocess.run(  # noqa: S603
        [EXE, "--game", "redux", "--headless", "--no-mods", "--pack", PACK, "--input", script],
        cwd=folder,
        capture_output=True,
        text=True,
        timeout=90,
    )
    trace = proc.stdout + proc.stderr
    script.with_suffix(".log").write_text(trace, encoding="utf-8")
    assert not proc.returncode and not re.search(
        r"ERR |TIMEOUT|WARNING|FATAL|WARN: unknown (script ID|callroutine)", trace
    ), script
    return trace


def check_unlocks(folder, save):
    # ee106660 psi_teleport_dest_table.yml. Each cast starts with exactly
    # one flag. The leader finishes four pixels east of the warp point.
    routes = [
        (209, "Onett", 2028, 1488),
        (210, "Twoson", 1412, 6560),
        (68, "Happy Happy", 3804, 7992),
        (211, "Threek", 5540, 9008),
        (213, "Winters", 500, 2312),
        (212, "Saturn Valley", 276, 7776),
        (136, "Dusty Dunes", 1284, 10008),
        (214, "Fourside", 3044, 4040),
        (215, "Summers", 4436, 2824),
        (217, "Scarabia", 1220, 4208),
        (216, "Dalaam", 4564, 3592),
        (218, "Deep Darkness", 5636, 7168),
        (219, "Tenda Village", 4516, 7112),
        (220, "Underworld", 2604, 2808),
    ]
    steps = ["flag 11 1", "learnpsi 1", "learnpsi 4", "teleport 4000 9300 6", "wait 10", "until idle 300"]
    steps += [f"flag {flag} 0" for flag, *_ in routes] + ["snap runway"]
    for flag, *_ in routes:
        steps += ["restore runway", f"flag {flag} 1"]
        for key in ("X", "DOWN", "A", "A"):
            steps += [f"press {key}", "wait 45"]
        steps += ["text", "press A", "wait 45", "until idle 1200", "state landed"]
    save.write_bytes(bytes(32768))
    trace = run(folder, "unlocks", steps)
    assert re.findall(r"^MENU w5\| (.*)$", trace, re.M) == [f">[{name}]" for _, name, *_ in routes]
    arrivals = trace.split("STATE landed ")[1:]
    assert len(arrivals) == len(routes)
    for (_, name, x, y), arrival in zip(routes, arrivals):
        state, party = arrival.splitlines()[:2]
        assert f"idle=yes input=1 pos=({x},{y})" in state and "PP 8/10" in party, name
    print("14 independent teleport unlocks passed")


def check_views(folder, save):
    from PIL import Image, ImageChops

    steps = ["flag 11 1", "snap room"]
    scenes = [
        ("coast", 640, 1488),
        ("town", 2024, 1488),
        ("neon", 7296, 3648),
        ("interior", 6016, 2112),
        ("swamp", 544, 9184),
        ("city", 6272, 3648),
    ]
    for width in (256, 400):
        for label, x, y in scenes:
            steps += [
                "restore room",
                f"viewport {width}x224",
                f"teleport {x} {y} 4",
                "wait 40",
                f"shot {label}{width}.png",
            ]
            if label == "coast":
                steps += ["wait 20", f"shot wave{width}.png", "wait 56", f"shot loop{width}.png"]
            if label == "neon":
                steps += ["wait 13", f"shot pulse{width}.png"]
    save.write_bytes(bytes(32768))
    run(folder, "views", steps)

    def frame(label, width):
        with Image.open(folder / f"{label}{width}.png") as image:
            assert image.size == (width, 224)
            return image.convert("RGB")

    for label in [name for name, _, _ in scenes] + ["wave", "loop", "pulse"]:
        # Above the coast the wide view has woods where the original has a flat colour.
        top = 32 if label in ("coast", "wave", "loop") else 0
        narrow = frame(label, 256).crop((0, top, 256, 224))
        wide = frame(label, 400).crop((72, top, 328, 224))
        assert narrow.getbbox() and narrow.tobytes() == wide.tobytes(), label
    # Isolate the water, away from Ness. Four frames at 19 ticks each.
    water = (0, 32, 112, 112)
    coast = frame("coast", 256).crop(water)
    assert ImageChops.difference(coast, frame("wave", 256).crop(water)).getbbox()
    assert coast.tobytes() == frame("loop", 256).crop(water).tobytes()
    assert ImageChops.difference(frame("neon", 256), frame("pulse", 256)).getbbox()
    print("Widescreen alignment, wave cycle and neon palette passed")


def main():
    if not PACK:
        sys.exit("Set REDUX_PACK to a pack built by ebtools/redux_pack.py")
    folder = Path(tempfile.mkdtemp(dir=EXE.parent, prefix="asmcall-"))
    print(folder)
    info = subprocess.check_output([EXE, "--game", "redux", "--profile-info"], cwd=folder, text=True)  # noqa: S603
    paths = dict(line.split("=", 1) for line in info.splitlines())
    if not Path(paths["pack"]).resolve().parent.parent.name.startswith("SaturnValleyQA"):
        raise RuntimeError("Requires the SV_ISOLATED_TEST build")
    save = (folder / paths["save"]).resolve()
    original = save.read_bytes() if save.exists() else None
    try:
        check_unlocks(folder, save)
        check_views(folder, save)
        for name, (steps, expected) in CASES.items():
            save.write_bytes(bytes(32768))
            trace = run(folder, name, steps)
            for text in expected:
                assert text in trace, (name, text)
            if "state finished" in steps:
                assert len(re.findall(r"STATE finished .*idle=yes", trace)) == steps.count("state finished"), name
            # data_19.ccs Escargo_Letterbox: bars while the courier talks, then gone.
            assert not re.search(r"STATE finished .* bars=", trace), name
            if name == "courier":
                assert re.search(r"STATE pickup .* bars=39", trace) and re.search(r"STATE charge .* bars=39", trace)
            if name in ("magikraken", "cop"):
                xp = 79267 if name == "magikraken" else 492
                assert f"Ness gained {xp} exp." in trace
                assert re.search(r"STATE returned .*idle=yes input=1 .*battle=0 ow_enemies=0", trace)
            if name == "event_tile":
                assert re.search(r"STATE before .*surface=0x80", trace)
                assert re.search(r"STATE after .*surface=0x00", trace)
            if name == "lobby":
                assert re.search(r"STATE locked .*idle=yes .*pos=\(5656,5984\) dir=UP", trace)
                assert re.search(r"STATE finished .*idle=yes .*pos=\(5912,5992\) dir=RIGHT", trace)
            if name == "trash":
                assert trace.count("Ness takes it.") == 1
                assert trace.count("FLAG 916 = 1") == 2
                assert re.findall(r"DIGEST .*? items=1:([0-9a-f]+)", trace) == [f"{FIRST_ITEM}05" + "00" * 12] * 2
            if name in ("courier", "unreachable"):
                assert re.findall(r"FLAG 181 = (\d)", trace) == ["1", "0"]
                items = re.findall(r"DIGEST .*? items=1:([0-9a-f]+)", trace)
                first = FIRST_ITEM + "00" * 13
                if name == "courier":
                    assert re.findall(r"FLAG 645 = (\d)", trace) == ["1", "0"]
                    assert items == [first, f"{FIRST_ITEM}5a" + "00" * 12], items
                    assert re.search(r"STATE stored .*money=82 ", trace)
                    assert re.search(r"STATE finished .*money=64 ", trace)
                else:
                    assert items == [first], items
                    assert re.search(r"STATE finished .*money=100 ", trace)
            if name.startswith("pizza-"):
                bag, cash, size = {
                    "pizza-small": ("5f", 452, "0"),
                    "pizza-large": ("61", 262, "1"),
                    "pizza-lost": ("00", 500, "0"),
                }[name]
                assert re.findall(r"FLAG 180 = (\d)", trace) == ["1", "0"]
                assert re.findall(r"FLAG 179 = (\d)", trace) == [size, "0"]
                assert re.search(rf"STATE finished .*money={cash} ", trace), name
                assert re.search(rf"DIGEST .*? items=1:{FIRST_ITEM}{bag}0", trace), re.search(r"items=\S+", trace)
            money = {"shop-buy": ("bought", 882), "shop-bulk": ("bought", 842), "shop-sell": ("sold", 103)}
            if name in money:
                label, cash = money[name]
                assert re.search(rf"STATE {label} .*money={cash} ", trace), name
            if name == "reset":
                assert "STATE fading" in trace and re.search(r"STATE rebooted .*SELECTION_MENU", trace), name
            if name == "moonside":
                assert re.search(r"STATE over .*modes=\[OVERWORLD\] idle=yes", trace), name
                before, after = re.findall(r"^HPT (.*) exp", trace, re.M)
                assert before == after and " 1:0/" not in after and " 3:0/" not in after, (before, after)
                party = trace.split("STATE over", 1)[1].splitlines()[1]
                assert party.startswith("PARTY") and " HP 0/" not in party, party
            print(name, "passed")
    finally:
        if original is not None:
            save.write_bytes(original)
        else:
            save.unlink(missing_ok=True)
    print("Redux asmcall checks passed")


if __name__ == "__main__":
    main()
