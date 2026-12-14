# The game's UI in a proper VR window: research and architecture (2026-12-14)

> **Status (2026-12-14):** research and architecture; no code changed. Branch
> `research/vr-ui-window`. Build tasks B to E (section 6) are for parallel agents; B and C start
> from section 1 and 5.

The owner, 2026-12-14: "We need a swarm done on the UI to properly render it in a VR window."

Read with: [FLOATING-UI.md](FLOATING-UI.md) (what ships today, every fix since bout 126),
[UI-AUDIT.md](UI-AUDIT.md) (20 issues, the VR UI target, public guidance and sources),
[GAME-MENU.md](GAME-MENU.md) (the game's screens, the mouse as the menus' input),
`build/housekeeping/captures/UI-DISABLE-RESEARCH.md` (hiding the game's HUD).

Tags: **[trace]** read in the 212 `hud_trace_*.log` files of 2026-12-10
(`D:/TsushimaVR-recordings/hud_traces-2026-12-10`); **[log]** the game log of 2026-12-14 14:08;
**[code]** read on `test/beta` 7f8abc7c; **[guess]** not checked.

---

## 1. Key findings (for agents B and C first)

1. **The UI is drawn in one pass, into the game's own image, at the game's output size**, with
   standard "over" blends: premultiplied quads (`ONE / INV_SRC_ALPHA`, alpha the same) and
   straight-alpha text runs (`SRC_ALPHA / INV_SRC_ALPHA`, alpha the same) [trace]. That means
   **the UI can be redirected into a transparent texture of our own and comes out as an exact
   premultiplied layer**, colour and alpha, with no guessing (section 2.3). Today the HUD is
   recovered from "after minus before" with heuristics (washes, tints, grey fits, dark rules,
   card seams) because one difference cannot give both colour and alpha.
2. **The owner's setup draws the UI at 2688 x 2880** (`resolution.txt` = `eye`, Quest 3 through
   Virtual Desktop) [log: `hud split: the UI pass draws into ... (2688x2880 format 28, the game's
   own target ...)`]. The game lays its UI out for that 0.93:1 frame. At 2560 x 1440 (no
   `resolution.txt`) it is 16:9. Everything below must take the size and shape from the UI
   target, never assume 16:9.
3. **Today's floating screen is the right eye's swapchain** (`HeadTracking.cpp ScreenLayer`:
   `quad->subImage.swapchain = g_eyeSwapchain[1]`, 2688 x 2880): the game image is blitted
   into the eye's buffer and shown on the cylinder. So the screen has no resolution of its own,
   is resampled twice, and while it is up there is no projection layer (the black surround is
   forced, not chosen). **Task C gives the screen its own swapchain.**
4. **Today's HUD image is squeezed**: one swapchain of the eye's shape, at most 1600 wide
   (`HudLayer.cpp Create`: `g_width = eyeWidth > 1600 ? 1600 : eyeWidth`, one mip), into which
   the whole UI image is drawn; the quads show rectangles of it (UI-AUDIT I-8).
5. **Per eye:** the HUD and the menus are screen-space: the same pixels in every image. Only the
   world-space markers (interact prompts, the objective's marker, awareness meters) differ per
   eye. Under AER each image has its own UI pass for one eye's camera; under native stereo part B
   the render half (UI pass and present included) runs twice a tick, so there are two identical
   UI passes a tick (`SyncStereo.h`: "two presents per tick") [code]. **A window layer is a
   single texture placed in the room**, so both eyes see it at its own depth: no double image by
   construction. The per-eye path is only needed for the world-space markers (`WorldUi.h`,
   exists).
6. **Input for the game's menus does not exist yet in VR** beyond the pad (ViGEm: sticks, A, B,
   LB/RB). The PC port's menus follow the mouse (`GetPhysicalCursorPos`, raw input; GAME-MENU.md
   section 4), so a laser on the window moved to the game's cursor is the way (task D). The
   mod's own menus already have lasers and a flat-panel ray hit (`game/VrMenu.h HitPanel`,
   `xr/MenuPanelLayer`).

---

## 2. How the game draws its UI

### 2.1 The frame's order [trace]

One frame of `hud_trace_13003656.log` (frame 3509, 2560 x 1440 then):

| Step | Target | What |
|---|---|---|
| Scene, post-processing | the game's own image **T**, `R8G8B8A8_UNORM` (format 28), output size; others `R16G16B16A16_FLOAT` (61), `R10G10B10A2` (10) | thousands of draws, the main depth (D32S8, cleared depth and stencil) |
| **UI pass** | **T** with the **UI depth** (D32S8, output size, cleared depth only) | bound three times a frame (once with the scene's depth, twice with the UI depth), cleared once, then on another thread about 20 to 50 draws, viewport = all of T: |
| | | `DRAW indexed 6 x 1 ... blend 1 2 6 1 / 2 6 1 / F`: quads, **premultiplied over** (colour `ONE, INV_SRC_ALPHA, ADD`; alpha `ONE, INV_SRC_ALPHA, ADD`; mask RGBA) |
| | | `DRAW 84..258 x 1 ... blend 1 5 6 1 / 5 6 1 / F`: text runs (non-indexed triangle lists), **straight-alpha over** (colour `SRC_ALPHA, INV_SRC_ALPHA`; alpha `SRC_ALPHA, INV_SRC_ALPHA`) |
| Final pass | T as a texture (barrier `RENDER_TARGET -> PIXEL/NON_PIXEL_SHADER_RESOURCE` 0x4 -> 0xC0), one full-screen triangle, blend off, into another output-size format-28 target | the game's last full-screen pass (brightness / sharpening [guess]) |
| To the swapchain | the swapchain's buffer, no depth, 4 to 5 quads, blend off (`0 2 1 1`) | the window's image |

(D3D12 numbers: blend 1 ZERO, 2 ONE, 5 SRC_ALPHA, 6 INV_SRC_ALPHA; op 1 ADD.)

- **Resolution:** the game's output size: 2560 x 1440 by default, 2688 x 2880 with
  `resolution.txt eye` (the owner's) [log]. Not the render size the upscaler starts from.
- **Colour:** T is UNORM, read and written without an sRGB view: the values are display-coded
  (gamma), and the game blends its UI in gamma space [trace: format 28 for every UI bind].
- **Alpha:** T's alpha channel is written by the blends but means nothing to the game (the final
  pass is opaque). The UI's own alpha exists only if the UI is drawn onto a transparent target.
- **Lists:** the pass binds on one list and draws on another thread; on some frames part of the
  UI is on a frame's second list (UI-AUDIT I-6; the 2026-12-14 log: every UI bind "on a frame's
  second list" counted in some seconds).
- **What else is in the pass:** the cutscene letterbox and the subtitles' boxes (black over the
  scene), the low-health vignette (red, full screen, on a fourth bind), the area banner's veil;
  the menus, the map, the loading screens and their backgrounds [FLOATING-UI.md, inferred from
  the pairs; the blend mix of menu frames: section 2.2].

### 2.2 The blend mix across all 212 traces

(Filled in below from the traces' DRAW lines on lists after a UI bind: which blends the UI pass
uses, and whether any draw is opaque or not an "over". This decides how much of the redirect in
2.3 needs twin pipelines.)

PENDING-TALLY

### 2.3 Why a redirect gives an exact UI layer

"Over" is associative. Drawing the pass's draws `d1 .. dn` onto T gives
`T' = dn over (... over (d1 over T))` = `(dn over ... over d1 over 0) over T` = `L over T`, where
`L` is the same draws onto a texture cleared to transparent black (0, 0, 0, 0), **provided each
draw's alpha is accumulated as `a_src + (1 - a_src) a_dst`**. Then:

- **Premultiplied quads** (`ONE, INV_SRC_ALPHA` on colour and alpha): exactly that. L is right.
- **Straight-alpha text** (`SRC_ALPHA, INV_SRC_ALPHA` on alpha too): the alpha written is
  `a^2 + (1 - a) a_dst`, short of `a` at antialiased edges (a = 0.5 gives 0.25). The colour is
  right (premultiplied `a c`). Fix: a **twin pipeline** with the alpha blend set to
  `ONE, INV_SRC_ALPHA`, swapped in only while drawing into L. Without twins the edges of text
  over a bright scene look a little thin; inside the glyphs (a = 1) it is exact.
- **Opaque draws** (blend off), if any: write the shader's alpha, which may be 0. A twin with the
  alpha forced to 1 (alpha blend `BLEND_FACTOR, ZERO` and `OMSetBlendFactor(1,1,1,1)`, or a write
  mask) fixes it. Section 2.2 says whether any exist.

The window and everything after the pass still see `T'`: at the pass's end one full-screen
triangle draws L over T (premultiplied over: the same `ONE, INV_SRC_ALPHA`), bit-for-bit the same
up to rounding (8-bit L: the composite of an 8-bit premultiplied layer differs from the game's
own by at most 1 to 2 codes at soft edges; an `R16G16B16A16_FLOAT` L removes even that).

What it buys:

- **The HUD's quads, the window and the world UI get the UI's true colour and alpha.** The
  heuristics in `HudLayout.h` / `shaders/hud.hlsl` that exist only to recover alpha (MaskPixel,
  FitWash, TintKeep, FitNeutral, DarkOwn's alpha part) are no longer needed for extraction; what
  is left is content choice (drop the letterbox's black, keep the red vignette out of the HUD).
- **The clean world comes free:** T before the composite is the world without the UI (today's
  "before" copy), so the eyes need no extra copy; the copy happens only to keep it.
- **Cost:** about the same as today's two copies (one composite draw plus at most one copy),
  fewer full-image copies at present (section 5).

Risk, and why it needs its own switch: it **changes the game's command list** (the UI target's
RTV swapped for ours, pipelines swapped for twins, a draw added). Today's split only adds copies
and barriers around the game's own state. A UI shader that reads T itself (a menu's blur of the
scene sampled from T) would read T without the earlier UI draws: harmless for a blur of the
scene, wrong only for UI that samples UI drawn before it [guess: not seen in the trace, where no
UI draw is FULLSCREEN in play]. The menus' frames need a trace before C uses L for them (C uses
the composite for menus anyway: section 3).

### 2.4 How the mod captures it today [code]

| Piece | What | File |
|---|---|---|
| The split | read-only hooks on the game's lists find the UI depth's clear and T bound with it; T is copied **before** the first UI draw and **after** the pass (barrier or `Close`), into a ring; at present the pair goes to the capture slot | `render/HudSplit.*`, `HudSplitRules.h`, `FrameCapture.cpp` |
| The clean world | the eyes get "before" (no UI) when the image is the head's view | `HudSplitRules.h CleanWorld` |
| The HUD | `shaders/hud.hlsl` turns after minus before into a premultiplied image with heuristics, drawn into one 1600-wide swapchain of the eye's shape; up to 9 quads show rectangles of it, lazily following the head | `xr/HudLayer.cpp`, `xr/HudLayout.h` |
| The world UI | out of a fight the same shader draws the UI pixels not on a quad back into each eye; under native stereo moved by a fixed 2 m disparity | `xr/WorldUi.h`, `hudlayer::RecordEyes` |
| The screen | menus, map, loading, cutscenes, and the "game waits" cards: the composite (after) image blitted into **the right eye's swapchain**, shown on a world-fixed cylinder (62 deg at 2.2 m, 10 deg low, glides back) with nothing else | `xr/FloatingUi.h`, `HeadTracking.cpp ScreenLayer`, `xr/FlatUi.h` |
| Before or after the UI pass | both: "before" for the eyes, "after" for the screen and (as after minus before) the HUD | |
| Per eye, AER | each image has its pair (its own UI pass); the eye pass uses the image's own pair | |
| Per eye, native stereo | each render presents and has its pair; the left and right UI passes are the same screen UI | |

---

## 3. The VR window: what goes where

PENDING-SECTION-3

## 4. Input in the window

PENDING-SECTION-4

## 5. Performance

PENDING-SECTION-5

## 6. Build tasks for parallel agents

PENDING-SECTION-6
