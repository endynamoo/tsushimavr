"""The VR menu's art, painted here and baked into the mod (the owner, 2026-12-18: "We need artwork in
our VR menu in game for everything cause it's too much text and We need images to make it feel more
complete").

    python tools/menu_art_bake.py [--sheet DIR] [--only NAME,NAME] [--add NAME,NAME]

Every picture is the mod's own: painted by this script with a small sumi-e brush (strokes with
bristle streaks and dry ends, soft washes that bleed, a vermilion accent), from coordinates written
below. No game image, icon, texture or capture is read; nothing outside this file and numpy/Pillow
is used, so every picture can be made again from here.

The pictures are light ink on the menu's dark ink panel (src/game/MenuInk.h): two layers, the ink
(drawn in the menu's paper colour, its strength the alpha) and the accent (vermilion, or the
rarities' colours where the menu tints it). Each pixel is one byte: 5 bits of ink, 3 of accent.
The pixels are run-length coded and written as base64 into src/game/MenuArtData.h, which
src/game/MenuArt.h decodes once and keeps.

--add NAME,NAME: paint only these and keep the rest of MenuArtData.h as it is (each picture has its own
seed, so the file comes out the same as a whole run, in seconds instead of minutes).

--sheet DIR: a contact sheet of every picture (at its baked size and at the menu's row and line
sizes, as the menu shrinks them) into DIR/menu-art-sheet.png.
"""

import base64
import math
import os
import re
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, 'src', 'game', 'MenuArtData.h')

SS = 3  # supersampling while painting

ICON = 96            # an icon's baked size (a page's plate shows it at this size; rows and lines shrink it)
HEAD_W, HEAD_H = 420, 72    # a page's header painting (right of its title)
SCENE_W, SCENE_H = 560, 168  # the first page's painting

# --- Noise ----------------------------------------------------------------------------------------


def value_noise(h, w, cell, rng):
    """Smooth noise in 0..1, features about `cell` pixels."""
    gh, gw = int(h / cell) + 3, int(w / cell) + 3
    g = rng.random((gh, gw)).astype(np.float32)
    img = Image.fromarray((g * 255).astype(np.uint8), 'L').resize((int(gw * cell), int(gh * cell)), Image.BICUBIC)
    a = np.asarray(img, np.float32)[:h, :w] / 255.0
    return a


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3 - 2 * t)


# --- The canvas ------------------------------------------------------------------------------------


class Art:
    """A picture `w` x `h` pixels, drawn in design units: icons 0..100 both ways, the wide pictures in
    their own pixels (unit 1)."""

    def __init__(self, w, h, unit, seed):
        self.w, self.h = w, h
        self.W, self.H = w * SS, h * SS
        self.k = unit * SS  # design unit -> supersampled pixels
        self.ink = np.zeros((self.H, self.W), np.float32)
        self.acc = np.zeros((self.H, self.W), np.float32)
        self.rng = np.random.default_rng(seed)

    # -- helpers
    def P(self, p):
        return (p[0] * self.k, p[1] * self.k)

    def layer(self, name):
        return self.acc if name == 'acc' else self.ink

    def put(self, cov, layer='ink', mode='over'):
        L = self.layer(layer)
        if mode == 'over':
            L[:] = 1 - (1 - L) * (1 - np.clip(cov, 0, 1))
            if layer == 'ink':  # painter's order: ink laid later covers the accent under it
                self.acc *= 1 - np.clip(cov, 0, 1)
        elif mode == 'max':
            np.maximum(L, cov, out=L)
        elif mode == 'erase':
            L *= 1 - np.clip(cov, 0, 1)
            if layer == 'ink':
                self.acc *= 1 - np.clip(cov, 0, 1)

    # -- strokes
    def stroke(self, pts, width, layer='ink', alpha=1.0, profile='brush', dry=0.35, bristles=None, widths=None,
               fade=0.0, mode='over', closed=False):
        """A brush stroke through `pts` (a Catmull-Rom spline), `width` units across at its fullest."""
        pts = [self.P(p) for p in pts]
        if closed:
            pts = pts + pts[:3]
        path = spline(pts)
        if len(path) < 2:
            return
        seg = np.hypot(np.diff(path[:, 0]), np.diff(path[:, 1]))
        s = np.concatenate([[0], np.cumsum(seg)])
        total = s[-1] if s[-1] > 0 else 1.0
        t = s / total
        # width along the stroke
        if widths is not None:
            wt = np.interp(t, np.linspace(0, 1, len(widths)), widths)
        elif profile == 'brush':  # a press at the start, a taper to the end
            wt = (0.55 + 0.45 * smoothstep(0.0, 0.12, t)) * (1 - 0.82 * smoothstep(0.55, 1.0, t))
        elif profile == 'taper':  # thin both ends
            wt = 0.18 + 0.82 * np.sin(np.pi * np.clip(t, 0, 1)) ** 0.55
        elif profile == 'tip':  # full, then a needle point
            wt = 1 - 0.9 * smoothstep(0.35, 1.0, t)
        elif profile == 'swell':  # thin start, full end (a rising stroke)
            wt = 0.2 + 0.8 * smoothstep(0.0, 0.8, t)
        else:
            wt = np.ones_like(t)
        r = 0.5 * width * self.k * wt
        nb = 22
        bri = bristles if bristles is not None else np.clip(self.rng.normal(0.85, 0.2, nb), 0.0, 1.0)
        gaps = self.rng.random(nb) < 0.22
        bri = np.where(gaps, self.rng.uniform(0.0, 0.3, nb), bri)
        dry_t = dry * smoothstep(0.5, 1.0, t) + 0.25 * dry * (1 - smoothstep(0.0, 0.08, t))
        # the stroke's own buffer over its bounding box
        pad = r.max() + 3
        x0 = int(max(0, math.floor(path[:, 0].min() - pad)))
        x1 = int(min(self.W, math.ceil(path[:, 0].max() + pad)))
        y0 = int(max(0, math.floor(path[:, 1].min() - pad)))
        y1 = int(min(self.H, math.ceil(path[:, 1].max() + pad)))
        if x1 <= x0 or y1 <= y0:
            return
        buf = np.zeros((y1 - y0, x1 - x0), np.float32)
        # tangents
        d = np.gradient(path, axis=0)
        n = np.hypot(d[:, 0], d[:, 1]) + 1e-6
        nx, ny = -d[:, 1] / n, d[:, 0] / n
        step = max(1, int(len(path) / max(1.0, total / 0.6)))
        for i in range(0, len(path), step):
            cx, cy, rr = path[i, 0], path[i, 1], r[i]
            if rr < 0.4:
                continue
            bx0, bx1 = int(max(x0, cx - rr - 2)), int(min(x1, cx + rr + 3))
            by0, by1 = int(max(y0, cy - rr - 2)), int(min(y1, cy + rr + 3))
            if bx1 <= bx0 or by1 <= by0:
                continue
            yy, xx = np.mgrid[by0:by1, bx0:bx1].astype(np.float32)
            dx, dy = xx + 0.5 - cx, yy + 0.5 - cy
            dist = np.sqrt(dx * dx + dy * dy)
            cov = np.clip(rr - dist + 0.5, 0, 1)
            across = (dx * nx[i] + dy * ny[i]) / max(rr, 1e-3)  # -1..1
            bi = np.clip(((across + 1) * 0.5 * (nb - 1)), 0, nb - 1)
            bv = np.interp(bi.ravel(), np.arange(nb), bri).reshape(bi.shape)
            cov = cov * (1 - dry_t[i] * (1 - bv)) * (alpha * (1 - fade * t[i]))
            sub = buf[by0 - y0:by1 - y0, bx0 - x0:bx1 - x0]
            np.maximum(sub, cov, out=sub)
        full = np.zeros((self.H, self.W), np.float32)
        full[y0:y1, x0:x1] = buf
        self.put(full, layer, mode)

    def line(self, a, b, width, **kw):
        self.stroke([a, ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2), b], width, **kw)

    # -- shapes
    def mask_poly(self, pts, rough=0.0):
        """A polygon's coverage (supersampled), its edge moved up to `rough` units by noise."""
        pts = [self.P(p) for p in pts]
        if rough > 0:
            pts = roughen(pts, rough * self.k, self.rng)
        img = Image.new('L', (self.W, self.H), 0)
        ImageDraw.Draw(img).polygon(pts, fill=255)
        return np.asarray(img, np.float32) / 255.0

    def mask_ellipse(self, cx, cy, rx, ry):
        img = Image.new('L', (self.W, self.H), 0)
        c = self.P((cx, cy))
        ImageDraw.Draw(img).ellipse([c[0] - rx * self.k, c[1] - ry * self.k, c[0] + rx * self.k, c[1] + ry * self.k],
                                    fill=255)
        return np.asarray(img, np.float32) / 255.0

    def blur(self, m, units):
        if units <= 0:
            return m
        img = Image.fromarray((np.clip(m, 0, 1) * 255).astype(np.uint8), 'L')
        return np.asarray(img.filter(ImageFilter.GaussianBlur(units * self.k)), np.float32) / 255.0

    def fill(self, pts, layer='ink', alpha=1.0, rough=0.6, soft=0.25, grain=0.12, mode='over'):
        """A solid shape (a silhouette), its edge a little rough and soft."""
        m = self.blur(self.mask_poly(pts, rough), soft)
        if grain:
            m *= 1 - grain * value_noise(self.H, self.W, 2.5 * self.k, self.rng)
        self.put(m * alpha, layer, mode)

    def wash(self, pts, alpha=0.5, blur=2.0, edge=0.35, layer='ink', grain=0.35, fade=None, ellipse=None, mode='over'):
        """A wet wash: soft, blotchy, darker at its rim. `fade` (y0, y1) units: it thins from y0 to y1."""
        if ellipse is not None:
            m = self.mask_ellipse(*ellipse)
        else:
            m = self.mask_poly(pts, rough=0.8)
        soft = self.blur(m, blur)
        rim = np.clip(self.blur(m, blur * 0.35) - self.blur(m, blur * 1.6), 0, 1)
        cov = soft * (1 - grain * value_noise(self.H, self.W, 6 * self.k, self.rng)) + edge * rim
        if fade is not None:
            ys = (np.arange(self.H, dtype=np.float32) / self.k)[:, None]
            cov *= 1 - smoothstep(fade[0], fade[1], ys)
        self.put(np.clip(cov, 0, 1) * alpha, layer, mode)

    def disc(self, cx, cy, r, layer='ink', alpha=1.0, soft=0.4, mode='over'):
        m = self.blur(self.mask_ellipse(cx, cy, r, r), soft)
        m *= 1 - 0.15 * value_noise(self.H, self.W, 3 * self.k, self.rng)
        self.put(m * alpha, layer, mode)

    def ring(self, cx, cy, r, width, layer='ink', alpha=1.0, start=0.0, sweep=1.0, dry=0.5, profile='brush'):
        """An ensō: a brush circle from angle `start` (turns), `sweep` turns long."""
        pts = []
        n = max(8, int(24 * sweep))
        for i in range(n + 1):
            a = 2 * math.pi * (start + sweep * i / n)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
        self.stroke(pts, width, layer=layer, alpha=alpha, dry=dry, profile=profile)

    def dots(self, pts, r, layer='ink', alpha=1.0):
        for p in pts:
            self.disc(p[0], p[1], r, layer=layer, alpha=alpha, soft=0.2)

    def erase_line(self, a, b, width):
        self.stroke([a, ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2), b], width, profile='even', dry=0.0, mode='erase')

    def fade_x(self, x0, x1):
        """Thin the whole picture from nothing at x0 to full at x1 (units): a painting that comes out of
        the panel."""
        xs = (np.arange(self.W, dtype=np.float32) / self.k)[None, :]
        f = smoothstep(x0, x1, xs)
        self.ink *= f
        self.acc *= f

    def fade_edges(self, units):
        xs = np.arange(self.W, dtype=np.float32) / self.k
        ys = np.arange(self.H, dtype=np.float32) / self.k
        wx = smoothstep(0, units, xs) * smoothstep(0, units, self.W / self.k - xs)
        wy = smoothstep(0, units, ys) * smoothstep(0, units, self.H / self.k - ys)
        f = wy[:, None] * wx[None, :]
        self.ink *= f
        self.acc *= f

    # -- out
    def finish(self):
        """The picture at its size (the supersampled one averaged), ink and accent 0..1."""
        def down(a):
            return a.reshape(self.h, SS, self.w, SS).mean(axis=(1, 3))
        return down(self.ink), down(self.acc)


def spline(pts):
    """Catmull-Rom through `pts` (supersampled pixels), sampled about every 0.5 pixel."""
    p = np.array(pts, np.float64)
    if len(p) == 2:
        n = max(2, int(np.hypot(*(p[1] - p[0])) / 0.5))
        return np.linspace(p[0], p[1], n)
    p = np.vstack([p[0], p, p[-1]])
    out = []
    for i in range(1, len(p) - 2):
        p0, p1, p2, p3 = p[i - 1], p[i], p[i + 1], p[i + 2]
        n = max(2, int(np.hypot(*(p2 - p1)) / 0.5))
        t = np.linspace(0, 1, n, endpoint=False)[:, None]
        t2, t3 = t * t, t * t * t
        seg = 0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 + (-p0 + 3 * p1 - 3 * p2 + p3) * t3)
        out.append(seg)
    out.append(p[-2][None, :])
    return np.vstack(out)


def roughen(pts, amount, rng):
    """The polygon's edges cut into short pieces, each point moved a little."""
    out = []
    n = len(pts)
    for i in range(n):
        a, b = np.array(pts[i]), np.array(pts[(i + 1) % n])
        L = np.hypot(*(b - a))
        k = max(1, int(L / (amount * 3 + 1)))
        for j in range(k):
            q = a + (b - a) * (j / k)
            out.append((q[0] + rng.normal(0, amount * 0.5), q[1] + rng.normal(0, amount * 0.5)))
    return out


def arc_pts(cx, cy, rx, ry, a0, a1, n=12):
    """Points on an ellipse from angle a0 to a1 (degrees, 0 = right, 90 = down)."""
    return [(cx + rx * math.cos(math.radians(a0 + (a1 - a0) * i / n)),
             cy + ry * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


# --- Shared motifs ----------------------------------------------------------------------------------


def katana(a, hilt, tip, width=5.0, sheathed=False, wrap=True, bend=0.06):
    """A katana from its hilt's end to its tip: the grip (wrapped), the guard, the curved blade."""
    hx, hy = hilt
    tx, ty = tip
    L = math.hypot(tx - hx, ty - hy)
    ux, uy = (tx - hx) / L, (ty - hy) / L
    nx, ny = uy, -ux  # the curve's side (the back of the blade)
    g = 0.27  # the grip's share
    gx, gy = hx + ux * L * g, hy + uy * L * g
    # grip
    a.stroke([(hx, hy), (gx, gy)], width * 1.15, profile='even', dry=0.15)
    if wrap:
        for i in range(1, 6):
            f = i / 6.0
            cx, cy = hx + ux * L * g * f, hy + uy * L * g * f
            a.line((cx - nx * width * 0.5 - ux * 1.2, cy - ny * width * 0.5 - uy * 1.2),
                   (cx + nx * width * 0.5 + ux * 1.2, cy + ny * width * 0.5 + uy * 1.2), width * 0.28, layer='ink',
                   profile='even', dry=0.0, mode='erase')
    # guard
    a.stroke([(gx - nx * width * 1.1, gy - ny * width * 1.1), (gx + nx * width * 1.1, gy + ny * width * 1.1)],
             width * 0.9, profile='even', dry=0.1, layer='acc')
    # blade (or scabbard): a slight curve toward its back
    pts = []
    for i in range(7):
        f = i / 6.0
        off = bend * L * math.sin(math.pi * f) * 0.6
        pts.append((gx + ux * (L * (1 - g)) * f + nx * off, gy + uy * (L * (1 - g)) * f + ny * off))
    if sheathed:
        a.stroke(pts, width * 1.05, profile='even', dry=0.2)
    else:
        a.stroke(pts, width * 0.85, profile='tip', dry=0.25)


def figure(a, cx, base, h, alpha=1.0, layer='ink', cloak=0.0, sword=True, mode='over'):
    """A standing samurai's silhouette: `cx` its middle, `base` its feet, `h` tall (units)."""
    s = h / 100.0

    def P(x, y):
        return (cx + (x - 50) * s, base + (y - 100) * s)

    body = [P(44, 21), P(37, 24), P(31, 40), P(38, 43), P(41, 33), P(42, 54), P(35, 97), P(46, 99), P(50, 76),
            P(54, 99), P(65, 97), P(58 + cloak * 10, 54), P(59, 33), P(62, 43), P(69, 40), P(63, 24), P(56, 21)]
    a.fill(body, layer=layer, alpha=alpha, rough=0.35 * s, soft=0.25 * s, mode=mode)
    hx, hy = P(50, 14)
    a.disc(hx, hy, 7.2 * s, layer=layer, alpha=alpha, soft=0.2 * s, mode=mode)
    a.stroke([P(48, 8), P(45, 4), P(41, 3)], 3.2 * s, layer=layer, alpha=alpha, profile='brush', mode=mode)  # topknot
    if sword:
        a.stroke([P(66, 50), P(56, 54), P(30, 63), P(18, 66)], 3.4 * s, layer=layer, alpha=alpha, profile='tip',
                 mode=mode)


def ridge(a, y, amp, alpha, seed, x0=0, x1=None, fade=None, layer='ink', freq=1.0, depth=26.0):
    """A mountain ridge: a brushed crest line and a wash under it that thins out `depth` units down."""
    x1 = a.w / (a.k / SS) if x1 is None else x1
    rng = np.random.default_rng(seed)
    ph = rng.random(3) * 6.28
    pts = []
    n = 40
    for i in range(n + 1):
        x = x0 + (x1 - x0) * i / n
        t = i / n * freq
        yy = y - amp * (0.6 * math.sin(6.0 * t + ph[0]) + 0.3 * math.sin(13.0 * t + ph[1]) + 0.15 * math.sin(29 * t + ph[2]))
        pts.append((x, yy))
    H = a.h / (a.k / SS)
    top = min(p[1] for p in pts)
    a.wash(pts + [(x1, H + 5), (x0, H + 5)], alpha=alpha, blur=1.2, edge=0.9, layer=layer,
           fade=fade if fade is not None else (top + depth * 0.3, max(p[1] for p in pts) + depth))
    a.stroke(pts[::2], 1.6 + amp * 0.08, alpha=min(1.0, alpha * 1.6), profile='taper', dry=0.6, layer=layer)


def pine(a, x, base, h, alpha=0.9, lean=0.1):
    """A lone pine: a bent trunk, flat layered boughs of needles brushed sideways."""
    s = h / 100.0
    L = lean * 40 * s
    a.stroke([(x, base), (x + 6 * s, base - 30 * s), (x - 4 * s + L, base - 62 * s), (x + 6 * s + L, base - 94 * s)],
             7 * s, alpha=alpha, profile='brush', dry=0.55)
    for (dx, dy, w) in ((-16, -60, 30), (18, -76, 34), (0, -94, 24), (22, -46, 20), (-6, -78, 16)):
        cx, cy = x + dx * s + L, base + dy * s
        for k in range(4):
            yy = cy - 3 * s + k * 2.2 * s
            ww = w * s * (0.55 - 0.08 * abs(k - 1.5))
            a.stroke([(cx - ww, yy + 1 * s), (cx, yy - 0.6 * s), (cx + ww, yy + 0.8 * s)], 2.6 * s, alpha=alpha,
                     profile='taper', dry=0.7)
        a.stroke([(cx - w * s * 0.1, cy + 2 * s), (x + L * 0.7 + dx * s * 0.2, cy + 4 * s)], 1.6 * s, alpha=alpha,
                 profile='taper', dry=0.3)


def flame(a, cx, cy, size, layer='ink', alpha=1.0, lean=0.0, tongues=3):
    """A flame: a round foot, tongues rising."""
    s = size / 40.0
    a.wash(None, alpha=alpha * 0.85, blur=2.5 * s, edge=0.4, layer=layer, ellipse=(cx, cy + 8 * s, 12 * s, 11 * s))
    for k in range(tongues):
        off = (k - (tongues - 1) / 2) * 7 * s
        top = 26 * s * (1.0 - 0.25 * abs(k - (tongues - 1) / 2))
        a.stroke([(cx + off * 0.6, cy + 14 * s), (cx + off, cy + 2 * s), (cx + off * 1.2 + lean * 6 * s, cy - top * 0.6),
                  (cx + off * 0.7 + lean * 12 * s, cy - top)], 9 * s, layer=layer, alpha=alpha, profile='brush', dry=0.3)


def talisman(a, x, y, w, h, angle=0.0, alpha=1.0, seal=True, seed=0):
    """An ofuda: a paper strip, a brush script down it, a red seal."""
    rng = np.random.default_rng(seed)
    ca, sa = math.cos(math.radians(angle)), math.sin(math.radians(angle))

    def R(px, py):  # local (0..1) -> units, rotated round the strip's middle
        lx, ly = (px - 0.5) * w, (py - 0.5) * h
        return (x + lx * ca - ly * sa, y + lx * sa + ly * ca)

    a.fill([R(0, 0), R(1, 0), R(1, 1), R(0, 1)], alpha=0.8 * alpha, rough=0.3, soft=0.2, grain=0.2)
    # the script: dark strokes cut out of the paper
    yy = 0.18
    while yy < 0.88:
        ln = rng.uniform(0.05, 0.12)
        p = [R(0.5 + rng.uniform(-0.18, 0.18), yy), R(0.5 + rng.uniform(-0.25, 0.25), yy + ln * 0.5),
             R(0.5 + rng.uniform(-0.2, 0.2), yy + ln)]
        a.stroke(p, w * 0.16, profile='brush', dry=0.2, mode='erase')
        yy += ln + rng.uniform(0.03, 0.07)
    if seal:
        c = R(0.5, 0.12)
        a.disc(c[0], c[1], w * 0.24, layer='acc', alpha=alpha)


def kunai(a, butt, tip, width=4.0, ring=True, layer='ink', alpha=1.0):
    bx, by = butt
    tx, ty = tip
    L = math.hypot(tx - bx, ty - by)
    ux, uy = (tx - bx) / L, (ty - by) / L
    nx, ny = uy, -ux
    if ring:
        a.ring(bx - ux * width * 0.9, by - uy * width * 0.9, width * 0.85, width * 0.45, alpha=alpha, dry=0.0,
               profile='even', layer=layer)
    hx, hy = bx + ux * L * 0.42, by + uy * L * 0.42
    a.stroke([(bx, by), (hx, hy)], width * 0.7, profile='even', dry=0.2, alpha=alpha, layer=layer)
    for i in range(1, 4):
        f = i / 4.0
        cx, cy = bx + ux * L * 0.42 * f, by + uy * L * 0.42 * f
        a.line((cx - nx * width * 0.45, cy - ny * width * 0.45), (cx + nx * width * 0.45, cy + ny * width * 0.45),
               width * 0.22, profile='even', dry=0.0, mode='erase')
    blade = [(hx - nx * width * 0.35, hy - ny * width * 0.35),
             (hx + ux * L * 0.18 - nx * width * 1.05, hy + uy * L * 0.18 - ny * width * 1.05), (tx, ty),
             (hx + ux * L * 0.18 + nx * width * 1.05, hy + uy * L * 0.18 + ny * width * 1.05),
             (hx + nx * width * 0.35, hy + ny * width * 0.35)]
    a.fill(blade, alpha=alpha, rough=0.15, soft=0.15, grain=0.05, layer=layer)
    a.stroke([(hx, hy), (tx - ux * 2, ty - uy * 2)], width * 0.22, profile='taper', dry=0.0, mode='erase')


def arrow_head(a, tip, angle, size, layer='ink', alpha=1.0):
    ca, sa = math.cos(math.radians(angle)), math.sin(math.radians(angle))
    for side in (-1, 1):
        bx = tip[0] - size * ca + side * size * 0.6 * -sa
        by = tip[1] - size * sa + side * size * 0.6 * ca
        a.stroke([(bx, by), tip], size * 0.45, profile='swell', dry=0.1, layer=layer, alpha=alpha)


# --- The pictures ------------------------------------------------------------------------------------

PICTURES = {}  # name -> (painter, kind)


def pic(name, kind='icon', size=None):
    """A picture: `kind` icon (ICON square, 0..100 units), header or scene (pixels); `size` (w, h) its own."""
    def deco(fn):
        PICTURES[name] = (fn, kind, size)
        return fn
    return deco


# ================================================================================================
# Gear: the slots and kinds (Gear.h), the game's own weapons shown on the Equipment page
# ================================================================================================


@pic('katana')
def p_katana(a):
    katana(a, (14, 88), (90, 10), width=6.5)


@pic('tanto')
def p_tanto(a):
    katana(a, (22, 80), (78, 22), width=7.5, bend=0.02)


@pic('bow')
def p_bow(a):
    # the yumi: tall, its grip below the middle; the string; an arrow nocked
    a.stroke(arc_pts(30, 52, 40, 46, -88, 88, 16), 5.5, profile='taper', dry=0.3)
    a.line((31, 6), (31, 98), 1.4, profile='even', dry=0.0, alpha=0.8)
    a.line((62, 60), (74, 60), 6.0, layer='acc', profile='even', dry=0.1)
    a.line((22, 60), (90, 60), 2.0, profile='even', dry=0.1)
    arrow_head(a, (94, 60), 0, 7)
    a.stroke([(24, 60), (18, 55)], 2.5, profile='taper', dry=0.0)
    a.stroke([(24, 60), (18, 65)], 2.5, profile='taper', dry=0.0)


@pic('armour')
def p_armour(a):
    # the dō with its laced rows, the shoulder plates, the skirt plates
    a.fill([(30, 20), (70, 20), (76, 34), (72, 62), (28, 62), (24, 34)], alpha=0.9, rough=0.5)
    for y in (32, 40, 48, 56):
        a.erase_line((26, y), (74, y), 1.4)
        for x in range(30, 72, 6):
            a.disc(x, y - 3.5, 0.9, layer='acc', alpha=0.9, soft=0.1)
    a.stroke([(36, 20), (50, 26), (64, 20)], 3.0, mode='erase', profile='even', dry=0.0)
    for side in (-1, 1):  # sode
        x = 50 + side * 33
        a.fill([(x - 9, 20), (x + 9, 20), (x + 11 + side * 3, 50), (x - 7 + side * 3, 52)], alpha=0.85, rough=0.5)
        for y in (29, 37, 45):
            a.erase_line((x - 10 + side * 1.5, y), (x + 10 + side * 1.5, y), 1.2)
    for i, x in enumerate((30, 42, 54, 66)):  # kusazuri
        a.fill([(x - 1, 65), (x + 11, 65), (x + 12, 88), (x - 2, 88)], alpha=0.75, rough=0.5)
        a.erase_line((x - 1, 76), (x + 11, 76), 1.2)


@pic('helmet')
def p_helmet(a):
    # the kabuto: bowl, flared neck guard, turnbacks, the crest
    a.fill(arc_pts(50, 58, 28, 28, 180, 360, 18), alpha=0.95, rough=0.4)
    for x in range(26, 76, 7):
        a.stroke([(x, 58), (50 + (x - 50) * 0.3, 32)], 1.2, mode='erase', profile='taper', dry=0.0)
    for k, (y, w) in enumerate(((60, 33), (68, 38), (76, 42))):
        a.stroke([(50 - w, y + 6), (50 - w * 0.6, y), (50 + w * 0.6, y), (50 + w, y + 6)], 6.0, profile='even',
                 dry=0.25, alpha=0.9 - 0.1 * k)
    a.fill([(22, 56), (16, 46), (24, 50)], alpha=0.9)
    a.fill([(78, 56), (84, 46), (76, 50)], alpha=0.9)
    a.stroke([(46, 32), (34, 14), (26, 4)], 4.0, layer='acc', profile='tip', dry=0.1)
    a.stroke([(54, 32), (66, 14), (74, 4)], 4.0, layer='acc', profile='tip', dry=0.1)
    a.disc(50, 33, 4.0, layer='acc')


@pic('mask')
def p_mask(a):
    # an oni menpō: brow, eye holes, nose, a snarl with teeth, horns
    a.fill([(22, 30), (78, 30), (82, 52), (72, 80), (50, 92), (28, 80), (18, 52)], alpha=0.92, rough=0.5)
    a.fill([(28, 40), (44, 38), (42, 48), (30, 48)], mode='erase', rough=0.2)
    a.fill([(72, 40), (56, 38), (58, 48), (70, 48)], mode='erase', rough=0.2)
    a.stroke([(50, 44), (46, 58), (54, 60)], 2.0, mode='erase', profile='even', dry=0.0)
    a.fill([(32, 66), (68, 66), (62, 78), (38, 78)], mode='erase', rough=0.2)
    for x in (38, 45, 52, 59):
        a.fill([(x, 66), (x + 5, 66), (x + 2.5, 72)], alpha=0.9)
    a.stroke([(26, 32), (18, 16), (20, 6)], 5.5, layer='acc', profile='tip')
    a.stroke([(74, 32), (82, 16), (80, 6)], 5.5, layer='acc', profile='tip')
    a.stroke([(24, 36), (50, 31), (76, 36)], 3.0, layer='acc', profile='taper', alpha=0.8)


@pic('half_mask')
def p_half_mask(a):
    # a lower-face guard: nose, a moustache, the throat plates
    a.fill([(20, 40), (80, 40), (78, 62), (62, 78), (38, 78), (22, 62)], alpha=0.92, rough=0.5)
    a.stroke([(50, 30), (45, 50), (55, 52)], 6.0, profile='even', dry=0.1)
    a.stroke([(50, 58), (38, 60), (28, 54)], 2.6, mode='erase', profile='brush', dry=0.0)
    a.stroke([(50, 58), (62, 60), (72, 54)], 2.6, mode='erase', profile='brush', dry=0.0)
    a.fill([(40, 66), (60, 66), (58, 70), (42, 70)], mode='erase')
    for k, y in enumerate((82, 89)):
        a.stroke([(34 - 3 * k, y), (50, y + 2), (66 + 3 * k, y)], 5, profile='even', dry=0.3, alpha=0.85)
    a.stroke([(20, 44), (10, 42)], 2.0, layer='acc', profile='taper')
    a.stroke([(80, 44), (90, 42)], 2.0, layer='acc', profile='taper')


@pic('charm')
def p_charm(a):
    # an omamori: the pouch, its knot and cords, a script down it
    a.fill([(30, 32), (34, 24), (66, 24), (70, 32), (70, 90), (30, 90)], alpha=0.9, rough=0.4)
    a.ring(50, 16, 6.5, 3.2, layer='acc', dry=0.1, profile='even')
    a.stroke([(46, 20), (40, 28)], 3.0, layer='acc', profile='even', dry=0.0)
    a.stroke([(54, 20), (60, 28)], 3.0, layer='acc', profile='even', dry=0.0)
    a.stroke([(46, 21), (38, 8)], 2.0, layer='acc', profile='taper')
    a.stroke([(54, 21), (62, 8)], 2.0, layer='acc', profile='taper')
    a.fill([(43, 38), (57, 38), (57, 82), (43, 82)], mode='erase', rough=0.2)
    for y, w in ((44, 5), (52, 4), (61, 6), (70, 4)):
        a.stroke([(50 - w, y), (50 + w, y + 2)], 2.2, profile='brush', alpha=0.9)
        a.stroke([(50, y - 2), (50 - 1, y + 5)], 1.8, profile='brush', alpha=0.9)


@pic('kunai_pouch')
def p_kunai_pouch(a):
    a.wash([(18, 56), (58, 52), (62, 92), (16, 92)], alpha=0.75, blur=1.0, edge=0.8)
    a.stroke([(16, 58), (38, 64), (60, 54)], 4.0, profile='even', dry=0.3)
    a.disc(38, 66, 3.5, layer='acc')
    kunai(a, (30, 64), (88, 10), width=7.0)


@pic('smoke_pouch')
def p_smoke_pouch(a):
    a.disc(44, 64, 22, layer='ink', alpha=0.9, soft=0.4)
    a.ring(44, 64, 22, 3.0, alpha=1.0, dry=0.3)
    a.stroke([(56, 46), (66, 36), (72, 34)], 3.0, profile='even', dry=0.2)
    a.disc(74, 32, 3.5, layer='acc')
    for k, (x, y, r) in enumerate(((70, 20, 10), (82, 12, 8), (60, 10, 7))):
        a.ring(x, y, r, 2.4, alpha=0.75, start=0.1 * k, sweep=0.75, dry=0.5)
    a.stroke([(32, 56), (40, 52)], 3.0, mode='erase', profile='taper', dry=0.0)


@pic('taken')
def p_taken(a):
    # a naginata: the long shaft, the curved blade
    a.stroke([(12, 92), (60, 40)], 4.0, profile='even', dry=0.35)
    a.stroke([(60, 40), (64, 36)], 6.5, layer='acc', profile='even', dry=0.0)
    a.fill([(62, 38), (72, 22), (84, 10), (90, 8), (86, 18), (74, 34), (66, 42)], alpha=1.0, rough=0.2, soft=0.2)
    a.stroke([(66, 37), (80, 18), (88, 10)], 1.0, mode='erase', profile='taper', dry=0.0)
    for y in (70, 78):
        a.stroke([(32 - (y - 70) * 0.9, y), (28 - (y - 70) * 0.9, y + 4)], 2.0, layer='acc', profile='even')


@pic('back')
def p_back(a):
    # a quiver on the back: its box, arrows out of it
    a.fill([(36, 44), (64, 44), (60, 94), (40, 94)], alpha=0.85, rough=0.4)
    a.erase_line((38, 56), (62, 56), 1.5)
    a.erase_line((39, 80), (61, 80), 1.5)
    for k, (x, lean) in enumerate(((42, -8), (50, 0), (58, 8))):
        a.stroke([(x, 46), (x + lean, 12)], 2.0, profile='even', dry=0.1)
        a.stroke([(x + lean, 12), (x + lean - 3, 6)], 4.0, layer='acc', profile='taper')
        a.stroke([(x + lean, 12), (x + lean + 3, 6)], 4.0, layer='acc', profile='taper')
    a.stroke([(24, 30), (76, 70)], 3.0, profile='even', dry=0.4, alpha=0.8)


@pic('belt')
def p_belt(a):
    # an obi knot with a gadget pouch hanging
    a.stroke([(8, 44), (40, 46), (60, 46), (92, 44)], 12, profile='even', dry=0.35)
    a.erase_line((8, 44), (92, 44), 1.0)
    a.fill([(42, 36), (58, 36), (60, 56), (40, 56)], layer='acc', alpha=0.95)
    a.stroke([(46, 56), (38, 80), (34, 92)], 5, profile='brush', dry=0.3)
    a.stroke([(54, 56), (62, 80), (68, 90)], 5, profile='brush', dry=0.3)
    a.wash([(70, 52), (86, 52), (88, 74), (68, 74)], alpha=0.7, blur=1.0, edge=0.8)


@pic('worn')
def p_worn(a):
    # a kimono hung on a stand: worn gear
    a.stroke([(8, 18), (50, 14), (92, 18)], 4, profile='even', dry=0.3)
    a.fill([(14, 20), (86, 20), (84, 44), (68, 44), (70, 92), (30, 92), (32, 44), (16, 44)], alpha=0.85, rough=0.5)
    a.stroke([(40, 20), (50, 44), (60, 20)], 3.0, mode='erase', profile='even', dry=0.0)
    a.fill([(31, 54), (69, 54), (69, 62), (31, 62)], layer='acc', alpha=0.95)
    a.stroke([(50, 44), (50, 92)], 1.4, mode='erase', profile='taper', dry=0.0)


@pic('weapons')
def p_weapons(a):
    katana(a, (12, 86), (88, 14), width=5.5)
    a.stroke([(88, 88), (20, 20)], 3.4, profile='even', dry=0.35)
    a.fill([(20, 20), (12, 6), (10, 4), (14, 14)], alpha=1.0)
    a.fill([(22, 22), (14, 8), (18, 10), (26, 18)], alpha=1.0)
    a.stroke([(26, 26), (20, 20)], 5.5, layer='acc', profile='even', dry=0.0)


@pic('gadgets')
def p_gadgets(a):
    kunai(a, (14, 86), (60, 30), width=5.5)
    a.disc(70, 66, 15, alpha=0.9, layer='ink', soft=0.4)
    a.stroke([(78, 54), (84, 44)], 2.4, profile='even')
    a.disc(86, 41, 3.2, layer='acc')
    a.ring(76, 22, 9, 2.0, alpha=0.7, sweep=0.7)


@pic('satchel')
def p_satchel(a):
    # a drawstring bag (kinchaku): the round bag, the gathered neck, the red cord
    a.wash(None, alpha=0.92, blur=0.8, edge=0.9, ellipse=(50, 64, 30, 26))
    a.fill([(32, 46), (40, 30), (46, 34), (50, 26), (54, 34), (60, 30), (68, 46)], alpha=0.95, rough=0.5)
    a.stroke([(34, 44), (50, 48), (66, 44)], 4.0, layer='acc', profile='even', dry=0.1)
    a.ring(70, 34, 9, 3.0, layer='acc', sweep=0.8, start=0.4, profile='even', dry=0.1)
    a.stroke([(34, 44), (24, 56), (26, 66)], 2.5, layer='acc', profile='tip')
    for k in range(4):
        a.stroke([(36 + k * 9, 52), (34 + k * 10, 78)], 1.3, mode='erase', profile='taper', dry=0.0)


@pic('materials')
def p_materials(a):
    # a bundle of cut bamboo tied with a red cord
    for k, x in enumerate((32, 42, 52, 62)):
        y = 22 + (k % 2) * 6
        a.stroke([(x, 92), (x + 1, y)], 9.0, profile='even', dry=0.35, alpha=0.9)
        a.erase_line((x - 5, 64 - k * 3), (x + 5, 64 - k * 3), 1.2)
        a.erase_line((x - 5, 40 + k * 2), (x + 5, 40 + k * 2), 1.2)
        a.fill([(x - 4, y), (x + 5, y - 6), (x + 5, y + 1)], alpha=0.9)
    a.stroke([(24, 56), (50, 60), (72, 54)], 4.0, layer='acc', profile='even', dry=0.1)
    a.stroke([(30, 76), (40, 78)], 2.0, profile='taper')
    a.wash(None, alpha=0.5, blur=1, ellipse=(80, 84, 9, 7))


@pic('supplies')
def p_supplies(a):
    # supplies: a stack of coins (mon) on a cord
    for k in range(5):
        y = 82 - k * 9
        a.wash(None, alpha=0.9, blur=0.4, edge=0.8, ellipse=(46 + (k % 2) * 2, y, 22, 7))
        a.fill([(43 + (k % 2) * 2, y - 2), (49 + (k % 2) * 2, y - 2), (49 + (k % 2) * 2, y + 2), (43 + (k % 2) * 2, y + 2)],
               mode='erase')
    a.stroke([(46, 90), (46, 30), (52, 20), (64, 16)], 2.4, layer='acc', profile='even', dry=0.1)
    a.ring(76, 40, 12, 3.5, alpha=0.9, dry=0.2, profile='even')
    a.fill([(73, 37), (79, 37), (79, 43), (73, 43)], mode='erase')

# docs/VR-MENU-QUALITY.md: the Equipment page's smith, its gadgets' and materials' own pictures.


@pic('smith')
def p_smith(a):
    # the smith: an anvil on its block, a hammer over it, a spark
    a.fill([(14, 42), (78, 42), (90, 34), (90, 46), (72, 54), (64, 54), (60, 66), (36, 66), (32, 54), (20, 54)],
           alpha=0.95, rough=0.35)
    a.erase_line((22, 47), (70, 47), 1.2)
    a.fill([(30, 68), (66, 68), (72, 92), (24, 92)], alpha=0.8, rough=0.5)
    a.stroke([(60, 30), (34, 6)], 4.0, profile='even', dry=0.3)
    a.fill([(52, 20), (70, 4), (78, 12), (60, 28)], alpha=1.0, rough=0.2)
    for k, (dx, dy) in enumerate(((-10, -8), (-4, -14), (6, -12), (12, -6))):
        a.stroke([(46, 38), (46 + dx, 38 + dy)], 1.8, layer='acc', profile='taper', dry=0.0)
    a.disc(46, 39, 3.0, layer='acc')


@pic('salvage')
def p_salvage(a):
    # salvage: a blade broken in three, the pieces apart, a red cord of the hilt
    katana(a, (12, 90), (40, 62), width=6.0, bend=0.0)
    a.fill([(46, 56), (64, 38), (68, 42), (50, 60)], alpha=0.95, rough=0.2, soft=0.15)
    a.fill([(70, 32), (88, 14), (92, 10), (90, 16), (74, 36)], alpha=0.95, rough=0.2, soft=0.15)
    for (x, y) in ((44, 50), (66, 30), (58, 66)):
        a.stroke([(x, y), (x + 4, y - 4)], 1.6, layer='acc', profile='taper', dry=0.0)
    a.wash(None, alpha=0.35, blur=1.2, ellipse=(50, 86, 36, 6))


@pic('arrows')
def p_arrows(a):
    # three arrows, fanned: shafts, heads, red fletching
    for k, (bx, by, tx, ty) in enumerate(((18, 90, 70, 10), (24, 92, 86, 20), (14, 82, 58, 6))):
        a.stroke([(bx, by), (tx, ty)], 2.4, profile='even', dry=0.15)
        ang = math.degrees(math.atan2(ty - by, tx - bx))
        arrow_head(a, (tx, ty), ang, 8)
        ux, uy = (tx - bx) / math.hypot(tx - bx, ty - by), (ty - by) / math.hypot(tx - bx, ty - by)
        for f in (0.04, 0.12):
            cx, cy = bx + (tx - bx) * f, by + (ty - by) * f
            a.stroke([(cx, cy), (cx - uy * 6 - ux * 4, cy + ux * 6 - uy * 4)], 2.6, layer='acc', profile='taper')
            a.stroke([(cx, cy), (cx + uy * 6 - ux * 4, cy - ux * 6 - uy * 4)], 2.6, layer='acc', profile='taper')


@pic('bomb')
def p_bomb(a):
    # a round bomb: the ball, a band, the fuse lit
    a.disc(44, 62, 28, alpha=0.95, soft=0.5)
    a.stroke([(20, 56), (44, 62), (68, 56)], 3.0, mode='erase', profile='even', dry=0.0)
    a.fill([(36, 30), (52, 30), (54, 38), (34, 38)], alpha=0.95)
    a.stroke([(44, 30), (52, 18), (64, 14)], 2.6, profile='brush', dry=0.2)
    flame(a, 70, 12, 9, layer='acc')
    a.stroke([(30, 50), (36, 44)], 3.5, mode='erase', profile='taper', dry=0.0)


@pic('dart')
def p_dart(a):
    # blowgun darts: two needles with red tufts, a little bottle of poison
    for k, (bx, by, tx, ty) in enumerate(((16, 80, 74, 22), (26, 90, 88, 40))):
        a.stroke([(bx, by), (tx, ty)], 1.6, profile='taper', dry=0.0)
        a.disc(bx, by, 5.0, layer='acc', soft=0.8)
    a.fill([(14, 30), (30, 30), (32, 52), (12, 52)], alpha=0.85, rough=0.4)
    a.fill([(18, 20), (26, 20), (26, 30), (18, 30)], alpha=0.9)
    a.disc(22, 42, 3.5, layer='acc')


@pic('ore')
def p_ore(a):
    # ore: a heap of rough stones, a glint of metal in them
    for k, (cx, cy, r) in enumerate(((34, 70, 20), (62, 74, 18), (48, 48, 16), (76, 54, 11))):
        pts = [(cx + r * math.cos(t) * (0.8 + 0.3 * ((k + i) % 3) / 2), cy + r * 0.8 * math.sin(t))
               for i, t in enumerate(np.linspace(0, 2 * math.pi, 7)[:-1])]
        a.fill(pts, alpha=0.9 - 0.08 * k, rough=1.2)
        a.stroke([(cx - r * 0.4, cy - r * 0.2), (cx + r * 0.2, cy - r * 0.5)], 1.6, mode='erase', profile='taper', dry=0.0)
    a.disc(52, 46, 3.0, layer='acc')
    a.disc(38, 68, 2.4, layer='acc')


@pic('steel')
def p_steel(a):
    # steel: two bars stacked, the smith's mark stamped in red
    for k, y in enumerate((60, 40)):
        x = 18 + k * 10
        a.fill([(x, y), (x + 56, y), (x + 64, y + 16), (x + 8, y + 16)], alpha=0.92 - 0.1 * k, rough=0.3)
        a.erase_line((x + 4, y + 4), (x + 58, y + 4), 1.0)
    a.disc(58, 72, 5.0, layer='acc', soft=0.3)
    a.stroke([(20, 86), (84, 84)], 2.0, profile='taper', alpha=0.5)


@pic('cloth')
def p_cloth(a):
    # cloth: a folded bolt with its loose end, a red band round it
    a.fill([(16, 36), (72, 36), (78, 50), (78, 78), (22, 78), (16, 64)], alpha=0.9, rough=0.4)
    for y in (46, 56, 66):
        a.erase_line((20, y), (74, y), 1.0)
    a.stroke([(78, 50), (88, 62), (84, 84), (90, 94)], 6.0, profile='brush', dry=0.3, alpha=0.8)
    a.fill([(42, 34), (52, 34), (52, 80), (42, 80)], layer='acc', alpha=0.9)


@pic('wood')
def p_wood(a):
    # wood: three logs stacked, their rings showing
    for k, (cx, cy) in enumerate(((30, 74), (62, 74), (46, 48))):
        a.disc(cx, cy, 14, alpha=0.9, soft=0.4)
        a.stroke(arc_pts(cx, cy, 8, 8, 0, 300, 10), 1.4, mode='erase', profile='even', dry=0.0)
        a.disc(cx, cy, 2.2, layer='acc', soft=0.2)
    a.stroke([(16, 92), (84, 92)], 2.4, profile='taper', alpha=0.6)


@pic('flowers')
def p_flowers(a):
    # flowers (the dyes' money): a sprig of three blossoms, red at their hearts
    a.stroke([(50, 94), (48, 60), (34, 36)], 2.4, profile='taper', dry=0.2)
    a.stroke([(48, 66), (66, 40)], 2.0, profile='taper', dry=0.2)
    a.stroke([(49, 78), (30, 70)], 1.8, profile='taper', dry=0.2)
    for cx, cy, r in ((34, 30, 12), (68, 34, 11), (26, 68, 8)):
        for i in range(5):
            t = math.radians(90 + i * 72)
            a.disc(cx + r * 0.55 * math.cos(t), cy - r * 0.55 * math.sin(t), r * 0.45, alpha=0.85, soft=0.5)
        a.disc(cx, cy, r * 0.25, layer='acc', soft=0.2)

# docs/DIALOGUE.md: the trader's goods and the village's store, each told from the others.


@pic('bamboo')
def p_bamboo(a):
    # bamboo: three cut poles leaning together, their joints, a cord, two leaves
    for k, (x0, x1) in enumerate(((26, 40), (46, 52), (70, 62))):
        a.stroke([(x0, 94), ((x0 + x1) / 2, 52), (x1, 10)], 11, profile='even', dry=0.12, alpha=0.95 - 0.06 * k)
        for j in range(1, 5):
            f = j / 5.0
            x, y = x0 + (x1 - x0) * f, 94 - 84 * f
            a.erase_line((x - 7, y), (x + 7, y), 1.8)
    a.stroke([(24, 62), (48, 66), (74, 62)], 5, layer='acc', profile='even', dry=0.1)
    a.stroke([(62, 26), (76, 24), (92, 32)], 6, profile='taper', dry=0.2)
    a.stroke([(62, 28), (74, 34), (84, 48)], 5, profile='taper', dry=0.2)


@pic('linen')
def p_linen(a):
    # linen: two rolls lying on each other, their ends showing the turns
    for k, (x, y, tail) in enumerate(((16, 74, False), (26, 46, True))):
        a.fill([(x + 12, y - 14), (x + 60, y - 14), (x + 60, y + 14), (x + 12, y + 14)], alpha=0.85, rough=0.4, grain=0.25)
        a.erase_line((x + 14, y - 7), (x + 58, y - 7), 0.9)
        a.wash(None, alpha=0.95, blur=0.3, edge=0.5, ellipse=(x + 12, y, 10, 14))
        a.ring(x + 12, y, 5.5, 1.6, layer='acc', alpha=1.0, sweep=1.1, dry=0.0, profile='even')
        if tail:
            a.stroke([(x + 60, y + 11), (x + 68, y + 20), (x + 66, y + 34)], 5.0, profile='brush', dry=0.3, alpha=0.8)


@pic('leather')
def p_leather(a):
    # leather: a hide stretched on its frame, the lacing in red
    for (p, q) in (((12, 10), (12, 92)), ((88, 10), (88, 92)), ((6, 16), (94, 16)), ((6, 86), (94, 86))):
        a.line(p, q, 4.5, profile='even', dry=0.25)
    hide = [(30, 26), (42, 30), (50, 24), (58, 30), (70, 26), (68, 42), (74, 54), (68, 64), (72, 78), (58, 72), (50, 78),
            (42, 72), (28, 78), (32, 64), (26, 54), (32, 42)]
    a.fill(hide, alpha=0.85, rough=0.8, grain=0.35)
    for (p, q) in (((30, 26), (14, 18)), ((70, 26), (86, 18)), ((28, 78), (14, 84)), ((72, 78), (86, 84)),
                   ((26, 54), (13, 52)), ((74, 54), (87, 52)), ((50, 24), (50, 17)), ((50, 78), (50, 85))):
        a.line(p, q, 1.8, layer='acc', profile='even', dry=0.0)


@pic('silk')
def p_silk(a):
    # silk: a hank of thread over a peg, tied in red, its long end loose; a cocoon beside it
    a.stroke([(14, 12), (74, 12)], 5, profile='even', dry=0.2)
    for k in range(9):
        w = (k - 4) * 4.4
        a.stroke([(44 + w, 12), (44 + w * 1.05, 26), (44 + w * 0.42, 40), (44 + w * 0.95, 58), (44 + w * 1.1, 78),
                  (44 + w * 0.9, 92)], 2.9, profile='even', dry=0.15, alpha=0.95 - 0.12 * (k % 2))
    a.stroke([(33, 39), (44, 42), (55, 39)], 6.5, layer='acc', profile='even', dry=0.0)
    a.wash(None, alpha=0.95, blur=0.4, edge=0.5, ellipse=(82, 80, 13, 9))
    a.stroke(arc_pts(82, 80, 8, 4.5, 190, 330, 6), 1.2, mode='erase', profile='taper', dry=0.0)


@pic('silver')
def p_silver(a):
    # silver: rough cast pieces and the beam of the scale that weighs them
    a.stroke([(50, 8), (50, 26)], 2.4, layer='acc', profile='even', dry=0.0)
    a.stroke([(14, 32), (50, 25), (88, 20)], 4.0, profile='taper', dry=0.1)
    for x, y, r in ((18, 32, 15), (84, 21, 12)):
        a.stroke([(x, y), (x - r * 0.8, y + 26)], 1.2, profile='even', dry=0.0)
        a.stroke([(x, y), (x + r * 0.8, y + 26)], 1.2, profile='even', dry=0.0)
        a.stroke([(x - r, y + 26), (x, y + 32), (x + r, y + 26)], 4.0, profile='even', dry=0.0)
    a.wash(None, alpha=1.0, blur=0.3, edge=0.4, ellipse=(18, 53, 8, 4.5))
    for k, (cx, cy) in enumerate(((36, 84), (62, 86), (50, 72))):
        a.wash(None, alpha=0.95, blur=0.4, edge=0.6, ellipse=(cx, cy, 15, 8))
        a.stroke([(cx - 7, cy - 2), (cx + 5, cy - 3)], 1.6, mode='erase', profile='taper', dry=0.0)


@pic('gold')
def p_gold(a):
    # gold: a pan with its grains in red
    a.wash(None, alpha=0.95, blur=0.5, edge=0.8, ellipse=(50, 58, 40, 24))
    a.fill(arc_pts(50, 55, 32, 16, 0, 360, 24), mode='erase', alpha=0.85)
    a.dots([(40, 56), (48, 61), (55, 54), (62, 60), (50, 50), (44, 64), (58, 65)], 3.4, layer='acc')
    a.stroke([(20, 84), (50, 92), (80, 84)], 3.0, profile='taper', dry=0.3, alpha=0.7)


# ================================================================================================
# The menu's own buttons and actions
# ================================================================================================


@pic('resume')
def p_resume(a):
    # back to the fight: a blade drawn from its scabbard, the red sun behind
    a.disc(60, 40, 24, layer='acc', alpha=0.9, soft=0.8)
    katana(a, (16, 84), (86, 18), width=6.0)
    a.stroke([(8, 92), (30, 74)], 7.0, profile='even', dry=0.4, alpha=0.8)


@pic('map')
def p_map(a):
    # a rolled map: the sheet, the rollers, a coast and a red mark
    a.fill([(16, 20), (84, 16), (86, 82), (14, 86)], alpha=0.85, rough=0.6)
    a.stroke([(12, 18), (14, 90)], 7.0, profile='even', dry=0.2)
    a.stroke([(88, 14), (88, 84)], 7.0, profile='even', dry=0.2)
    a.stroke([(24, 30), (36, 38), (32, 52), (44, 62), (40, 76)], 2.4, mode='erase', profile='taper', dry=0.0)
    a.stroke([(56, 28), (66, 36), (62, 46)], 2.0, mode='erase', profile='taper', dry=0.0)
    a.stroke([(50, 66), (60, 70), (72, 64)], 1.6, mode='erase', profile='taper', dry=0.0)
    a.disc(64, 52, 5.0, layer='acc')


@pic('quit')
def p_quit(a):
    # leaving: a torii in mist
    a.stroke([(10, 22), (30, 26), (70, 26), (92, 20)], 7.0, profile='even', dry=0.2, layer='acc')
    a.stroke([(18, 36), (82, 36)], 4.0, profile='even', dry=0.2, layer='acc')
    a.stroke([(30, 24), (27, 92)], 6.0, profile='even', dry=0.3, layer='acc')
    a.stroke([(70, 24), (73, 92)], 6.0, profile='even', dry=0.3, layer='acc')
    a.wash([(0, 76), (40, 70), (100, 74), (100, 100), (0, 100)], alpha=0.4, blur=3.0, edge=0.1, fade=(80, 100))


@pic('next')
def p_next(a):
    a.stroke([(14, 52), (50, 50), (82, 50)], 8.0, profile='brush', dry=0.45)
    arrow_head(a, (88, 50), 0, 18)


@pic('previous')
def p_previous(a):
    # back: a brush stroke curling back, its head pointing left
    a.stroke([(84, 72), (80, 40), (58, 28), (30, 32)], 8.0, profile='brush', dry=0.45)
    arrow_head(a, (16, 34), 180, 17)


@pic('more')
def p_more(a):
    for k, x in enumerate((24, 50, 76)):
        a.disc(x, 52, 8.5 - k, layer='ink' if k else 'acc', soft=0.5)


@pic('done')
def p_done(a):
    a.stroke([(18, 52), (40, 76)], 10, profile='brush', dry=0.2)
    a.stroke([(40, 76), (62, 46), (86, 18)], 9, profile='tip', dry=0.45)
    a.disc(82, 76, 6, layer='acc')


@pic('reset')
def p_reset(a):
    a.ring(50, 52, 30, 8.0, start=0.12, sweep=0.82, dry=0.5)
    arrow_head(a, (78, 34), -70, 16, layer='acc')


@pic('respec')
def p_respec(a):
    # the Tama coming back: a jewel, two arrows round it
    a.ring(50, 50, 32, 6.0, start=0.05, sweep=0.38, dry=0.4)
    a.ring(50, 50, 32, 6.0, start=0.55, sweep=0.38, dry=0.4)
    arrow_head(a, (24, 72), 135, 13)
    arrow_head(a, (76, 28), -45, 13)
    tama_shape(a, 50, 50, 15)


def tama_shape(a, cx, cy, r, layer='acc'):
    """A magatama: a round head, a tail curling down round it, a hole in the head."""
    a.disc(cx - r * 0.15, cy - r * 0.35, r * 0.72, layer=layer, alpha=1.0, soft=0.25)
    a.stroke([(cx + r * 0.25, cy - r * 0.55), (cx + r * 0.6, cy + r * 0.1), (cx + r * 0.25, cy + r * 0.8),
              (cx - r * 0.55, cy + r * 1.15)], r * 1.25, layer=layer, profile='tip', dry=0.0)
    a.disc(cx - r * 0.2, cy - r * 0.45, r * 0.2, layer=layer, alpha=1.0, soft=0.1, mode='erase')


@pic('tama')
def p_tama(a):
    tama_shape(a, 50, 46, 26)
    a.ring(50, 50, 40, 2.5, alpha=0.6, sweep=0.85, start=0.3)


@pic('ki')
def p_ki(a):
    # Ki: a breath, an ensō with a flame of red in it
    a.ring(50, 50, 34, 9.0, start=0.3, sweep=0.92, dry=0.55)
    flame(a, 50, 54, 26, layer='acc', tongues=2)


@pic('perk')
def p_perk(a):
    # a perk: a spark, four strokes and a red heart
    for ang in (0, 90, 45, 135):
        ca, sa = math.cos(math.radians(ang)), math.sin(math.radians(ang))
        L = 38 if ang % 90 == 0 else 22
        a.stroke([(50 - ca * L, 50 - sa * L), (50, 50), (50 + ca * L, 50 + sa * L)], 6 if ang % 90 == 0 else 3,
                 profile='taper', dry=0.2)
    a.disc(50, 50, 7, layer='acc')


@pic('sort')
def p_sort(a):
    for k, L in enumerate((70, 50, 30)):
        a.stroke([(14, 26 + k * 22), (14 + L, 26 + k * 22)], 9, profile='brush', dry=0.45)
    a.stroke([(84, 20), (84, 80)], 4, profile='even', dry=0.2, layer='acc')
    arrow_head(a, (84, 86), 90, 12, layer='acc')


@pic('drop')
def p_drop(a):
    # dropped: a piece falling to the ground
    a.stroke([(50, 10), (50, 56)], 6, profile='even', dry=0.4)
    arrow_head(a, (50, 66), 90, 18)
    a.stroke([(12, 84), (50, 80), (88, 84)], 6, profile='taper', dry=0.5, alpha=0.8)
    a.disc(50, 78, 5, layer='acc')


@pic('equip')
def p_equip(a):
    # on: a piece going down into its place (a red frame)
    a.stroke([(20, 56), (20, 88), (80, 88), (80, 56)], 5, layer='acc', profile='even', dry=0.2)
    a.stroke([(50, 8), (50, 54)], 7, profile='even', dry=0.35)
    arrow_head(a, (50, 70), 90, 18)


@pic('unequip')
def p_unequip(a):
    a.stroke([(20, 56), (20, 88), (80, 88), (80, 56)], 5, layer='acc', profile='even', dry=0.2)
    a.stroke([(50, 74), (50, 26)], 7, profile='even', dry=0.35)
    arrow_head(a, (50, 12), -90, 18)


@pic('learn')
def p_learn(a):
    # learn: an open scroll, its lines, a red seal
    a.fill([(18, 26), (82, 26), (82, 78), (18, 78)], alpha=0.85, rough=0.5)
    a.stroke([(14, 22), (14, 82)], 7, profile='even', dry=0.2)
    a.stroke([(86, 22), (86, 82)], 7, profile='even', dry=0.2)
    for x in (70, 60, 50, 40):
        a.stroke([(x, 34), (x + 1, 52), (x, 68)], 2.6, mode='erase', profile='brush', dry=0.0)
    a.disc(30, 66, 5, layer='acc')


@pic('loadout')
def p_loadout(a):
    # six slots, the first ones filled
    for i in range(6):
        x = 18 + (i % 3) * 24
        y = 26 + (i // 3) * 30
        if i < 4:
            a.fill([(x, y), (x + 18, y), (x + 18, y + 22), (x, y + 22)], alpha=0.9, rough=0.4)
        else:
            a.stroke([(x, y), (x + 18, y), (x + 18, y + 22), (x, y + 22), (x, y)], 2.6, profile='even', dry=0.3, alpha=0.8)
    a.disc(27, 37, 4.5, layer='acc')


# ================================================================================================
# The Samurai page
# ================================================================================================


@pic('samurai')
def p_samurai(a):
    a.disc(64, 34, 20, layer='acc', alpha=0.9, soft=1.0)
    figure(a, 46, 98, 92)


@pic('head')
def p_head(a):
    # a samurai's head from the front: the face, the topknot, the ears, the neck
    a.fill(arc_pts(50, 54, 22, 27, 0, 360, 24), alpha=0.92, rough=0.3)
    a.fill([(48, 28), (46, 14), (56, 10), (58, 16), (53, 28)], alpha=0.95)
    a.stroke([(46, 14), (40, 8), (30, 8)], 5, profile='brush', dry=0.2)
    a.stroke([(51, 26), (51, 22)], 6, layer='acc', profile='even', dry=0.0)
    a.wash(None, alpha=0.9, blur=0.3, ellipse=(27, 56, 3.5, 6))
    a.wash(None, alpha=0.9, blur=0.3, ellipse=(73, 56, 3.5, 6))
    a.stroke([(38, 50), (46, 50)], 2.0, mode='erase', profile='taper', dry=0.0)
    a.stroke([(54, 50), (62, 50)], 2.0, mode='erase', profile='taper', dry=0.0)
    a.stroke([(50, 54), (48, 64), (52, 64)], 1.4, mode='erase', profile='even', dry=0.0)
    a.stroke([(44, 70), (56, 70)], 1.6, mode='erase', profile='taper', dry=0.0)
    a.wash([(40, 80), (60, 80), (66, 100), (34, 100)], alpha=0.7, blur=1.0)


@pic('hair')
def p_hair(a):
    # a topknot: the shaved crown, the tied knot, loose strands
    a.fill(arc_pts(50, 60, 28, 26, 180, 360, 16), alpha=0.9, rough=0.4)
    a.stroke([(50, 36), (54, 22), (70, 14), (84, 16)], 8, profile='brush', dry=0.35)
    a.stroke([(52, 34), (50, 30)], 6, layer='acc', profile='even', dry=0.0)
    for k in range(5):
        a.stroke([(24 + k * 2, 62), (16 + k * 3, 80), (20 + k * 4, 94)], 2.0, profile='taper', dry=0.3, alpha=0.8)
    for k in range(5):
        a.stroke([(76 - k * 2, 62), (84 - k * 3, 80), (80 - k * 4, 94)], 2.0, profile='taper', dry=0.3, alpha=0.8)


@pic('beard')
def p_beard(a):
    a.wash(None, alpha=0.4, blur=1.0, ellipse=(50, 40, 22, 26))
    for k in range(9):
        x = 30 + k * 5
        a.stroke([(x, 50), (x - 2 + (k - 4) * 0.5, 70), (x + (k - 4) * 1.2, 92)], 3.0, profile='brush', dry=0.5)
    a.stroke([(34, 48), (50, 52), (66, 48)], 4, profile='taper', dry=0.2)
    a.stroke([(44, 58), (56, 58)], 2.5, layer='acc', profile='even', dry=0.0)


@pic('band')
def p_band(a):
    # a headband (hachimaki): the band round a brow, its tails
    a.fill(arc_pts(46, 58, 24, 30, 0, 360, 24), alpha=0.7, rough=0.3)
    a.stroke([(16, 44), (46, 38), (76, 44)], 9, layer='acc', profile='even', dry=0.35)
    a.stroke([(76, 44), (88, 58), (94, 74)], 5, layer='acc', profile='tip', dry=0.35)
    a.stroke([(76, 44), (92, 48), (98, 60)], 5, layer='acc', profile='tip', dry=0.35)
    a.disc(46, 40, 3.5, layer='ink')


@pic('sounds')
def p_sounds(a):
    # a voice: a wind bell, its tongue and paper strip, sound rings round it
    a.fill(arc_pts(40, 46, 18, 20, 180, 360, 14) + [(58, 52), (22, 52)], alpha=0.95, rough=0.3)
    a.stroke([(40, 52), (40, 66)], 1.6, profile='even', dry=0.0)
    a.fill([(36, 66), (44, 66), (45, 92), (35, 92)], layer='acc', alpha=0.95)
    a.stroke([(40, 26), (40, 14)], 2.0, profile='even', dry=0.0)
    for k, r in enumerate((14, 24, 34)):
        a.stroke(arc_pts(56, 42, r, r * 1.05, -50, 50, 10), 3.6 - k * 0.6, profile='taper', dry=0.3,
                 alpha=0.95 - 0.15 * k)


# ================================================================================================
# War, Training, Settings
# ================================================================================================


def nobori(a, x, base, h, mon=True, alpha=0.9, wave=0.0):
    """A tall banner: its pole, the cloth hung from the crossbar, a red crest."""
    a.stroke([(x, base), (x, base - h)], max(1.6, h * 0.035), profile='even', dry=0.2, alpha=alpha)
    a.stroke([(x, base - h * 0.96), (x + h * 0.3, base - h * 0.96)], max(1.2, h * 0.025), profile='even', dry=0.0,
             alpha=alpha)
    w = h * 0.28
    a.fill([(x + 1, base - h * 0.95), (x + w, base - h * 0.95), (x + w + wave, base - h * 0.32),
            (x + 1 + wave * 0.5, base - h * 0.34)], alpha=alpha * 0.85, rough=0.3, grain=0.2)
    if mon:
        a.disc(x + w * 0.55 + wave * 0.2, base - h * 0.72, w * 0.26, layer='acc', alpha=alpha)


@pic('war')
def p_war(a):
    nobori(a, 30, 96, 88, wave=2)
    nobori(a, 58, 96, 70, wave=3, alpha=0.75)
    a.wash([(0, 86), (100, 80), (100, 100), (0, 100)], alpha=0.6, blur=1.0)


@pic('tales')
def p_tales(a):
    # a tale: a scroll tied with a red cord, a brush beside it
    a.stroke([(14, 70), (70, 26)], 20, profile='even', dry=0.15, alpha=0.9)
    a.ring(14, 70, 9, 3.0, alpha=1.0, profile='even', dry=0.0)
    a.stroke([(36, 62), (48, 46)], 3.5, layer='acc', profile='even', dry=0.0)
    a.stroke([(46, 50), (54, 66)], 2.5, layer='acc', profile='taper')
    a.stroke([(60, 88), (90, 58)], 3.0, profile='even', dry=0.2)
    a.stroke([(56, 92), (62, 86)], 5.0, profile='tip', dry=0.0)


@pic('loadouts')
def p_loadouts(a):
    # a set of armour on its stand: helmet, body, the stand's cross
    a.stroke([(50, 30), (50, 96)], 3, profile='even', dry=0.2)
    a.stroke([(30, 96), (70, 96)], 4, profile='even', dry=0.2)
    a.fill(arc_pts(50, 26, 14, 14, 180, 360, 12), alpha=0.95)
    a.stroke([(36, 28), (64, 28)], 5, profile='even', dry=0.2)
    a.stroke([(46, 14), (40, 4)], 3, layer='acc', profile='tip')
    a.stroke([(54, 14), (60, 4)], 3, layer='acc', profile='tip')
    a.fill([(36, 36), (64, 36), (68, 48), (64, 68), (36, 68), (32, 48)], alpha=0.85)
    for y in (46, 54, 62):
        a.erase_line((34, y), (66, y), 1.2)
    a.fill([(20, 36), (34, 36), (32, 56), (18, 54)], alpha=0.8)
    a.fill([(80, 36), (66, 36), (68, 56), (82, 54)], alpha=0.8)


@pic('mark')
def p_mark(a):
    # mark a place: a small red flag on a stake, a ring on the ground
    a.stroke([(40, 90), (40, 16)], 4, profile='even', dry=0.2)
    a.fill([(41, 16), (78, 24), (41, 40)], layer='acc', alpha=0.95)
    a.stroke(arc_pts(40, 88, 26, 7, 0, 360, 20), 3, profile='even', dry=0.3, alpha=0.8)


@pic('fortify')
def p_fortify(a):
    # a palisade: sharpened stakes, a cross rail
    for x in range(14, 90, 12):
        a.stroke([(x, 92), (x, 30)], 8, profile='even', dry=0.35)
        a.fill([(x - 4, 31), (x, 20), (x + 4, 31)], alpha=1.0)
    a.stroke([(8, 60), (92, 56)], 4, layer='acc', profile='even', dry=0.2)


@pic('win')
def p_win(a):
    # won: a banner planted, a red sun
    a.disc(64, 34, 22, layer='acc', soft=0.8)
    nobori(a, 30, 96, 90, mon=False)
    a.stroke([(10, 96), (90, 92)], 5, profile='taper', dry=0.5)


@pic('class_samurai')
def p_class_samurai(a):
    katana(a, (20, 86), (84, 20), width=5.5, sheathed=True)
    a.fill(arc_pts(50, 44, 22, 20, 180, 360, 14), alpha=0.9)
    a.stroke([(30, 46), (50, 50), (70, 46)], 7, profile='even', dry=0.3)


@pic('class_hunter')
def p_class_hunter(a):
    p_bow(a)


def dummy_shape(a, x, base, h, alpha=0.9, tilt=0.0):
    """A straw training dummy on its post: the post, the arms' bar, the straw body tied, the head."""
    s = h / 100.0
    a.stroke([(x, base), (x + tilt * s, base - 60 * s)], 5 * s, profile='even', dry=0.3, alpha=alpha)
    a.stroke([(x - 30 * s + tilt * s, base - 62 * s), (x + 30 * s + tilt * s, base - 64 * s)], 5 * s, profile='even',
             dry=0.3, alpha=alpha)
    a.fill([(x - 14 * s + tilt * s, base - 74 * s), (x + 14 * s + tilt * s, base - 74 * s),
            (x + 17 * s + tilt * s, base - 40 * s), (x + 10 * s, base - 26 * s), (x - 10 * s, base - 26 * s),
            (x - 17 * s + tilt * s, base - 40 * s)], alpha=alpha * 0.9, rough=0.6 * s, grain=0.3)
    for y in (66, 50, 34):
        a.stroke([(x - 16 * s + tilt * s, base - y * s), (x + 16 * s + tilt * s, base - y * s + 1 * s)], 2.2 * s,
                 layer='acc', profile='even', dry=0.2, alpha=alpha)
    a.disc(x + tilt * s, base - 84 * s, 9 * s, layer='ink', alpha=alpha, soft=0.3 * s)
    for k in range(5):  # straw ends
        a.stroke([(x - 8 * s + k * 4 * s, base - 28 * s), (x - 10 * s + k * 5 * s, base - 18 * s)], 1.4 * s,
                 profile='taper', dry=0.3, alpha=alpha)


@pic('dummy')
def p_dummy(a):
    dummy_shape(a, 50, 98, 96)


@pic('start')
def p_start(a):
    # a taiko drum on its stand, struck
    a.wash(None, alpha=0.9, blur=0.6, edge=0.8, ellipse=(50, 52, 30, 28))
    a.ring(50, 52, 22, 3.0, layer='acc', dry=0.2, profile='even')
    a.disc(50, 52, 6, layer='acc')
    a.stroke([(28, 80), (20, 96)], 4, profile='even', dry=0.3)
    a.stroke([(72, 80), (80, 96)], 4, profile='even', dry=0.3)
    a.stroke([(84, 8), (66, 30)], 4, profile='brush', dry=0.2)
    a.disc(64, 32, 4, layer='ink')


@pic('leave')
def p_leave(a):
    # leave: footsteps going out through a gate
    a.stroke([(20, 20), (80, 20)], 6, profile='even', dry=0.2)
    a.stroke([(26, 20), (26, 90)], 5, profile='even', dry=0.3)
    a.stroke([(74, 20), (74, 90)], 5, profile='even', dry=0.3)
    for k, (x, y) in enumerate(((46, 84), (54, 70), (46, 56), (54, 42))):
        a.wash(None, alpha=0.8 - 0.12 * k, blur=0.3, ellipse=(x, y, 3.5, 6))
    arrow_head(a, (50, 30), -90, 10, layer='acc')


@pic('spar')
def p_spar(a):
    # sparring: two wooden swords crossed
    a.stroke([(14, 86), (86, 18)], 6, profile='taper', dry=0.35)
    a.stroke([(86, 86), (14, 18)], 6, profile='taper', dry=0.35)
    a.stroke([(14, 86), (26, 74)], 8, layer='acc', profile='even', dry=0.1)
    a.stroke([(86, 86), (74, 74)], 8, layer='acc', profile='even', dry=0.1)


@pic('settings')
def p_settings(a):
    # settings: a brush resting on an inkstone
    a.fill([(14, 62), (86, 58), (90, 88), (12, 90)], alpha=0.85, rough=0.6)
    a.wash(None, alpha=0.9, blur=0.5, ellipse=(36, 74, 14, 7), mode='erase')
    a.stroke([(26, 46), (90, 14)], 5, profile='even', dry=0.2)
    a.fill([(26, 46), (14, 54), (8, 58), (16, 48), (24, 42)], alpha=1.0)
    a.stroke([(76, 21), (84, 17)], 6, layer='acc', profile='even', dry=0.0)


@pic('controls')
def p_controls(a):
    # the controls: an open hand, a ray from its finger
    a.fill([(30, 92), (28, 60), (22, 44), (26, 40), (34, 50), (34, 26), (40, 24), (42, 46), (44, 20), (50, 20),
            (51, 46), (54, 24), (60, 26), (59, 50), (64, 34), (70, 36), (66, 64), (60, 92)], alpha=0.9, rough=0.5)
    a.stroke([(46, 20), (66, 4)], 3, layer='acc', profile='swell', dry=0.0)
    a.disc(70, 2, 3, layer='acc')


@pic('debug')
def p_debug(a):
    # debug: a beetle (a bug), red on its back
    a.wash(None, alpha=0.95, blur=0.5, edge=0.8, ellipse=(50, 56, 20, 26))
    a.disc(50, 26, 8, layer='ink', soft=0.4)
    a.stroke([(50, 34), (50, 80)], 1.6, mode='erase', profile='even', dry=0.0)
    a.disc(42, 52, 4, layer='acc')
    a.disc(58, 64, 4, layer='acc')
    for k, y in enumerate((44, 56, 68)):
        a.stroke([(32, y), (18, y - 6 + k * 4), (10, y - 2 + k * 6)], 2.2, profile='taper', dry=0.2)
        a.stroke([(68, y), (82, y - 6 + k * 4), (90, y - 2 + k * 6)], 2.2, profile='taper', dry=0.2)
    a.stroke([(46, 20), (38, 8)], 1.8, profile='taper')
    a.stroke([(54, 20), (62, 8)], 1.8, profile='taper')


@pic('tips')
def p_tips(a):
    # tips: a card with a hand drawn on it
    a.fill([(22, 14), (78, 14), (78, 88), (22, 88)], alpha=0.85, rough=0.4)
    a.fill([(36, 70), (36, 50), (40, 44), (44, 54), (44, 34), (49, 32), (52, 52), (56, 38), (60, 40), (60, 70)],
           mode='erase', rough=0.2)
    a.disc(64, 26, 5, layer='acc')
# ================================================================================================
# Jutsu: the schools, the arts (JutsuArts.h, SkillTree.h kNodes), the skills
# ================================================================================================


@pic('seal')
def p_seal(a):
    a.ring(50, 52, 42, 4.0, layer='acc', start=0.62, sweep=0.9, dry=0.5)
    hand_seal(a, 50, 52, 78)


@pic('school_combat')
def p_school_combat(a):
    a.disc(66, 34, 22, layer='acc', soft=0.8)
    katana(a, (14, 88), (90, 12), width=6.0)


@pic('school_elements')
def p_school_elements(a):
    flame(a, 36, 62, 44)
    bolt(a, [(76, 8), (62, 40), (76, 44), (60, 90)], 6, layer='acc')


def bolt(a, pts, width, layer='ink', alpha=1.0):
    """A lightning bolt: hard bends, a needle end."""
    a.stroke(pts, width, layer=layer, alpha=alpha, profile='tip', dry=0.1,
             widths=[1.0] + [0.85] * (len(pts) - 2) + [0.1])


@pic('school_stealth')
def p_school_stealth(a):
    # a crescent moon behind a hooded face, its eyes' slit
    a.disc(64, 34, 24, layer='acc', soft=0.4)
    a.disc(74, 26, 21, layer='acc', soft=0.4, mode='erase')
    a.fill(arc_pts(44, 58, 26, 30, 180, 360, 16) + [(70, 94), (18, 94)], alpha=0.92, rough=0.5)
    a.fill([(26, 54), (62, 54), (58, 63), (30, 63)], mode='erase')
    a.stroke([(32, 58), (40, 58)], 3, layer='acc', profile='even')
    a.stroke([(48, 58), (56, 58)], 3, layer='acc', profile='even')


# --- The arts

@pic('urami')
def p_urami(a):
    # the grudge: a cut's slash, three red marks round it, a burst
    a.stroke([(14, 86), (44, 52), (88, 14)], 11, profile='brush', dry=0.55)
    for (x, y, r) in ((30, 30, 7), (70, 64, 7), (52, 86, 6)):
        a.disc(x, y, r, layer='acc')
        a.stroke([(x + r * 0.7, y - r * 0.2), (x + r * 1.2, y + r * 0.9), (x + r * 0.2, y + r * 1.6)], r * 0.9,
                 layer='acc', profile='tip', dry=0.1)


@pic('onibi')
def p_onibi(a):
    # ghost fire in an open hand
    flame(a, 50, 42, 56, tongues=3, lean=0.3)
    a.disc(50, 52, 8, layer='acc', soft=0.8)
    a.stroke([(12, 78), (30, 84), (50, 86), (70, 84), (88, 76)], 7, profile='taper', dry=0.45, alpha=0.85)


@pic('ikazuchi')
def p_ikazuchi(a):
    # a cloud, a bolt down to a red strike
    a.wash(None, alpha=0.8, blur=1.2, edge=0.7, ellipse=(40, 18, 28, 11))
    a.wash(None, alpha=0.8, blur=1.2, edge=0.7, ellipse=(64, 14, 22, 9))
    bolt(a, [(52, 22), (40, 46), (56, 50), (42, 84)], 8)
    a.disc(42, 88, 7, layer='acc', soft=0.8)
    for ang in (200, 250, 290, 340):
        ca, sa = math.cos(math.radians(ang)), math.sin(math.radians(ang))
        a.stroke([(42 + ca * 10, 88 + sa * 10), (42 + ca * 20, 88 + sa * 20)], 2.6, layer='acc', profile='taper')


@pic('gofu')
def p_gofu(a):
    talisman(a, 30, 52, 17, 60, angle=-14, seed=1)
    talisman(a, 50, 48, 17, 62, angle=0, seed=2)
    talisman(a, 70, 52, 17, 60, angle=14, seed=3)


@pic('hitodama')
def p_hitodama(a):
    soul(a, 42, 70, 36, lean=0.6)
    a.ring(42, 70, 30, 2.4, layer='acc', start=0.1, sweep=0.6, dry=0.5)


@pic('tsukumo')
def p_tsukumo(a):
    # spirit kunai circling a red core
    a.disc(50, 50, 7, layer='acc')
    a.ring(50, 50, 26, 2.0, alpha=0.5, dry=0.6, sweep=0.95)
    for k in range(5):
        ang = math.radians(-90 + k * 72)
        cx, cy = 50 + 30 * math.cos(ang), 50 + 30 * math.sin(ang)
        tx, ty = -math.sin(ang), math.cos(ang)
        kunai(a, (cx - tx * 13, cy - ty * 13), (cx + tx * 13, cy + ty * 13), width=3.6, ring=False)


@pic('ghost_host')
def p_ghost_host(a):
    # Bunshin: the onryo and its shadow double beside it
    figure(a, 62, 98, 86, alpha=0.45, sword=False)
    figure(a, 40, 98, 90)
    a.stroke([(56, 50), (66, 48)], 2.0, layer='acc', profile='taper')
    a.disc(40, 14, 2.0, layer='acc')


@pic('genjutsu')
def p_genjutsu(a):
    # an eye in a spiral
    pts = []
    for i in range(60):
        t = i / 59.0
        ang = 2 * math.pi * 1.7 * t
        r = 10 + 34 * t
        pts.append((50 + r * math.cos(ang), 50 + r * math.sin(ang)))
    a.stroke(pts, 4.5, profile='swell', dry=0.5, alpha=0.9)
    a.fill(arc_pts(50, 50, 22, 12, 0, 360, 24), alpha=0.0)
    a.stroke(arc_pts(50, 60, 24, 18, 200, 340, 12), 3.0, profile='taper', dry=0.0)
    a.stroke(arc_pts(50, 40, 24, 18, 20, 160, 12), 3.0, profile='taper', dry=0.0)
    a.disc(50, 50, 7.5, layer='acc')


@pic('sumigakure')
def p_sumigakure(a):
    # dissolving into ink: a cloud of ink, a figure half gone
    figure(a, 48, 96, 80, alpha=0.55, sword=False)
    for (x, y, r) in ((30, 64, 20), (60, 54, 22), (46, 34, 16), (72, 76, 16)):
        a.ring(x, y, r, 3.0, start=0.2, sweep=0.7, alpha=0.85, dry=0.6)
    a.wash(None, alpha=0.5, blur=3.0, ellipse=(50, 62, 36, 26))
    a.disc(52, 22, 3, layer='acc')


@pic('reigan')
def p_reigan(a):
    # the spirit eye: an open eye, rays through stone
    a.stroke(arc_pts(50, 64, 34, 26, 200, 340, 14), 4.5, profile='taper', dry=0.2)
    a.stroke(arc_pts(50, 36, 34, 26, 20, 160, 14), 4.5, profile='taper', dry=0.2)
    a.disc(50, 50, 12, layer='ink', soft=0.4)
    a.disc(50, 50, 6, layer='acc')
    for ang in range(-160, -10, 25):
        ca, sa = math.cos(math.radians(ang)), math.sin(math.radians(ang))
        a.stroke([(50 + ca * 26, 50 + sa * 26), (50 + ca * 44, 50 + sa * 44)], 2.2, profile='taper', dry=0.2)


@pic('shijima')
def p_shijima(a):
    # silence: a temple bell, its striker still, a red bar through its sound
    a.stroke([(50, 6), (50, 16)], 3, profile='even')
    a.fill([(38, 16), (62, 16), (66, 30), (68, 66), (74, 74), (26, 74), (32, 66), (34, 30)], alpha=0.92, rough=0.4)
    for y in (36, 50):
        a.erase_line((34, y), (66, y), 1.3)
    a.disc(50, 62, 4, layer='ink', mode='erase')
    for k, r in enumerate((18, 28)):
        a.stroke(arc_pts(50, 44, r + 22, r + 26, -30, 30, 8), 2.5, alpha=0.6 - 0.2 * k, profile='taper')
        a.stroke(arc_pts(50, 44, r + 22, r + 26, 150, 210, 8), 2.5, alpha=0.6 - 0.2 * k, profile='taper')
    a.stroke([(10, 90), (90, 10)], 5, layer='acc', profile='taper', dry=0.2)


@pic('kanashibari')
def p_kanashibari(a):
    # binding: a figure bound by a rope, a talisman on it
    figure(a, 50, 98, 88, alpha=0.7, sword=False)
    for k, y in enumerate((36, 50, 64)):
        a.stroke([(20, y + 6), (50, y), (80, y + 6)], 3.5, profile='even', dry=0.3, mode='erase')
        a.stroke([(20, y + 6), (50, y), (80, y + 6)], 2.4, profile='even', dry=0.2)
    talisman(a, 50, 50, 14, 40, seed=7)


@pic('guide')
def p_guide(a):
    # the Guide: a paper lantern, lit
    a.stroke([(50, 6), (50, 16)], 2.5, profile='even')
    a.fill([(40, 16), (60, 16), (60, 22), (40, 22)], alpha=1.0)
    a.wash(None, alpha=0.95, blur=0.6, edge=0.9, ellipse=(50, 52, 24, 30))
    for y in (34, 44, 54, 64, 74):
        a.stroke([(30, y), (50, y + 2), (70, y)], 1.2, mode='erase', profile='even', dry=0.0)
    a.disc(50, 54, 9, layer='acc', soft=1.2)
    a.fill([(40, 82), (60, 82), (60, 88), (40, 88)], alpha=1.0)


# --- The skills

@pic('hara')
def p_hara(a):
    a.ring(50, 50, 36, 10, start=0.35, sweep=0.93, dry=0.6)
    a.disc(50, 56, 6, layer='acc')
    a.stroke([(50, 56), (42, 44), (52, 34), (62, 40)], 2.4, profile='taper', layer='acc')


@pic('zanshin')
def p_zanshin(a):
    # after the cut: a blade held level, a red leaf falling in two
    katana(a, (6, 66), (94, 52), width=7.5, wrap=True)
    a.fill([(52, 16), (66, 8), (72, 18), (60, 26)], layer='acc')
    a.fill([(56, 30), (68, 28), (66, 38), (56, 38)], layer='acc', alpha=0.85)
    a.stroke([(44, 24), (80, 20)], 1.6, profile='taper', alpha=0.7)


@pic('raiu')
def p_raiu(a):
    a.wash(None, alpha=0.75, blur=1.2, edge=0.6, ellipse=(50, 16, 34, 11))
    for k in range(6):
        x = 16 + k * 14
        a.stroke([(x, 32), (x - 8, 70)], 2.0, profile='taper', dry=0.3, alpha=0.7)
    bolt(a, [(56, 24), (46, 50), (60, 54), (48, 90)], 6, layer='acc')


@pic('inori')
def p_inori(a):
    # prayer beads, a red tassel
    for k in range(18):
        ang = 2 * math.pi * k / 18
        a.disc(50 + 28 * math.cos(ang), 42 + 28 * math.sin(ang), 4.2, layer='acc', alpha=0.95, soft=0.3)
    a.disc(50, 72, 6, layer='acc')
    a.stroke([(50, 76), (46, 94)], 3, layer='acc', profile='tip')
    a.stroke([(50, 76), (54, 94)], 3, layer='acc', profile='tip')


@pic('musubi')
def p_musubi(a):
    # a knot: two loops of red cord tied
    a.ring(34, 46, 16, 5, layer='acc', dry=0.2, profile='even', start=0.0, sweep=0.92)
    a.ring(66, 46, 16, 5, layer='acc', dry=0.2, profile='even', start=0.5, sweep=0.92)
    a.disc(50, 50, 6, layer='acc')
    a.stroke([(48, 54), (40, 72), (36, 90)], 4.5, layer='acc', profile='tip')
    a.stroke([(52, 54), (60, 72), (64, 90)], 4.5, layer='acc', profile='tip')
    a.stroke([(10, 50), (90, 50)], 1.4, alpha=0.5, profile='taper')


@pic('kuji')
def p_kuji(a):
    # the nine cuts: five across, four down
    for k in range(5):
        y = 18 + k * 16
        a.stroke([(14, y), (86, y + 1)], 4.5, profile='brush', dry=0.5)
    for k in range(4):
        x = 24 + k * 17
        a.stroke([(x, 12), (x + 1, 88)], 4.5, profile='brush', dry=0.5)
    a.disc(82, 84, 6, layer='acc')


@pic('nukiashi')
def p_nukiashi(a):
    # quiet steps: a tiptoe's prints, the toes only
    for k, (x, y) in enumerate(((24, 82), (42, 64), (60, 48), (78, 30))):
        al = 1.0 - 0.15 * k
        a.wash(None, alpha=al, blur=0.15, edge=0.3, ellipse=(x, y, 6, 6.5))
        for t in range(4):
            a.disc(x - 6 + t * 4, y - 10 + abs(t - 1.5) * 1.2, 1.9, alpha=al, soft=0.1)
    a.stroke([(8, 46), (28, 44)], 2.4, layer='acc', profile='taper')
    a.stroke([(10, 56), (26, 55)], 2.4, layer='acc', profile='taper')


@pic('kagebashiri')
def p_kagebashiri(a):
    # a running shadow, speed in its wake
    pts = [(30, 90), (40, 66), (36, 50), (46, 34), (60, 30), (64, 40), (58, 52), (70, 64), (82, 72), (76, 78),
           (60, 68), (52, 58), (48, 72), (40, 92)]
    a.fill(pts, alpha=0.92, rough=0.4)
    a.disc(64, 22, 7, alpha=0.95)
    for k, y in enumerate((38, 50, 62)):
        a.stroke([(30 - k * 2, y), (6, y + 2)], 2.4, profile='taper', dry=0.5, alpha=0.7)
    a.stroke([(40, 30), (24, 26)], 3, layer='acc', profile='tip')


@pic('kakure')
def p_kakure(a):
    # hidden in tall grass, a red glint of eyes
    for k in range(11):
        x = 10 + k * 8
        lean = (k % 3 - 1) * 8
        a.stroke([(x, 96), (x + lean * 0.4, 60), (x + lean, 18 + (k % 4) * 6)], 4.0, profile='tip', dry=0.4,
                 alpha=0.9)
    a.stroke([(40, 54), (46, 54)], 2.5, layer='acc', profile='even')
    a.stroke([(54, 54), (60, 54)], 2.5, layer='acc', profile='even')


@pic('kagenote')
def p_kagenote(a):
    # a hand reaching out of shadow
    a.wash([(0, 60), (40, 50), (40, 100), (0, 100)], alpha=0.6, blur=3.0)
    a.fill([(20, 72), (50, 60), (60, 52), (80, 44), (84, 48), (66, 58), (86, 54), (88, 58), (68, 64), (84, 66),
            (82, 70), (62, 70), (48, 78), (24, 84)], alpha=0.92, rough=0.4)
    a.disc(84, 30, 4, layer='acc')


@pic('kasumi')
def p_kasumi(a):
    # haze: a peak through bands of mist
    a.fill([(10, 80), (40, 30), (50, 22), (62, 36), (90, 80)], alpha=0.85, rough=0.5)
    for k, y in enumerate((44, 58, 72)):
        a.wash([(0, y), (100, y - 4), (100, y + 6), (0, y + 9)], alpha=0.95, blur=2.0, mode='erase')
        a.stroke([(6 + k * 8, y + 2), (94 - k * 6, y - 1)], 2.0, alpha=0.5, profile='taper')
    a.disc(76, 20, 6, layer='acc')


@pic('mimi')
def p_mimi(a):
    # sharp ears: an ear, a buzz in red
    a.stroke([(56, 84), (42, 82), (38, 62), (34, 40), (44, 18), (64, 16), (72, 32), (66, 48), (58, 58), (58, 72)],
             7, profile='brush', dry=0.35)
    a.stroke([(56, 36), (50, 46), (56, 52)], 3, profile='taper')
    for k, r in enumerate((10, 18)):
        a.stroke(arc_pts(74, 44, r, r * 1.2, -50, 50, 8), 3.0 - k * 0.6, layer='acc', profile='taper')
# ================================================================================================
# The pages' header paintings (right of the title, HEAD_W x HEAD_H) and the first page's painting
# ================================================================================================


def mist(a, y, h, alpha=0.35, x0=0, x1=None):
    x1 = a.w if x1 is None else x1
    a.wash([(x0, y), (x1, y - h * 0.2), (x1, y + h), (x0, y + h * 1.1)], alpha=alpha, blur=h * 0.35, edge=0.1, grain=0.5)


@pic('head_paused', 'header')
def h_paused(a):
    a.disc(300, 26, 17, layer='ink', alpha=0.85, soft=1.5)
    ridge(a, 46, 10, 0.35, 11, x0=80, x1=420)
    ridge(a, 58, 7, 0.55, 12, x0=60, x1=420, freq=1.4)
    pine(a, 372, 70, 64, alpha=0.9, lean=-0.15)
    a.disc(248, 52, 4.0, layer='acc', soft=0.6)
    a.fade_x(60, 200)


@pic('head_inventory', 'header')
def h_inventory(a):
    a.stroke([(120, 66), (300, 64), (410, 66)], 3, profile='taper', dry=0.5, alpha=0.7)
    # a bundle
    a.wash(None, alpha=0.85, blur=0.8, edge=0.9, ellipse=(330, 50, 30, 16))
    a.fill([(318, 36), (308, 22), (322, 28), (330, 38)], alpha=0.9)
    a.fill([(342, 36), (354, 20), (342, 26), (332, 38)], alpha=0.9)
    a.disc(330, 37, 3.5, layer='acc')
    # a gourd
    a.disc(270, 54, 10, alpha=0.85)
    a.disc(270, 38, 7, alpha=0.85)
    a.stroke([(270, 31), (271, 25)], 3, profile='even')
    a.stroke([(264, 45), (276, 45)], 2.4, layer='acc', profile='even')
    # kunai and a pouch
    kunai(a, (214, 62), (246, 30), width=4.0)
    a.wash([(380, 44), (402, 44), (404, 64), (378, 64)], alpha=0.75, blur=0.6, edge=0.8)
    a.stroke([(378, 46), (391, 50), (404, 45)], 2.5, profile='even')
    a.fade_x(120, 230)


def castle(a, cx, base, h, alpha=0.8):
    """A castle keep: a stone base, three storeys, each under a roof with its ends turned up."""
    s = h / 40.0
    a.fill([(cx - 14 * s, base), (cx + 14 * s, base), (cx + 11 * s, base - 8 * s), (cx - 11 * s, base - 8 * s)],
           alpha=alpha, rough=0.3)
    y = base - 8 * s
    for k, w in enumerate((10, 7.5, 5)):
        a.fill([(cx - w * s, y), (cx + w * s, y), (cx + w * s, y - 6 * s), (cx - w * s, y - 6 * s)], alpha=alpha * 0.9)
        y -= 6 * s
        a.stroke([(cx - (w + 5) * s, y + 1.5 * s), (cx - w * s, y - 0.5 * s), (cx + w * s, y - 0.5 * s),
                  (cx + (w + 5) * s, y + 1.5 * s)], 2.6 * s, alpha=alpha, profile='even', dry=0.2)
        y -= 2 * s
    a.stroke([(cx - 2 * s, y + 1 * s), (cx + 2 * s, y + 1 * s)], 2 * s, layer='acc', alpha=alpha)


@pic('head_war', 'header')
def h_war(a):
    # a castle on a far hill, tents, banners in a row, smoke
    ridge(a, 44, 8, 0.25, 21, x0=140, x1=420, depth=12)
    castle(a, 336, 42, 34, alpha=0.6)
    for k, x in enumerate((180, 222, 262, 302)):
        a.fill([(x - 16, 66), (x, 48), (x + 16, 66)], alpha=0.75, rough=0.4)
        a.stroke([(x, 48), (x, 42)], 1.4, profile='even')
    for k, x in enumerate((206, 246, 286, 366, 396)):
        nobori(a, x, 70, 56 - (k % 2) * 6, alpha=0.95 - 0.08 * (k % 2), wave=1.5)
    for k in range(3):
        a.ring(158 + k * 10, 34 - k * 10, 7 + k * 2, 2.0, alpha=0.4, sweep=0.7, start=0.2 * k)
    a.stroke([(120, 70), (420, 68)], 3.0, profile='taper', dry=0.6, alpha=0.7)
    a.fade_x(110, 220)


@pic('head_equipment', 'header')
def h_equipment(a):
    # a sword rack with two blades, an armour on its stand
    for (y, L) in ((30, 150), (48, 120)):
        katana(a, (200, y + 4), (200 + L, y - 6), width=4.0, sheathed=True, bend=0.03)
    a.stroke([(214, 20), (214, 66)], 4, profile='even', dry=0.3)
    a.stroke([(330, 20), (330, 66)], 4, profile='even', dry=0.3, alpha=0.8)
    a.stroke([(196, 66), (346, 66)], 4, profile='even', dry=0.4)
    # the armour
    ax = 384
    a.stroke([(ax, 18), (ax, 68)], 2.5, profile='even')
    a.fill(arc_pts(ax, 16, 9, 8, 180, 360, 10), alpha=0.95)
    a.stroke([(ax - 4, 8), (ax - 8, 2)], 2.0, layer='acc', profile='tip')
    a.stroke([(ax + 4, 8), (ax + 8, 2)], 2.0, layer='acc', profile='tip')
    a.fill([(ax - 13, 22), (ax + 13, 22), (ax + 15, 34), (ax + 12, 50), (ax - 12, 50), (ax - 15, 34)], alpha=0.85)
    for y in (32, 38, 44):
        a.erase_line((ax - 14, y), (ax + 14, y), 0.9)
    a.fill([(ax - 24, 22), (ax - 14, 22), (ax - 15, 40), (ax - 25, 38)], alpha=0.8)
    a.fill([(ax + 24, 22), (ax + 14, 22), (ax + 15, 40), (ax + 25, 38)], alpha=0.8)
    a.fill([(ax - 12, 52), (ax + 12, 52), (ax + 14, 64), (ax - 14, 64)], alpha=0.7)
    a.stroke([(ax - 14, 46), (ax + 14, 46)], 2.0, layer='acc', profile='even')
    a.fade_x(150, 260)


@pic('head_samurai', 'header')
def h_samurai(a):
    a.disc(326, 30, 28, layer='acc', alpha=0.95, soft=2.0)
    ridge(a, 64, 5, 0.5, 31, x0=120, x1=420, freq=0.8, depth=10)
    figure(a, 318, 66, 62)
    for k in range(16):  # grass in the wind
        x = 236 + k * 10
        a.stroke([(x, 70), (x + 4, 62), (x + 11, 56 + (k % 3) * 2)], 1.6, profile='tip', dry=0.3, alpha=0.8)
    a.stroke([(313, 12), (296, 14), (280, 10)], 2.0, profile='tip', alpha=0.8)  # the hair in the wind
    a.fade_x(130, 240)


@pic('head_settings', 'header')
def h_settings(a):
    # an inkstone, a brush on its rest, a scroll unrolled
    a.fill([(170, 40), (330, 38), (332, 64), (168, 66)], alpha=0.6, rough=0.5)
    for x in (300, 282, 264, 246, 228, 210, 192):
        a.stroke([(x, 44), (x + 1, 52), (x, 60)], 2.0, mode='erase', profile='brush', dry=0.0)
    a.stroke([(164, 36), (166, 70)], 5, profile='even', dry=0.2)
    a.stroke([(334, 34), (336, 68)], 5, profile='even', dry=0.2)
    a.disc(318, 58, 4, layer='acc')
    a.fill([(350, 46), (408, 44), (410, 66), (348, 68)], alpha=0.85, rough=0.5)
    a.wash(None, alpha=0.9, blur=0.3, ellipse=(370, 56, 10, 5), mode='erase')
    a.stroke([(346, 36), (410, 30)], 2.5, profile='even', dry=0.2)
    a.stroke([(360, 26), (360, 36)], 2, profile='even')
    a.stroke([(400, 26), (400, 32)], 2, profile='even')
    a.stroke([(354, 30), (414, 22)], 3.5, profile='even', dry=0.2)
    a.fill([(354, 30), (344, 34), (338, 36), (346, 30), (352, 27)], alpha=1.0)
    a.stroke([(404, 23), (412, 22)], 4.5, layer='acc', profile='even')
    a.fade_x(150, 250)


@pic('head_jutsu', 'header')
def h_jutsu(a):
    hand_seal(a, 320, 40, 64)
    for k, (x, ang) in enumerate(((262, -12), (378, 10), (236, 8))):
        talisman(a, x, 36 + (k % 2) * 6, 10, 38, angle=ang, alpha=0.85 - 0.15 * (k == 2), seed=20 + k)
    soul(a, 360, 58, 10, lean=0.7, alpha=0.6)
    soul(a, 200, 52, 8, lean=0.5, alpha=0.5)
    a.ring(320, 40, 40, 2.0, layer='acc', start=0.55, sweep=0.8, alpha=0.8)
    a.fade_x(140, 240)


@pic('head_training', 'header')
def h_training(a):
    # a yard: a fence of bamboo, dummies on posts
    for x in range(130, 420, 9):
        a.stroke([(x, 68), (x + 0.5, 30 + (x % 4) * 2)], 4, profile='even', dry=0.4, alpha=0.35)
    a.stroke([(130, 40), (420, 38)], 2.5, profile='even', dry=0.4, alpha=0.4)
    dummy_shape(a, 250, 70, 58, alpha=0.75)
    dummy_shape(a, 310, 70, 66, alpha=0.9, tilt=3)
    dummy_shape(a, 372, 70, 58, alpha=0.75, tilt=-2)
    a.stroke([(140, 70), (420, 69)], 3.0, profile='taper', dry=0.6)
    a.fade_x(130, 230)


@pic('head_quit', 'header')
def h_quit(a):
    tx = 330
    a.stroke([(tx - 50, 14), (tx - 36, 18), (tx + 36, 18), (tx + 50, 12)], 6, profile='even', dry=0.3, layer='acc')
    a.stroke([(tx - 40, 26), (tx + 40, 26)], 3.5, profile='even', dry=0.3, layer='acc')
    a.stroke([(tx - 30, 16), (tx - 32, 70)], 5, profile='even', dry=0.3, layer='acc')
    a.stroke([(tx + 30, 16), (tx + 32, 70)], 5, profile='even', dry=0.3, layer='acc')
    mist(a, 50, 24, alpha=0.55, x0=150)
    ridge(a, 40, 6, 0.25, 41, x0=150, x1=420)
    a.fade_x(140, 240)


@pic('scene_paused', 'scene')
def s_paused(a):
    # a lake under the moon, ridges, a lone samurai on a rock, pines, mist
    a.disc(390, 48, 30, layer='ink', alpha=0.8, soft=2.0)
    ridge(a, 78, 18, 0.3, 51, freq=1.2)
    ridge(a, 100, 14, 0.45, 52, freq=1.6)
    mist(a, 104, 20, alpha=0.4)
    for k in range(6):  # the moon on the water
        y = 130 + k * 7
        a.stroke([(390 - 22 + k * 2, y), (390 + 22 - k * 3, y)], 2.4 - 0.25 * k, profile='taper', dry=0.4,
                 alpha=0.7 - 0.09 * k)
    a.fill([(60, 176), (96, 140), (150, 132), (196, 146), (220, 176)], alpha=0.8, rough=1.2)
    figure(a, 150, 136, 70)
    a.disc(138, 108, 2.4, layer='acc')
    pine(a, 470, 150, 120, alpha=0.85, lean=-0.2)
    pine(a, 520, 160, 80, alpha=0.6, lean=0.1)
    a.stroke([(244, 150), (330, 148)], 2, profile='taper', alpha=0.5)
    a.fade_edges(24)
# ================================================================================================
# Phase 2 (2026-12-18): the weak icons redrawn, the rows that had none, the boot menu's art
# ================================================================================================


def soul(a, cx, cy, r, lean=0.4, alpha=1.0, layer='ink'):
    """A hitodama: a teardrop of pale fire, its tail streaming up and away in wisps."""
    s = r / 30.0
    head = arc_pts(cx, cy, r * 0.62, r * 0.6, 20, 160, 10)
    tip = (cx - r * 0.15 + lean * r * 1.1, cy - r * 1.9)
    pts = head + [(cx - r * 0.62, cy - r * 0.1), (cx - r * 0.35 + lean * r * 0.3, cy - r * 0.8), tip,
                  (cx + r * 0.25 + lean * r * 0.5, cy - r * 0.7), (cx + r * 0.62, cy - r * 0.1)]
    a.fill(pts, layer=layer, alpha=alpha * 0.9, rough=0.3 * s, soft=1.2 * s, grain=0.25)
    for k, off in enumerate((-0.25, 0.1, 0.4)):
        a.stroke([(cx + off * r, cy - r * 0.5), (cx + off * r + lean * r * 0.5, cy - r * 1.3),
                  (cx + off * r * 0.4 + lean * r * 1.4, cy - r * (2.0 + 0.25 * k))], r * 0.16, layer=layer,
                 alpha=alpha * 0.6, profile='tip', dry=0.5)
    a.disc(cx - r * 0.1, cy + r * 0.05, r * 0.28, layer=layer, alpha=0.5 * alpha, soft=r * 0.15, mode='erase')


def hand_seal(a, cx, cy, h, alpha=1.0):
    """Two hands pressed together, fingers up (a seal), from the front: rounded fingertips, the
    fingers' lines, the thumbs crossed at the bottom, the sleeves."""
    s = h / 100.0

    def P(x, y):
        return (cx + (x - 50) * s, cy + (y - 50) * s)

    palms = arc_pts(cx, cy - 26 * s, 15 * s, 12 * s, 180, 360, 12) + [P(65, 30), P(66, 60), P(62, 76), P(38, 76),
                                                                      P(34, 60), P(35, 30)]
    a.fill(palms, alpha=alpha * 0.95, rough=0.3 * s, soft=0.4 * s)
    for x in (42, 50, 58):  # the fingers' lines
        a.stroke([P(x, 18 + abs(x - 50) * 0.3), P(x, 46)], 1.6 * s, profile='taper', dry=0.0, mode='erase')
    for k, y in enumerate((30, 40)):  # the knuckles
        a.stroke([P(39, y), P(61, y)], 0.8 * s, profile='taper', dry=0.0, mode='erase', alpha=0.6)
    a.stroke([P(36, 66), P(46, 56), P(52, 52)], 3.6 * s, profile='brush', dry=0.1, mode='erase')  # the thumbs
    a.stroke([P(36, 66), P(46, 56), P(52, 52)], 2.0 * s, profile='brush', dry=0.1, alpha=alpha)
    a.stroke([P(64, 66), P(54, 58), P(49, 55)], 2.0 * s, profile='brush', dry=0.1, alpha=alpha)
    for side in (-1, 1):  # sleeves
        a.wash([P(50 + side * 12, 76), P(50 + side * 34, 82), P(50 + side * 36, 104), P(50 + side * 4, 104)],
               alpha=alpha * 0.55, blur=1.5 * s)


@pic('clap')
def p_clap(a):
    hand_seal(a, 50, 52, 96)


@pic('fist')
def p_fist(a):
    # a fist from the side: four knuckles over curled fingers, the thumb across, the wrist
    a.fill([(24, 40), (30, 26), (72, 22), (80, 32), (82, 56), (74, 74), (40, 78), (26, 66)], alpha=0.95, rough=0.4)
    for k in range(4):  # the curled fingers' lines
        y = 34 + k * 10
        a.stroke([(32, y), (60, y - 2), (78, y + 2)], 1.4, mode='erase', profile='taper', dry=0.0)
    for k in range(4):  # the knuckles: bumps along the top
        a.stroke(arc_pts(36 + k * 12, 26, 6, 4, 180, 360, 6), 1.6, mode='erase', profile='taper', dry=0.0)
    a.stroke([(26, 64), (44, 56), (62, 58)], 6.0, profile='brush', dry=0.1, mode='erase')  # the thumb across
    a.stroke([(26, 64), (44, 56), (62, 58)], 4.2, profile='brush', dry=0.1)
    a.wash([(38, 78), (66, 76), (70, 100), (34, 100)], alpha=0.6, blur=1.2)
    a.disc(86, 16, 5, layer='acc')


@pic('game')
def p_game(a):
    # the game's own menu: a folding fan, open, a red edge
    for k in range(9):
        ang = math.radians(200 + k * 17.5)
        a.stroke([(50, 84), (50 + 46 * math.cos(ang), 84 + 46 * math.sin(ang))], 7.5, profile='even', dry=0.3,
                 alpha=0.92 - 0.05 * (k % 2))
    a.stroke(arc_pts(50, 84, 46, 46, 200, 340, 16), 4.0, layer='acc', profile='even', dry=0.2)
    a.stroke(arc_pts(50, 84, 20, 20, 200, 340, 10), 2.0, mode='erase', profile='even', dry=0.0)
    a.disc(50, 84, 4.5)


@pic('kagefumi')
def p_kagefumi(a):
    # a shadow step: the onryo's fading shape left behind, its steps, the onryo at the red mark
    figure(a, 22, 92, 56, alpha=0.3, sword=False)
    for k, (x, y) in enumerate(((38, 88), (50, 84), (62, 80))):
        a.wash(None, alpha=0.5 + 0.15 * k, blur=0.15, edge=0.3, ellipse=(x, y, 3.2, 1.8))
    a.ring(80, 90, 12, 3.0, layer='acc', profile='even', dry=0.2, alpha=0.9)
    figure(a, 80, 90, 64, sword=False)


@pic('nukegara')
def p_nukegara(a):
    # the empty shell: the onryo's outline left standing, the onryo stepping out of it
    figure(a, 40, 96, 90, alpha=0.95, sword=False)
    figure(a, 40, 93, 82, alpha=1.0, sword=False, mode='erase')
    a.stroke([(40, 30), (42, 52)], 1.6, layer='acc', profile='taper')
    figure(a, 76, 96, 56, alpha=0.9, sword=False)


@pic('class_ronin')
def p_class_ronin(a):
    # a ronin: a wide straw hat over a shadowed face, a straw cape on the shoulders
    a.fill([(20, 98), (26, 70), (40, 58), (60, 58), (74, 70), (80, 98)], alpha=0.75, rough=0.5)
    for k in range(9):
        a.stroke([(26 + k * 6, 62), (22 + k * 7, 98)], 1.2, mode='erase', profile='taper', dry=0.0)
    a.disc(50, 50, 13, alpha=0.5)
    a.fill([(8, 48), (50, 14), (92, 48), (74, 52), (26, 52)], alpha=0.95, rough=0.4)
    for k in range(7):
        a.stroke([(50, 16), (14 + k * 12, 50)], 1.0, mode='erase', profile='taper', dry=0.0)
    a.stroke([(36, 52), (50, 66), (64, 52)], 1.4, profile='taper', alpha=0.8)  # the chin cord
    a.stroke([(42, 56), (47, 56)], 2.4, layer='acc', profile='even')
    a.stroke([(53, 56), (58, 56)], 2.4, layer='acc', profile='even')


@pic('class_assassin')
def p_class_assassin(a):
    # a hooded face, a cloth over the mouth, the eyes' red glint, a kunai behind
    kunai(a, (82, 92), (96, 52), width=4.5, ring=False)
    a.fill([(20, 96), (22, 56), (32, 28), (50, 14), (68, 28), (78, 56), (80, 96)], alpha=0.95, rough=0.5)
    a.fill(arc_pts(50, 54, 18, 20, 0, 360, 20), mode='erase', rough=0.2)
    a.fill([(30, 58), (70, 58), (66, 80), (50, 86), (34, 80)], alpha=0.85, rough=0.3)  # the mouth cloth
    for k in range(3):
        a.stroke([(34, 64 + k * 6), (66, 64 + k * 6)], 0.9, mode='erase', profile='taper', dry=0.0)
    a.stroke([(37, 48), (46, 49)], 3.2, layer='acc', profile='taper')
    a.stroke([(54, 49), (63, 48)], 3.2, layer='acc', profile='taper')
    a.stroke([(32, 28), (50, 20), (68, 28)], 1.4, mode='erase', profile='taper', dry=0.0)


@pic('school_spirit')
def p_school_spirit(a):
    soul(a, 38, 76, 26, lean=0.5)
    soul(a, 72, 58, 17, lean=0.3, alpha=0.7)
    a.disc(38, 78, 5, layer='acc')


# --- Rows that had no picture

@pic('rise')
def p_rise(a):
    # rise: the onryo standing up out of the ground, the red sun rising behind
    a.disc(50, 56, 30, layer='acc', soft=0.8)
    a.wash([(0, 78), (100, 74), (100, 100), (0, 100)], alpha=0.8, blur=1.2, edge=0.7)
    figure(a, 50, 84, 74)
    for k in (-1, 1):
        a.stroke([(50 + k * 34, 30), (50 + k * 44, 18)], 2.4, layer='acc', profile='taper')
    a.stroke([(50, 6), (50, 16)], 2.4, layer='acc', profile='taper')


@pic('tip_in')
def p_tip_in(a):
    a.disc(50, 50, 10, layer='acc')
    for side in (-1, 1):
        a.stroke([(50 + side * 44, 50), (50 + side * 22, 50)], 7, profile='brush', dry=0.4)
        arrow_head(a, (50 + side * 16, 50), 0 if side < 0 else 180, 13)


@pic('tip_out')
def p_tip_out(a):
    a.disc(50, 50, 10, layer='acc')
    for side in (-1, 1):
        a.stroke([(50 + side * 18, 50), (50 + side * 38, 50)], 7, profile='brush', dry=0.4)
        arrow_head(a, (50 + side * 46, 50), 180 if side < 0 else 0, 13)


@pic('load')
def p_load(a):
    # load: kept tales, three scrolls stacked, a red cord on the top one
    for k, y in enumerate((80, 60, 40)):
        a.stroke([(16 + k * 3, y), (84 - k * 3, y - 6)], 15, profile='even', dry=0.2, alpha=0.95 - 0.1 * k)
        a.ring(16 + k * 3, y, 7, 2.2, profile='even', dry=0.0)
    a.stroke([(50, 26), (52, 48)], 3.5, layer='acc', profile='even')


@pic('new')
def p_new(a):
    # new: the sun rising over the sea, a first light
    a.disc(50, 66, 26, layer='acc', soft=0.6)
    a.fill([(0, 66), (100, 66), (100, 100), (0, 100)], mode='erase', rough=0.0)
    for k in range(4):
        y = 72 + k * 7
        a.stroke([(26 - k * 4, y), (74 + k * 4, y)], 3.0 - 0.4 * k, profile='taper', dry=0.4, alpha=0.9 - 0.15 * k)
    for ang in (200, 230, 260, 290, 320, 340):
        ca, sa = math.cos(math.radians(ang)), math.sin(math.radians(ang))
        a.stroke([(50 + 32 * ca, 66 + 32 * sa), (50 + 44 * ca, 66 + 44 * sa)], 2.4, profile='taper', dry=0.2)


@pic('fresh')
def p_fresh(a):
    # fresh: a sprout on a clean sheet
    a.fill([(14, 70), (86, 66), (88, 92), (12, 94)], alpha=0.6, rough=0.5)
    a.stroke([(50, 70), (50, 50), (52, 34)], 3.5, profile='brush', dry=0.2)
    a.fill([(52, 40), (66, 26), (80, 26), (70, 40), (56, 44)], alpha=0.95, rough=0.3)
    a.fill([(50, 48), (36, 34), (22, 36), (32, 48), (46, 52)], alpha=0.95, rough=0.3)
    a.disc(52, 32, 3.5, layer='acc')


@pic('recalibrate')
def p_recalibrate(a):
    # recalibrate: the body standing in a T, a level line through the shoulders
    figure(a, 50, 96, 86, sword=False)
    a.stroke([(8, 34), (34, 34)], 5, profile='even', dry=0.3)
    a.stroke([(66, 34), (92, 34)], 5, profile='even', dry=0.3)
    a.stroke([(4, 30), (96, 30)], 1.8, layer='acc', profile='even', dry=0.0)
    arrow_head(a, (98, 30), 0, 7, layer='acc')
    arrow_head(a, (2, 30), 180, 7, layer='acc')


@pic('save')
def p_save(a):
    # a save: a scroll with a red seal
    a.fill([(22, 18), (78, 18), (78, 84), (22, 84)], alpha=0.85, rough=0.5)
    a.stroke([(18, 14), (82, 14)], 6, profile='even', dry=0.2)
    a.stroke([(18, 88), (82, 88)], 6, profile='even', dry=0.2)
    for x in (66, 56, 46):
        a.stroke([(x, 26), (x + 1, 44), (x, 58)], 2.4, mode='erase', profile='brush', dry=0.0)
    a.fill([(28, 62), (42, 62), (42, 76), (28, 76)], layer='acc', alpha=0.95, rough=0.2)


# --- The boot menu's art: the realm (red sky, a pale moon, the spirit gate)

@pic('head_home', 'header')
def h_home(a):
    a.disc(330, 30, 24, layer='acc', alpha=0.9, soft=2.0)
    tx = 330
    a.stroke([(tx - 44, 22), (tx - 32, 26), (tx + 32, 26), (tx + 44, 20)], 5, profile='even', dry=0.3)
    a.stroke([(tx - 34, 34), (tx + 34, 34)], 3, profile='even', dry=0.3)
    a.stroke([(tx - 26, 24), (tx - 28, 70)], 4.5, profile='even', dry=0.3)
    a.stroke([(tx + 26, 24), (tx + 28, 70)], 4.5, profile='even', dry=0.3)
    for k, x in enumerate((230, 262, 396)):
        soul(a, x, 46 - (k % 2) * 8, 7, lean=0.5, alpha=0.6)
    ridge(a, 60, 4, 0.4, 61, x0=140, x1=420, depth=10)
    a.fade_x(140, 240)


@pic('head_load', 'header')
def h_load(a):
    for k, (x, y) in enumerate(((300, 52), (318, 38), (336, 24))):
        a.stroke([(x - 50, y + 4), (x + 50, y - 4)], 11, profile='even', dry=0.2, alpha=0.9 - 0.15 * k)
        a.ring(x - 50, y + 4, 5, 1.6, profile='even', dry=0.0, alpha=0.9 - 0.15 * k)
    a.stroke([(340, 20), (342, 32)], 3, layer='acc', profile='even')
    a.stroke([(180, 66), (420, 64)], 2.5, profile='taper', dry=0.6, alpha=0.7)
    a.fade_x(140, 240)


@pic('head_new', 'header')
def h_new(a):
    a.disc(330, 56, 30, layer='acc', soft=1.5)
    a.fill([(0, 56), (420, 56), (420, 72), (0, 72)], mode='erase', rough=0.0)
    for k in range(4):
        y = 60 + k * 3.5
        a.stroke([(300 - k * 14, y), (360 + k * 14, y)], 1.6, profile='taper', dry=0.4, alpha=0.8 - 0.15 * k)
    figure(a, 250, 56, 40, alpha=0.9)
    a.fade_x(140, 240)


@pic('scene_realm', 'scene', size=(280, 232))
def s_realm(a):
    # the realm under a red moon: the spirit gate, the onryo before it, souls drifting, mist
    a.disc(140, 70, 46, layer='acc', alpha=0.9, soft=3.0)
    gx = 140
    a.stroke([(gx - 70, 52), (gx - 50, 58), (gx + 50, 58), (gx + 70, 50)], 8, profile='even', dry=0.3)
    a.stroke([(gx - 56, 72), (gx + 56, 72)], 5, profile='even', dry=0.3)
    a.stroke([(gx - 40, 56), (gx - 43, 150)], 7, profile='even', dry=0.35)
    a.stroke([(gx + 40, 56), (gx + 43, 150)], 7, profile='even', dry=0.35)
    figure(a, gx, 200, 80)
    a.stroke([(gx - 43, 150), (gx - 46, 196)], 7, profile='even', dry=0.35)
    a.stroke([(gx + 43, 150), (gx + 46, 196)], 7, profile='even', dry=0.35)
    for (x, y, r, l) in ((40, 140, 10, 0.5), (240, 110, 9, 0.3), (228, 176, 7, 0.6), (56, 70, 7, 0.4)):
        soul(a, x, y, r, lean=l, alpha=0.65)
    mist(a, 190, 22, alpha=0.4)
    a.fade_edges(18)

# docs/MORALE.md: what a village needs, and its people.


@pic('food')
def p_food(a):
    # food: a bowl of rice heaped over its rim, two chopsticks in red, steam
    a.fill(arc_pts(50, 52, 27, 20, 180, 360, 16) + [(77, 54), (23, 54)], alpha=0.95, rough=0.9, grain=0.3)
    a.fill([(14, 56), (86, 56), (76, 78), (62, 88), (38, 88), (24, 78)], alpha=0.9, rough=0.3)
    a.erase_line((12, 55), (88, 55), 1.6)
    a.erase_line((24, 68), (76, 68), 1.2)
    a.stroke([(60, 42), (92, 14)], 3.6, layer='acc', profile='even', dry=0.05)
    a.stroke([(66, 46), (97, 23)], 3.6, layer='acc', profile='even', dry=0.05)
    for k, x in enumerate((34, 48)):
        a.stroke([(x, 26), (x - 4, 19), (x + 3, 12), (x - 1, 4)], 2.6, profile='taper', dry=0.3, alpha=0.7)


@pic('water')
def p_water(a):
    # water: a well bucket on its rope, a ripple of water at the brim
    a.stroke([(50, 2), (50, 24)], 2.6, layer='acc', profile='even', dry=0.0)
    a.stroke([(24, 46), (32, 28), (50, 22), (68, 28), (76, 46)], 3.6, profile='even', dry=0.15)
    a.fill([(20, 46), (80, 46), (73, 92), (27, 92)], alpha=0.88, rough=0.3)
    for y in (58, 82):
        a.erase_line((22, y), (78, y), 2.0)
    for x in (36, 50, 64):
        a.erase_line((x, 60), (x + (x - 50) * -0.1, 91), 0.9)
    a.wash(None, alpha=1.0, blur=0.3, edge=0.6, ellipse=(50, 46, 30, 7))
    a.stroke([(30, 46), (42, 43), (54, 48), (70, 45)], 2.0, mode='erase', profile='taper', dry=0.0)


@pic('shelter')
def p_shelter(a):
    # shelter: a thatched house, its door dark, a red cloth over it
    a.fill([(22, 90), (78, 90), (78, 54), (22, 54)], alpha=0.65, rough=0.3)
    a.fill([(4, 60), (28, 16), (72, 16), (96, 60), (80, 58), (20, 58)], alpha=0.95, rough=0.8, grain=0.3)
    for k in range(-3, 4):
        a.stroke([(50 + k * 6, 22), (50 + k * 11, 56)], 1.0, mode='erase', profile='taper', dry=0.0)
    a.stroke([(26, 15), (74, 15)], 6.0, profile='even', dry=0.2)
    a.fill([(40, 90), (60, 90), (60, 62), (40, 62)], mode='erase', rough=0.2)
    a.fill([(39, 61), (61, 61), (61, 72), (39, 72)], layer='acc', alpha=0.95)
    a.stroke([(8, 92), (92, 92)], 2.4, profile='taper', alpha=0.6)


@pic('stores')
def p_stores(a):
    # stores: straw bales stacked three high, their ropes in red
    for k, (cx, cy) in enumerate(((30, 76), (70, 76), (50, 48))):
        a.fill([(cx - 19, cy - 13), (cx + 19, cy - 13), (cx + 21, cy), (cx + 19, cy + 13), (cx - 19, cy + 13), (cx - 21, cy)],
               alpha=0.92 - 0.05 * k, rough=0.6, grain=0.3)
        for x in (-10, 10):
            a.stroke([(cx + x, cy - 14), (cx + x + 1, cy), (cx + x, cy + 14)], 2.6, layer='acc', profile='even', dry=0.0)
        a.erase_line((cx - 17, cy), (cx + 17, cy), 0.9)
    a.stroke([(8, 92), (92, 92)], 2.6, profile='taper', alpha=0.6)
    a.stroke([(50, 34), (50, 22), (58, 14)], 2.0, profile='taper', dry=0.2)


@pic('folk')
def p_folk(a):
    # the people of a village: three of them close together, one small
    for x, h, al in ((30, 64, 0.8), (66, 72, 0.95), (50, 42, 1.0)):
        s = h / 72.0
        a.fill([(x - 17 * s, 94), (x + 17 * s, 94), (x + 13 * s, 94 - h * 0.55), (x + 5 * s, 94 - h * 0.7), (x - 5 * s, 94 - h * 0.7),
                (x - 13 * s, 94 - h * 0.55)], alpha=al, rough=0.4, grain=0.2)
        a.disc(x, 94 - h * 0.84, 9.5 * s, alpha=al, soft=0.3)
        a.stroke([(x - 6 * s, 94 - h * 0.66), (x, 94 - h * 0.45), (x + 6 * s, 94 - h * 0.66)], 1.4, mode='erase', profile='even', dry=0.0)
    a.stroke([(42, 78), (50, 80), (58, 78)], 4.0, layer='acc', profile='even', dry=0.0)


# ================================================================================================
# The Talk page (docs/DIALOGUE.md): the people of a freed village, head and shoulders
# ================================================================================================


def bust(a, cx=50, face=0.92, robe=0.8, r=16, cy=42):
    """Head and shoulders: the robe crossed left over right, the neck, the face left for the caller."""
    a.fill([(cx - 40, 100), (cx - 34, 76), (cx - 14, 66), (cx + 14, 66), (cx + 34, 76), (cx + 40, 100)], alpha=robe,
           rough=0.6, grain=0.25)
    a.fill([(cx - 6, 54), (cx + 6, 54), (cx + 8, 70), (cx, 80), (cx - 8, 70)], alpha=face)
    a.stroke([(cx + 13, 65), (cx + 2, 80), (cx - 14, 98)], 2.6, mode='erase', profile='even', dry=0.0)
    a.stroke([(cx - 13, 65), (cx - 4, 74), (cx, 80)], 2.6, mode='erase', profile='even', dry=0.0)
    a.fill(arc_pts(cx, cy, r * 0.86, r, 0, 360, 24), alpha=face, rough=0.25)


def features(a, cx=50, cy=42, brow=0.0, eyes=2.0, mouth=9):
    for side in (-1, 1):
        a.stroke([(cx + side * 9.5, cy - 4 - brow), (cx + side * 3, cy - 3 + brow)], 1.9, mode='erase', profile='taper', dry=0.0)
        a.stroke([(cx + side * 8.5, cy + 0.5), (cx + side * 3.5, cy + 1)], eyes, mode='erase', profile='taper', dry=0.0)
    a.stroke([(cx, cy + 1), (cx - 1.5, cy + 7), (cx + 1.5, cy + 7.4)], 1.3, mode='erase', profile='even', dry=0.0)
    a.stroke([(cx - 4, cy + mouth + 1.5), (cx + 4, cy + mouth + 1)], 1.6, mode='erase', profile='taper', dry=0.0)


@pic('talk_headman')
def p_talk_headman(a):
    # the headman: a soft cap folded to one side, a long thin beard, the tally of the village in red
    bust(a, face=0.95)
    features(a, brow=-1.3, eyes=1.5)
    a.fill([(35, 32), (37, 20), (48, 13), (64, 12), (80, 18), (84, 27), (72, 25), (65, 32), (50, 28)], alpha=0.8, rough=0.5,
           grain=0.3)
    a.stroke([(46, 15), (60, 17), (74, 23)], 1.4, mode='erase', profile='taper', dry=0.0)
    a.erase_line((35, 31), (65, 31), 1.6)
    for k in range(5):
        x = 44 + k * 3
        a.stroke([(x, 54), (x + (k - 2) * 0.6, 66), (50 + (k - 2) * 1.6, 82)], 2.2, profile='taper', dry=0.3)
    for k in range(3):
        a.stroke([(74 + k * 5, 70), (75 + k * 5, 96)], 3.4, layer='acc', profile='even', dry=0.05)
    a.stroke([(70, 76), (90, 76)], 1.8, profile='even', dry=0.0)


@pic('talk_recruiter')
def p_talk_recruiter(a):
    # the recruiter: a wide straw hat over the eyes, a bundle of spears behind
    for x0, x1 in ((82, 74), (90, 86), (74, 64)):
        a.stroke([(x0, 100), (x1, 14)], 2.6, profile='even', dry=0.2, alpha=0.75)
        a.stroke([(x1 + 0.4, 18), (x1 - 0.8, 2)], 5.0, profile='tip', dry=0.0, layer='acc' if x0 == 90 else 'ink')
    bust(a, cx=46, face=0.95)
    features(a, cx=46, cy=44, mouth=8)
    a.fill([(6, 40), (24, 26), (46, 10), (68, 26), (86, 40), (66, 37), (46, 36), (26, 37)], alpha=1.0, rough=0.4)
    for k in range(-4, 5):
        a.stroke([(46 + k * 1.5, 13), (46 + k * 8, 37)], 0.9, mode='erase', profile='taper', dry=0.0)
    a.stroke([(30, 38), (36, 56), (46, 63), (56, 56), (62, 38)], 1.8, layer='acc', profile='even', dry=0.0)


@pic('talk_smith')
def p_talk_smith(a):
    # the smith: a knotted headband, one shoulder bare, the hammer over it, sparks
    bust(a, cx=46, face=0.95)
    features(a, cx=46, brow=0.6)
    a.fill(arc_pts(46, 34, 14.5, 12, 180, 360, 14), alpha=0.95, rough=0.4)
    a.stroke([(31, 35), (46, 32), (61, 35)], 5.0, layer='acc', profile='even', dry=0.1)
    a.stroke([(61, 35), (70, 32), (76, 36)], 3.6, layer='acc', profile='tip', dry=0.1)
    a.stroke([(61, 35), (69, 40), (72, 47)], 3.4, layer='acc', profile='tip', dry=0.1)
    a.stroke([(54, 98), (72, 72), (86, 50)], 4.6, profile='even', dry=0.15)
    a.fill([(72, 44), (84, 36), (99, 50), (88, 59)], alpha=1.0, rough=0.2)
    for (p, q) in (((90, 30), (94, 20)), ((82, 28), (82, 16)), ((97, 36), (99, 30))):
        a.line(p, q, 1.8, layer='acc', profile='taper', dry=0.0)


@pic('talk_trader')
def p_talk_trader(a):
    # the trader: a cloth tied over the head, a tall pack on its frame behind
    a.stroke([(66, 98), (70, 8)], 3.0, profile='even', dry=0.2, alpha=0.85)
    a.stroke([(94, 98), (92, 8)], 3.0, profile='even', dry=0.2, alpha=0.85)
    for k, y in enumerate((14, 34, 54)):
        a.fill([(64, y), (96, y), (97, y + 17), (65, y + 17)], alpha=0.8 - 0.08 * k, rough=0.5)
        a.erase_line((65, y + 1), (96, y + 1), 1.4)
    a.stroke([(80, 13), (81, 71)], 3.2, layer='acc', profile='even', dry=0.05)
    a.fill(arc_pts(40, 42, 21, 24, 0, 360, 20), mode='erase', rough=0.2)
    bust(a, cx=40, face=0.95)
    features(a, cx=40, mouth=8.5)
    a.stroke([(36, 53), (41, 53.5), (46, 51)], 1.4, mode='erase', profile='taper', dry=0.0)
    a.fill(arc_pts(40, 36, 17, 17, 172, 368, 16) + [(52, 34), (28, 34)], alpha=0.9, rough=0.4)
    a.stroke([(23, 36), (40, 32.5), (57, 36)], 1.6, mode='erase', profile='even', dry=0.0)
    a.stroke([(24, 40), (28, 54), (38, 61)], 4.0, profile='even', dry=0.1, alpha=0.9)
    a.stroke([(38, 61), (30, 70)], 4.0, profile='tip', dry=0.1)
    a.stroke([(38, 61), (45, 70)], 4.0, profile='tip', dry=0.1)


@pic('talk')
def p_talk(a):
    # words: a face in profile, three strokes leaving its mouth
    a.fill([(8, 96), (10, 74), (6, 52), (12, 28), (30, 16), (46, 22), (50, 38), (57, 50), (50, 54), (51, 60), (47, 63),
            (49, 69), (44, 77), (32, 78), (32, 96)], alpha=0.92, rough=0.4)
    a.stroke([(34, 40), (43, 40)], 2.4, mode='erase', profile='taper', dry=0.0)
    a.stroke([(60, 58), (72, 48), (86, 42)], 5.0, profile='taper', dry=0.2)
    a.stroke([(61, 65), (76, 64), (95, 64)], 5.6, layer='acc', profile='taper', dry=0.1)
    a.stroke([(60, 72), (72, 80), (86, 86)], 5.0, profile='taper', dry=0.2)


def house(a, x, base, w, h, alpha=0.8):
    """A thatched house: a deep roof, a low wall, the dark of its door."""
    a.fill([(x + w * 0.14, base), (x + w * 0.86, base), (x + w * 0.86, base - h * 0.45), (x + w * 0.14, base - h * 0.45)],
           alpha=alpha * 0.6, rough=0.3)
    a.fill([(x, base - h * 0.36), (x + w * 0.24, base - h), (x + w * 0.76, base - h), (x + w, base - h * 0.36)], alpha=alpha,
           rough=0.6, grain=0.3)
    a.stroke([(x + w * 0.2, base - h), (x + w * 0.8, base - h)], h * 0.09, alpha=alpha, profile='even', dry=0.2)
    a.fill([(x + w * 0.42, base), (x + w * 0.58, base), (x + w * 0.58, base - h * 0.32), (x + w * 0.42, base - h * 0.32)],
           mode='erase', rough=0.2)


@pic('head_talk', 'header')
def h_talk(a):
    # a village at dusk: thatched houses, and two people talking over a fire
    ridge(a, 40, 9, 0.22, 31, x0=120, x1=420, depth=14)
    house(a, 180, 66, 62, 40, alpha=0.6)
    house(a, 246, 60, 44, 27, alpha=0.42)
    house(a, 352, 66, 66, 44, alpha=0.62)
    for x, side in ((300, 1), (338, -1)):
        a.fill([(x - 9, 68), (x + 9, 68), (x + 6, 50), (x + 1, 45), (x - 5, 50)], alpha=0.98, rough=0.3)
        a.disc(x + side * 1.5, 40, 4.6, alpha=0.98, soft=0.3)
    flame(a, 319, 67, 13, layer='acc', alpha=1.0)
    for k in range(3):
        a.ring(319 + k * 3, 42 - k * 11, 4 + k * 1.8, 1.6, alpha=0.4, sweep=0.65, start=0.15 + 0.2 * k)
    a.stroke([(120, 70), (420, 68)], 3.0, profile='taper', dry=0.6, alpha=0.7)
    a.fade_x(130, 230)


# ================================================================================================
# Baking
# ================================================================================================

SIZES = {'icon': (ICON, ICON, ICON / 100.0), 'header': (HEAD_W, HEAD_H, 1.0), 'scene': (SCENE_W, SCENE_H, 1.0)}


def paint(name):
    fn, kind, size = PICTURES[name]
    w, h, unit = SIZES[kind]
    if size:
        w, h = size
    seed = sum(ord(c) * (i + 1) for i, c in enumerate(name)) & 0xFFFF
    a = Art(w, h, unit, seed)
    fn(a)
    ink, acc = a.finish()
    return kind, ink, acc


def quantise(ink, acc):
    """One byte a pixel: 5 bits of ink, 3 of accent."""
    i5 = np.clip(np.round(ink * 31.0), 0, 31).astype(np.uint8)
    a3 = np.clip(np.round(acc * 7.0), 0, 7).astype(np.uint8)
    return (i5 << 3) | a3


def runs(data):
    """(count, value) pairs, a count at most 255."""
    out = bytearray()
    flat = data.ravel()
    i, n = 0, len(flat)
    while i < n:
        v = flat[i]
        j = i + 1
        while j < n and j - i < 255 and flat[j] == v:
            j += 1
        out += bytes((j - i, int(v)))
        i = j
    return bytes(out)


def decode(q):
    """The byte back to ink and accent (as the mod reads it)."""
    return (q >> 3).astype(np.float32) / 31.0, (q & 7).astype(np.float32) / 7.0


PAPER = np.array([242, 233, 216], np.float32)  # bannerart::kPaper (MenuInk.h kPaper), near enough for the sheet
VERMILION = np.array([206, 52, 36], np.float32)
PANEL = np.array([22, 14, 12], np.float32)


def shade(q, bg=PANEL):
    ink, acc = decode(q)
    col = bg[None, None, :] * (1 - ink[..., None]) + PAPER * ink[..., None]
    col = col * (1 - acc[..., None]) + VERMILION * acc[..., None]
    return Image.fromarray(np.clip(col, 0, 255).astype(np.uint8), 'RGB')


def shrink(q, size):
    """As MenuArt.h Scaled does: premultiplied, area-averaged to `size` (square)."""
    ink, acc = decode(q)
    h, w = q.shape
    out = []
    for layer in (ink, acc):
        img = Image.fromarray((layer * 255).astype(np.uint8), 'L').resize((size, size * h // w), Image.BOX)
        out.append(np.asarray(img, np.float32) / 255.0)
    return out


def sheet(baked, out_dir):
    from PIL import ImageFont
    font_path = os.path.join(os.environ.get('WINDIR', r'C:\Windows'), 'Fonts', 'segoeui.ttf')
    font = ImageFont.truetype(font_path, 13) if os.path.exists(font_path) else None
    icons = [n for n in baked if baked[n][0] == 'icon']
    wides = [n for n in baked if baked[n][0] != 'icon']
    cols = 8
    cell_w, cell_h = 150, 150
    rows = (len(icons) + cols - 1) // cols
    wide_h = sum(baked[n][1].shape[0] + 26 for n in wides)
    W = max(cols * cell_w, max([baked[n][1].shape[1] for n in wides] + [0]) + 20)
    img = Image.new('RGB', (W, rows * cell_h + wide_h + 20), tuple(int(v) for v in PANEL))
    d = ImageDraw.Draw(img)
    for i, n in enumerate(icons):
        q = baked[n][1]
        x, y = (i % cols) * cell_w + 6, (i // cols) * cell_h + 4
        img.paste(shade(q), (x, y))
        for k, s in enumerate((40, 22)):
            ink, acc = shrink(q, s)
            col = PANEL * (1 - ink[..., None]) + PAPER * ink[..., None]
            col = col * (1 - acc[..., None]) + VERMILION * acc[..., None]
            img.paste(Image.fromarray(np.clip(col, 0, 255).astype(np.uint8), 'RGB'), (x + 100, y + 4 + k * 50))
        d.text((x, y + 100), n, fill=(220, 200, 170), font=font)
    y = rows * cell_h + 10
    for n in wides:
        q = baked[n][1]
        d.text((10, y), n, fill=(220, 200, 170), font=font)
        img.paste(shade(q), (10, y + 18))
        y += q.shape[0] + 26
    os.makedirs(out_dir, exist_ok=True)
    path = os.path.join(out_dir, 'menu-art-sheet.png')
    img.save(path)
    return path


def read_header():
    """The pictures MenuArtData.h holds now: name -> (kind, their bytes as an image)."""
    with open(HEADER, encoding='utf-8') as f:
        text = f.read()
    table = re.findall(r'\{"(\w+)", Kind::(\w+), (\d+), (\d+), (\d+), (\d+)\}', text)
    blob = base64.b64decode(''.join(re.findall(r'^    "([A-Za-z0-9+/=]+)",$', text, re.M)))
    out = {}
    for name, kind, w, h, off, size in table:
        r = np.frombuffer(blob, np.uint8, int(size), int(off))
        out[name] = (kind.lower(), np.repeat(r[1::2], r[0::2]).reshape(int(h), int(w)))
    return out


def write_header(baked):
    names = sorted(baked)
    blob = bytearray()
    table = []
    for n in names:
        kind, q = baked[n]
        r = runs(q)
        table.append((n, kind, q.shape[1], q.shape[0], len(blob), len(r)))
        blob += r
    text = base64.b64encode(bytes(blob)).decode('ascii')
    chunks = [text[i:i + 12000] for i in range(0, len(text), 12000)]
    lines = []
    lines.append('#pragma once')
    lines.append('')
    lines.append('// GENERATED by tools/menu_art_bake.py: do not edit (paint there, then run it).')
    lines.append('// The VR menu\'s art (MenuArt.h): the mod\'s own, painted by that script; no game image.')
    lines.append('// Each picture one byte a pixel (5 bits ink, 3 accent) run-length coded as (count, value) pairs,')
    lines.append('// all of them one blob in base64 (kChunks, read in order).')
    lines.append('')
    lines.append('#include <cstdint>')
    lines.append('')
    lines.append('namespace tsv::menuart::data {')
    lines.append('')
    lines.append('enum class Kind : uint8_t { Icon, Header, Scene };')
    lines.append('')
    lines.append('struct Picture {')
    lines.append('    const char* name;')
    lines.append('    Kind kind;')
    lines.append('    uint16_t w, h;')
    lines.append('    uint32_t offset, size;  // its runs in the decoded blob')
    lines.append('};')
    lines.append('')
    lines.append('inline constexpr Picture kPictures[] = {')
    kinds = {'icon': 'Kind::Icon', 'header': 'Kind::Header', 'scene': 'Kind::Scene'}
    for (n, kind, w, h, off, size) in table:
        lines.append('    {"%s", %s, %d, %d, %d, %d},' % (n, kinds[kind], w, h, off, size))
    lines.append('};')
    lines.append('inline constexpr int kPictureCount = static_cast<int>(sizeof(kPictures) / sizeof(kPictures[0]));')
    lines.append('inline constexpr uint32_t kBlobSize = %d;' % len(blob))
    lines.append('')
    lines.append('inline constexpr const char* kChunks[] = {')
    for c in chunks:
        lines.append('    "%s",' % c)
    lines.append('};')
    lines.append('inline constexpr int kChunkCount = static_cast<int>(sizeof(kChunks) / sizeof(kChunks[0]));')
    lines.append('')
    lines.append('}  // namespace tsv::menuart::data')
    lines.append('')
    with open(HEADER, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines))
    return len(blob), len(text)


def main():
    args = sys.argv[1:]
    only = None
    if '--only' in args:
        only = set(args[args.index('--only') + 1].split(','))
    add = set(args[args.index('--add') + 1].split(',')) if '--add' in args else None
    kept = {n: v for n, v in read_header().items() if n in PICTURES and n not in add} if add else {}
    sheet_dir = args[args.index('--sheet') + 1] if '--sheet' in args else None
    baked = {}
    for name in PICTURES:
        if (only and name not in only) or name in kept:
            continue
        kind, ink, acc = paint(name)
        baked[name] = (kind, quantise(ink, acc))
    if sheet_dir:
        print(sheet(baked, sheet_dir))
    if not only:
        baked.update(kept)
        size, text = write_header(baked)
        px = sum(q.size for _, q in baked.values())
        print('%d pictures, %d pixels, %d bytes of runs, %d of base64 -> %s' % (len(baked), px, size, text, HEADER))


if __name__ == '__main__':
    main()
