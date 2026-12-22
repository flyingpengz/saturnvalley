"""List Redux doors (source px -> dest px). Args: dest box x0 y0 x1 y1 in px, or 'src' box."""
import os, re, sys
mode = sys.argv[1]; x0, y0, x1, y1 = map(int, sys.argv[2:6])
txt = open(os.environ.get("REDUX_CHECKOUT", "F:/external/MaternalBound-Redux") + "/Project/map_doors.yml").read()
txt = re.sub(r",\n\s+", ", ", txt)
ay = ax = None
for line in txt.splitlines():
    if m := re.match(r"^(\d+):", line): ay = int(m.group(1)); continue
    if m := re.match(r"^  (\d+):", line): ax = int(m.group(1)); continue
    m = re.search(r"X: (\d+), Y: (\d+), Type: (\w+)(.*)\}", line)
    if not m: continue
    sx, sy = ax * 256 + int(m.group(1)) * 8, ay * 256 + int(m.group(2)) * 8
    dm = re.search(r"Destination X: (\d+), Destination Y: (\d+)", m.group(4))
    dx, dy = (int(dm.group(1)) * 8, int(dm.group(2)) * 8) if dm else (None, None)
    px, py = (sx, sy) if mode == "src" else (dx, dy)
    if px is not None and x0 <= px <= x1 and y0 <= py <= y1:
        print(f"src ({sx},{sy}) {m.group(3)} -> ({dx},{dy}) {m.group(4)[:110]}")
