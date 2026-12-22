"""Pictures of the VR menus in the ink look, for looking at without the headset.

    python tools/menu_ink_image.py [--raw DIR] [--out DIR] [--guide-before OLD_VrMenuImage.h]

Runs `build/bin/menu_ink_selftest.exe --preview <temp>` (build it first), which draws the VR main
menu's home, the in-game menu's first page, War > Tales (a tale just picked), Samurai and Settings
with the mod's own code (src/game/MenuInk.h, the system's fonts through src/debug/WideGlyphs.cpp),
and lays each over a made-up dusk landscape (tools/banner_image.py's: no game image) into
docs/menus/ (or --out). A --raw DIR that also holds before_<page>.rgba (the same pages drawn by the
code before the makeover) gets before/after pairs. The controls guide (its own coverage mask and
shader, tools/vr_menu_image.py and shaders/vr_menu.hlsl) is coloured here as the shader does it,
from src/render/VrMenuImage.h (and, with --guide-before, the header before the makeover).

Needs Pillow and Windows' Segoe UI (the captions).
"""

import os
import re
import subprocess
import sys
import tempfile

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import banner_image as bi  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOOL = os.path.join(ROOT, 'build', 'bin', 'menu_ink_selftest.exe')
OUT = os.path.join(ROOT, 'docs', 'menus')

PAGES = [
    ('home', 'VR main menu (boot): home, Load pointed at'),
    ('paused', 'In-game menu: the first page, War pointed at'),
    ('tales', 'War > Tales: a tale just picked (TRACKED, the confirmation)'),
    ('samurai', 'Samurai: the creator, a row pointed at'),
    ('settings', 'Settings, Controls pointed at'),
    ('samurai-head', 'Samurai > Head'),
    ('inventory', 'Inventory: the groups, Weapons pointed at'),
    ('inventory-weapons', 'Inventory > Weapons'),
    ('inventory-item', 'Inventory > a Legendary katana'),
    ('equipment', 'Equipment: what is worn'),
    ('equipment-item', 'Equipment > an Epic helmet'),
    ('training', 'Training'),
    ('samurai-grid', 'Phase 2: Samurai, what is worn as pictures (Mask pointed at)'),
    ('samurai-head-grid', 'Phase 2: Samurai > Head'),
    ('inventory-weapons-grid', 'Phase 2: Inventory > Weapons as pictures'),
    ('inventory-weapons-models', 'Phase 2: Inventory > Weapons, item_models.txt on (models not read here)'),
    # `skill_tree_selftest.exe --preview DIR`, then this with --raw DIR.
    ('skills', 'Skills: the first view, Combat pointed at'),
    ('skills-combat', 'Skills > Combat'),
    ('skills-spirit', 'Skills > Spirit'),
    ('skills-stealth', 'Skills > Stealth, the first page'),
    ('skills-art', 'Skills > Combat > Urami, equipped'),
    ('skills-learn', 'Skills > Combat > Hara, the next rank'),
    ('skills-later', 'Skills > Stealth > Kagefumi, not in this build'),
    ('skills-replace', 'Skills > Spirit > Gofu > Equip with every slot full: which one to replace'),
    ('skills-loadout', 'Skills > Loadout'),
    ('skills-respec', 'Skills > Respec'),
    # docs/VR-MENU-QUALITY.md: every view of the Equipment page (item_models.txt off and on), the
    # Inventory page with models, the War table's map.
    ('equipment-models', 'Equipment: what is worn (item_models.txt on; models drawn as icons here)'),
    ('equipment-inventory', 'Equipment > Inventory'),
    ('equipment-inventory-models', 'Equipment > Inventory (item_models.txt on)'),
    ('equipment-item-models', 'Equipment > an Epic helmet (item_models.txt on)'),
    ('equipment-worn-item', 'Equipment > the worn Legendary katana'),
    ('equipment-worn-item-models', 'Equipment > the worn Legendary katana (item_models.txt on)'),
    ('equipment-smith', 'Equipment > Smith'),
    ('equipment-smith-confirm', 'Equipment > Smith > Salvage pressed once'),
    ('equipment-reroll', 'Equipment > Smith > Reroll'),
    ('equipment-worn', 'Equipment > Worn'),
    ('equipment-gadgets', 'Equipment > Gadgets'),
    ('equipment-materials', 'Equipment > Materials'),
    ('equipment-gear', "Equipment > Gear (the game's own)"),
    ('inventory-models', 'Inventory (item_models.txt on)'),
    ('inventory-item-models', 'Inventory > an Epic helmet (item_models.txt on)'),
    ('war', 'War table: the map'),
    ('war-loadouts', 'War table: loadouts'),
    # docs/DIALOGUE.md: talking to the people of a freed village.
    ('talk-headman', 'Talk: the headman, two raids beaten off since the last visit'),
    ('talk-paid', 'Talk: the headman > Collect'),
    ('talk-news', 'Talk: the headman > News'),
    ('talk-people', 'Talk: the headman > People'),
    ('talk-raid', 'Talk: a raid cuts in'),
    ('talk-recruiter', 'Talk: the recruiter'),
    ('talk-recruiter-short', 'Talk: the recruiter, not enough Food'),
    ('talk-hungry', 'Talk: the headman of a village just freed, nobody has eaten'),
    ('talk-fed', 'Talk: the headman > Feed'),
    ('talk-smith', 'Talk: the smith'),
    ('talk-trader', 'Talk: the trader'),
    ('talk-buy', 'Talk: the trader > Buy'),
    ('talk-swap', 'Talk: the trader > Swap: what to give'),
    ('talk-swap-for', 'Talk: the trader > Swap: what for'),
]


GUIDE_HEADER = os.path.join(ROOT, 'src', 'render', 'VrMenuImage.h')


def decode_guide(path):
    """The controls guide's coverage mask (render/VrMenuImage.h, tools/vr_menu_image.py): the image,
    the page height, the tabs' boxes."""
    import numpy as np
    text = open(path, encoding='utf-8').read()
    width = int(re.search(r'kWidth = (\d+);', text).group(1))
    page = int(re.search(r'kPageHeight = (\d+);', text).group(1))
    pages = int(re.search(r'kPages = (\d+);', text).group(1))
    strip = int(re.search(r'kBannerHeight = (\d+);', text).group(1))
    lefts = [int(v) for v in re.search(r'kTabLeft\[kPages\] = \{([^}]*)\}', text).group(1).split(',')]
    rights = [int(v) for v in re.search(r'kTabRight\[kPages\] = \{([^}]*)\}', text).group(1).split(',')]
    top = int(re.search(r'kTabTop = (\d+);', text).group(1))
    bottom = int(re.search(r'kTabBottom = (\d+);', text).group(1))
    body = text[text.index('kRuns[] = {') + len('kRuns[] = {'):]
    body = body[:body.index('};')]
    data = np.array([int(v) for v in body.replace('\n', ' ').split(',') if v.strip()], dtype=np.uint8)
    counts, values = data[0::2].astype(np.int64), data[1::2]
    flat = np.repeat(values, counts)
    image = flat[: width * (page * pages + strip)].reshape(-1, width)
    return image, page, (lefts, rights, top, bottom)


def shade_guide(mask, page, tabs, chosen, lit, new):
    """The guide's page 0 as shaders/vr_menu.hlsl colours it: before (new False) or in the ink look."""
    import numpy as np
    lefts, rights, top, bottom = tabs
    h, w = page, mask.shape[1]
    text = mask[0:h].astype(np.float32) / 255.0
    ys, xs = np.mgrid[0:h, 0:w].astype(np.float32)
    u, v = xs / w, ys / h

    def box(i):
        return ((xs >= lefts[i]) & (xs <= rights[i]) & (ys >= top) & (ys <= bottom)).astype(np.float32)

    ch, li = box(chosen), box(lit)
    if not new:
        edge = np.minimum(np.minimum(u, 1 - u), np.minimum(v, 1 - v))
        panel = np.clip(edge / 0.010, 0, 1)
        panel = panel * panel * (3 - 2 * panel)
        col = np.zeros((h, w, 3), np.float32) + np.array([0.05, 0.06, 0.08], np.float32)
        col = col * (1 - ch[..., None]) + np.array([0.78, 0.47, 0.12]) * ch[..., None]
        col = col * (1 - (li * (1 - ch))[..., None]) + np.array([0.30, 0.32, 0.36]) * (li * (1 - ch))[..., None]
        col = col * (1 - (li * ch)[..., None]) + np.array([0.95, 0.62, 0.22]) * (li * ch)[..., None]
        col = col * (1 - text[..., None]) + np.array([1.0, 1.0, 1.0]) * text[..., None]
        alpha = (0.90 + 0.10 * np.maximum(text, np.maximum(ch, li))) * panel
    else:
        def hash1(i):
            return np.modf(np.sin(i * 12.9898 + 78.233) * 43758.5453)[0] % 1.0

        def noise1(t):
            i = np.floor(t)
            f = t - i
            f = f * f * (3 - 2 * f)
            return hash1(i) * (1 - f) + hash1(i + 1) * f

        ex = np.minimum(xs, 1024 - xs) - 5 * noise1(ys / 22.0)
        ey = np.minimum(ys, h - ys) - 5 * noise1(xs / 24.0 + 7.0)
        t = np.clip((np.minimum(ex, ey) - 1) / 16.0, 0, 1)
        panel = t * t * (3 - 2 * t) * (0.92 + 0.08 * noise1(ys / 1.6 + 3.0))
        seal = ((xs >= 40) & (xs <= 92) & (ys >= 22) & (ys <= 74)).astype(np.float32)
        rule = ((ys >= 150) & (ys <= 163)).astype(np.float32)
        k = np.clip(0.55 * v + 0.45 * u, 0, 1)[..., None]
        col = np.array([0.105, 0.067, 0.055]) * (1 - k) + np.array([0.047, 0.031, 0.027]) * k
        for amount, rgb in ((ch, [0.72, 0.20, 0.14]), (li * (1 - ch), [0.33, 0.12, 0.09]),
                            (li * ch, [0.86, 0.30, 0.20]), (seal, [0.70, 0.19, 0.13])):
            col = col * (1 - amount[..., None]) + np.array(rgb) * amount[..., None]
        ink = np.array([0.96, 0.93, 0.86]) * (1 - rule[..., None]) + np.array([0.87, 0.68, 0.33]) * rule[..., None]
        col = col * (1 - text[..., None]) + ink * text[..., None]
        alpha = (0.93 + 0.07 * np.maximum(text, np.maximum(ch, np.maximum(li, seal)))) * panel
    premul = np.dstack([col * alpha[..., None], alpha[..., None]])
    return Image.fromarray(np.clip(premul * 255 + 0.5, 0, 255).astype(np.uint8), 'RGBA')


def guide_pictures(before_header, out):
    """Before and after of the controls guide's first page (its first tab chosen, the third pointed at)."""
    made = []
    pics = []
    for header, new, caption in ((before_header, False, 'Controls guide (before)'),
                                 (GUIDE_HEADER, True, 'Controls guide: the ink look')):
        if not header or not os.path.exists(header):
            continue
        mask, page, tabs = decode_guide(header)
        art = shade_guide(mask, page, tabs, 0, 2, new)
        pics.append(bi.menu_picture(art, caption))
    if pics:
        name = os.path.join(out, 'menu-guide.png')
        bi.save_png(pics[-1], name)
        made.append(name)
    if len(pics) == 2:
        b, a = pics
        img = Image.new('RGB', (b.size[0] + a.size[0] + 20, max(b.size[1], a.size[1]) + 40), (12, 11, 11))
        d = ImageDraw.Draw(img)
        d.text((10, 6), 'Before', font=bi.font(24, True), fill=(220, 170, 90))
        d.text((b.size[0] + 30, 6), 'After', font=bi.font(24, True), fill=(220, 170, 90))
        img.paste(b, (0, 40))
        img.paste(a, (b.size[0] + 20, 40))
        name = os.path.join(out, 'menu-guide-before-after.png')
        bi.save_png(img, name)
        made.append(name)
    return made


def picture(raw_path, caption):
    return bi.menu_picture(bi.read_raw(raw_path), caption)


def main():
    args = sys.argv[1:]
    raw = args[args.index('--raw') + 1] if '--raw' in args else None
    out = args[args.index('--out') + 1] if '--out' in args else OUT
    if raw is None:
        if not os.path.exists(TOOL):
            sys.exit('build %s first (cmake --build build --target menu_ink_selftest)' % TOOL)
        raw = tempfile.mkdtemp(prefix='menu_ink_')
        subprocess.run([TOOL, '--preview', raw], check=True, stdout=subprocess.DEVNULL)
    os.makedirs(out, exist_ok=True)
    made = []
    for page, caption in PAGES:
        after = os.path.join(raw, page + '.rgba')
        if not os.path.exists(after):
            continue
        a = picture(after, caption)
        name = os.path.join(out, 'menu-%s.png' % page)
        bi.save_png(a, name)
        made.append(name)
        before = os.path.join(raw, 'before_' + page + '.rgba')
        if os.path.exists(before):
            b = picture(before, caption + ' (before)')
            w = b.size[0] + a.size[0] + 20
            h = max(b.size[1], a.size[1]) + 40
            img = Image.new('RGB', (w, h), (12, 11, 11))
            d = ImageDraw.Draw(img)
            d.text((10, 6), 'Before', font=bi.font(24, True), fill=(220, 170, 90))
            d.text((b.size[0] + 30, 6), 'After', font=bi.font(24, True), fill=(220, 170, 90))
            img.paste(b, (0, 40))
            img.paste(a, (b.size[0] + 20, 40))
            name = os.path.join(out, 'menu-%s-before-after.png' % page)
            bi.save_png(img, name)
            made.append(name)
    # The controls guide (its own shader): --guide-before <the old VrMenuImage.h> for the pair.
    before_header = args[args.index('--guide-before') + 1] if '--guide-before' in args else None
    made += guide_pictures(before_header, out)
    for m in made:
        print(m)


if __name__ == '__main__':
    main()
