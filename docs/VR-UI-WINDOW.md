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
   straight-alpha text runs (`SRC_ALPHA / INV_SRC_ALPHA`, alpha the same), plus a few additive
   and multiply draws: 95 % of the pass's draws are "over" (section 2.2) [trace]. That means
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

16 of the 212 traces (every 14th file, all taken in play around L3 presses; no menu frames:
see the limit below), 282,281 draws on lists after a UI bind [trace]:

| Draws | Share | Colour blend (src, dst) / alpha blend / mask | What it is | Into a transparent L |
|---|---|---|---|---|
| 184,416 | 65 % | `ONE, INV_SRC_ALPHA` / `ONE, INV_SRC_ALPHA` / RGBA, indexed quads | premultiplied over: panels, icons, bars | **exact** as is |
| 71,022 | 25 % | `SRC_ALPHA, INV_SRC_ALPHA` / `SRC_ALPHA, INV_SRC_ALPHA`, non-indexed lists of 84 to 258 vertices | straight-alpha over: text runs | colour exact; alpha `a^2` at soft edges: **twin** alpha `ONE, INV_SRC_ALPHA` |
| 1,074 | 0.4 % | the same, **one full-screen triangle** | full-screen washes: the hit vignette, veils, fades | the same twin: then an exact translucent sheet in L (content rules decide whether the HUD keeps it) |
| 14,023 | 5 % | `ONE, ONE` / `ONE, ONE` | additive: glows, highlights | colour exact; alpha must not grow (an additive light does not hide what is under it): **twin** alpha `ZERO, ONE` |
| 11,125 | 4 % | `DEST_COLOR, INV_SRC_ALPHA` / `DEST_ALPHA, INV_SRC_ALPHA` | a multiply: `dst * (src + 1 - a)`, a tinted darkening (dark see-through panels) | **not representable** as one over layer (it needs a per-channel transmittance). Twin: colour `ZERO, INV_SRC_ALPHA`, alpha `ONE, INV_SRC_ALPHA` = a black over of alpha a: right for dark panels, loses the tint's colour |
| 378 | 0.1 % | `ONE, INV_SRC_COLOR` / `ONE, INV_SRC_ALPHA` | a screen blend | close enough as is (small) |
| 243 | 0.1 % | blend off, write mask 0 | stencil-only draws (masks) | no colour written: harmless (they need the UI depth/stencil, which stays the game's) |

(D3D12 `D3D12_BLEND`: 1 ZERO, 2 ONE, 4 INV_SRC_COLOR, 5 SRC_ALPHA, 6 INV_SRC_ALPHA, 7 DEST_ALPHA,
9 DEST_COLOR; op 1 ADD.)

**Every blend in the pass is affine in the destination** (`result = X + K * dst` per channel),
so an *exact* layer for all of them is two numbers a pixel: X (the UI's own light, premultiplied)
and K (per-channel transmittance). One over layer (X, alpha) is the case K = 1 - alpha, grey.
95 % of the draws fit that exactly (with twins); the multiply's coloured tint is the only loss.
An exact (X, K) would need the pass drawn twice (onto black and onto white: K = white - black),
or K recovered from today's pair; neither is worth it for 4 % of dark panels. OpenXR layers
blend as over, so (X, alpha) is what a layer can show anyway.

**The limit:** no trace has a menu, the map or a loading screen in it (the traces were taken in
play). Task B's first headset run must take one `hud_trace.txt` with the pause menu and the map
open, and check the same table for them (in particular any blend off with a full write mask:
an opaque picture, which needs a twin with alpha forced to 1).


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
- **Additive draws** (`ONE, ONE`): twin alpha `ZERO, ONE` (light added, nothing hidden). Exact.
- **Multiply draws** (`DEST_COLOR, ...`): twin as a black over (2.2). Exact for black panels,
  loses a coloured tint.
- **Opaque draws** (blend off with colour written): none in play (2.2); if menus have them, a
  twin with the alpha forced to 1 (alpha blend `BLEND_FACTOR, ZERO` with
  `OMSetBlendFactor(1,1,1,1)`).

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
scene, wrong only for UI that samples UI drawn before it [guess: in play the pass's 1,074
full-screen draws are all straight-alpha washes, which do not need to read T; menus not traced]. The menus' frames need a trace before C uses L for them (C uses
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

### 3.1 Three surfaces, one source each

| Surface | Source (per game image) | Layer | Per eye? |
|---|---|---|---|
| **The screen** (menus, map, gear, skills, options, journal, loading, flat cutscenes and dialogue, the death screen, cards and prompts while the game waits) | the **composite** image (the game's own, UI over its background), at the UI's own size | a cylinder (flat quad without `XR_KHR_composition_layer_cylinder`), **its own swapchain** | no: one texture, both eyes |
| **The HUD** in play (health, Resolve, tools, prompts, objective, pick-ups, subtitles, pop-ups, banners, cards) | the **UI layer L** (section 2.3: exact colour and alpha), at the UI's own size | up to 9 quads cut from one swapchain of L's size and shape | no |
| **World-space UI** in play (interact prompts, the objective's marker, awareness meters, the wind's prompts) | each image's own L (AER: that eye's camera; native stereo: each render's) | drawn into the eye images (`WorldUi.h`, exists) | **yes**, and only this |

A layer is one image placed at a distance in the room; the compositor draws it for each eye from
that eye's pose. So the screen and the HUD can never show a double image or a wrong depth: they
are at their layer's depth, as a real screen is. The game's per-eye differences (AER's alternate
images, native stereo's two renders) are invisible in them because the screen-space UI is the
same in every image; only the newest image is used.

### 3.2 Placement by UI type

| UI type | Lock | Where | Exists today |
|---|---|---|---|
| Pause menu, game menu tabs, map, gear, skills, options, journal | **world-locked when opened** (placed in front of the head, yaw only), glides back after 60 deg for 2 s or 0.75 m; reopens where it was within 1 s | cylinder 2.4 m wide at 2.2 m (about 62 deg), its middle 10 deg below the eyes | yes (`FloatingUi.h`) |
| Loading screens, flat cutscenes, dialogue | same screen | same | yes |
| Cards and prompts that wait for the player (modal screens, tutorials, confirm boxes, choices) | same screen, while the game waits | same | yes (`FlatUi.h`, `flat_ui.txt`) |
| Death screen (MissionFail 77) | same screen | same | **no**: it keeps the gameplay camera, stays in play (UI-AUDIT I-3, P1-4) |
| HUD corners (health, Resolve, tools, objective, pick-ups) | **body-locked, lazy, yaw only**: no pitch follow, no glide in a fight | 1.4 m, the bottom row about 26 deg low, the top row 2 deg up | yes, but `follow_pitch` defaults to 1 and it glides in fights (UI-AUDIT I-10, P1-3) |
| Subtitles | lazy, yaw only | 1.4 m, 12 to 15 deg low (UI-AUDIT 3.2) | yes, at 28 deg low |
| The prompt line (heal, revive) | lazy | 20 deg low | yes (in a fight, while low or downed) |
| Pop-ups, side banner, level-up cards | lazy, shrunk | their own quads | yes (heuristic card detection, I-5) |
| Interact prompts, markers | world (in the eyes) | where the game draws them | yes, out of a fight |
| The mod's own VR menu, item banner, debug panel | world-locked panels | 0.8 to 1.2 m | yes (separate layers) |

Nothing is head-locked. Comfort rules as UI-AUDIT 3.4: nothing moves in a fight, every
appearance fades, all quads within 35 deg of the view's middle, about 6 layers in play.

### 3.3 Resolution and sharpness

- **Where the pixels come from:** the game draws its UI at its output size (2560 x 1440, or
  2688 x 2880 with `resolution.txt eye`). That is the highest resolution the UI exists at without
  changing how the game draws (see 3.4). The window must keep it: **no squeeze into the eye's
  swapchain (the screen) or a 1600-wide eye-shaped image (the HUD)**.
- **What the headset shows:** Quest 3 at 2688 x 2880 an eye over tan 1.376 x 1.428 is about 1213
  pixels a tangent [log], **about 21 px/deg in the middle** of the eye buffer. The screen at
  62 deg gets 2688 / 62 = **43 px/deg** from the UI image: twice the display's density. Shown
  without a mip chain or a pre-filter, a 2:1 minification shimmers on thin text and lines (Meta's
  OVROverlay notes: supersampling and mips against flicker on high-contrast edges).
- **So:** the screen's swapchain is either the UI's size with a full mip chain (if the runtime
  uses mips: VDXR unknown, C measures it), or pre-filtered to a set density (`ppd`, default 32
  px/deg: 62 deg -> about 1980 px wide) with a good downsample (a 2x2 box per level, or a
  Lanczos-2 once). The HUD's swapchain: the UI's size and shape, mips, quads cut from it (the
  quads are at 46 deg for the whole image: 2688 / 46 = 58 px/deg, more than enough; the small
  text's problem is its angle, not its pixels: E3).
- **Colour:** L and the composite are display-coded UNORM. The eye blit already maps the game
  image into the chosen swapchain format (`R8G8B8A8_UNORM_SRGB` first, if the runtime offers it);
  the new swapchains must use the same conversion, and for the HUD's premultiplied L the
  conversion is: unpremultiply, decode to linear, premultiply again (a compositor blends in linear
  when the swapchain is sRGB; a premultiplied gamma value decoded as is gives dark fringes on
  antialiased edges).

### 3.4 Higher than the game's output (optional, later)

If text on the screen or the HUD is still soft at the game's output size, the redirect (2.3)
allows drawing the UI pass at k times the size: L and a twin UI depth at k x, the pass's
viewports and scissors scaled while L is bound, the composite into T downsampled. Risks: shaders
that use pixel positions (dithering, a screen-space sample) and glyph atlases that are only as
sharp as their own texture; the stencil clears must be repeated on the twin depth. Only after
2.3 is confirmed in the headset (task B6). The cheaper way to more UI pixels is the game's own
output size (`resolution.txt`), which the owner already runs at the eye's size.

## 4. Input in the window

**Today:** in the game's menus the controllers are a pad (ViGEm): sticks, A confirms, B backs,
LB / RB change tabs, START opens the game menu (via the mod's VR menu's "Game menu" row,
`menu_button.txt`). The mod's own menus have lasers (`xr/MenuPanelLayer`, `game/VrMenu.h
HitPanel` for a flat panel, `VrMainMenu.h Hand`). There is no pointing at the game's screen.

**The proposal (task D): the laser as the game's mouse.** The PC port's menus follow the mouse:
hover lights a row, a click confirms; the map pans with a drag and zooms with the wheel; the exe
imports `GetPhysicalCursorPos`, `ScreenToClient`, `SetCursorPos`, `ShowCursor`, `ClipCursor` and
the raw-input calls, and the UI has mouse listeners (`IS_MOUSE_LISTENER`, `SHOW_MOUSE_CURSOR`)
[static, GAME-MENU.md section 4].

| Controller | While the screen shows a menu, the map or a waiting card |
|---|---|
| Either hand's aim | a laser to the screen; where it meets the cylinder (or quad) is (u, v) on the UI image, mapped to the game window's client pixel; `SetCursorPos` there (the mod runs in the game's process; the window has the focus in VR) |
| Trigger | left click (`SendInput` down on press, up on release: drags work) |
| B | back (the pad's B, as today) |
| Right stick up / down | the mouse wheel on the map (zoom) and in long lists; elsewhere the pad's stick as today |
| Grip held + aim | a left drag (the map's pan) |
| The laser off the screen, or a stick used | the cursor parked off the rows (a hovering mouse holds the selection: MAIN-MENU.md), so the pad works again |

- **Only where it means something:** not during loading, cutscenes or dialogue without a choice
  (`floatui::Why` and `gamemenu` screens say which), never in play.
- **Feedback:** the game draws its own cursor in its UI (`SHOW_MOUSE_CURSOR`), so it shows on
  the screen where the laser points; a dot at the hit and a haptic tick on each click.
- **The mapping:** (u, v) on the image is the UI target's pixel; the client pixel is that times
  client size / UI target size (they differ when the swapchain is forced to the eye's size by
  `resolution.txt`: the window may be smaller than its backbuffer). D must log the cursor it set
  and the game's hover to confirm.
- **Risks to research first (D's first commit is research):** (1) the PC port switches its glyphs
  to the keyboard's when the mouse moves (UI-AUDIT I-18 shows both sets appear): the menus would
  show "ESC" and "Q/E" while the player holds controllers; find the glyph mode's switch (RE) or
  move the mouse only while the trigger or the laser is actively used; (2) raw input: the game may
  read the mouse's moves, not its position, in some screens (the map's drag); `SendInput` relative
  moves cover that; (3) the window must keep the focus (it does in VR; log when it does not).

## 5. Performance: the UI once, not per eye

- **The game's own UI work** is once per image (AER) or twice per tick (native stereo: the two
  renders draw the same screen UI). The mod cannot skip the game's second UI pass without
  writing its lists more; it costs a fraction of a millisecond. The mod's work must not add a
  per-eye cost for the screen or the HUD.
- **Window layers are drawn by the compositor for each eye at the display's rate** (about 0.1 ms
  a layer, Meta), from one texture: the UI is rendered once by construction. Their swapchains are
  written **once per new game image**, not per headset frame, and not per eye.
- **Native stereo:** take the HUD's L from the left render only (the right render's L only while
  the world UI is drawn into the right eye). Half the copies.
- **Copies today at the owner's size** (2688 x 2880 x 4 bytes = 31 MB a full image): the split's
  two copies in the game's list, the slot's copies at present, the HUD shader reading both
  (with about 36 probes and the card seams) into a 1600 x 1714 image, the eyes' world-UI pass, and
  the screen's blit into the eye swapchain. The capture ring holds 8 slots x 2 textures: about
  500 MB of VRAM at this size (FLOATING-UI.md's "240 MB" was at 2560 x 1440).
- **With the redirect:** one composite draw (L over T) and one copy (the clean world, which today
  is the "before" copy) in the game's list; L itself is the HUD's input (no after copy, no
  heuristics' probes). The ring can be 3 entries.
- **Never lower the headset's frame rate, no dynamic caps** (project rule): nothing here skips or
  slows frames; a missing L shows nothing on the HUD (as today's "no pair"), never stalls.

## 6. Build tasks for parallel agents

Each is one agent's branch off `test/beta`. "Exists" marks what is already there.

### (B) UI capture to its own texture: `feat/vr-ui-capture`

Exists: the split's hooks on the game's lists (`render/HudSplit.cpp`: Close, DrawInstanced,
DrawIndexedInstanced, OMSetRenderTargets, ClearDepthStencilView, ExecuteIndirect, Reset,
ResourceBarrier; with `hud_trace.txt` also RSSetViewports, SetPipelineState,
ClearRenderTargetView and the device's CreateGraphicsPipelineState), its rules (`HudSplitRules.h
UiPassBind`, the pass's end at a barrier or Close, `EmptyPassPair`), its ring, its SEH guard and
device checks, and the capture slot's SRVs (`FrameCapture.cpp`). Not there: an exact UI layer.

1. **Twin pipelines** (`CreateGraphicsPipelineState` hook, always on with the switch): for each
   pipeline with one render target of the UI target's format and a D32S8 depth, by its blend
   (section 2.2's table): straight-alpha over -> alpha `ONE, INV_SRC_ALPHA`; additive -> alpha
   `ZERO, ONE`; multiply -> colour `ZERO, INV_SRC_ALPHA`, alpha `ONE, INV_SRC_ALPHA`; blend off
   with colour written -> alpha forced to 1; premultiplied over and mask-0 draws need none. Made at
   creation (the description's bytecode pointers are only valid during the call). Map pipeline ->
   twin. Log the counts by kind; an unknown blend gets no twin and is counted.
2. **The redirect:** when the split's rule finds the UI pass's bind (T with the UI depth), clear
   L (same size, **same format** as T, so the game's pipelines are valid with it) at the frame's
   first UI bind, and bind L instead of T; `SetPipelineState` swaps in a twin while L is bound.
3. **The pass's end** (the split's "after" points: a barrier moving T, or Close): copy T (the
   world without the UI: today's "before"), then draw L over T with one full-screen triangle
   (`ONE, INV_SRC_ALPHA`), so the window and the game's last passes see what they always saw. UI
   on a frame's second list (I-6): clear once a frame, composite at the frame's last pass end.
4. **Hand over:** the capture slot gets L (premultiplied, display-coded) and the clean world, with
   the frame they came from, next to today's pair (`capture::Frame`). Keep the split's pair as the
   fallback (`ui_layer.txt` absent or a fault: exactly today).
5. **Safety:** every inserted command under the split's SEH guard; a fault ends the redirect for
   the session and falls back to the split (log it). The redirect binds L only on lists where the
   split saw the bind; never on the scene's lists.
6. **Later, only after the headset says 1 to 5 work:** `scale=2` (section 3.4).

Switch: **`ui_layer.txt`** (its own file; shipped once seen in the headset, then in
`ShippedDefaults.h`, the launcher's Picture page and the uninstaller). Selftests: a pure header
(`render/UiLayer.h`) with the blend rules (which pipeline gets which twin), the over-associativity
in numbers (each blend kind of 2.2's table onto T vs into L then composited: equal within 1 code
with twins; the a^2 error without), the pass start/end on the replayed frame of
`hud_split_selftest`; a WARP device test drawing both ways. Log: `ui layer: ON (redirect) ...`,
`ui layer: twin pipelines: N (straight-alpha S, opaque O)`, every 10 s `ui layer: in the last 10 s
P passes redirected, C composited, F fell back to the split`.
Files: `render/HudSplit.cpp` (hooks), new `render/UiLayer.h` / `.cpp`, `render/FrameCapture.*`,
`tests/`. Do not touch `xr/` (C and E own it) or `shaders/hud.hlsl` (E owns it).

### (C) The VR window layer, placement and comfort: `feat/vr-ui-layer`

Exists: the screen's placement (`xr/FloatingUi.h`: cylinder, flat fallback, glide, reopen,
drop, `floating_screen.txt`), the flat UI while the game waits (`xr/FlatUi.h`), the HUD's lazy
anchor and the layer budget (`HeadTracking.cpp` frame assembly, `g_maxLayers` 16 on VDXR).

1. **The screen's own swapchain** (C does not need B: the composite "after" image exists today):
   replace `g_eyeSwapchain[1]` in `ScreenLayer` with a swapchain of the UI image's size and shape;
   written once per new game image with the same colour conversion as the eye blit; a mip chain,
   or the `ppd` pre-filter (3.3). Measure both in the headset (text on the map's corners, the
   Options rows): keep the sharper.
2. **Placement per type** (3.2): the death screen (77) on the screen (with UI-AUDIT P1-4's
   game-side half); the menus' state from the game's screens, not the camera (UI-AUDIT I-7, P2-5).
3. **The surround:** black stays the default. With its own swapchain the projection can stay under
   the screen: an experimental `surround = world` in `floating_screen.txt` (the last VR images,
   dimmed, at the pose they were rendered with, so the compositor keeps them still in the room).
4. **The HUD's swapchain** at the UI image's size and shape with mips, replacing the 1600-wide
   eye-shaped one (`HudLayer.cpp Create`), and the quads' rectangles in that image (coordinate with
   E: C owns the swapchain and `Layers`, E owns the parts' rectangles and the shader).
Settings: new numbers in `floating_screen.txt` (`ppd`, `mips`, `surround`), no new switch (it is
the floating UI's own change). Selftests: swapchain size from the image and `ppd`, the aspect from
the UI's size (not 16:9), the surround's rules. Log: `floating ui: the screen's own swapchain
WxH (mips M | ppd P)`.

### (D) Menu input and laser pointer: `feat/vr-ui-input`

Exists: lasers for the mod's menus (`xr/MenuPanelLayer`), a flat-panel ray hit (`game/VrMenu.h
HitPanel`), the pad (ViGEm). Not there: pointing at the game's screen.

1. **Research commit first** (logged probe, no clicks): the cursor's mapping (UI image pixel ->
   client pixel under `resolution.txt`), whether the game takes `SetCursorPos` hover in VR, the
   glyph flip when the mouse moves (I-18), what the map's drag and zoom read (absolute or raw).
2. A pure `xr/ScreenPointer.h`: ray vs the screen's cylinder (and quad), (u, v), the client
   pixel, the parking rule, the trigger's click edges; selftest.
3. The laser and its dot as quads (reuse `MenuPanelLayer`'s laser), only while the screen shows
   a menu, the map or a waiting card; `SetCursorPos` + `SendInput` clicks, wheel and drag
   (section 4); a haptic tick on click.
Switch: **`screen_pointer.txt`**. Log: `screen pointer: ON ...`, each click `screen pointer: click
at (x, y) on <screen>`, every 10 s while used the hits and clicks.

### (E) The HUD layout: `feat/vr-ui-hud` (after B's step 4 lands)

Exists: the parts (`xr/HudLayout.h`: corners, subtitles, prompt line, pop-ups, banner, card,
notice hold), `game_hud.txt` modes, the shader (`shaders/hud.hlsl`).

1. **Read the HUD from L** (exact alpha): keep the content rules (the letterbox's black dropped,
   the red vignette and the hit flash kept out by colour, the card's own quad); the alpha-recovery
   heuristics stay only as the fallback when L is missing.
2. **The owner's shape:** at 2688 x 2880 the game lays its HUD out for a 0.93:1 frame; measure
   where each element is (one frame of L at that size, and one at 2560 x 1440) and make the
   parts' rectangles follow the image's shape, not fractions measured at 16:9.
3. **Text by angle** (`text_deg`, UI-AUDIT I-8, P2-2): small text at about 0.6 deg.
4. **Calm the anchor** (UI-AUDIT I-10, P1-3): `follow_pitch` 0, 45 deg, 6 s, no glide in a fight.
5. **Cards from the game's screens** instead of seams (UI-AUDIT I-5 long term).
Selftests: `hud_layout_selftest` extended (parts by shape, text by angle, the anchor). Log as today
(`hud:`), plus `hud: from the UI layer (exact) | from the pair (fallback)` when it changes.

### Order and overlap

- B and C start now, in parallel (C1 uses today's composite). D can start now (its research
  commit and the ray maths need only `ScreenLayer`'s pose). E starts when B hands L to the slot.
- File owners, to avoid conflicts: B `render/` (HudSplit, UiLayer, FrameCapture); C
  `xr/FloatingUi.h`, `ScreenLayer` and the HUD swapchain in `xr/HudLayer.cpp Create`/`Layers`;
  D new `xr/ScreenPointer.h` and the input side; E `xr/HudLayout.h`, `shaders/hud.hlsl`,
  `HudLayer.cpp Record`.
- Headset test order: C1 (sharper screen, nothing else changes), then B (the window looks the
  same, the HUD's quads exact), then E, then D.

## 7. Sources

- The game's frames: `hud_trace_*.log` (2026-12-10, 212 files, 4.7 GB,
  `D:/TsushimaVR-recordings/hud_traces-2026-12-10`), the game log of 2026-12-14 14:08.
- Khronos, OpenXR 1.1: `XrCompositionLayerCylinderKHR`, `XrCompositionLayerQuad`,
  `XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT` (premultiplied layers), swapchain sRGB
  rules. https://registry.khronos.org/OpenXR/specs/1.1/html/xrspec.html
- Microsoft, D3D12 blend state (`D3D12_BLEND`, `D3D12_RENDER_TARGET_BLEND_DESC`,
  `OMSetBlendFactor`). https://learn.microsoft.com/en-us/windows/win32/api/d3d12/ne-d3d12-d3d12_blend
- Porter and Duff, "Compositing Digital Images" (1984): "over" is associative with premultiplied
  alpha. https://dl.acm.org/doi/10.1145/964965.808606
- Meta, compositor layers and OVROverlay (one sample, about 0.1 ms a layer, supersampling and
  mips against shimmer); Microsoft mixed reality typography and comfort: as listed in UI-AUDIT.md
  section 4.
- Microsoft, `SetCursorPos` and `SendInput`. https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-sendinput
