"""Draw SaturnValley's app icon: the main menu's ringed planet over its hills.

    python port/unix/package/make_icon.py OUT.png|OUT.icns

Our own art, so the packages carry nothing from the game. Needs Pillow.
"""

import sys
from pathlib import Path

from PIL import Image

SIZE = 64  # one unit is one block of the finished 1024 px picture
SKY = [(22, 20, 56), (32, 25, 73), (48, 32, 95), (71, 41, 116), (101, 57, 132), (152, 72, 137)]
STARS = [(10, 9), (18, 20), (51, 8), (55, 24), (8, 33), (31, 6), (57, 38), (43, 12)]
PLANET = [(237, 191, 133), (199, 138, 130), (128, 87, 125)]
RING = (252, 227, 171)
HILLS = [((100, 53, 119), 20, 7, 13), ((54, 41, 89), 13, 5, 9), ((22, 22, 50), 7, 4, 11)]


def draw() -> Image.Image:
    img = Image.new("RGBA", (SIZE, SIZE))
    px = img.load()
    for y in range(SIZE):
        for x in range(SIZE):
            px[x, y] = (*SKY[y * len(SKY) // SIZE], 255)
    for x, y in STARS:
        px[x, y] = (255, 240, 214, 255)
    for y in range(-18, 19):
        for x in range(-30, 31):
            tilt = y + x * 0.28
            ring = x * x / 784 + tilt * tilt / 42
            ball = x * x + y * y < 196
            if 0.52 < ring < 1 and (tilt > 0 or not ball):
                color = RING
            elif ball:
                shade = (x + 4) ** 2 + (y + 5) ** 2
                color = PLANET[0 if shade < 90 else 1 if shade < 210 else 2]
            else:
                continue
            px[SIZE // 2 + x, 26 + y] = (*color, 255)
    for color, base, rise, width in HILLS:
        for x in range(SIZE):
            height = base + abs((x + base) % (width * 2) - width) * rise // width
            for y in range(SIZE - height, SIZE):
                px[x, y] = (*color, 255)
    # Rounded corners, in the same blocks
    r = 12
    for y in range(SIZE):
        for x in range(SIZE):
            dx, dy = max(r - x, x - (SIZE - 1 - r), 0), max(r - y, y - (SIZE - 1 - r), 0)
            if dx * dx + dy * dy > r * r:
                px[x, y] = (0, 0, 0, 0)
    return img


def main() -> None:
    out = Path(sys.argv[1])
    if out.suffix == ".icns":
        # macOS icons keep a margin around the shape
        canvas = Image.new("RGBA", (1024, 1024))
        canvas.paste(draw().resize((832, 832), Image.Resampling.NEAREST), (96, 96))
        canvas.save(out)
    else:
        draw().resize((512, 512), Image.Resampling.NEAREST).save(out)


if __name__ == "__main__":
    main()
