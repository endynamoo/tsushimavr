# Sharper picture: `upscale.txt` (sharpening, the game's FSR, FSR 4)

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

## Not built, and why

- **FSR per eye in matched pairs** (two FFX contexts, one per eye, through the same import
  hooks): each context would see every other frame, but the game's motion vectors point one
  frame back, to the other eye. The game's "previous camera" would have to be the same eye's
  (the native-stereo work has that hook: `CameraStorePrev +0x808A40`), and the jitter split per
  eye. Possible, but only with headset tests; the plan is in the research file.
- **The mod's own FSR on each eye's image**: needs the game's motion vectors and depth per eye
  (only depth is copied today, `render/MainDepth.cpp`) and a jitter, and FSR 4 is only in
  AMD's signed DLLs. Not worth it while the game's own FSR can be had.
- **FSR 1's EASU per eye** (`upscale.txt` `fsr1`): built and cut on 2026-12-09 for the game's
  own FSR 4 / DLSS / XeSS under native stereo (above).
- **Native stereo** (`native_stereo.txt`, off by default, not tested): with `on`, both eyes are
  rendered each tick, and the launcher then writes the game's own upscaler (above).

## Tests

`build\bin\upscale_selftest.exe`: the words, RCAS on the CPU (flat stays flat, black and white,
the range), the advice, the FidelityFX layouts, and the sharpened blit on the software device
as DXIL and DXBC against the CPU (at most 1 of 255 apart).
