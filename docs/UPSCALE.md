# Sharper picture: `upscale.txt` (sharpening, the game's FSR, FSR 4)

> **0.2 (2026-12-09):** 0.2 renders with alternate eye rendering (AER, `stereo_on.txt`), so the
> launcher's automatic choice is **SMAA** and sharpening (`upscale.txt` `sharpen 0.6`, shipped).
> Everything below that needs native stereo (the GPU's upscaler in stereo, **FSR 4 per eye**)
> rides on `native_stereo.txt` `on`, which is an early same-frame test, not true native stereo
> yet, and off by default (docs/NATIVE-STEREO.md, status). It comes with true native stereo,
> planned next.

Written 2026-12-08. **Not tried in the headset.** Research and sources:
`build/housekeeping/captures/FSR4-VR-2026-12-08.md` (outside the repository); the older plan
is `docs/FSR4.md` on the unmerged branch `feat/fsr4` (2026-12-03).

## Why the picture is soft

1. **Resolution.** The game renders 2560 x 1440 and the mod stretches it over each eye's
   2688 x 2880 swapchain: half the headset's lines vertically. Bilinear magnification softens it.
2. **A temporal AA with alternating eyes.** With `stereo_on.txt` (matched pairs, AER) each game
   frame is the other eye. FSR native AA, TAA, DLAA, DLSS, XeSS and SMAA T2x keep **one** history
   and blend each frame with the last one, which is the other eye 6 cm away: soft near edges and
   ghosts. SMAA has no history. The owner's VR profile on 2026-12-08 was **FSR native AA** with
   `stereo_on.txt`, so this applied.
3. FSR 4 (the driver's ML upscaler) is better than FSR 3.1 at the same job, but it is the same
   kind of temporal upscaler with one history: it does not fix point 2.

## `upscale.txt`

| Text | What it does |
|---|---|
| no file, `off` | nothing |
| `sharpen <0..1>` (`sharpen` alone is 0.5) | each eye's image through RCAS (AMD's contrast-adaptive sharpening from FSR 1, MIT) as it is drawn into the headset (`shaders/xr_blit_sharp.hlsl`). Spatial only: no history, so it is right with alternating eyes and in mono. Not under native stereo's warp (it draws the eyes itself) or with the debug lines. |
| `fsr per_eye [sharpen <0..1>]` | as `fsr`, and under native stereo the right eye gets its own FSR context (below, "FSR 4 per eye"). Read at start. |
| `fsr` / `fsr sharpen <0..1>` | read at the game's start: the mod watches the game's FidelityFX calls through its import table (`render/UpscaleGame.cpp`) and logs which upscaler really runs (`upscale: fsr: the game's upscaler is 4.x ...: FSR 4 from the driver`, or not), its sizes and the jitter every 5 s. **Nothing in the calls is changed**, and AMD's signed DLL is not touched, so the driver's upgrade still applies. Optional sharpening as above. |

The launcher: Picture page, "Sharpness" (Off, light 0.3, medium 0.6, strong 1, the game's FSR
with 0.3). `no_sharpen_pipeline.txt` keeps the sharpened blit from being made (crash guard:
`sharpen` is in `kOverlayPipelines`). The uninstall script removes both files.

Log at start: `upscale: <mode>, sharpening <n>`, `upscale: the game's graphics at start: ...`,
the anti-aliasing in effect and why (`upscale: SMAA because native stereo is on (the game keeps
one history for both eyes)`, `upscale: SMAA because the eyes alternate`), and a warning when the
game's AA or upscaler is temporal in stereo, alternating or native. If native stereo
falls back to alternating eyes while the game's picture is temporal, `upscale: WARNING: native
stereo fell back ...` once (the game's AA cannot be changed while it runs).

## The launcher's automatic choice (2026-12-09)

The owner: "Cut FSR 1, we'll use FSR 4", and "add DLSS and XeSS". **In stereo** (native stereo,
`native_stereo.txt` `on`, or alternating eyes, `stereo_on.txt`) the launcher writes SMAA and no
upscaler: the game keeps one temporal history for both eyes, so a temporal AA blends each eye
with the other's last image (bout 244, 2026-12-09: FSR native AA under native stereo doubled the
picture; docs/NATIVE-STEREO.md B6). When each eye has its own history (`kPerEyeHistory` in
LauncherCore.h), native stereo gets the GPU's own upscaler again: FSR at Quality on AMD (FSR 4
from the driver on an RX 9000) and any other card, DLSS at Quality on NVIDIA RTX (DLAA when
`resolution.txt` is `eye` or the profile is 2160 lines), XeSS at Quality on Intel Arc. In mono the profile's own is kept. The
developers' override is `vr_aa.txt` (Mod, Picture). Table, game values and checks:
docs/HEADSET-RESOLUTION.md.

## What to set

**A. Sharper now (any GPU):**

- Launcher, Graphics page, VR settings: anti-aliasing **SMAA** (the launcher's default; the
  owner's profile had FSR native AA). Upscaling Off. Same in the game's own menu if set there.
- Launcher, Picture page: Sharpness **medium** (`sharpen 0.6`); try strong and light.

**B. FSR 4 (Radeon RX 9000, AMD Software 25.5.1 or later; the owner has 26.3.1, FSR 4.1):**

1. Close the game. AMD Software: Gaming, Games, Ghost of Tsushima DIRECTOR'S CUT (or Gaming,
   Graphics for all games): turn on **AMD FSR Upscaling** (called "FidelityFX Super Resolution 4"
   / "FSR 4" in older versions; the ML one). Leave Radeon Super Resolution and Radeon Image
   Sharpening off (they work on the desktop image and the headset never sees it).
2. The game's graphics: anti-aliasing **FSR native AA** (no upscaling, same 2560 x 1440), or
   Upscaling **FSR** at Quality with a 3840 x 2160 output for more detail at more cost. Frame
   generation off (the launcher forces it off in VR).
3. Launcher, Picture page: Sharpness **the game's FSR** (`fsr sharpen 0.3`).
4. In the log, `upscale: fsr: the game's upscaler is ...` must say FSR 4. If it says 3.1, the
   driver switch is off for this game.
5. **Best with mono** (untick "Stereo in matched pairs"), where FSR's one history is right. With
   matched pairs it shares one history between the eyes (above); compare it with A.

## FSR 4 per eye (`fsr per_eye`, 2026-12-09, built, not headset-tested; needs native stereo's test mode)

Native stereo (`native_stereo.txt` `on`) renders the left eye and then the right in each tick,
but the game makes **one** FSR context, and an FSR context owns its history: so far FSR blended
each eye with the other's last image (bout 244's doubling), and the launcher writes SMAA. With
`upscale.txt` **`fsr per_eye`** (`fsr per_eye sharpen 0.3`; the launcher's Picture page,
Sharpness, "Testing: the game's FSR per eye ...") the right eye gets its own context.

**The API path** (static, read-only: `GhostOfTsushima.exe`'s import table). The game imports
from `amd_fidelityfx_dx12.dll` (1.0.1.41314, the FidelityFX API of SDK 1.1.x, FSR 3.1) exactly
`ffxCreateContext`, `ffxConfigure`, `ffxQuery`, `ffxDispatch` and `ffxDestroyContext`. AMD's driver
(`amdxcffx64.dll`, `amdxc64.dll`, loaded in the owner's process on 2026-12-09) upgrades contexts
made through that DLL to FSR 4. The mod changes only the **game's own import-table slots**
(as the `fsr` watch already did); AMD's signed DLLs are neither changed nor shipped.

**What it does** (`render/UpscaleGame.cpp`; the routing in `render/Upscale.h` `EyeRouter`):

1. When the game makes its upscale context (`ffxCreateContext`, type `0x00010000`), the mod
   makes a second one (the twin) through the same DLL with **the game's own create description**
   (its chain too: the DX12 backend and device), right after. Both are the driver's FSR 4 when
   the game's is; the log names each one's provider.
2. The game's settings of its context (`ffxConfigure`) go to the twin too.
3. Each of the game's upscale dispatches on its context goes to one of the two: **left eye: the
   game's context, right eye: the twin.** The dispatch may run on a job thread after the render
   that made it, so the eye is not read from "the second render runs now". The second render
   starts only once all of the first render's jobs are done (docs/NATIVE-STEREO.md B5 step 1),
   so a tick's left dispatch always comes before its right render starts. Native stereo counts
   the right-eye renders it starts (`syncstereo::Marks`); the first dispatch after that count
   moved is the right eye's, every other is the left's. A skipped second render is two lefts in
   a row (normal); two rights in a row would be out of step (counted in the log).
4. **Motion vectors and the previous camera**: each context's history is now one eye's last
   image, so each eye's motion vectors must point at that eye's last camera. While the twin
   exists, native stereo banks each eye's previous camera (what `eye_history=1` does) even with
   the game's temporal AA (`sync stereo: FSR per eye on: each eye's previous camera is banked`).
5. **Reset** (a fresh history for that eye) when the game asks (a camera cut), at each eye's first
   dispatch after routing starts or comes back, after more than 250 ms without a dispatch for that
   eye, or when the eye's temporal update had no own previous camera (its motion vectors pointed
   at the other eye's image). When routing stops (native stereo paused or back to alternating
   eyes) the game's context gets one reset, as it held only the left eye.
6. **Frame time**: the second render runs with the clock frozen (1e-4 s), so the right eye's
   dispatch says ~0.1 ms. Under 1 ms (or not a number) the mod gives that eye's time since its
   last dispatch (1..100 ms). Only a copy of the dispatch description is changed, never the game's.
7. **Jitter**: each dispatch keeps the jitter the game used for that render, so each context gets
   the right offsets; if the game's sequence steps per render, each eye sees every other phase
   (fine for FSR). The 5 s line shows each eye's last jitter.
8. When the game ends its context, the twin ends too.

Only with `native_stereo.txt` `on` at start (else `fsr per eye: asked, but native stereo is not
on`). `per_eye` is read at start (the twin is made with the game's context). Without native pairs
(menus, paused, AER fallback) every dispatch goes to the game's context as before.

**The launcher** (`LauncherCore.h` `ChooseVrAa`, `UpscalePerEye`): with native stereo on and
`upscale.txt` `fsr per_eye`, VR gets **the game's FSR at Quality on any GPU** (FSR 4 from the
driver on an RX 9000; only FSR has a context per eye: DLSS and XeSS stay one history), and the
Graphics page says why. Without `per_eye` it is SMAA as before. `vr_aa.txt` is still over all.
`kPerEyeHistory` (every upscaler) stays false.

**Log** (`upscale: fsr per eye: ...`): `on: the game's FSR context gets a twin`, `the right eye's
context made`, `the right eye's context is 4.x ... FSR 4 from the driver` (next to `the game's
upscaler is 4.x`), `the first left-eye / right-eye dispatch went to ...`, then every 5 s: left and
right dispatches, resets (by the mod; no own previous camera), the mod's frame times, each eye's
jitter, out of step (left twice, right twice), not routed, failed, one thread or more. A failed
twin: `the right eye's context was NOT made (code)` and one context as before.

**Risks**

- **VRAM x2 for FSR**: the twin has its own history, lock and internal buffers at the game's
  output size (FSR 4 at 2560 x 1440 output: some hundreds of MB more; native stereo's two renders
  already cost twice the GPU time).
- **The driver**: FSR 4's override is AMD's; two contexts on one device in one process is
  allowed by the API but untested here. If the driver refuses the second or makes it FSR 3.1,
  the log says so (each context's provider).
- **The eye count**: relies on one upscale dispatch per render and native stereo's job wait. The
  5 s line's "right twice" and "failed" must be 0; "left twice" only with skipped second renders.
- **Other histories** stay shared: the game's shadow mask, volumetric fog and screen-effect
  histories (NATIVE-STEREO.md B6) see banked cameras now; expect some softness there, not in FSR.

**How to test (owner, headset, RX 9070 XT)**

1. AMD Software: the FSR 4 switch on for the game (B below). `native_stereo.txt` with `on`.
2. Launcher, Picture page, Sharpness: **Testing: the game's FSR per eye ...** (writes `fsr
   per_eye sharpen 0.3`). The Graphics page should say "VR anti-aliasing: the game's FSR at
   Quality, because native stereo is on and Sharpness asks for FSR per eye". Start.
3. Look at a fence 1-3 m away, close one eye then the other; walk, turn, ride. Compare with
   Sharpness "Sharpen, medium" (SMAA).
4. In the log: both providers FSR 4, the first left and right dispatches, then the 5 s lines:
   left and right counts about equal, right twice 0, failed 0, few resets.
5. Bad: doubling again (the eyes swapped between contexts: send the log), a crash at load (the
   twin), or `NOT made`. Back to SMAA: any other Sharpness choice.
6. When it is right in the headset: make `fsr per_eye` the launcher's default under native stereo
   (`ChooseVrAa`, and the Sharpness default).

## Frame generation in VR (2026-12-11, built, not headset-tested)

The game's Frame Generation (FSR 3.1 FG, or the driver's FSR 4 / ML FG through the same calls)
puts a proxy in front of the swapchain that presents a made-up frame between each two of the
game's, from AMD's own thread. The mod counts every present as one game frame and pairs the eyes
by that count, and the made-up frame is half a left eye and half a right eye: the eyes, the HUD
and the frame-rate cap all break (research: `captures/FRAMEGEN-RESEARCH.md`).

Stage 1, always on in VR (with or without `upscale.txt` `fsr`; flat play keeps the game's frame
generation as it is):

- **Held in passthrough.** The FidelityFX import-table watch (`render/UpscaleGame.cpp`) sees the
  game's frame-generation configure call (`ffxConfigure`, type `0x00020002`) and sends it on in a
  copy with `frameGenerationEnabled = false`: AMD's documented passthrough, one present per game
  frame, the swapchain kept. Nothing in AMD's DLL is touched; the FSR 4 upgrade still applies.
- **Only AMD's layout is touched** (`render/FrameGenPolicy.h` `Decide`): the type, the layout's
  offsets and size (static asserts against SDK 1.1.x), the three yes/no fields only 0 or 1, a
  swapchain, flags in the low byte, a generation rectangle that is empty or a picture's.
  Anything else goes on untouched with `framegen: a frame-generation configure call was LEFT
  ALONE: <why>`, and the debug panel shows `Frame gen: ON (FSR FG), NOT held off` in red.
- **The cap paces the game.** Every present logs its thread (`present: the first present is on
  thread N (...)`, and when it changes). When the presents come from AMD's presenter and the
  game's configure call comes once per present (within 10% over 120 presents), the cap waits on
  the game's own thread at that call instead of sleeping AMD's presenter
  (`FrameGenPolicy.h ChoosePace`); otherwise at the present, as before. The rate is the same.
- **The frame count stays the game's.** In passthrough each present is one real frame, so
  `FrameIndex` and the eye pairing are right; the 5 s line checks it (`... 1.00 presents a game
  frame`), and says `MADE-UP FRAMES ARE COUNTED` if frame generation still makes frames.
- **Logs:** `framegen: the game made its ... context (...) on thread N` (frame generation and its
  proxy swapchain), `framegen: the game's first frame-generation configure: frame generation ON
  (...)`, `framegen: the game's frame generation is ON; the mod keeps it in passthrough in VR`,
  and every 5 s while it runs `framegen: 5 s: ... configure calls (... held off ...); ...
  presents (... on the game's thread, ... on another); ... presents a game frame; the cap waits
  ...`.
- **Debug panel:** `Frame gen: game ON, held off in VR` (yellow). DLSS-G (NVIDIA, Streamline) is
  not held off yet: still red.
- **Launcher:** writes `FrameGen=0` / `DLSSG=0` for VR with the `own` profile too
  (`FrameGenOffForVr`); the System page's Before Play warns when the game has frame generation on.

Headset check: Frame Generation ON in the game's menu, `debug_panel.txt`; expect the `held off`
line, `present fps` at the real rate, eyes fused, HUD right; then OFF, which changes nothing.

## Headset and Scale in the launcher (2026-12-12, experimental, not headset-tested)

A PSVR2 tester found the picture very blurry ("looks like 200p"): the game drew 2560 x 1440
16:9 for eyes of 2000 x 2040 panels. The launcher's Graphics page now has two experimental
lists (marked with a test tube), under the VR graphics:

- **Headset**: Auto (the headset's own eye size: the size its runtime recommends, read live by
  the mod; the owner's Quest 3 over Virtual Desktop: 2688 x 2880), or a preset that draws each
  eye at the headset's per-eye panel.
- **Scale**: 50% to 200% per side in 10% steps, on top of the preset or Auto. The line under
  them shows the result live, for example "2200 x 2248 per eye, 0.64x the pixels of the
  headset's own 2688 x 2880" (PSVR2 at 110%; sides are rounded to 8, as the mod draws).

| Preset | Per-eye panel | Source |
|---|---|---|
| Meta Quest 2 | 1832 x 1920 | developers.meta.com/horizon/essentials/render-scale |
| Meta Quest 3 | 2064 x 2208 | same |
| Meta Quest 3S | 1832 x 1920 | same |
| Meta Quest Pro | 1800 x 1920 | same |
| PlayStation VR2 | 2000 x 2040 | playstation.com/ps-vr2/ps-vr2-tech-specs |
| Valve Index | 1440 x 1600 | valvesoftware.com/index/headset |
| Pico 4 / 4 Ultra | 2160 x 2160 | picoxr.com/products/pico4/specs |
| Pimax Crystal Light | 2880 x 2880 | pimax.com/pages/crystal-light |
| Bigscreen Beyond 2 | 2560 x 2560 | uploadvr.com/bigscreen-beyond-2-and-beyond-2e-announced |
| HP Reverb G2 | 2160 x 2160 | roadtovr.com/hp-reverb-g2-review |
| HTC Vive Pro 2 | 2448 x 2448 | roadtovr.com/htc-vive-pro-2-review |

How it reaches the game: picking either list writes `resolution.txt` in the game folder at
once, with a `# launcher-pick <headset> <percent>` comment so the launcher shows the pick again:
Auto is `eye` (or `eye <pct>` with a Scale), a preset `size <w> <h>`. With no `resolution.txt`
at all, Play writes Auto's `eye`. The mod gives that size to the game's swapchain and to its
display and render size (`render/HeadsetResolutionGame.cpp`, docs/HEADSET-RESOLUTION.md). The
game draws one eye at a time, so the size is per eye. The headset's refresh rate is never
touched. A `resolution.txt` written by hand, or an old `off` (the game's own 16:9 size: the
"stuck at 1440p" of 2026-12-12), shows as "As in resolution.txt" until a list is changed.
Code: `src/launcher/HeadsetPresets.h` (tested in `launcher_selftest`).

**Window always (2026-12-12).** The owner: "We should stop setting it into borderless or full
screen. Let's keep it in windowed mode so we can set it in the XR view." The launcher writes
the game's `Fullscreen=0`, `ExclusiveFullscreen=0`, `WindowMaximized=0` (registry
`HKCU\Software\Sucker Punch Productions\Ghost of Tsushima DIRECTOR'S CUT\Graphics`; the game
reads them into its display settings +0 and +1) for every profile, and for the player's own
settings in VR; the Display list shows only "Window (VR draws its own view)". The window is
the Resolution, fitted inside the monitor's work area (Windows would clamp a larger one): it
is only the desktop mirror, since the mod sizes the swapchain, output and render size from
`resolution.txt`, not from the window. `tools/vr_graphics.ps1` writes Window too. At start the
mod logs one line, for example `resolution: Window, eye 2688x2880 x 100% -> 2688x2880 per eye,
each eye 80% x 81% of its pixels` (the share is of the eye's own pixel density: the game draws
one symmetric frustum that covers both eyes, so the runtime's eye size gives about 80% a side
on a Quest 3; Scale 120% about 97%, 130% about 105%). Not Window gives a WARNING on that line.

Experimental. Higher is sharper but slower. If the picture is blurry, try your headset's preset
or raise the scale.

## Not built, and why

- **The mod's own FSR on each eye's image**: needs the game's motion vectors and depth per eye
  (only depth is copied today, `render/MainDepth.cpp`) and a jitter, and FSR 4 is only in
  AMD's signed DLLs. Not worth it while the game's own FSR can be had.
- **FSR 1's EASU per eye** (`upscale.txt` `fsr1`): built and cut on 2026-12-09 for the game's
  own FSR 4 / DLSS / XeSS under native stereo (above).
- **Native stereo** (`native_stereo.txt`, off by default, not tested): with `on`, both eyes are
  rendered each tick, and the launcher then writes the game's own upscaler (above).

## Tests

`build\bin\upscale_selftest.exe`: the words (`per_eye` too), the per-eye routing (`EyeRouter`:
left then right, skipped and lost dispatches, resets, frame times, routing off and back), RCAS on the CPU (flat stays flat, black and white,
the range), the advice, the FidelityFX layouts, frame generation held in passthrough in VR (`FrameGenPolicy.h`:
AMD's layout or left alone; where the cap waits, never twice a frame), and the sharpened blit on the software device
as DXIL and DXBC against the CPU (at most 1 of 255 apart).
