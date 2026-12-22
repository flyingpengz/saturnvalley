"""Print absolute pixel positions of NPC ids from Redux map_sprites.yml."""
import os, re, sys
want = {int(a) for a in sys.argv[1:]}
ay = ax = None
for line in open(os.environ.get("REDUX_CHECKOUT", "F:/external/MaternalBound-Redux") + "/Project/map_sprites.yml"):
    if m := re.match(r"^(\d+):", line): ay = int(m.group(1))
    elif m := re.match(r"^  (\d+):", line): ax = int(m.group(1))
    elif m := re.search(r"NPC ID: (\d+), X: (\d+), Y: (\d+)", line):
        n, x, y = map(int, m.groups())
        if n in want: print(n, "x", ax * 256 + x, "y", ay * 256 + y)
