"""Makes the TsushimaVR launcher icon from code, so that it can be made again.

An original mark (a fan mod: no game logos, art or fonts): a vermilion sun, the colour
of a seal and of the launcher's one accent (docs/LAUNCHER-DESIGN.md), cut by a curved
paper-white blade with an ink grip. Transparent background, so it sits on light and
dark taskbars alike.

Every size is drawn on its own grid, supersampled and box-filtered down, and the small
sizes (32 px and under) use a bolder variant so that the blade still reads at 16 px.

    python tools/make_icon.py              writes assets/icon/tsushimavr.ico and
                                           assets/icon/tsushimavr_1024.png
    python tools/make_icon.py --candidates also writes assets/icon/candidates.png,
                                           the three designs at 256, 32 and 16 px

Needs Pillow.
"""

import argparse
import io
import math
import struct
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "assets" / "icon"

# The launcher's palette (docs/LAUNCHER-DESIGN.md).
VERMILION = (184, 54, 42, 255)  # #B8362A
PAPER = (234, 228, 214, 255)  # #EAE4D6
INK = (23, 24, 27, 255)  # #17181B
PAGE = (23, 24, 27, 255)

ICO_SIZES = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]
SUPERSAMPLE = 16  # each pixel is drawn as 16 x 16 and averaged


class Canvas:
    """Draws in unit coordinates: (0, 0) is the middle, the icon spans -1 to 1."""

    def __init__(self, size, ss=None):
        self.size = size
        self.ss = ss or SUPERSAMPLE
        self.n = size * self.ss
        self.img = Image.new("RGBA", (self.n, self.n), (0, 0, 0, 0))
        self.draw = ImageDraw.Draw(self.img)

    def px(self, x, y):
        half = self.n / 2
        return (half + x * half, half + y * half)

    def disc(self, cx, cy, r, fill):
        x0, y0 = self.px(cx - r, cy - r)
        x1, y1 = self.px(cx + r, cy + r)
        self.draw.ellipse([x0, y0, x1, y1], fill=fill)

    def ellipse(self, cx, cy, rx, ry, fill):
        x0, y0 = self.px(cx - rx, cy - ry)
        x1, y1 = self.px(cx + rx, cy + ry)
        self.draw.ellipse([x0, y0, x1, y1], fill=fill)

    def poly(self, points, fill):
        self.draw.polygon([self.px(x, y) for x, y in points], fill=fill)

    def rrect(self, x0, y0, x1, y1, r, fill):
        a = self.px(x0, y0)
        b = self.px(x1, y1)
        self.draw.rounded_rectangle([a, b], radius=r * self.n / 2, fill=fill)

    def result(self):
        # Box filter: the exact average of each supersampled block, premultiplied so
        # that the transparent edges do not go dark.
        return self.img.reduce(self.ss) if self.ss > 1 else self.img


def _quad(a, c, b, t):
    """A point on the quadratic curve a -> b bent towards c."""
    u = 1 - t
    return (u * u * a[0] + 2 * u * t * c[0] + t * t * b[0], u * u * a[1] + 2 * u * t * c[1] + t * t * b[1])


def _normal(a, c, b, t):
    u = 1 - t
    dx = 2 * u * (c[0] - a[0]) + 2 * t * (b[0] - c[0])
    dy = 2 * u * (c[1] - a[1]) + 2 * t * (b[1] - c[1])
    length = math.hypot(dx, dy)
    return (-dy / length, dx / length)


def design_katana(size, small):
    """A: the sun with a curved blade across it, the tip to the top right."""
    cv = Canvas(size)
    cv.disc(0, 0, 0.98, VERMILION)

    # The sword's line: from the pommel (bottom left) to the tip (top right), bent so
    # that the back of the blade is convex (the sori).
    start = (-0.62, 0.62)
    end = (0.64, -0.64)
    bend = 0.10 if not small else 0.06
    ctrl = ((start[0] + end[0]) / 2 + bend, (start[1] + end[1]) / 2 + bend)

    grip_end = 0.30  # fraction of the line
    blade_w = 0.21 if small else 0.13
    grip_w = 0.25 if small else 0.15

    # Blade: the edge is on the outside of the bend (lower right); the back (upper
    # left) runs straight on to the tip and the edge sweeps up to meet it (the kissaki).
    steps = 64
    back, edge = [], []
    for i in range(steps + 1):
        t = grip_end + (1 - grip_end) * i / steps
        p = _quad(start, ctrl, end, t)
        n = _normal(start, ctrl, end, t)  # towards the lower right
        frac = (t - grip_end) / (1 - grip_end)
        w = blade_w * (1 - 0.15 * frac)  # a slight taper
        edge_off = w * 0.5
        point = 0.80 if not small else 0.84
        if frac > point:
            x = (frac - point) / (1 - point)
            edge_off = w * 0.5 - w * x * x
        back.append((p[0] - n[0] * w * 0.5, p[1] - n[1] * w * 0.5))
        edge.append((p[0] + n[0] * edge_off, p[1] + n[1] * edge_off))
    cv.poly(back + edge[::-1], PAPER)

    # Grip (ink), with a squared end.
    grip = []
    side = []
    for i in range(17):
        t = 0.0 + grip_end * i / 16
        p = _quad(start, ctrl, end, t)
        n = _normal(start, ctrl, end, t)
        grip.append((p[0] + n[0] * grip_w * 0.5, p[1] + n[1] * grip_w * 0.5))
        side.append((p[0] - n[0] * grip_w * 0.5, p[1] - n[1] * grip_w * 0.5))
    cv.poly(grip + side[::-1], INK)

    # Guard (tsuba): an ink oval across the line.
    p = _quad(start, ctrl, end, grip_end)
    n = _normal(start, ctrl, end, grip_end)
    gw = 0.36 if small else 0.30
    gt = 0.11 if small else 0.075
    d = (-n[1], n[0])  # along the line
    pts = []
    for i in range(32):
        a = 2 * math.pi * i / 32
        u = math.cos(a) * gw * 0.5
        v = math.sin(a) * gt * 0.5
        pts.append((p[0] + n[0] * u + d[0] * v, p[1] + n[1] * u + d[1] * v))
    cv.poly(pts, INK)
    return cv.result()


def design_visor(size, small):
    """B: the sun with a headset's visor across it."""
    cv = Canvas(size)
    cv.disc(0, 0, 0.98, VERMILION)
    h = 0.62 if small else 0.52
    cv.rrect(-0.74, -h / 2, 0.74, h / 2, h * 0.42, PAPER)
    # The nose notch, cut back to the sun's colour.
    nw = 0.26 if small else 0.2
    cv.poly([(-nw / 2, h / 2 + 0.01), (nw / 2, h / 2 + 0.01), (0, h / 2 - (0.24 if small else 0.2))], VERMILION)
    # Two ink lenses.
    lr = 0.17 if small else 0.14
    cv.ellipse(-0.35, -0.02, lr * 1.25, lr, INK)
    cv.ellipse(0.35, -0.02, lr * 1.25, lr, INK)
    return cv.result()


def design_monogram(size, small):
    """C: a square seal with a geometric 'TV' cut from straight strokes."""
    cv = Canvas(size)
    cv.rrect(-0.94, -0.94, 0.94, 0.94, 0.26, VERMILION)
    s = 0.25 if small else 0.18  # stroke
    # T
    cv.poly([(-0.74, -0.62), (0.02, -0.62), (0.02, -0.62 + s), (-0.74, -0.62 + s)], PAPER)
    cv.poly([(-0.36 - s / 2, -0.62), (-0.36 + s / 2, -0.62), (-0.36 + s / 2, 0.66), (-0.36 - s / 2, 0.66)], PAPER)
    # V: two diagonals meeting at the bottom.
    top_y, bot_y = -0.62, 0.66
    l, r, mid = 0.0, 0.76, 0.38
    cv.poly([(l, top_y), (l + s * 1.1, top_y), (mid + s * 0.55, bot_y), (mid - s * 0.55, bot_y)], PAPER)
    cv.poly([(r - s * 1.1, top_y), (r, top_y), (mid + s * 0.55, bot_y), (mid - s * 0.55, bot_y)], PAPER)
    return cv.result()


DESIGNS = [("A  sun and blade", design_katana), ("B  sun and visor", design_visor), ("C  TV seal", design_monogram)]
CHOSEN = design_katana


def render(design, size):
    return design(size, small=size <= 32)


def write_ico(path, images):
    """An .ico with one entry per size: 32-bit BMP for the small ones, PNG for 256."""
    entries = []
    for img in images:
        w, h = img.size
        if w >= 256:
            buf = io.BytesIO()
            img.save(buf, format="PNG", optimize=True)
            data = buf.getvalue()
        else:
            header = struct.pack("<IiiHHIIiiII", 40, w, h * 2, 1, 32, 0, 0, 0, 0, 0, 0)
            rows = []
            px = img.tobytes("raw", "BGRA")
            for y in range(h - 1, -1, -1):
                rows.append(px[y * w * 4:(y + 1) * w * 4])
            mask_stride = ((w + 31) // 32) * 4
            mask = bytearray()
            alpha = img.getchannel("A").tobytes()
            for y in range(h - 1, -1, -1):
                row = bytearray(mask_stride)
                for x in range(w):
                    if alpha[y * w + x] == 0:
                        row[x // 8] |= 0x80 >> (x % 8)
                mask += row
            data = header + b"".join(rows) + bytes(mask)
        entries.append((w, h, data))
    out = bytearray(struct.pack("<HHH", 0, 1, len(entries)))
    offset = 6 + 16 * len(entries)
    for w, h, data in entries:
        out += struct.pack("<BBBBHHII", w % 256, h % 256, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    for _, _, data in entries:
        out += data
    path.write_bytes(bytes(out))


def candidates_sheet(path):
    """Each design at 256, 32 and 16 px (and 16 px enlarged 4x, pixel for pixel), on
    the launcher's dark page and on white."""
    cell = 280
    rows = len(DESIGNS)
    sheet = Image.new("RGBA", (cell * 4 * 2, cell * rows), (0, 0, 0, 255))
    for half, bg in enumerate([PAGE, (255, 255, 255, 255)]):
        x0 = half * cell * 4
        sheet.paste(Image.new("RGBA", (cell * 4, cell * rows), bg), (x0, 0))
        for r, (_, design) in enumerate(DESIGNS):
            y = r * cell
            big = render(design, 256)
            s32 = render(design, 32)
            s16 = render(design, 16)
            zoom = s16.resize((128, 128), Image.NEAREST)
            sheet.alpha_composite(big, (x0 + 12, y + 12))
            sheet.alpha_composite(s32, (x0 + cell + 124, y + 124))
            sheet.alpha_composite(s16, (x0 + cell * 2 + 132, y + 132))
            sheet.alpha_composite(zoom, (x0 + cell * 3 + 76, y + 76))
    sheet.convert("RGB").save(path, optimize=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--candidates", action="store_true", help="also write assets/icon/candidates.png")
    args = parser.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    images = [render(CHOSEN, s) for s in ICO_SIZES]
    write_ico(OUT / "tsushimavr.ico", images)
    # The 1024 px picture: drawn at 4x (16x would be a 16k canvas).
    big = _render_large(CHOSEN, 1024)
    big.save(OUT / "tsushimavr_1024.png", optimize=True)
    if args.candidates:
        candidates_sheet(OUT / "candidates.png")
    print("wrote", OUT)


def _render_large(design, size):
    global SUPERSAMPLE
    saved = SUPERSAMPLE
    SUPERSAMPLE = 4
    try:
        return design(size, small=False)
    finally:
        SUPERSAMPLE = saved


if __name__ == "__main__":
    main()
