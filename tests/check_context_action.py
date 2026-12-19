"""Context action regression: a present opened with A must hold its gift.

From the repo root with a built runtime executable, game data set up and the
story saves in playtest/saves:

    python tests/check_context_action.py

Opens the present in Tracy's room (npc 1412, a Cracked bat), the first
present on the Onett hilltop (npc 1407, a Bread roll) and a $1000 present
(npc 1495) with Check (L) and with the context action (A). The
gift sits in the text window's memory, which the context action opened only
after the search, so its presents said they were empty. Set EB_BIN to test
another executable and EB_PACK to pass --pack.
"""

import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EXE = Path(
    os.environ.get("EB_BIN") or ROOT / "port/unix/build" / ("earthbound.exe" if os.name == "nt" else "earthbound")
)
BOOT = ["300 -", "1 START", "200 -", "1 A", "120 -", "1 A", "120 -", "1 A", "until idle 900"]
CASES = [
    ("01-Start", 805, "7464 754", "There is a Cracked bat inside!"),
    ("02-Sharks", 800, "1904 434", "There is a Bread roll inside!"),
    ("24-Museum", 888, "2600 9850", "$1000 dollars."),
]


def run(save, flag, where, button, folder):
    shutil.copyfile(ROOT / "playtest/saves" / f"{save}.srm", folder / "s.srm")
    lines = [*BOOT, f"flag {flag} 0", "setting gameplay.context_action 1", f"teleport {where} 0", "wait 30"]
    lines += [f"press {button}", "until idle 600 advance", "end"]
    (folder / "t.play").write_text("\n".join(lines) + "\n")
    args = [str(EXE), "--headless", "--game", "earthbound", "--no-mods", "--viewport", "256x224"]
    args += ["--save", "s.srm", "--record-audio", os.devnull, "--input", "t.play"]
    if os.environ.get("EB_PACK"):
        args += ["--pack", os.environ["EB_PACK"]]
    proc = subprocess.run(args, cwd=folder, capture_output=True, text=True, timeout=300)  # noqa: S603
    assert proc.returncode == 0, (proc.stdout + proc.stderr)[-2000:]
    return [line for line in proc.stdout.splitlines() if line.startswith("TEXT w1|")]


def main():
    missing = [save for save, *_ in CASES if not (ROOT / "playtest/saves" / f"{save}.srm").exists()]
    if missing:
        print(f"skipped: no story saves {missing} in playtest/saves")
        return
    with tempfile.TemporaryDirectory(prefix="context-action-") as scratch:
        folder = Path(scratch)
        for save, flag, where, gift in CASES:
            for button in ("L", "A"):
                text = run(save, flag, where, button, folder)
                assert any(gift in line for line in text), f"{save} {button}: {text}"
                print(f"{save} present with {button}: {gift}")
    print("context action check passed")


if __name__ == "__main__":
    try:
        main()
    except AssertionError as e:
        print(f"FAIL: {e}")
        sys.exit(1)
