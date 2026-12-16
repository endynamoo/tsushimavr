"""Makes the in-headset VR menu's pages (docs/VR-MENU.md, src/game/VrMenu.h).

    python tools/vr_menu_image.py [--preview]

Reads src/launcher/ControlsTable.h (the launcher's Controls page: the same rows, the same
tabs) and writes src/render/VrMenuImage.h: one coverage mask (0 to 255) per page, 1024 x 896,
all pages one under the other, run-length coded. The headset's menu (render/VrMenuPanel.cpp,
shaders/vr_menu.hlsl) draws it paper-white on an ink panel with soft brushed edges (the mod's
menus' ink look, src/game/MenuInk.h), fills the seal's box vermilion under its kanji, colours the
rule under the tabs gold, and lights the chosen tab vermilion from kTabLeft/kTabRight. Pages: one per context of the table (Movement, Sword, Riding, Gear, Menus),
then "Settings (coming)"; under the pages, the first opening's strip (kBannerTop): the
line on where the guide is any time and an "Understood" button (don't show it again; one word a
button, game/InGameMenu.h OneWord), drawn over the panel the first time the
guide opens by itself (game/VrMenu.h FirstOpen). Each guide page: the name of a control in bold and how, dim,
under it, in two columns, a thin heading per group; a dot marks "not tested in the headset
yet", a ring "changing soon", "Off" an option that is off by default. Before each row's words,
its picture: the recordings' controller overlay, both controllers with L and R beside them and
the parts it uses lit (a let-go an outline and an arrow up), or a figure for a motion of the
body, the same as the launcher's cards (src/launcher/ControlArt.h). The pictures come from
`build/bin/controls_guide_selftest.exe --art`, so build it first (cmake --build build).

Needs Pillow and Windows' Segoe UI (or Arial). The header is committed, so the mod's build does
not need Python; run this again after ControlsTable.h changes (vr_menu_selftest checks that the
header's row counts still match the table).
"""

import os
import re
import subprocess
import sys
import tempfile

from PIL import Image, ImageDraw, ImageFont

WIDTH, PAGE = 1024, 896
MARGIN = 40
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TABLE = os.path.join(ROOT, 'src', 'launcher', 'ControlsTable.h')
OUT = os.path.join(ROOT, 'src', 'render', 'VrMenuImage.h')
ART_TOOL = os.path.join(ROOT, 'build', 'bin', 'controls_guide_selftest.exe')
ART_HEIGHT = 46        # a row's picture, px (rows are 46 to 58)
LETTER = 13           # L and R beside the picture

BOLD = ['segoeuib.ttf', 'arialbd.ttf']
SERIF = ['palab.ttf', 'georgiab.ttf', 'timesbd.ttf']  # the ink look's title (src/game/MenuInk.h)
KANJI = ['YuGothB.ttc', 'meiryob.ttc', 'msgothic.ttc']  # the seal's kanji
SEMI = ['seguisb.ttf', 'segoeuib.ttf', 'arialbd.ttf']
PLAIN = ['segoeui.ttf', 'arial.ttf']

TITLE_Y = 26
# The ink look (src/game/MenuInk.h, the owner 2026-12-16: "The entire VR menu needs the same
# makeover as our banners"): the seal at the top left (shaders/vr_menu.hlsl fills its box in
# vermilion under the kanji drawn here), the title in spaced serif capitals right of it, a gold
# brush rule under the tabs (the shader colours the rule's rows gold).
TITLE = 'Controls guide'
SEAL_LEFT, SEAL_TOP, SEAL_SIZE = 40, 22, 52
SEAL_KANJI = '\u64cd'  # 操: to handle, to work (the controls)
RULE_Y = 156            # TAB_BOTTOM + 16: shaders/vr_menu.hlsl kRuleTop..kRuleBottom
TAB_TOP, TAB_BOTTOM = 92, 140
# The Close button, top right (pointed at and clicked with a trigger, game/VrMenu.h).
CLOSE_LEFT, CLOSE_RIGHT, CLOSE_TOP, CLOSE_BOTTOM = 846, 984, 22, 74
CONTENT_TOP, CONTENT_BOTTOM = 172, 836
FOOTER_Y = 852
COLUMN_GAP = 40
HEADING = 34            # a group's heading, px
MOST_ROW, LEAST_ROW = 58, 44  # 44: the Sword page with Chi-Homura (2026-12-06) is 45

WHITE, HOW, DIM, LINE = 255, 178, 140, 70

# The first opening's strip (game/VrMenu.h kBannerRows): 96 rows under the pages, so its top
# is a whole number of strips down (the shader finds it as page kBannerTop / kBannerHeight).
BANNER = 96
# The strip's button: the guide never opens by itself again (one word a button).
DONT_SHOW = 'Understood'
BANNER_LINES = ['This guide opens by itself once.', "The launcher's Controls page has it any time."]
DONT_LEFT, DONT_RIGHT, DONT_TOP, DONT_BOTTOM = 704, 984, 22, 74


def font(names, size):
    for name in names:
        path = os.path.join(os.environ.get('WINDIR', r'C:\Windows'), 'Fonts', name)
        if os.path.exists(path):
            return ImageFont.truetype(path, size)
    sys.exit('no font found: ' + ', '.join(names))


def read_table():
    text = open(TABLE, encoding='utf-8').read()
    contexts = re.findall(r'case Context::(\w+): return L"([^"]*)";', text)
    if len(contexts) != 5:
        sys.exit('ControlsTable.h: expected 5 contexts, found %d' % len(contexts))
    groups = {}
    for group, context in re.findall(r'case Group::(\w+):\s*(?:case Group::\w+:\s*)*return Context::(\w+);', text):
        groups[group] = context
    # Cases that fall through: "case Group::Basics:\n case Group::Comfort: return Context::OnFoot;"
    for block in re.findall(r'((?:case Group::\w+:\s*)+)return Context::(\w+);', text):
        for group in re.findall(r'Group::(\w+)', block[0]):
            groups[group] = block[1]
    names = dict(re.findall(r'case Group::(\w+): return L"([^"]*)";', text))
    rows = []
    pattern = re.compile(r'\{Group::(\w+), L"([^"]*)", L"([^"]*)", L"([^"]*)",\s*Hand::\w+, Part::\w+, '
                         r'Spot::\w+, Motion::\w+, (?:L"[^"]*"|nullptr), Status::(\w+), Default::(\w+)'
                         r'(?:, (?:L"[^"]*"|nullptr))?\}')  # the clip, since 2026-12-04
    for m in pattern.finditer(text):
        group, label, how, _replaces, status, default = m.groups()
        rows.append({'group': group, 'context': groups[group], 'label': label, 'how': how,
                     'status': status, 'option': default == 'Option', 'index': len(rows)})
    if len(rows) < 40:
        sys.exit('ControlsTable.h: only %d rows parsed' % len(rows))
    return contexts, names, rows


def fit(draw, text, names, size, width):
    """The font at `size` or smaller so that `text` is at most `width` wide."""
    while size > 12:
        f = font(names, size)
        box = draw.textbbox((0, 0), text, font=f)
        if box[2] - box[0] <= width:
            return f
        size -= 1
    sys.exit('does not fit: %r in %d px' % (text, width))


def text_at(draw, xy, text, f, fill, right=None):
    box = draw.textbbox(xy, text, font=f)
    limit = right if right is not None else WIDTH - MARGIN
    if box[0] < 0 or box[2] > limit + 1 or box[1] < 0:
        sys.exit('does not fit: %r %r' % (text, box))
    draw.text(xy, text, font=f, fill=fill)
    return box


def spaced(draw, xy, text, f, fill, track):
    """`text` from xy, `track` px between its letters. Returns its box."""
    x, y = xy
    left = x
    top, bottom = None, None
    for ch in text:
        box = draw.textbbox((x, y), ch, font=f)
        draw.text((x, y), ch, font=f, fill=fill)
        top = box[1] if top is None else min(top, box[1])
        bottom = box[3] if bottom is None else max(bottom, box[3])
        x += draw.textlength(ch, font=f) + track
    return (left, top, x - track, bottom)


def brush_rule(draw, x0, x1, y, thick):
    """A gold brush rule (the shader colours its rows): pressed at its start, thinning to its end."""
    for x in range(x0, x1):
        u = (x - x0) / max(1, x1 - x0)
        t = thick * (0.55 + 0.45 * min(1.0, u / 0.06)) * (1.0 - 0.7 * max(0.0, (u - 0.5) / 0.5))
        fade = 1.0 - 0.9 * max(0.0, (u - 0.72) / 0.28)
        half = t / 2.0
        for yy in range(int(y - half - 1), int(y + half + 2)):
            cover = max(0.0, min(1.0, half + 0.5 - abs(yy + 0.5 - y)))
            v = int(255 * cover * fade)
            if v > 0:
                old = draw.im.getpixel((x, yy))
                draw.point((x, yy), fill=max(old, v))


def seal(draw):
    """The seal's kanji, white, in the middle of its box (the shader fills the box vermilion)."""
    f = font(KANJI, 38)
    cx, cy = SEAL_LEFT + SEAL_SIZE / 2, SEAL_TOP + SEAL_SIZE / 2
    draw.text((cx, cy), SEAL_KANJI, font=f, fill=WHITE, anchor='mm')
    # The paper line inside its edge.
    inset = SEAL_SIZE // 11
    draw.rectangle((SEAL_LEFT + inset, SEAL_TOP + inset, SEAL_LEFT + SEAL_SIZE - 1 - inset,
                    SEAL_TOP + SEAL_SIZE - 1 - inset), outline=200, width=1)


def header(draw, tabs, chosen):
    seal(draw)
    left = SEAL_LEFT + SEAL_SIZE + 16
    size = 34
    while True:
        title = font(SERIF, size)
        track = max(1, size // 12)
        width = sum(draw.textlength(ch, font=title) for ch in TITLE.upper()) + track * (len(TITLE) - 1)
        if left + width <= 520 or size <= 22:
            break
        size -= 1
    title_box = spaced(draw, (left, SEAL_TOP + SEAL_SIZE / 2 - size * 0.62), TITLE.upper(), title, WHITE, track)
    # The Close button: a frame with a cross and the word; the shader lights it when pointed at.
    draw.rounded_rectangle((CLOSE_LEFT, CLOSE_TOP, CLOSE_RIGHT, CLOSE_BOTTOM), radius=10,
                           outline=LINE + 40, width=2)
    middle = (CLOSE_TOP + CLOSE_BOTTOM) / 2
    cx = CLOSE_LEFT + 26
    draw.line((cx - 8, middle - 8, cx + 8, middle + 8), fill=WHITE, width=3)
    draw.line((cx - 8, middle + 8, cx + 8, middle - 8), fill=WHITE, width=3)
    close = font(SEMI, 26)
    draw.text((cx + 18, middle), 'Close', font=close, fill=WHITE, anchor='lm')
    hint = font(PLAIN, 20)
    lines = ['Point a finger, pull its trigger', 'Right stick: tabs    B: close']
    for i, words in enumerate(lines):
        box = draw.textbbox((0, 0), words, font=hint)
        x = CLOSE_LEFT - 20 - (box[2] - box[0])
        if x < title_box[2] + 20:
            sys.exit('the hint runs into the title')
        text_at(draw, (x, TITLE_Y + 2 + 26 * i), words, hint, DIM)
    lefts, rights = [], []
    gap = 8
    width = (WIDTH - 2 * MARGIN - gap * (len(tabs) - 1)) / len(tabs)
    for i, name in enumerate(tabs):
        left = int(round(MARGIN + i * (width + gap)))
        right = int(round(MARGIN + i * (width + gap) + width))
        lefts.append(left)
        rights.append(right)
        f = fit(draw, name, BOLD if i == chosen else SEMI, 26, right - left - 12)
        # Centred on the font's middle, not the word's: the tabs' words sit on one line.
        draw.text(((left + right) / 2, (TAB_TOP + TAB_BOTTOM) / 2), name, font=f,
                  fill=WHITE if i == chosen else DIM, anchor='mm')
        if i != chosen:  # a thin frame round the others; the shader fills the chosen one
            draw.rounded_rectangle((left, TAB_TOP, right, TAB_BOTTOM), radius=10, outline=LINE, width=2)
    brush_rule(draw, MARGIN, WIDTH - MARGIN + 10, RULE_Y, 3.0)
    return lefts, rights


def columns(items):
    """Splits a page's items (('h', name) or ('r', row)) into two columns of about the same
    height. A group cut in two has its heading again at the top of the second column."""
    def height(part, row):
        return sum(HEADING if kind == 'h' else row for kind, _ in part)
    space = CONTENT_BOTTOM - CONTENT_TOP
    if height(items, MOST_ROW) <= space:
        return items, []  # one column is enough
    best = None
    for cut in range(1, len(items)):
        first, second = items[:cut], items[cut:]
        if first[-1][0] == 'h':
            continue  # a heading never ends a column
        if second[0][0] == 'r':
            heading = [it for it in first if it[0] == 'h'][-1]
            second = [heading] + second
        tall = max(height(first, MOST_ROW), height(second, MOST_ROW))
        if best is None or tall < best[0]:
            best = (tall, first, second)
    if best is None:
        return items, []
    return best[1], best[2]


def load_art(count):
    """Each row's picture (ControlArt.h) by the table's index, from the selftest's --art."""
    if not os.path.exists(ART_TOOL):
        sys.exit('build %s first (cmake --build build --target controls_guide_selftest)' % ART_TOOL)
    folder = tempfile.mkdtemp(prefix='vr_menu_art_')
    subprocess.run([ART_TOOL, '--art', folder, str(ART_HEIGHT)], check=True, stdout=subprocess.DEVNULL)
    art = []
    for line in open(os.path.join(folder, 'art.txt'), encoding='ascii').read().split('\n'):
        if not line.strip():
            continue
        index, kind, left, right = line.split()
        image = Image.open(os.path.join(folder, index + '.pgm'))
        image.load()
        art.append({'image': image, 'body': kind == 'body', 'used': (left == '1', right == '1')})
    if len(art) != count:
        sys.exit('the pictures (%d) are not the table\'s rows (%d): rebuild the selftest' % (len(art), count))
    return art


def draw_art(page, draw, x, y, pitch, art):
    """The row's picture at x, its middle on the row's: L, the pair, R; or the figure.
    Returns its width."""
    image = art['image']
    top = y + max(0, (pitch - image.height) // 2)
    f = font(SEMI, 15)
    if art['body']:
        page.paste(image, (x + LETTER, top))
        return LETTER + image.width + LETTER
    for i, letter in enumerate(('L', 'R')):
        cx = x + LETTER // 2 if i == 0 else x + LETTER + image.width + LETTER // 2
        draw.text((cx, top + image.height // 2), letter, font=f, fill=WHITE if art['used'][i] else DIM,
                  anchor='mm')
    page.paste(image, (x + LETTER, top))
    return LETTER + image.width + LETTER


def guide_page(page, draw, page_rows, names, art):
    items = []
    group = None
    for row in page_rows:
        if row['group'] != group:
            group = row['group']
            items.append(('h', names[group]))
        items.append(('r', row))
    left, right = columns(items)
    space = CONTENT_BOTTOM - CONTENT_TOP
    pitch = MOST_ROW
    for part in (left, right):
        heads = sum(1 for kind, _ in part if kind == 'h')
        rows = len(part) - heads
        if rows:
            pitch = min(pitch, (space - heads * HEADING) // rows)
    if pitch < LEAST_ROW:
        sys.exit('a page is too full: %d px a row' % pitch)
    column = (WIDTH - 2 * MARGIN - COLUMN_GAP) // 2
    label_size = int(pitch * 0.46)
    how_size = int(pitch * 0.38)
    marks = set()
    for c, part in enumerate((left, right)):
        x = MARGIN + c * (column + COLUMN_GAP)
        y = CONTENT_TOP
        for kind, item in part:
            if kind == 'h':
                f = font(SEMI, 20)
                text_at(draw, (x, y + 4), item.upper(), f, DIM)
                box = draw.textbbox((x, y + 4), item.upper(), font=f)
                draw.line((box[2] + 12, y + 16, x + column, y + 16), fill=LINE, width=1)
                y += HEADING
                continue
            row = item
            indent = 22
            if row['status'] == 'New':
                draw.ellipse((x + 2, y + 9, x + 14, y + 21), fill=WHITE)
                marks.add('New')
            elif row['status'] == 'Changing':
                draw.ellipse((x + 2, y + 9, x + 14, y + 21), outline=WHITE, width=2)
                marks.add('Changing')
            off_w = 0
            if row['option']:
                f_off = font(SEMI, how_size)
                box = draw.textbbox((0, 0), 'Off', font=f_off)
                off_w = box[2] - box[0] + 12
                text_at(draw, (x + column - (box[2] - box[0]), y + 2), 'Off', f_off, DIM)
                marks.add('Off')
            text_x = x + indent + draw_art(page, draw, x + indent, y, pitch, art[row['index']]) + 2
            f_label = fit(draw, row['label'], BOLD, label_size, x + column - text_x - off_w)
            text_at(draw, (text_x, y), row['label'], f_label, WHITE)
            f_how = fit(draw, row['how'], PLAIN, how_size, x + column - text_x)
            text_at(draw, (text_x, y + int(pitch * 0.50)), row['how'], f_how, HOW)
            y += pitch
        if y > CONTENT_BOTTOM + 1:
            sys.exit('a column runs past the bottom: %d' % y)
    # The marks this page uses, once at its bottom.
    f = font(PLAIN, 20)
    x = MARGIN
    legend = [('New', 'not tested in the headset yet'), ('Changing', 'changing soon'),
              ('Off', 'off until turned on in the launcher')]
    for mark, words in legend:
        if mark not in marks:
            continue
        if mark == 'New':
            draw.ellipse((x, FOOTER_Y + 7, x + 12, FOOTER_Y + 19), fill=DIM)
            x += 20
        elif mark == 'Changing':
            draw.ellipse((x, FOOTER_Y + 7, x + 12, FOOTER_Y + 19), outline=DIM, width=2)
            x += 20
        else:
            fo = font(SEMI, 20)
            box = text_at(draw, (x, FOOTER_Y), 'Off', fo, DIM)
            x = box[2] + 8
        box = text_at(draw, (x, FOOTER_Y), words, f, DIM)
        x = box[2] + 32


def settings_page(draw):
    big = font(BOLD, 52)
    text_at(draw, (MARGIN + 40, CONTENT_TOP + 60), 'Settings (coming)', big, WHITE)
    f = font(PLAIN, 28)
    lines = [
        'The game\'s graphics, from the launcher\'s profiles.',
        'The mod\'s settings: sword, combat, hands, body,',
        'movement, comfort and picture, here in the headset.',
        '',
        'For now: TsushimaVR.exe, Settings.',
    ]
    y = CONTENT_TOP + 160
    for line in lines:
        if line:
            text_at(draw, (MARGIN + 40, y), line, f, HOW)
        y += 46


def banner_strip(draw):
    f = font(SEMI, 28)
    for i, words in enumerate(BANNER_LINES):
        box = text_at(draw, (MARGIN, 10 + 38 * i), words, f, WHITE, right=DONT_LEFT - 24)
        if box[3] > BANNER - 4:
            sys.exit('the strip\'s line runs off its bottom')
    draw.rounded_rectangle((DONT_LEFT, DONT_TOP, DONT_RIGHT, DONT_BOTTOM), radius=10,
                           outline=LINE + 40, width=2)
    button = fit(draw, DONT_SHOW, SEMI, 26, DONT_RIGHT - DONT_LEFT - 24)
    draw.text(((DONT_LEFT + DONT_RIGHT) / 2, (DONT_TOP + DONT_BOTTOM) / 2), DONT_SHOW,
              font=button, fill=WHITE, anchor='mm')


def main():
    contexts, names, rows = read_table()
    art = load_art(len(rows))
    order = [key for key, _ in contexts]
    tabs = [name for _, name in contexts] + ['Settings']
    if (PAGE * len(tabs)) % BANNER:
        sys.exit('the strip does not start a whole number of strips down')
    image = Image.new('L', (WIDTH, PAGE * len(tabs) + BANNER), 0)
    per_page = []
    lefts = rights = None
    for p, tab in enumerate(tabs):
        page = Image.new('L', (WIDTH, PAGE), 0)
        draw = ImageDraw.Draw(page)
        lefts, rights = header(draw, tabs, p)
        if p < len(order):
            page_rows = [r for r in rows if r['context'] == order[p]]
            per_page.append(len(page_rows))
            guide_page(page, draw, page_rows, names, art)
        else:
            per_page.append(0)
            settings_page(draw)
        image.paste(page, (0, p * PAGE))
    strip = Image.new('L', (WIDTH, BANNER), 0)
    banner_strip(ImageDraw.Draw(strip))
    image.paste(strip, (0, PAGE * len(tabs)))
    # 16 levels: the edges stay smooth, and the runs get long.
    image = image.point(lambda v: int(round(v / 17.0)) * 17)
    pixels = image.tobytes()
    runs = []
    value, count = pixels[0], 0
    for p in pixels:
        if p == value and count < 255:
            count += 1
        else:
            runs.append((count, value))
            value, count = p, 1
    runs.append((count, value))
    data = [b for run in runs for b in run]
    lines = []
    for i in range(0, len(data), 32):
        lines.append('    ' + ','.join(str(b) for b in data[i:i + 32]) + ',')
    with open(OUT, 'w', newline='\r\n') as f:
        f.write('#pragma once\n\n')
        f.write('// Generated by tools/vr_menu_image.py from src/launcher/ControlsTable.h. Do not edit.\n')
        f.write('// The VR menu\'s pages as one coverage mask, %d wide, %d pages of %d rows one under the\n' % (WIDTH, len(tabs), PAGE))
        f.write('// other and the first opening\'s strip under them, run-length coded as (count, value) byte pairs.\n\n')
        f.write('#include <cstddef>\n#include <cstdint>\n\n')
        f.write('namespace tsv::vrmenuimage {\n\n')
        f.write('inline constexpr int kWidth = %d;\n' % WIDTH)
        f.write('inline constexpr int kPageHeight = %d;\n' % PAGE)
        f.write('inline constexpr int kPages = %d;\n' % len(tabs))
        f.write('// The first opening\'s strip: its rows, under the pages.\n')
        f.write('inline constexpr int kBannerTop = kPageHeight * kPages;\n')
        f.write('inline constexpr int kBannerHeight = %d;\n' % BANNER)
        f.write('inline constexpr int kHeight = kBannerTop + kBannerHeight;\n')
        f.write('// Its Don\'t show again button\'s box (px, from the strip\'s top).\n')
        f.write('inline constexpr int kDontLeft = %d;\n' % DONT_LEFT)
        f.write('inline constexpr int kDontRight = %d;\n' % DONT_RIGHT)
        f.write('inline constexpr int kDontTop = %d;\n' % DONT_TOP)
        f.write('inline constexpr int kDontBottom = %d;\n' % DONT_BOTTOM)
        f.write('// The tabs\' boxes (px), the same on every page; the last tab is Settings.\n')
        f.write('inline constexpr int kTabLeft[kPages] = {%s};\n' % ', '.join(str(v) for v in lefts))
        f.write('inline constexpr int kTabRight[kPages] = {%s};\n' % ', '.join(str(v) for v in rights))
        f.write('inline constexpr int kTabTop = %d;\n' % TAB_TOP)
        f.write('inline constexpr int kTabBottom = %d;\n' % TAB_BOTTOM)
        f.write('// The Close button\'s box (px), the same on every page.\n')
        f.write('inline constexpr int kCloseLeft = %d;\n' % CLOSE_LEFT)
        f.write('inline constexpr int kCloseRight = %d;\n' % CLOSE_RIGHT)
        f.write('inline constexpr int kCloseTop = %d;\n' % CLOSE_TOP)
        f.write('inline constexpr int kCloseBottom = %d;\n' % CLOSE_BOTTOM)
        f.write('// The table\'s rows on each page, when this was made (vr_menu_selftest compares).\n')
        f.write('inline constexpr int kRowsOnPage[kPages] = {%s};\n' % ', '.join(str(v) for v in per_page))
        f.write('inline constexpr int kRows = %d;\n' % len(rows))
        f.write('inline constexpr uint8_t kRuns[] = {\n')
        f.write('\n'.join(lines))
        f.write('\n};\n\n')
        f.write('// Decodes into `out` (kWidth * kHeight bytes). False if the runs do not fill it exactly.\n')
        f.write('inline bool Decode(uint8_t* out) {\n')
        f.write('    size_t at = 0;\n')
        f.write('    for (size_t i = 0; i + 1 < sizeof(kRuns); i += 2) {\n')
        f.write('        for (int k = 0; k < kRuns[i]; ++k) {\n')
        f.write('            if (at >= static_cast<size_t>(kWidth) * kHeight) return false;\n')
        f.write('            out[at++] = kRuns[i + 1];\n')
        f.write('        }\n')
        f.write('    }\n')
        f.write('    return at == static_cast<size_t>(kWidth) * kHeight;\n')
        f.write('}\n\n')
        f.write('}  // namespace tsv::vrmenuimage\n')
    print('%s: %d pages, %d rows, %d runs, %d bytes' % (OUT, len(tabs), len(rows), len(runs), len(data)))
    if '--preview' in sys.argv:
        os.makedirs(os.path.join(ROOT, 'build'), exist_ok=True)
        image.save(os.path.join(ROOT, 'build', 'vr_menu_preview.png'))


if __name__ == '__main__':
    main()
