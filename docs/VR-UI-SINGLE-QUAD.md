# One flat HUD quad: research and numbers (2026-12-16)

> **Status:** research + diagnostics only (branch `research/vr-ui-single-quad`). The build is
> `feat/vr-ui-single-quad` (another agent). Nothing here changes what the player sees.

The owner, 2026-12-16: "We need to iron out the UI. I believe we concept-built off CP2077's UI (the
cyberpunk-vr-port HUD quad pattern, MIT, credited in the README) and right now it looks like it
uses 2 quads curved in front of the user. Perhaps we should use one instead and make it flat for
now. The issue: the UI is generally cut off in a janky manner, or swapped incorrectly, or doesn't
fit. Perhaps pull the headset's resolution first and then build the UI appropriately. The follow
feature works correctly."

Tags: **[log]** the game log of 2026-12-15 15:43 (`tsushimavr.log`; also `.1.log` 14:41);
**[code]** `test/beta` 6abd2d7c; **[rec]** a frame of a bout recording; **[calc]** computed here
(the formulas are in `src/xr/HudLayout.h`, checked by hud_layout_selftest); **[guess]** not checked.

---

## 0. The numbers (Quest 3 through Virtual Desktop)

| What | Value | Source |
|---|---|---|
| Runtime's recommended eye size | **2688 x 2880** | [log] `resolution: the headset: Meta Quest 3 (VirtualDesktopXR), 2688x2880 an eye` |
| Left eye's field (XrFovf, radians) | L -0.942, R +0.698, D -0.960, U +0.768 = **L 54.0, R 40.0, D 55.0, U 44.0 deg** (94 x 99 deg an eye) | [log] `xr: view0 ... fov=(-0.942,0.698,-0.960,0.768)` |
| Both eyes together | tan 1.376 each side, **108 deg across**, tan 1.428 / 0.966 down / up | [log] `the eyes cover tan 1.376 across and 1.428 up and down`, `the eyes' 108` |
| Eye-buffer density | 1213 px a tangent = **21.2 px/deg** in the middle (the panel is about 25 ppd: VD supersamples a little) | [log] `the eye's own density 1213 x 1203 pixels a tangent` |
| The game's UI target | **2688 x 2880 (0.933:1)**, the game's own image, format 28 | [log] `hud split: the UI pass draws into ... (2688x2880 format 28, the game's own target ...)` |
| HUD swapchain | `old`: 1600 x 1714, 1 level. `sharp`: drawn at 2688 x 2880 with 6 mips, filtered to the runtime's 1600 x 1714 | [log] `hud: layer ready 1600x1714`; `VrUi.h SharpHudImage` [code] |
| Widest flat 16:9 quad, corners within 35 deg | **62.8 deg** (1.71 x 0.96 m at 1.4 m) | [calc] `FlatWidthForCorner(35, 9/16)` |
| Widest flat eye-shaped (0.933:1) quad, corners within 35 deg | **51.1 deg wide, 54.5 deg tall** (1.34 x 1.43 m at 1.4 m) | [calc] `FlatWidthForCorner(35, 2880/2688)` |
| The game's small text | 18 to 22 px of 1440 at 16:9 = **0.70 to 0.86 % of the image's width** (bout 257, "MAP AND JOURNAL NOW AVAILABLE", 22 px cap height) | [rec] bout257_part1.mp4 at 290 s |
| That text on a 62.8 deg quad | **0.49 to 0.60 deg** in the middle (10 to 13 eye px); less towards the edges | [calc] `FlatFeatureDeg` |
| Width for 0.6 deg at 22 px | 62.7 deg; at 18 px: 73.6 deg | [calc] `FlatWidthForFeature` |
| Source density at 62.8 deg | 2688 / 62.8 = 43 px/deg = 2x the display: keep the mip chain (sharp) | [calc] |

**What this means:** a single flat 16:9 quad about 60 to 63 deg wide is the limit. It keeps the
corners 35 deg in, and the game's normal text is at or just under 0.6 deg. The game's **whole
0.93:1 UI image** on one quad doesn't fit: at 51 deg wide (the corner limit) the same text is
0.47 deg. At 63 deg wide it is 67 deg tall, with corners 42 deg out. So the single quad has to
show a **16:9-shaped (or smaller) source**, not the whole tall image (section 4).

### Formulas for other headsets

With the runtime's eye size `W x H`, the eye's tangents `l, r, u, d` (XrFovf, `tan(angle)`), and a
flat quad centred on the gaze, `w` deg wide, aspect `a = height / width`:

- the eye's density in its middle: `ppd = W / (r - l) * pi / 180`
- corner off-centre: `corner = atan(tan(w/2) * sqrt(1 + a^2))`
- the widest quad for a corner limit `c`: `w = 2 atan(tan(c) / sqrt(1 + a^2))`
- a feature that is share `s` of the image's width, at the middle: `deg = atan(2 s tan(w/2))`
- the width for `deg`: `w = 2 atan(tan(deg) / (2 s))`
- the quad's size in metres at distance `D`: `2 D tan(w/2)` by `a` times that
- the source pixels a degree: `imageWidth / w` (over about 1.5x the display's ppd: use mips)

The corner limit and the text size depend only on angles, not on the headset. The headset only
sets the eye's ppd, and with it how many eye pixels the text gets (`deg * ppd`; aim for 10 or more).
A narrower headset (Index 108 deg, Pico 4 105 deg) fits a 60 deg quad the same way.
`hud fit:` in the log (section 5) prints these numbers for whatever headset is attached.

---

## 1. Today's HUD, end to end

### 1.1 Capture (render/HudSplit.cpp, HudSplitRules.h, HudTint.h)

1. The game draws its UI in one pass into its own image **T** (2688 x 2880 under native stereo
   with `resolution.txt eye`; 2560 x 1440 with the desktop 16:9 default), with a separate UI depth
   (D32S8, cleared depth only) [log: `hud split: the UI pass's depth is ... (2688x2880, cleared
   depth only)`; VR-UI-WINDOW.md 2.1].
2. The split copies T **before** the UI pass and **after** it (4 ring slots: `before-UI texture
   0..3 made, 2688x2880`). The HUD is recovered as *after minus before* with a mask (`mask =
   0.03`), the key, the wash fit (`full_layer`) and the hit-tint guard.
3. **The full-screen layer exclusion** (2026-12-15): a one-triangle full-screen draw in the UI
   pass (the low-health vignette, veils) before the HUD's first draw starts no copy; the game's
   image keeps it, and the HUD doesn't get it [log: `hud split: a full-screen layer in the UI pass ...
   kept out of the HUD`; the 1 s line: `87 full-screen layers in the UI pass kept out of the
   HUD`].
4. "Clean world": the eyes get the image **without** the UI, and only the regions the quads don't
   show get the UI back (`shaders/hud.hlsl`, `mask.w`: the eyes' pass draws `1 - where`).

### 1.2 The HUD image (xr/HudLayer.cpp, shaders/hud.hlsl, xr/VrUi.h R6)

- One swapchain. `hud.hlsl` draws the whole UI image onto it with **one full-screen triangle,
  u to x and v to y, row 0 at the top, no flip** (HudLayout.h `SourceRect` comment) [code].
- `old`: the eye's shape, 1600 wide at most: **1600 x 1714**, 1 level (`OldHudImage`).
- `sharp` (R6): drawn at the game's size (2688 x 2880) into a texture of the mod's with a 6-level
  chain, then filtered into the runtime's 1600 x 1714 at `lod` = log2(2688/1600) = 0.75
  (`SharpHudImage`) [code]. The log from the 14:41 run shows an earlier sharp form: `layer ready
  2688x2880 ... levels=6` [log].
- The shader also keeps only the pixels inside the parts' rectangles (`PartAlpha`, feather 0.012),
  and the eyes' pass shows the rest. **A rectangle that doesn't match where the game drew is the
  bug**: inside goes to a quad, outside stays in the eyes at the lens rim.

### 1.3 The quads (HudLayer.cpp `Layers`)

**All flat `XrCompositionLayerQuad`s, none curved.** With `layout = 1` (the default), 5 to 9 of
them. Each is turned to face the eyes at its own yaw and pitch, so a row of them looks like a bent
strip ("2 quads curved": the bottom row and the top row):

| Quad | Source (u, v of the image) | Measured on | Placed |
|---|---|---|---|
| bottom left | 0.00-0.32, 0.66-1.00 | 16:9 bouts 202 / 257 | row `bottom` -27 deg, yaw from u |
| bottom right | 0.68-1.00, 0.72-1.00 | 16:9 bout 257 | row below |
| top left | 0.00-0.32, 0.00-0.25 | 16:9 | row `top` +2 deg (capped by `hud_up` 6) |
| top right | 0.68-1.00, 0.00-0.25 | 16:9 | row above |
| subtitles | 0.32-0.68, 0.80-1.00 | 16:9 | own quad, 15 deg under the horizon (R10) |
| prompt line | 0.35-0.65, 0.55-0.66 | 16:9 bout 202 | row below, in a fight while low/downed |
| banner | 0.65-1.00, 0.36-0.72 | 16:9 bout 257 | 18 deg right, 25 % size |
| pop-ups | 0.32-0.68, 0.14-0.32 | 16:9 bout 257 | shrunk to 25 %, up to `up_max` |
| card | 0.14-0.86, 0.25-0.97 | 16:9 bout 266 | 55 %, while a card is seen |

- Size: `hud_size` 52 deg for the whole image's width (vr_ui.txt; hud.txt's `size` 46). Distance
  1.4 m. Height = width x `ImageAspect(tanH, tanV)` = width x 1.428/1.376 = **1.038**, not 9/16
  [log: `hud: settings distance=1.40 m size=52 deg ... tilt=-6 deg follow_pitch=0 layout=parts`].
- Follow (keep it): vr_ui.txt R1 to R5: body-follow, yaw only, a dashboard under the horizon,
  comes round past 45 deg or after 6 s, in a fight only past 70 deg, no quad over 6 deg up [log:
  `hud: vr_ui.txt ON: the HUD follows the body (yaw only ...) (turn 45 deg, settle 6.0 s, in a fight
  only past 70 deg), the game's image 52 deg wide, no quad over 6 deg above the horizon`]. The
  anchor is `hud::Anchor`. 178 + 134 + 127 + 79 glides in the 2026-12-15 logs.
- `layout = 0` already exists: **one flat quad of the whole image** (`hud::Place`, rect 0..1),
  with the shader keeping a `band` (0.24) along each side.

### 1.4 Where each of the owner's symptoms comes from

1. **"Cut off"**: the parts' rectangles were measured on 16:9 images and are used as fractions of
   the 0.93:1 image. Wherever the game's element crosses a rectangle's edge, the part inside is on
   a quad and the part outside is in the eyes at the lens rim (or hidden by clean world). The UI's
   map (`hud: the UI's map: the <part> part ... cuts UI in two along its <edge> edge`) was built
   to measure exactly this, but **no headset run has logged it yet**: 0 `UI's map` lines in
   `tsushimavr.log` and `.1` to `.10.log` (all 2026-12-15, the last 17:15). The swarm build came
   after them.
2. **"Swapped"**: the middle rectangles (banner v 0.36-0.72, pop-ups v 0.14-0.32, prompt line v
   0.55-0.66, card) point at places where the 16:9 layout had those elements. On the tall image the
   game puts them elsewhere (section 3), so the banner's quad, 18 deg to the right, can show part
   of the card or the prompt, and the pop-up quad shows whatever crosses v 0.14-0.32. Each quad is
   then *placed* by its 16:9 v (`PartPitch` uses `aspect` 1.038 but the 16:9 row centres 0.85 and
   0.125), so the rows' vertical spacing is about 1.85x what was designed. Also the earlier "split
   in half and flipped" with `hud_texture sharp`: fixed by `SourceRect` on 2026-12-15 [code
   comment].
3. **"Doesn't fit"**: the whole image is 52 deg wide x 54 deg tall (aspect 1.038) on the quads'
   scale. The top row sits 2 to 6 deg up and the bottom row 27 deg down; the corners' content lands
   36 to 40 deg off-centre with the head level. Pop-ups and cards are shrunk to 25 to 55 % and
   their text is under 0.3 deg.

---

## 2. The headset as the basis

From `xrEnumerateViewConfigurationViews` (`HeadTracking.cpp CreateSwapchain`) the mod takes only
`recommendedImageRect*`. **New log line** `xr: view N: recommended WxH (max WxH), samples` prints
the max size too. The eye's fields come from `xrLocateViews` (`view0 ... fov=`). The mod already
writes both into `resolution.txt`'s record (HeadsetResolution.h `Eye`). **New log line** `hud fit:`
prints the angles, ppd and the single quad's limits for whatever headset is attached.

Quest 3 numbers: section 0. The ones that decide the quad:
- The binocular field is 108 deg, but **comfort, not the field, is the limit**. Corners within 35
  deg (UI-AUDIT 3.4, the owner's rule) keep everything in the lenses' sharp middle and readable
  with a glance and no head turn.
- 21 px/deg in the eye buffer: 0.6 deg text = 13 eye pixels; 0.5 deg = 10.6. Below about 0.45 deg
  (under 10 px) the game's thin font breaks up.

---

## 3. Where the game puts its HUD in the tall image

**Measured so far (no headset UI map yet):**
- The menu at 2688 x 2880 (bout 346 at 600 s, the window shown 1:1 on the 2560 x 1440 desktop, so
  only the top 1316 rows are visible) [rec]: the map's tab bar "MAP JOURNAL GEAR TECHNIQUES
  COLLECTIONS OPTIONS" spans about 0.49 of the image's width, with text about 20 px tall. That is
  the same share and size as at 2560 x 1440. "GUIDING WIND TARGET" starts at u 0.01, "EXIT" is
  near u 0.95. **The game scales its UI by the width (fit-width), and uses the full width.** The
  tab bar is at v 0.124 (row 358). That's neither a 16:9 box centred in the image (it would start
  at v 0.24) nor the top-anchored 16:9 position (about row 150). The menu spreads into the extra
  height in its own way.
- In play, the window shows the clean world (no HUD), so the recordings can't show the HUD's
  layout: the headset map is needed.

**What to expect [guess, to be confirmed by the map]:** fit-width means the HUD corners keep their
16:9 size in pixels, anchored to the tall image's corners. That puts the top row in about the top
14 % of the image and the bottom row in the bottom 14 %, with **a hollow middle of about 0.15 to
0.85 of the height**: pop-ups, the prompt line and cards are centred. The 16:9 rectangles then
cover the wrong rows by up to 0.3 of the height (bottom left v 0.66-1.00 is 979 rows tall and
takes in the prompt and card areas).

**Can the game be made to lay its UI out at 16:9?**
- The PC game has **no safe-zone or general HUD-scale setting**. Its HUD scaling only narrows the
  HUD on ultrawide (wider than 16:9) screens [code: HudLayout.h header; UI-DISABLE-RESEARCH.md].
  Nothing narrows it for a taller-than-16:9 image. (Check Options > Display / Interface once in the
  headset for a text-size or HUD-size entry; none is known.)
- The UI target is the game's output (the eye image), so a 16:9 output (`resolution.txt` off)
  would bring back 16:9 UI but costs native stereo its eye-shaped frustum (HEADSET-RESOLUTION.md:
  widened frustum, fewer pixels in the eye). **Not acceptable.**
- The redirect in VR-UI-WINDOW.md 2.3 (the UI pass drawn into a transparent target of the mod's
  own) could be given a 16:9 target with the pass's viewport set to 16:9. But the game lays its UI
  out from its output size, not from the viewport, so the layout would stay tall and be squeezed.
  It would need the game's UI layout size (unknown address) [guess]. **Later, not for the beta.**
- So: **take the game's tall layout as it is and crop on our side.** Fit-width keeps every element
  at its 16:9 pixel size, so cropping out the empty middle rows gives a clean 16:9-like image.

---

## 4. Recommendation for the single flat quad

1. **One flat `XrCompositionLayerQuad`**, alpha-blended (`BLEND_TEXTURE_SOURCE_ALPHA`, the HUD's
   premultiplied image as today). Clean world off for everything the quad shows. The eyes keep only
   the world-space prompts and markers (WorldUi.h), as now.
2. **Its image: a 16:9 composite of the UI image, built by the HUD shader**, not a sub-rect
   (one swapchain, about **2688 x 1512**, mips as `sharp`):
   - rows `0 .. gapTop` of the UI image to the top of the composite, 1:1;
   - rows `gapBottom .. 1` to the bottom, 1:1;
   - the hollow middle (`gapTop .. gapBottom`, from `hud: the UI's box ... empty rows v a-b`) left
     out, so the seam is in rows with no UI. Elements stay whole and undistorted, and nothing is
     cut or swapped.
   - Pop-ups, the prompt line and cards may be in the middle rows (the "UI ever" box says). The
     composite has spare height (1512 minus the two bands): fill it with the image's middle rows
     around v 0.5, 1:1, so the seams sit in the empty rows on either side of them. All on the
     **same** quad, never on separate quads.
   - Until the map is logged (or when it finds no gap): show the **whole image, undistorted**
     (source rect 0..1, quad 51 deg wide x 54.5 deg tall, section 0). Never 16:9 fractions,
     never a vertical squeeze.
   - With a 16:9 UI image (no `resolution.txt`), the composite is the image itself.
3. **Size: 60 deg wide** (`hud_size`; 62.8 max for 35 deg corners). That is **1.62 x 0.91 m at
   1.4 m**, and the game's 22 px text is 0.58 deg. Distance 1.4 m (keep; at 2 m it is the same
   angle and only parallax with the hands changes).
4. **Placement: its middle on the horizon line of the body's yaw** (pitch 0, no tilt, or at most
   -5 deg). The corners then stay 35 deg from a level gaze. The old -27 deg dashboard row pushed
   the bottom corners to 40+ deg. **Follow: keep the existing body-follow** (`hud::Anchor` with
   vr_ui.txt's turn 45 / settle 6 s / fight 70). The owner says it works.
5. **The empty middle:** the composite is transparent where the game drew no UI (the HUD split
   gives alpha 0 there), so the world shows through. Nothing extra is needed. Keep a **clear
   centre**: no UI in the middle 30 x 20 deg except the game's own centred pop-ups and cards,
   which come and go.
6. **The game's settings:** HUD scaling at its default (16:9 behaviour); there is no safe-zone or
   size setting to use. Subtitles stay on their own quad (R10), which already works.
7. Drop the parts' 16:9 rectangles, the banner/pop-up/card quads and their seam heuristics for this
   path (`layout = 2` or similar). `layout = 1` stays as the fallback until the headset agrees.

---

## 5. Diagnostics added (this branch)

| Where | Line | Word |
|---|---|---|
| HeadTracking.cpp `CreateSwapchain` | `xr: view N: recommended WxH (max WxH), samples S (max M)` | always, once |
| HeadsetResolutionGame.cpp `SetEyeFov` | `hud fit: the left eye L R U D deg, P eye pixels a degree in the middle; one flat quad within 35 deg corners: 16:9 W deg wide (text of 22 px of 1440 at X deg, 18 px at Y), the eye's shape E deg wide; 0.6 deg for 22 px text needs Z deg` | always, once a start |
| HudLayer.cpp `MapUi` (every 30 s with `ui_map`, on by default) | `hud: the UI's box (UI at least 20% of the time): u a-b v c-d, its empty rows v e-f; UI ever: ...` | `ui_map` (default 1) |
| same | `hud: the UI's full map (32x36 cells, one a character ...)` | `ui_map_full = 1` in hud.txt |

The math (`MapBox`, `MapTextFull`, `FlatCornerDeg`, `FlatWidthForCorner`, `FlatFeatureDeg`,
`FlatWidthForFeature`) is in `src/xr/HudLayout.h`, checked by `hud_layout_selftest`.

### The one headset run that answers section 3

1. Put `ui_map_full = 1` in hud.txt (alongside the defaults; the map is on by default).
2. Play about 3 minutes in the open world with: a fight (health, Resolve, the tools), a new area
   (the area's name pop-up), an item pickup or level-up card, low health (the prompt line), and
   subtitles (talk to someone).
3. Read the log: `hud: the UI's full map`, `hud: the UI's box ... empty rows v a-b` (gives
   `gapTop` / `gapBottom`), `hud: the UI's rows ... left band / middle / right band`, and
   `hud: the UI's map: the <part> part ... cuts UI in two` (the old parts' cuts, for the record);
   `xr: view 0: recommended ... (max ...)` and `hud fit:` once.
