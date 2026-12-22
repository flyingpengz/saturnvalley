"""Plan a controller route on a colmap dump.
Usage: plan.py COL X0,Y0 X1,Y1 [margin] [blockfile]
Prints until lines. If the goal is unknown/unreachable, walks to the reachable
tile nearest the goal and prints '# partial' last."""
import collections, struct, sys
from pathlib import Path
d = open(sys.argv[1], "rb").read()
tx, ty, w, h = struct.unpack_from("<4H", d)
g = d[8:]
(sx, sy), (ex, ey) = (tuple(map(int, a.split(","))) for a in sys.argv[2:4])
m = int(sys.argv[4]) if len(sys.argv) > 4 else 1
blocked = set()
if len(sys.argv) > 5 and Path(sys.argv[5]).exists():
    for l in Path(sys.argv[5]).read_text().split():
        a, b = l.split(","); blocked.add((int(a), int(b)))
def solid(x, y):
    return (x, y) in blocked or not (tx <= x < tx + w and ty <= y < ty + h) or g[(y - ty) * w + (x - tx)] & 0xC0
def ok(cx, cy):
    return all(not solid(x, y) for x in range(cx - 1 - m, cx + 1 + m) for y in range(cy - m, cy + 2 + m))
start, goal = (sx // 8, sy // 8), (ex // 8, ey // 8)
prev = {start: None}; q = collections.deque([start])
while q:
    c = q.popleft()
    if c == goal: break
    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        n = (c[0] + dx, c[1] + dy)
        if n not in prev and (ok(*n) or n == goal):
            prev[n] = c; q.append(n)
partial = goal not in prev
if partial:
    goal = min(prev, key=lambda c: (abs(c[0] - goal[0]) + abs(c[1] - goal[1])))
    if goal == start:
        sys.exit("no progress possible")
path = []; c = goal
while c: path.append(c); c = prev[c]
path.reverse()
runs = []
for a, b in zip(path, path[1:]):
    d_ = (b[0] - a[0], b[1] - a[1])
    if runs and runs[-1][0] == d_: runs[-1][1] = b
    else: runs.append([d_, b])
names = {(1, 0): ("x>", "RIGHT"), (-1, 0): ("x<", "LEFT"), (0, 1): ("y>", "DOWN"), (0, -1): ("y<", "UP")}
for d_, end in runs:
    cond, key = names[d_]
    v = end[0] * 8 + 4 if d_[0] else end[1] * 8 + 4
    v = v - 1 if cond[1] == ">" else v + 1
    print(f"until {cond}{v} 900 {key}")
if partial:
    print("# partial")
