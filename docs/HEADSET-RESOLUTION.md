# Headset resolution, anti-aliasing and upscaling (EXPERIMENTAL)

Written 2026-12-09, from a tester's request ("desktop resolutions should match headset
resolutions") and the owner's four asks. **Not tried in the headset.** Code:
`src/render/HeadsetResolution.h` (the rules, tested), `src/render/HeadsetResolutionGame.cpp`
(the mod), `shaders/xr_blit_easu.hlsl` (FSR 1), `src/launcher/LauncherCore.h` (the guard,
the preview). Tests: `headset_resolution_selftest`, `upscale_selftest`, `launcher_selftest`.

## 1. What is wrong today (measured from the 2026-12-09 log)

- The game draws 2560 x 1440 (the launcher's Resolution). OpenXR asks 2688 x 2880 an eye
  (`xr: swapchains 2x 2688x2880`); the eyes' fields (view0, radians) are left -0.942, right
  0.698, down -0.960, up 0.768, and view1 the mirror.
- The mod gives the game one **symmetric** frustum that covers both eyes
  (`cameramath::CoverFov`): tan 1.375 across, 1.428 up and down, a shape of 0.96. The game
  keeps its own image shape (16:9), so it must widen the frustum to tan 2.54 across: most
  columns are drawn where no eye looks.
- So each eye gets about **41% x 42%** of its own pixels per side (about 1115 x 1205 of
  2688 x 2880), stretched bilinearly. The runtime gets the image with the frustum it was
  drawn with (the projection layer's FOV is the image's), so the geometry is right: it is
  only soft. That is why "matching the desktop to the headset" helps.
- With stereo in matched pairs (`stereo_on.txt`, AER) a temporal AA or upscaler keeps one
  history for both eyes and blends them (docs/UPSCALE.md). The owner's profile had FSR
  native AA.

## 2. The Cyberpunk VR port's launcher (dariulone/cyberpunk-vr-port, MIT)

Read 2026-12-09 from the public repository (LICENSE: "Copyright (c) 2026 dariulone", MIT):

- `rust/crates/cvr-settings/src/launcher_presets.rs` has a table of 19 headsets (Quest 2/3/3S,
  Pico 4 / 4 Ultra, Index, Vive, Vive Pro, PSVR2, Beyond 2/2e, Reverb G2, Pimax ...), each
  with a "ladder" of per-eye render sizes. Its rule: **every ladder is shaped by the eye's
  window (its field of view), not by the panel**: aspect = (tan L + tan R) / (tan U + tan D),
  sides multiples of 8, the pick by nearest pixel cost.
- `launcher_dialog.rs` is the dialog: the headset, a size from its ladder (or typed), a
  pixel-count slider. The game's window is set to that per-eye size; the desktop shows one
  eye. There is no separate desktop-resolution list.
- What we took (written again, credited in README and THIRD_PARTY_NOTICES.md): the headset
  table, sizes shaped by the field of view and rounded to 8. We do not need ladders: the mod
  knows the runtime's live numbers, so a share of the eye's density is enough.

## 3. "ANR" and the upscalers: what can be shipped

- **"ANR" is Apex Neural Rendering** (github.com/apex-compute/ANR): the port loads its
  `nvngx_dlssg.dll` unchanged as **frame generation** (`src/Framegen/AnrFrameGen.cpp`,
  "the ANR FG frame generation model, shipped unchanged beside the plugin"). It is not an
  upscaler (ANR's README: "ANR SR: super resolution, beta soon", "source code: coming soon").
  The ANR repository has **no LICENSE file** (the GitHub API's license is null): no right to
  copy or redistribute. **Verdict: we cannot ship it.** Frame generation also fights matched
  pairs (made frames cannot be paired), which is why the launcher turns it off in VR.
- What the port ships for the picture: the game's own temporal upscalers with **one history
  per eye** (`upscaler_views.rs`), foveated FSR/DLSS, and CAS sharpening. Its "OSR" (which our
  README credits) is its reconstruction of the other eye from depth, not an upscaler.
- **AMD FidelityFX FSR 1** (EASU + RCAS): MIT, "Copyright (c) 2021 Advanced Micro Devices,
  Inc." (github.com/GPUOpen-Effects/FidelityFX-FSR, license.txt). Spatial, no history: right
  with alternating eyes. **Built** as `upscale.txt` `fsr1`.
- **NVIDIA Image Scaling**: MIT, "Copyright(c) 2022 NVIDIA CORPORATION & AFFILIATES"
  (github.com/NVIDIAGameWorks/NVIDIAImageScaling, licence.txt). Also spatial and usable; not
  built yet (a compute pass with coefficient tables, more work than EASU for a similar
  result). `nis` is a known word: the log says it is not built.

## 4. What was built

### `resolution.txt` (Mod page, Picture tab: "EXPERIMENTAL: the game drawn in the headset eye's shape")

| Text | Size (owner's Quest 3 numbers) | Share of each eye's pixels a side | Cost vs 2560 x 1440 |
|---|---|---|---|
| no file, `off` | 2560 x 1440 | 41% x 42% | 1x |
| `match` | 1880 x 1960 (the eyes' shape, same pixels) | 56% x 57% | 1x |
| `eye` | 2688 x 2880 (the runtime's own eye size: "2880p") | 81% x 81% | 2.1x the pixels |
| `scale 50` / `60` / `70` / `85` / `100` | 1672 x 1720 ... 3336 x 3440 | 50% ... 100% | 0.78x ... 3.1x |
| `size <w> <h>` | exactly that (360..8192 a side) | | |

- How: the game's DXGI swapchain is made, and every resize, at that size
  (`platform/Probe.cpp`: CreateSwapChain*, ResizeBuffers, ResizeBuffers1). The frustum is the
  one the mod already gives (the view's aspect), so the eye sees the same field; nothing is
  cropped or letterboxed, and the runtime still gets the image's true FOV. **No crop or
  letterbox in the headset by design.** The desktop window shows the image stretched to the
  window (it is a mirror).
- The size needs the eye: OpenXR's eye size is known before the game's swapchain (34.3 s vs
  37.4 s on the log); the eyes' fields only once the session runs. The mod writes both to
  `tsushimavr_headset.txt` at each start, and uses the last start's fields: **the first start
  with resolution.txt uses the eye size's shape (close); the second is exact** (the log says
  which).
- Guards: exclusive fullscreen is refused (Borderless or Window); a game that resizes more than
  6 times in 2 s gets its own size back (logged); safe mode leaves the file out.
- Log lines (`resolution:`): the headset (system name, runtime, eye size, the table's match),
  `the game asked for WxH, given WxH (mode, from ...)`, the share of each eye now and for every
  word, and `the game's own resolution is now WxH` from GoTFix's `resolution` place (read only;
  it says `NOT the size the mod gave` if the game draws a part of the swapchain).

### The launcher

- Graphics page, under the settings: **Headset**: the headset found at the last start (from
  `tsushimavr_headset.txt`), then the table (Quest 2, 3, 3S, Pro; Pico 4, 4 Ultra; Index; Vive
  Pro 2; Reverb G2; Bigscreen Beyond / Beyond 2; PSVR2 on PC; Varjo Aero). Beside it: the share
  of the eye that the Resolution gives, and what the Picture tab's choice would draw.
- Table sources (per-eye panel): Meta's render-scale page for Quest 2/3/3S/Pro panels and
  default eye buffers (developers.meta.com/horizon/essentials/render-scale); picoxr.com spec
  pages (Pico 4, 4 Ultra); valvesoftware.com/index/headset (Index 1440 x 1600; SteamVR 100% is
  2016 x 2240); playstation.com PS VR2 tech specs (2000 x 2040); Road to VR reviews (Vive Pro 2
  2448 x 2448, Reverb G2 2160 x 2160, Varjo Aero 2880 x 2720); UploadVR (Beyond 2560 x 2560).
  Where no default eye size is published the preview uses the panel x 1.2 (Meta's rule).
  The mod itself always uses the runtime's live numbers, never the table.

### The anti-aliasing fix (owner's ask 3)

- In VR with **Stereo in matched pairs** on, the launcher writes **SMAA** and **no upscaler**
  to the game (also over "Keep my graphics"), and the Graphics page says so in amber.
- **Override:** Picture tab, Sharpness, "The game's FSR" (`upscale.txt` `fsr ...`): the game's
  FSR is kept as chosen, with a note that it may blur near edges.
- The mod's start still warns in the log when the game's picture is temporal with pairs.

### FSR 1 per eye (owner's ask 4)

- `upscale.txt` `fsr1` (Picture tab, Sharpness, "AMD FSR 1 upscaling (EASU) into each eye"):
  the blit becomes FSR 1's EASU (`shaders/xr_blit_easu.hlsl`), from the game's image to each
  eye's 2688 x 2880. One pass; RCAS is not chained after it (it would need a second target).
  Made like the other pipelines, after the game is shown; `no_easu_pipeline.txt` leaves it out
  (crash guard). Not with native stereo's warp or the debug lines (they draw the eyes
  themselves).
- Best with `match` or `scale 50..70`: EASU is made for 1.3x to 2x upscales.

## 5. Test steps for the owner

1. Close the game. Launcher, Mod, Picture: Sharpness "AMD FSR 1 upscaling"; and **the eye's
   own size (2880p ...)** for the headset's shape. Save, Play from TsushimaVR.exe.
   (Or by hand: `resolution.txt` with the line `eye`, `upscale.txt` with `fsr1`.)
2. In the log, look for `resolution: CreateSwapChainForHwnd: the game asked for 2560x1440,
   given 2688x2880`, then `resolution: the game's own resolution is now 2688x2880` (if it says
   NOT, the game draws a part: report it), and `game: present fps=... 2688x2880`.
3. In the headset: is the picture sharper, is the field the same (no squeeze, no stretch), is
   the HUD placed right? Note the fps (`xr: loop frame avg`, `game: present fps`).
4. The first start with the file uses the eye size's shape; start a second time for the exact
   shape (`from the eyes' fields`).
5. Compare `match` (same cost) and `eye` (2.1x the pixels) against no file, at the same spot.
   Expect `eye` to cost up to about 2x the GPU time of 2560 x 1440 where the GPU is the limit
   (the 2026-12-09 log: about 100 game fps at 1440p, so roughly 50-60 at 2880p, below the
   72 needed for matched pairs at 72 Hz); `match` should cost about the same as now.
6. Back: Picture, "Off" (or delete `resolution.txt`).

## 6. Risks

- The game may size its render targets from the window rather than the swapchain: then it
  draws a part of a bigger swapchain (the log's `NOT the size`). Then the window route is next:
  the launcher's Window mode at the eye's shape (needs a monitor tall enough).
- Nixxes' HUD at a narrow (0.96) shape may be placed or scaled differently; cutscene letterbox
  bars may appear (GoTFix's `letterbox` place, not used).
- A resize loop with some runtimes or overlays: guarded (6 in 2 s), logged.
- EASU has not been seen on a real GPU (only the software device in the test: in range, flat
  stays flat, alpha kept, DXIL and DXBC).
