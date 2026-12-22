# Headset resolution, anti-aliasing and upscaling (EXPERIMENTAL)

Written 2026-12-09, from a tester's request ("desktop resolutions should match headset
resolutions") and the owner's four asks. **Not tried in the headset.** Code:
`src/render/HeadsetResolution.h` (the rules, tested), `src/render/HeadsetResolutionGame.cpp`
(the mod), `src/launcher/LauncherCore.h` (the VR anti-aliasing's automatic choice, the
preview), `src/render/Upscale.h` (the start's log line). Tests: `headset_resolution_selftest`, `upscale_selftest`, `launcher_selftest`.

> **TODO, the owner 2026-12-21: render above the monitor's size here too.** In Rubicon Eyes (the AC6
> mod, `endynamoo/rubiconvr`) the owner saw the same softness in native stereo ("super pixelated like I
> doubt it's 2880p"): the game is capped to the monitor (2560x1440) and that 16:9 image is stretched over
> the headset's field of view. The owner: "We need to do that for Genko as well." Rubicon is building the
> fix on `feat/render-size` (`docs/RENDER-SIZE.md` there): offer the game display modes larger than the
> monitor through dxgi (`GetDisplayModeList`, the swap chain's size) so it renders each eye at about the
> headset's size, with FSR per eye buying the frame rate back. When it works there, port it here (both are
> our own MIT code) and measure against section 1's numbers below.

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
- **AMD FidelityFX FSR 1's EASU** (spatial, no history) was built per eye on 2026-12-09 and
  **cut the same day** (the owner: "Cut FSR 1, we'll use FSR 4"): the game's own temporal
  upscalers are used instead, with native stereo (below). RCAS, the sharpening from FSR 1 that
  `upscale.txt` `sharpen` had before, stays.
- **NVIDIA Image Scaling** (MIT, spatial): not built, for the same reason.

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
- Guards: exclusive fullscreen is refused (the launcher always sets Window since 2026-12-12); a game that resizes more than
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
- **The launcher's Resolution list** ("In the headset", beside Headset;
  `src/launcher/ResolutionPicker.h`, the owner 2026-12-09): the sizes for the picked headset,
  each with W x H, its pixels against 2560 x 1440 and a rough fps (1 / pixels, for a game
  limited by its graphics card): **Desktop 16:9 (default)** (`off`), **Match** (`match`), the
  headset's steps (`steps` in `kHeadsets`: 50/67/75/85/100% per side for most; Index 67..140%,
  Beyond from 50/60%, Aero from 40%) written exactly as `size <w> <h>`, and for a found or
  unknown headset the runtime's eye size (`eye`). A table headset's steps are its panel times
  the percent (its shape); the found headset's are what `scale <pct>` draws from its live eye and
  fields. **Other headset** (the last entry, the default when none was found) writes
  `scale <pct>`: the mod sizes it at the start. Sizes are multiples of 8, as the mod draws them.
  Picking an entry writes `resolution.txt` at once (the player's own setting; comment lines and a
  `# note` after the setting are kept) and the Mod page's Picture row follows; the file's text
  selects its entry when the page opens, or shows "As in the file: ...".
- **Every eye-shaped entry says EXPERIMENTAL** and Desktop 16:9 stays the default: in bout 246
  (2026-12-09) `eye` made the swapchain 2688 x 2880 but the game kept drawing 2560 x 1440 into
  its top-left corner, so the view was off centre. The mod's fix (the game's own render size
  following the swapchain) is separate work.

### The VR anti-aliasing and upscaler, chosen automatically (the owner, 2026-12-09)

The game has its own temporal upscalers: **FSR** (AMD's driver upgrades it to **FSR 4** on a
Radeon RX 9000, the owner's RX 9070 XT), **DLSS** (NVIDIA RTX) and **XeSS** (Intel, any GPU).
No third-party code is needed. All are temporal, with **one history**: right only when each
eye keeps its own, with **native stereo** (`native_stereo.txt` `on`: both eyes rendered each
tick). With alternating eyes (`stereo_on.txt`, AER) one history mixes the eyes. So the
launcher writes, in VR (also over "Keep my graphics"):

> **Later on 2026-12-09 (bout 244, `kPerEyeHistory` false in `LauncherCore.h` `ChooseVrAa`):**
> the game keeps one history even under native stereo, so the launcher now writes **SMAA in
> any stereo**, native or alternating; the rows below with native stereo `on` apply only once
> each eye has its own history. The one exception: native stereo `on` with Sharpness's
> **FSR per eye** (`upscale.txt` `fsr per_eye`) gets FSR (docs/UPSCALE.md). 0.2 renders with
> alternate eyes; native stereo's `on` is an early test (docs/NATIVE-STEREO.md, status).

| Native stereo `on` | Alternating eyes | GPU (DXGI vendor id, name) | The game's VR graphics |
|---|---|---|---|
| yes | any | AMD (0x1002) | FSR at Quality, AA FSR (`UpscaleMethod 2`, `UpscaleQuality 3`, `AA 5`) |
| yes | any | NVIDIA (0x10DE) with "RTX" | DLSS at Quality, AA DLAA (`1`, `3`, `4`); **DLAA alone** (`0`, `AA 4`) when the game already draws many pixels (`resolution.txt` `eye`, or a 2160-line profile) |
| yes | any | Intel (0x8086) with "Arc" | XeSS at Quality, AA XeAA (`3`, `3`, `6`) |
| yes | any | any other | FSR, as AMD |
| no | yes | any | SMAA, no upscaler (`AA 1` unless it was off, `UpscaleMethod 0`) |
| no | no (mono) | any | the profile's own |

- The values were checked in `GhostOfTsushima.exe` (v1053.9.1110, read only): the name tables
  after "XeAA" (file offset 0x14993B8) are AA Off, SMAA, SMAAT2x, TAA, DLAA, FSR, XeAA;
  upscalers None, DLSS, FSR, XeSS; qualities Ultra Performance, Performance, Balanced,
  **Quality (3)**, Ultra Quality, Ultra Quality Plus.
- The Graphics page says what VR uses and why, in amber (for example "VR anti-aliasing: the
  SMAA, because native stereo is on (the game keeps one history for both eyes; a temporal one
  would double the picture)." since bout 244, 2026-12-09; docs/UPSCALE.md).
- **Developers' override:** Mod page, Picture tab, "VR anti-aliasing and upscaler over the
  automatic choice" (`vr_aa.txt`: `smaa`, `fsr`, `dlss`, `dlaa`, `xess`; no file is
  automatic).
- The mod logs at start which one is in effect and why: `upscale: FSR (the driver makes it
  FSR 4 on a Radeon RX 9000) because native stereo is on`, or `upscale: SMAA because the eyes
  alternate`. If native stereo falls back to alternating eyes while the game's picture is
  temporal, it logs once `upscale: WARNING: native stereo fell back to alternating eyes ...`:
  the game's AA cannot be changed while it runs.
- `upscale.txt` `fsr` (Picture, Sharpness, "The game's FSR") still watches the game's
  FidelityFX calls and logs whether the driver really runs FSR 4.
- Native stereo is on the launcher's Picture page since 2026-12-09 ("Both eyes in each frame
  (early test, not true native stereo yet)", off by default); its default `eye_history` is off,
  so how the game's history is kept per eye under it is to be checked in the headset
  (docs/NATIVE-STEREO.md B5). DLSS loads NVIDIA Streamline, which the mod has not been run
  with (the launcher turns Reflex off in VR for that reason): untested.

### Bout 246 (2026-12-09): the picture off-centre with `eye`, fixed

- **Cause.** The swapchain was 2688 x 2880, but the game kept drawing its own 2560 x 1440 (its
  display's "output": in Borderless the monitor's rectangle) into the swapchain's top left
  (`the game's own resolution is now 2560x1440 (NOT the size ...)`). The headset showed the
  whole swapchain with the image's frustum, so the picture sat in the top of each eye.
- **Fix.** The game's display update (GhostOfTsushima.exe v1053.9.1110 +0x46C640, read only;
  every site checked byte for byte, all four hooks or none, only with `resolution.txt`) is
  given the mod's size: its output (+0x46C738), the output's shape (+0x46C77D, Borderless:
  the monitor's shape turned to the new one), the render size (+0x46C9C2: the upscaler still
  takes its share after it) and the render size's shape (+0x46CA05). Exclusive fullscreen is
  left alone. So the game draws the whole swapchain and asks for it itself.
- **Safety net.** The `resolution` place now also reads the renderer's copy of the output
  (renderer +0x2B65AC, checked at +0x4DB3D0). If the output is still not the swapchain's size,
  the capture copies only that part (from the top left) for the eyes and the HUD split, and the
  log says `resolution: WARNING: the game draws WxH into the WxH swapchain ...`: the view is
  centred with the game's own frustum, only less sharp than asked.
- **Log lines.** `resolution: the game's display hooks installed`, `the game's display: its
  output 2560x1440 given 2688x2880`, `the game's own resolution is now 2688x2880, its output
  2688x2880 (the size the mod gave its swapchain ...)`, and `the camera's shape is 0.933, the
  swapchain's 0.933 (the same ...)` (if `NOT the same`, the frustum is widened to the camera's
  shape: right, but fewer of its pixels in the eye).

## 5. Test steps for the owner

1. Close the game. Launcher, Mod, Picture: **the eye's own size (2880p ...)** for the
   headset's shape. Save, Play from TsushimaVR.exe. (Or by hand: `resolution.txt` with the
   line `eye`.) The Graphics page's amber line says which anti-aliasing VR gets.
2. In the log, look for `resolution: the game's display hooks installed`, `the game's display:
   its output 2560x1440 given 2688x2880`, then `resolution: the game's own resolution is now
   2688x2880, its output 2688x2880 (the size the mod gave ...)`; a `WARNING: the game draws`
   line means the display did not follow (the view is still centred: report it), and
   `game: present fps=... 2688x2880`. `the camera's shape` says whether the frustum is the eye's.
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
- The game's FSR, DLSS and XeSS under native stereo are untested in the headset.
