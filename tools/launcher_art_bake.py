"""The launcher's art (TsushimaVR.exe), painted here and baked into src/launcher/LauncherArtData.h
(the owner, 2026-12-18: "Have a sub also start updating our launcher with the same art style").

    python tools/launcher_art_bake.py [--sheet DIR]

The same sumi-e kit as the VR menu (tools/menu_art_bake.py: its brush, washes and motifs are
imported from there, nothing is copied): light ink on the launcher's dark ink pages, a vermilion
accent. Every picture is the mod's own, painted from the coordinates below or by the VR menu's
painters (the icons the launcher shares with the menu are painted again here, by name, so the
launcher keeps its own snapshot and never reads the menu's header). No game image, icon, texture
or capture is read.

The launcher draws at any Windows scale (100% to 200%+), so its wide paintings are baked at twice
their design size (unit 2); the icons at the menu's 96 px. The format is the menu's: one byte a
pixel (5 bits of ink, 3 of accent), run-length coded, base64; src/launcher/LauncherArt.h decodes it.

--sheet DIR: a contact sheet of every picture into DIR/launcher-art-sheet.png.
"""

import base64
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import menu_art_bake as mab  # noqa: E402  (the brush, the washes, the motifs)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, 'src', 'launcher', 'LauncherArtData.h')

# The menu's icons the launcher shows (buttons, the side bar, the Controls page's tabs).
SHARED_ICONS = [
    'controls', 'settings', 'guide', 'previous', 'done', 'reset', 'more', 'tales', 'map', 'satchel', 'drop',
    'equip', 'katana', 'bow', 'clap', 'kagebashiri', 'charm', 'game', 'quit', 'resume', 'debug', 'reigan',
    'dummy', 'learn',
]

# name -> (painter, design w, design h, unit)
PICTURES = {}


def pic(name, w, h, unit):
    def deco(fn):
        PICTURES[name] = (fn, w, h, unit)
        return fn
    return deco


ICON = (100, 100, 0.96)        # 96 px, as the menu's
HEAD = (400, 64, 2.0)          # a settings page's header painting, 800 x 128 px
HOME_RIGHT = (280, 470, 2.0)   # the home screen's right painting
HOME_LEFT = (230, 300, 2.0)    # the home screen's left painting


# --- Icons of the launcher's own ---------------------------------------------------------------------

@pic('horse', *ICON)
def p_horse(a):
    # a horse's head and neck in profile, a vermilion tassel on the bridle
    a.fill([(26, 96), (30, 66), (36, 44), (44, 26), (52, 14), (56, 6), (60, 13), (66, 18), (80, 36), (86, 46),
            (82, 52), (72, 49), (62, 46), (58, 58), (64, 96)], alpha=0.92, rough=0.5)
    for k in range(5):  # the mane
        y = 22 + k * 12
        a.stroke([(46 - k * 2.5, y), (36 - k * 3, y + 9), (30 - k * 3, y + 16)], 3.2, profile='brush', dry=0.5)
    a.disc(64, 28, 2.2, mode='erase')
    a.stroke([(80, 44), (66, 40), (58, 30)], 2.2, layer='acc', profile='even', dry=0.1)
    a.stroke([(66, 41), (62, 54)], 2.6, layer='acc', profile='tip', dry=0.2)
    a.disc(61, 57, 3.4, layer='acc')


@pic('picture', *ICON)
def p_picture(a):
    # the picture: a moon over a ridge, in a brushed frame
    a.stroke([(12, 20), (88, 18), (90, 82), (10, 84), (12, 20)], 4.5, profile='even', dry=0.45)
    a.disc(64, 40, 10, layer='acc', soft=0.6)
    mab.ridge(a, 66, 7, 0.75, 7, x0=14, x1=86, depth=14)


@pic('system', *ICON)
def p_system(a):
    # the system: a castle keep on its stone base
    mab.castle(a, 50, 92, 84, alpha=0.95)


@pic('blood', *ICON)
def p_blood(a):
    # blood: a drop and its spatter
    a.fill([(50, 10), (62, 38), (70, 56), (68, 72), (58, 82), (42, 82), (32, 72), (30, 56), (38, 38)],
           layer='acc', rough=0.4)
    a.dots([(22, 84), (80, 80), (74, 90), (16, 70)], 3.2, layer='acc')
    a.stroke([(44, 52), (42, 66)], 2.4, mode='erase', profile='taper', dry=0.0)


# --- The settings pages' header paintings --------------------------------------------------------------

@pic('head_controls', *HEAD)
def h_controls(a):
    # a samurai in the yard, the seal of two hands, talismans in the air
    mab.ridge(a, 42, 6, 0.25, 61, x0=120, x1=400, depth=14)
    for k, (x, y, ang) in enumerate(((214, 24, -12), (238, 18, 8), (262, 28, -4))):
        mab.talisman(a, x, y, 9, 22, angle=ang, alpha=0.7 - 0.1 * k, seed=70 + k)
    mab.figure(a, 312, 62, 52, alpha=0.95)
    mab.hand_seal(a, 366, 34, 44, alpha=0.85)
    a.stroke([(140, 62), (400, 61)], 2.6, profile='taper', dry=0.6, alpha=0.7)
    a.fade_x(110, 220)


@pic('head_graphics', *HEAD)
def h_graphics(a):
    # the moon over the sea and the hills, its light on the water
    a.disc(318, 20, 12, layer='acc', alpha=0.9, soft=0.8)
    mab.ridge(a, 36, 6, 0.35, 62, x0=120, x1=400, freq=1.3, depth=10)
    mab.ridge(a, 44, 4, 0.5, 63, x0=150, x1=400, freq=1.7, depth=8)
    for k in range(4):
        y = 50 + k * 4
        a.stroke([(318 - 16 + k * 2, y), (318 + 16 - k * 3, y)], 1.6 - 0.25 * k, profile='taper', dry=0.4,
                 layer='acc', alpha=0.7 - 0.12 * k)
    mab.pine(a, 382, 64, 60, alpha=0.9, lean=-0.2)
    a.fade_x(110, 230)


@pic('head_system', *HEAD)
def h_system(a):
    # a castle over the mist, banners at its foot
    mab.ridge(a, 46, 7, 0.3, 64, x0=120, x1=400, depth=12)
    mab.castle(a, 322, 50, 44, alpha=0.9)
    for k, x in enumerate((262, 282, 372)):
        mab.nobori(a, x, 62, 30 - (k % 2) * 4, alpha=0.85, wave=1.2)
    mab.mist(a, 50, 14, alpha=0.4, x0=120)
    a.fade_x(110, 220)


@pic('head_help', *HEAD)
def h_help(a):
    # a lantern hung from a branch over a path, a walker on it
    a.stroke([(250, 6), (320, 10), (398, 4)], 3.2, profile='brush', dry=0.6)
    a.stroke([(336, 10), (336, 16)], 1.4, profile='even')
    a.fill([(330, 16), (342, 16), (342, 19), (330, 19)])
    a.wash(None, alpha=0.95, blur=0.5, edge=0.9, ellipse=(336, 31, 10, 13))
    for y in (24, 30, 36):
        a.stroke([(327, y), (336, y + 1), (345, y)], 0.8, mode='erase', profile='even', dry=0.0)
    a.disc(336, 32, 4.5, layer='acc', soft=0.8)
    a.fill([(331, 44), (341, 44), (341, 47), (331, 47)])
    a.stroke([(140, 62), (230, 58), (300, 60), (400, 56)], 3.0, profile='taper', dry=0.6, alpha=0.7)
    mab.figure(a, 262, 59, 30, alpha=0.8)
    a.fade_x(110, 220)


@pic('head_mod', *HEAD)
def h_mod(a):
    # the mod's switches: talismans pinned in a row
    a.stroke([(150, 10), (400, 8)], 2.2, profile='taper', dry=0.5, alpha=0.6)
    for k, x in enumerate(range(232, 400, 26)):
        mab.talisman(a, x, 32, 12, 40, angle=(k % 3 - 1) * 5, alpha=0.95 - 0.06 * (k % 2), seed=90 + k)
    a.fade_x(140, 260)


# --- The home screen's paintings -----------------------------------------------------------------------

def torii(a, cx, top, bottom, half, alpha=0.95, layer='ink'):
    """A torii: the curved top beam (kasagi), the tie beam (nuki), two posts."""
    a.stroke([(cx - half * 1.32, top + 6), (cx - half * 1.1, top + 1), (cx, top), (cx + half * 1.1, top + 1),
              (cx + half * 1.32, top + 6)], 11, profile='even', dry=0.3, alpha=alpha, layer=layer)
    a.stroke([(cx - half * 1.1, top + 14), (cx + half * 1.1, top + 14)], 6, profile='even', dry=0.3, alpha=alpha,
             layer=layer)
    a.stroke([(cx - half * 1.02, top + 38), (cx + half * 1.02, top + 38)], 7, profile='even', dry=0.35, alpha=alpha,
             layer=layer)
    a.stroke([(cx, top + 14), (cx, top + 38)], 5, profile='even', dry=0.2, alpha=alpha, layer=layer)
    for side in (-1, 1):
        a.stroke([(cx + side * half * 0.84, top + 8), (cx + side * half * 0.88, bottom)], 10, profile='even',
                 dry=0.35, alpha=alpha, layer=layer)


@pic('home_right', *HOME_RIGHT)
def s_home_right(a):
    # the red sun behind a torii, the onryo between its posts, ink rain, mist on the ground
    a.disc(150, 150, 74, layer='acc', alpha=0.95, soft=2.0)
    torii(a, 150, 104, 404, 84)
    mab.figure(a, 150, 402, 92, alpha=0.95)
    rng = np.random.default_rng(5)
    for k in range(18):
        x, y = rng.uniform(16, 270), rng.uniform(20, 380)
        if abs(x - 150) < 100 and 90 < y < 410:
            continue
        a.stroke([(x, y), (x - 2, y + 12)], 2.6, profile='swell', dry=0.2, alpha=0.55)
    mab.mist(a, 400, 16, alpha=0.22, x0=40, x1=250)
    a.stroke([(10, 406), (150, 402), (276, 408)], 3.0, profile='taper', dry=0.6, alpha=0.7)
    a.fade_edges(36)


@pic('home_left', *HOME_LEFT)
def s_home_left(a):
    # the moon over the ridges, a pine leaning out, mist
    a.disc(84, 64, 32, layer='ink', alpha=0.85, soft=2.0)
    mab.ridge(a, 160, 22, 0.22, 81, x0=0, x1=230, freq=1.2, depth=26)
    mab.ridge(a, 200, 16, 0.34, 82, x0=0, x1=230, freq=1.6, depth=22)
    mab.mist(a, 214, 18, alpha=0.25, x0=10, x1=220)
    mab.pine(a, 178, 290, 150, alpha=0.9, lean=-0.35)
    a.disc(126, 206, 3.0, layer='acc')
    a.fade_edges(44)


# --- Baking -------------------------------------------------------------------------------------------

def paint(name):
    if name in PICTURES:
        fn, w, h, unit = PICTURES[name]
        kind = 'icon' if (w, h) == (100, 100) else 'header' if h == 64 else 'scene'
    else:
        fn, kind = mab.PICTURES[name]
        if kind != 'icon':
            raise SystemExit('only the menu\'s icons are shared: ' + name)
        w, h, unit = ICON
    pw, ph = int(round(w * unit)), int(round(h * unit))
    seed = sum(ord(c) * (i + 1) for i, c in enumerate(name)) & 0xFFFF
    a = mab.Art(pw, ph, unit, seed)
    fn(a)
    ink, acc = a.finish()
    return kind, mab.quantise(ink, acc)


def sheet(baked, out_dir):
    icons = [n for n in baked if baked[n][0] == 'icon']
    wides = [n for n in baked if baked[n][0] != 'icon']
    cols = 10
    cell = 120
    rows = (len(icons) + cols - 1) // cols
    W = max(cols * cell, sum(baked[n][1].shape[1] // 2 + 20 for n in wides if baked[n][0] == 'scene') + 20)
    heads = [n for n in wides if baked[n][0] == 'header']
    scenes = [n for n in wides if baked[n][0] == 'scene']
    heads_h = sum(baked[n][1].shape[0] // 2 + 24 for n in heads)
    scenes_h = max([baked[n][1].shape[0] // 2 for n in scenes] + [0]) + 30
    W = max(W, max([baked[n][1].shape[1] // 2 for n in heads] + [0]) + 20)
    img = Image.new('RGB', (W, rows * cell + heads_h + scenes_h + 20), tuple(int(v) for v in mab.PANEL))
    d = ImageDraw.Draw(img)
    for i, n in enumerate(icons):
        q = baked[n][1]
        x, y = (i % cols) * cell + 10, (i // cols) * cell + 4
        img.paste(mab.shade(q), (x, y))
        d.text((x, y + 98), n, fill=(220, 200, 170))
    y = rows * cell + 10
    for n in heads:
        q = baked[n][1]
        d.text((10, y), n, fill=(220, 200, 170))
        img.paste(mab.shade(q).resize((q.shape[1] // 2, q.shape[0] // 2), Image.BOX), (10, y + 14))
        y += q.shape[0] // 2 + 24
    x = 10
    for n in scenes:
        q = baked[n][1]
        d.text((x, y), n, fill=(220, 200, 170))
        img.paste(mab.shade(q).resize((q.shape[1] // 2, q.shape[0] // 2), Image.BOX), (x, y + 14))
        x += q.shape[1] // 2 + 20
    os.makedirs(out_dir, exist_ok=True)
    path = os.path.join(out_dir, 'launcher-art-sheet.png')
    img.save(path)
    return path


def write_header(baked):
    names = sorted(baked)
    blob = bytearray()
    table = []
    for n in names:
        kind, q = baked[n]
        r = mab.runs(q)
        table.append((n, kind, q.shape[1], q.shape[0], len(blob), len(r)))
        blob += r
    text = base64.b64encode(bytes(blob)).decode('ascii')
    chunks = [text[i:i + 12000] for i in range(0, len(text), 12000)]
    kinds = {'icon': 'Kind::Icon', 'header': 'Kind::Header', 'scene': 'Kind::Scene'}
    lines = [
        '#pragma once',
        '',
        '// GENERATED by tools/launcher_art_bake.py: do not edit (paint there, then run it).',
        '// The launcher\'s art (LauncherArt.h): the mod\'s own, painted by that script; no game image.',
        '// Each picture one byte a pixel (5 bits ink, 3 accent) run-length coded as (count, value) pairs,',
        '// all of them one blob in base64 (kChunks, read in order).',
        '',
        '#include <cstdint>',
        '',
        'namespace tsv::launcherart::data {',
        '',
        'enum class Kind : uint8_t { Icon, Header, Scene };',
        '',
        'struct Picture {',
        '    const char* name;',
        '    Kind kind;',
        '    uint16_t w, h;',
        '    uint32_t offset, size;  // its runs in the decoded blob',
        '};',
        '',
        'inline constexpr Picture kPictures[] = {',
    ]
    for (n, kind, w, h, off, size) in table:
        lines.append('    {"%s", %s, %d, %d, %d, %d},' % (n, kinds[kind], w, h, off, size))
    lines += [
        '};',
        'inline constexpr int kPictureCount = static_cast<int>(sizeof(kPictures) / sizeof(kPictures[0]));',
        'inline constexpr uint32_t kBlobSize = %d;' % len(blob),
        '',
        'inline constexpr const char* kChunks[] = {',
    ]
    for c in chunks:
        lines.append('    "%s",' % c)
    lines += [
        '};',
        'inline constexpr int kChunkCount = static_cast<int>(sizeof(kChunks) / sizeof(kChunks[0]));',
        '',
        '}  // namespace tsv::launcherart::data',
        '',
    ]
    with open(HEADER, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines))
    return len(blob), len(text)


def main():
    args = sys.argv[1:]
    sheet_dir = args[args.index('--sheet') + 1] if '--sheet' in args else None
    baked = {}
    for name in SHARED_ICONS + list(PICTURES):
        baked[name] = paint(name)
    if sheet_dir:
        print(sheet(baked, sheet_dir))
    size, text = write_header(baked)
    px = sum(q.size for _, q in baked.values())
    print('%d pictures, %d pixels, %d bytes of runs, %d of base64 -> %s' % (len(baked), px, size, text, HEADER))


if __name__ == '__main__':
    main()
