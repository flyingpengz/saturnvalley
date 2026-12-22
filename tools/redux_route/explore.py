"""Restore snapshot NAME in the isolated QA build, play steps, print the trace.

Usage: REDUX_PACK=pack python explore.py NAME 'step;step;...'
Snapshots ('snap X') live in the isolated QA profile's snaps folder.
"""
import os, re, subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
EXE = ROOT / "port/unix/build/isolated/earthbound.exe"
# Work folder for snapshots and dumps; override with REDUX_ROUTE_WORK.
WORK = Path(os.environ.get("REDUX_ROUTE_WORK", ROOT / "port/unix/build/isolated/route-work"))
sys.path.insert(0, str(ROOT / "tests"))
from check_smooth_camera import BOOT  # noqa: E402
PACK = os.environ["REDUX_PACK"]
folder = Path(tempfile.mkdtemp(dir=EXE.parent, prefix="explore-"))
steps = BOOT + [f"restore {sys.argv[1]}", "wait 5", "state restored"] + [s.strip() for s in sys.argv[2].split(";") if s.strip()]
play = folder / "x.play"; play.write_text("\n".join(steps) + "\n", encoding="ascii")
p = subprocess.run([EXE, "--game", "redux", "--headless", "--no-mods", "--pack", PACK, "--input", play],
                   cwd=folder, capture_output=True, text=True, timeout=900)
out = p.stdout + p.stderr
(folder / "x.log").write_text(out, encoding="utf-8")
tail = out[out.find("STATE restored"):]
last = None
for l in tail.splitlines():
    if re.match(r"(STATE|PARTY|NEAR|TEXT w|WIN w|MENU|WARN|ERR|UNTIL|SHOT|FLAG|SNAP|TELEPORT|BATTLE|DIGEST)", l) and l != last:
        print(l[:230]); last = l
print("rc", p.returncode, folder)
