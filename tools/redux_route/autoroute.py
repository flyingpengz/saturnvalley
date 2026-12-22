"""Build a deterministic walking route from a snapshot, fighting battles on the way.
Usage: autoroute.py SNAP PREFIXFILE GX,GY OUTFILE [margin]"""
import os, re, subprocess, sys
from pathlib import Path
HERE = Path(__file__).resolve().parent
WORK = Path(os.environ.get("REDUX_ROUTE_WORK", HERE.parents[1] / "port/unix/build/isolated/route-work"))
WORK.mkdir(parents=True, exist_ok=True)
PY = sys.executable
snap, prefix_file, goal, out = sys.argv[1:5]
margin = sys.argv[5] if len(sys.argv) > 5 else "1"
prefix = [l for l in Path(prefix_file).read_text().splitlines() if l.strip()] if Path(prefix_file).exists() else []
col, block = WORK / "auto.col", WORK / "auto.block"
block.write_text("")
def run(steps):
    r = subprocess.run([PY, str(HERE / "explore.py"), snap, ";".join(steps)], capture_output=True, text=True)
    return r.stdout
stuck = 0
for attempt in range(60):
    trace = run(prefix + ["state here"])
    m = re.findall(r"STATE here .*?pos=\((\d+),(\d+)\)", trace)
    if not m:
        sys.exit("no position:\n" + trace[-1500:])
    x, y = map(int, m[-1])
    box = (max(0, x - 1500), max(0, y - 1500), x + 1500, y + 1500)
    run(prefix + [f"colmap {box[0]} {box[1]} {box[2]} {box[3]} {col}"])
    plan = None
    for mg in (margin, "0"):
        p = subprocess.run([PY, str(HERE / "plan.py"), str(col), f"{x},{y}", goal, mg, str(block)], capture_output=True, text=True)
        if p.returncode == 0:
            plan = p.stdout.splitlines(); break
    if plan is None:
        sys.exit(f"no path from {x},{y}")
    partial = "# partial" in plan
    segs = [s for s in plan if s.startswith("until")]
    steps = []
    for i, s in enumerate(segs):
        steps += [s, f"state w{i}"]
    trace = run(prefix + steps)
    states = dict(re.findall(r"STATE (w\d+) (.*)", trace))
    done = True
    for i, s in enumerate(segs):
        st = states.get(f"w{i}", "")
        pos = re.search(r"pos=\((\d+),(\d+)\)", st)
        if "battle=0" not in st or "BATTLE" in st or "idle=battle" in st:
            prefix += steps[: 2 * i + 1] + ["until idle 12000 A|-", "state fought"]
            print(f"battle on segment {i} at {pos.group(0)}", flush=True)
            done = False; break
        cond = re.match(r"until ([xy])([<>])(\d+)", s)
        v = int(pos.group(1 if cond.group(1) == "x" else 2))
        if not (v < int(cond.group(3)) if cond.group(2) == "<" else v > int(cond.group(3))):
            prefix += steps[: 2 * i + 1]
            px, py = int(pos.group(1)) // 8, int(pos.group(2)) // 8
            dx, dy = {"x>": (1, 0), "x<": (-1, 0), "y>": (0, 1), "y<": (0, -1)}[cond.group(1) + cond.group(2)]
            cells = [(px + dx * k + o * dy, py + dy * k + o * dx) for k in (1, 2, 3) for o in (-1, 0, 1)]
            if dy > 0: cells += [(c[0], c[1] + 1) for c in cells]
            block.write_text(block.read_text() + " " + " ".join(f"{a},{b}" for a, b in cells))
            print(f"blocked on segment {i} ({s}) at {pos.group(0)}; marking ahead", flush=True)
            done = False; break
    if done:
        prefix += steps
        if not partial:
            Path(out).write_text("\n".join(prefix) + "\n")
            print("route complete,", len(prefix), "steps ->", out)
            break
        print("reached the edge of the known area; replanning", flush=True)
        block.write_text("")
else:
    sys.exit("gave up")
