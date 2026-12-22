"""Render a colmap dump to PNG (white=open, black=solid 0xC0, blue=other flags). Marks given points."""
import struct, sys, zlib
path, out = sys.argv[1], sys.argv[2]
pts = [tuple(map(int, p.split(","))) for p in sys.argv[3:]]
d = open(path, "rb").read()
tx, ty, w, h = struct.unpack_from("<4H", d)
g = d[8:]
rows = []
for y in range(h):
    r = bytearray()
    for x in range(w):
        f = g[y * w + x]
        c = (0, 0, 0) if f & 0xC0 else ((120, 160, 255) if f else (255, 255, 255))
        r += bytes(c)
    rows.append(r)
for i, (px, py) in enumerate(pts):
    cx, cy = px // 8 - tx, py // 8 - ty
    for yy in range(cy - 3, cy + 4):
        for xx in range(cx - 3, cx + 4):
            if 0 <= xx < w and 0 <= yy < h:
                rows[yy][xx * 3:xx * 3 + 3] = bytes([(255, 0, 0), (0, 180, 0), (255, 140, 0), (160, 0, 200)][i % 4])
raw = b"".join(b"\0" + bytes(r) for r in rows)
def chunk(t, b): return struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b))
open(out, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))
print(w, h, tx, ty)
