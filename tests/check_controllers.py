"""Controller regression: pad families, button layouts, unplugging and remapping.

From the repo root with a built runtime executable and game data set up:

    python tests/check_controllers.py

Plugs software controllers with real pads' USB ids into a headless run (the
input script's vpad command), presses each button and reads the SNES pad it
gives. Xbox, PlayStation and generic pads keep their positions (bottom = A);
Switch and Switch 2 pads keep their labels, the SNES layout (right = A,
bottom = B). Unplugging releases everything, and a remapped button follows
its label on every family. Set EB_BIN to test another executable and EB_PACK
to pass --pack.
"""

import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EXE = Path(
    os.environ.get("EB_BIN") or ROOT / "port/unix/build" / ("earthbound.exe" if os.name == "nt" else "earthbound")
)

PAD_B, PAD_Y, PAD_SELECT, PAD_START = 0x8000, 0x4000, 0x2000, 0x1000
PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT = 0x0800, 0x0400, 0x0200, 0x0100
PAD_A, PAD_X, PAD_L, PAD_R = 0x0080, 0x0040, 0x0020, 0x0010

# The SDL button names are positions: a = bottom, b = right, x = left, y = top
POSITIONAL = {"a": PAD_A, "b": PAD_B, "x": PAD_X, "y": PAD_Y}
SNES_LAYOUT = {"a": PAD_B, "b": PAD_A, "x": PAD_Y, "y": PAD_X}
COMMON = {
    "dpup": PAD_UP,
    "dpdown": PAD_DOWN,
    "dpleft": PAD_LEFT,
    "dpright": PAD_RIGHT,
    "start": PAD_START,
    "back": PAD_SELECT,
    "leftshoulder": PAD_L,
    "rightshoulder": PAD_R,
}
FAMILIES = {
    "xbox": ("xbox", POSITIONAL),
    "ps4": ("playstation", POSITIONAL),
    "ps5": ("playstation", POSITIONAL),
    "switch": ("nintendo", SNES_LAYOUT),
    "switch2": ("nintendo", SNES_LAYOUT),
    "generic": ("xbox", POSITIONAL),
}
# Default bindings, so a developer's own settings.ini can't change the result
DEFAULTS = [
    ("up", "dpup"),
    ("down", "dpdown"),
    ("left", "dpleft"),
    ("right", "dpright"),
    ("a", "a"),
    ("b", "b"),
    ("x", "x"),
    ("y", "y"),
    ("l", "leftshoulder"),
    ("r", "rightshoulder"),
    ("start", "start"),
    ("select", "back"),
]


def run(lines, folder, game="earthbound"):
    play = folder / "pads.play"
    play.write_text("\n".join(["wait 30", *(f"bindpad {a} {b}" for a, b in DEFAULTS), *lines, "end"]) + "\n")
    args = [str(EXE), "--headless", "--game", game, "--no-mods", "--input", str(play)]
    pack = os.environ.get("REDUX_PACK" if game == "redux" else "EB_PACK")
    if pack:
        args += ["--pack", pack]
    proc = subprocess.run(args, cwd=folder, capture_output=True, text=True, timeout=300)  # noqa: S603
    out = proc.stdout + proc.stderr
    assert proc.returncode == 0, out[-2000:]
    assert "ERR" not in out, [line for line in out.splitlines() if "ERR" in line]
    # each check is a 'note' line followed by the PADS line it labels
    found = re.findall(r"^> (\S+)\nPADS last=(\w+) style=(\w+) live=0x([0-9a-f]{4})", out, re.M)
    return {label: (last, style, int(live, 16)) for label, last, style, live in found}


def main():
    lines, want = [], {}
    for kind, (style, face) in FAMILIES.items():
        lines += [f"vpad add {kind}", "wait 2"]
        for button, bit in {**face, **COMMON}.items():
            label = f"{kind}-{button}"
            lines += [f"vpad {button} 1", "wait 1", f"note {label}", "pads", f"vpad {button} 0"]
            want[label] = ("pad", style, bit)
        lines += ["vpad leftx -30000", "wait 1", f"note {kind}-stick", "pads", "vpad leftx 0"]
        want[f"{kind}-stick"] = ("pad", style, PAD_LEFT)
        # unplugged while a button is held: nothing stays pressed
        lines += ["vpad a 1", "wait 1", "vpad remove", "wait 2", f"note {kind}-unplugged", "pads"]
        want[f"{kind}-unplugged"] = ("pad", style, 0)
    # remapping is by label: the button labelled X confirms on every family
    lines += ["bindpad a x", "vpad add switch2", "wait 2", "vpad y 1", "wait 1", "note remap-switch2-top", "pads"]
    lines += ["vpad y 0", "vpad b 1", "wait 1", "note remap-switch2-right", "pads", "vpad remove", "wait 2"]
    lines += ["vpad add xbox", "wait 2", "vpad x 1", "wait 1", "note remap-xbox-left", "pads", "vpad remove"]
    want["remap-switch2-top"] = ("pad", "nintendo", PAD_A)
    want["remap-switch2-right"] = ("pad", "nintendo", 0)
    want["remap-xbox-left"] = ("pad", "xbox", PAD_A)

    # The Run button is Redux's Y. In EarthBound it is an option of its own.
    trigger = ["vpad add xbox", "wait 2", "vpad lefttrigger 32767", "wait 1", "note run-{}", "pads"]
    trigger += ["vpad lefttrigger -32768", "wait 1", "note run-{}-off", "pads", "vpad remove"]
    games = {"earthbound": lines + [line.format("earthbound") for line in trigger]}
    want |= {"run-earthbound": ("pad", "xbox", 0), "run-earthbound-off": ("pad", "xbox", 0)}
    if os.environ.get("REDUX_PACK"):
        games["redux"] = [line.format("redux") for line in trigger]
        want |= {"run-redux": ("pad", "xbox", PAD_Y), "run-redux-off": ("pad", "xbox", 0)}

    got = {}
    for game, steps in games.items():
        with tempfile.TemporaryDirectory(prefix="controllers-") as scratch:
            got |= run(steps, Path(scratch), game)
    bad = [f"{k}: want {v}, got {got.get(k)}" for k, v in want.items() if got.get(k) != v]
    assert not bad, "\n".join(bad)
    print(f"{len(want)} controller checks across {len(FAMILIES)} pad families")
    print("controller check passed")


if __name__ == "__main__":
    try:
        main()
    except AssertionError as e:
        print(f"FAIL: {e}")
        sys.exit(1)
