"""Pictures of the mod's banners and the war table's Tales page, for looking at without the headset.

    python tools/banner_image.py [--raw DIR] [--out DIR]

Runs `build/bin/banner_art_selftest.exe --preview <temp>` (build it first: cmake --build build), which
draws every banner kind with the mod's own code (src/xr/BannerArt.h, the system's fonts through
src/debug/WideGlyphs.cpp) and the in-game menu's Tales page (src/game/InGameMenuPanel.h), and writes
them as raw premultiplied RGBA. Each is laid over a made-up dusk landscape (drawn here: no game
image) at the size it has in a Quest 3 (about 22 pixels a degree, the headset's own sharpness),
and saved as a PNG into docs/banners/ (or --out). With --raw, the raw pictures are read from DIR
instead (a DIR that also holds before_*.rgba gets before/after pairs).

Needs Pillow and Windows' Segoe UI (the captions).
"""

import glob
import os
import subprocess
import sys
import tempfile

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOOL = os.path.join(ROOT, 'build', 'bin', 'banner_art_selftest.exe')
OUT = os.path.join(ROOT, 'docs', 'banners')

# The strip is drawn at 32 px a degree (BannerArt.h kStripPxPerDeg); Quest 3 shows about 22 px a
# degree in the middle of its view, so the pictures are shrunk to that: what the eye gets.
STRIP_PX_PER_DEG = 32.0
HEADSET_PX_PER_DEG = 22.0
MENU_PX_PER_DEG = 22.0   # the in-game menu: 960 px over 0.96 m at 1.2 m (about 44 degrees)

CAPTIONS = {
    'fortress': 'Fortress / camp level  (seal: fortress)',
    'raid': 'Raids and the war  (seal: raid)',
    'tale': 'Tales  (seal: duty)',
    'tracking': 'Tale picked on the war table  (seal: duty)',
    'ki': 'Ki readout  (seal: ki)',
    'resolve': 'Resolve readout  (seal: resolve)',
    'ability': 'Techniques  (seal: technique)',
    'item': 'Items  (seal: goods)',
    'warning': 'Warnings  (seal: danger)',
    'notice': 'Anything else  (seal: report)',
}
ORDER = ['fortress', 'raid', 'tale', 'tracking', 'ki', 'resolve', 'ability', 'item', 'warning', 'notice']


def font(size, bold=False):
    names = ['seguisb.ttf', 'segoeuib.ttf', 'arialbd.ttf'] if bold else ['segoeui.ttf', 'arial.ttf']
    for name in names:
        path = os.path.join(os.environ.get('WINDIR', r'C:\Windows'), 'Fonts', name)
        if os.path.exists(path):
            return ImageFont.truetype(path, size)
    return ImageFont.load_default()


def read_raw(path):
    with open(path, 'rb') as f:
        head = f.readline().split()
        w, h = int(head[0]), int(head[1])
        data = f.read(w * h * 4)
    return Image.frombytes('RGBA', (w, h), data)


def backdrop(w, h, seed=0):
    """A dusk over hills and a field: a sky gradient, three ridges, a dark meadow (all made up)."""
    import math
    img = Image.new('RGB', (w, h))
    px = img.load()
    horizon = int(h * 0.58)
    ridges = []
    for k, (base, amp, col) in enumerate([(0.40, 0.10, (92, 84, 104)), (0.47, 0.08, (62, 58, 74)),
                                          (0.54, 0.06, (40, 40, 46))]):
        ys = []
        for x in range(w):
            t = x / max(1, w)
            y = base + amp * (0.55 * math.sin(6.1 * t + 1.7 * k + seed) + 0.3 * math.sin(13.7 * t + 0.4 * k) +
                              0.15 * math.sin(31.0 * t + 2.0 * k))
            ys.append(int(y * h))
        ridges.append((ys, col))
    for y in range(h):
        for x in range(w):
            if y < horizon:
                t = y / horizon
                r = int(58 + (214 - 58) * t ** 1.6)
                g = int(66 + (150 - 66) * t ** 1.6)
                b = int(98 + (112 - 98) * t ** 1.6)
                c = (r, g, b)
            else:
                t = (y - horizon) / max(1, h - horizon)
                c = (int(46 - 20 * t), int(54 - 22 * t), int(36 - 16 * t))
            for ys, col in ridges:
                if ys[x] <= y < horizon + 6:
                    c = col
            px[x, y] = c
    # A few grass strokes in the meadow.
    d = ImageDraw.Draw(img)
    import random
    rnd = random.Random(7 + seed)
    for _ in range(w // 3):
        x = rnd.randrange(w)
        y = rnd.randrange(horizon + 4, h)
        d.line((x, y, x + rnd.randrange(-3, 4), y - rnd.randrange(4, 12)), fill=(62, 74, 44), width=1)
    return img


def over(base, art, xy):
    """Premultiplied RGBA `art` over the RGB `base` at xy."""
    bw, bh = base.size
    aw, ah = art.size
    bp = base.load()
    ap = art.load()
    x0, y0 = xy
    for y in range(ah):
        for x in range(aw):
            r, g, b, a = ap[x, y]
            if a == 0 and r == 0 and g == 0 and b == 0:
                continue
            X, Y = x0 + x, y0 + y
            if 0 <= X < bw and 0 <= Y < bh:
                dr, dg, db = bp[X, Y]
                k = 1.0 - a / 255.0
                bp[X, Y] = (min(255, int(r + dr * k + 0.5)), min(255, int(g + dg * k + 0.5)),
                            min(255, int(b + db * k + 0.5)))


def shrink(art, k):
    """A premultiplied picture shrunk by k (box-filtered, so its edges stay right)."""
    if abs(k - 1.0) < 1e-3:
        return art
    w, h = art.size
    return art.resize((max(1, int(round(w * k))), max(1, int(round(h * k)))), Image.LANCZOS)


def banner_picture(art, caption, k=HEADSET_PX_PER_DEG / STRIP_PX_PER_DEG):
    small = shrink(art, k)
    w, h = small.size
    W, H = w + 120, h + 110
    img = backdrop(W, H)
    over(img, small, (60, 40))
    d = ImageDraw.Draw(img)
    d.rectangle((0, H - 30, W, H), fill=(14, 12, 12))
    d.text((12, H - 26), caption, font=font(16), fill=(230, 224, 212))
    return img


def menu_picture(art, caption):
    w, h = art.size
    img = backdrop(w + 80, h + 100, seed=1)
    over(img, art, (40, 30))
    d = ImageDraw.Draw(img)
    d.rectangle((0, img.size[1] - 34, img.size[0], img.size[1]), fill=(14, 12, 12))
    d.text((14, img.size[1] - 29), caption, font=font(18), fill=(230, 224, 212))
    return img


def save_png(img, name):
    """256 colours (octree, dithered): a quarter of the size, no banding to speak of on these."""
    img.convert('RGB').quantize(256, method=Image.Quantize.FASTOCTREE).save(name, optimize=True)


def side_by_side(a, b, la, lb):
    w = max(a.size[0], b.size[0])
    h = a.size[1] + b.size[1] + 64
    img = Image.new('RGB', (w, h), (12, 11, 11))
    d = ImageDraw.Draw(img)
    d.text((10, 4), la, font=font(20, True), fill=(220, 170, 90))
    img.paste(a, (0, 30))
    d.text((10, a.size[1] + 34), lb, font=font(20, True), fill=(220, 170, 90))
    img.paste(b, (0, a.size[1] + 62))
    return img


def main():
    args = sys.argv[1:]
    raw = None
    out = OUT
    if '--raw' in args:
        raw = args[args.index('--raw') + 1]
    if '--out' in args:
        out = args[args.index('--out') + 1]
    if raw is None:
        if not os.path.exists(TOOL):
            sys.exit('build %s first (cmake --build build --target banner_art_selftest)' % TOOL)
        raw = tempfile.mkdtemp(prefix='banner_art_')
        subprocess.run([TOOL, '--preview', raw], check=True, stdout=subprocess.DEVNULL)
    os.makedirs(out, exist_ok=True)
    made = []
    pictures = {}
    for kind in ORDER:
        path = os.path.join(raw, kind + '.rgba')
        if not os.path.exists(path):
            continue
        pic = banner_picture(read_raw(path), CAPTIONS[kind])
        pictures[kind] = pic
        name = os.path.join(out, 'banner-%s.png' % kind)
        save_png(pic, name)
        made.append(name)
    # All kinds on one sheet.
    if pictures:
        w = max(p.size[0] for p in pictures.values())
        h = sum(p.size[1] for p in pictures.values())
        sheet = Image.new('RGB', (w, h), (12, 11, 11))
        y = 0
        for kind in ORDER:
            if kind in pictures:
                sheet.paste(pictures[kind], (0, y))
                y += pictures[kind].size[1]
        name = os.path.join(out, 'banners-all.png')
        save_png(sheet, name)
        made.append(name)
    # The motion: the strip sliding in and fading (frames of the first 250 ms).
    frames = sorted(glob.glob(os.path.join(raw, 'motion_*.rgba')))
    if frames:
        arts = [shrink(read_raw(f), HEADSET_PX_PER_DEG / STRIP_PX_PER_DEG) for f in frames]
        w = max(a.size[0] for a in arts) + 140
        h = sum(a.size[1] + 14 for a in arts) + 40
        img = backdrop(w, h, seed=2)
        y = 20
        for f, a in zip(frames, arts):
            # motion_<ms>_<slide px>.rgba: the slide moves it out (left) by that many pixels.
            parts = os.path.basename(f)[:-5].split('_')
            slide = int(parts[2]) if len(parts) > 2 else 0
            over(img, a, (70 - int(slide * HEADSET_PX_PER_DEG / STRIP_PX_PER_DEG), y))
            ImageDraw.Draw(img).text((w - 66, y + 4), parts[1] + ' ms', font=font(14), fill=(240, 234, 220))
            y += a.size[1] + 14
        name = os.path.join(out, 'banner-motion.png')
        save_png(img, name)
        made.append(name)
    # The Tales page.
    for which in ('tales', 'tales_picked'):
        path = os.path.join(raw, which + '.rgba')
        if os.path.exists(path):
            caption = ('War table, Tales: the tracked tale (filled bar, check, Tracked tag)' if which == 'tales'
                       else 'War table, Tales: just picked (the confirmation in the banner look, and a haptic tick)')
            pic = menu_picture(read_raw(path), caption)
            name = os.path.join(out, 'menu-%s.png' % which.replace('_', '-'))
            save_png(pic, name)
            made.append(name)
    # Before and after, when the raw folder has the before pictures.
    pairs = []
    for kind in ORDER:
        before = os.path.join(raw, 'before_' + kind + '.rgba')
        if os.path.exists(before) and kind in pictures:
            b = banner_picture(read_raw(before), CAPTIONS[kind], k=HEADSET_PX_PER_DEG / 21.7)
            pairs.append((b, pictures[kind]))
    if pairs:
        w = max(max(b.size[0], a.size[0]) for b, a in pairs) * 2 + 20
        h = sum(max(b.size[1], a.size[1]) for b, a in pairs) + 40
        img = Image.new('RGB', (w, h), (12, 11, 11))
        d = ImageDraw.Draw(img)
        half = (w - 20) // 2
        d.text((10, 8), 'Before', font=font(22, True), fill=(220, 170, 90))
        d.text((half + 30, 8), 'After', font=font(22, True), fill=(220, 170, 90))
        y = 40
        for b, a in pairs:
            img.paste(b, (0, y))
            img.paste(a, (half + 20, y))
            y += max(b.size[1], a.size[1])
        name = os.path.join(out, 'banners-before-after.png')
        save_png(img, name)
        made.append(name)
    for which in ('tales',):
        before = os.path.join(raw, 'before_' + which + '.rgba')
        after = os.path.join(raw, which + '_picked.rgba')
        if os.path.exists(before) and os.path.exists(after):
            b = menu_picture(read_raw(before), 'Before: the tracked tale only a small filled box; the status line')
            a = menu_picture(read_raw(after), 'After: filled bar, brush check, Tracked tag; the confirmation in the banner look')
            img = side_by_side(b, a, 'Before', 'After')
            name = os.path.join(out, 'menu-tales-before-after.png')
            save_png(img, name)
            made.append(name)
    for m in made:
        print(m)


if __name__ == '__main__':
    main()
