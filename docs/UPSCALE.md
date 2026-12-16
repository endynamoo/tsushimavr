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
| `fsr per_eye [sharpen <0..1>] game_sharpen <0..1 \| game>` (2026-12-15) | FSR's own sharpening in each eye's dispatch under native stereo (the game asks on 0.60; RCAS inside FSR, before the mod's `sharpen`): `0` turns it off, a number sets it, `game` (or no word) leaves the game's. Live (read about once a second). Shown in `masks 10 s:` as `FSR's sharpening off 0.00 (upscale.txt game_sharpen)`. |
| `xess per_eye [sharpen <0..1>]`, `dlss per_eye [sharpen <0..1>]` (2026-12-16, 🧪) | the same for the game's XeSS (a second XeSS context for the right eye) and DLSS (Streamline viewport 1 for the right eye); below, "XeSS and DLSS per eye". `xess` / `dlss` alone: watched in the log only. Read at start. |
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

## The launcher's automatic choice (2026-12-09; native stereo's since 2026-12-14)

**Since 2026-12-14** (the owner, after a headset session with FSR native AA and `fsr per_eye
sharpen 0.3`: "looks great"): with native stereo on, the launcher's Automatic is **the game's FSR
native AA with FSR per eye**: `ChooseVrAa` gives `FsrNative` (AA 5, no upscaler, the same as
`vr_aa.txt` `fsr_native`), and at Play (and at the Graphics page's native stereo pick) the
launcher writes `upscale.txt` `fsr per_eye sharpen 0.3`, keeping the player's own FSR sharpening
when the file already had `fsr ... sharpen <n>` (`NativeUpscaleText`). Turning native stereo
back to Off puts the shipped `sharpen 0.6` back. `vr_aa.txt` stays over all: `smaa` there keeps
SMAA and leaves `upscale.txt` alone; SMAA and SMAA T2x stay selectable. **Alternate eyes are
unchanged**: SMAA, the shipped `sharpen 0.6`. Log: `upscale.txt for native stereo on: fsr per_eye
sharpen 0.3` in the launcher's log.

The 2026-12-09 rule, still the one for alternate eyes:

The owner: "Cut FSR 1, we'll use FSR 4", and "add DLSS and XeSS". **In stereo** (native stereo,
`native_stereo.txt` `on`, or alternating eyes, `stereo_on.txt`) the launcher writes SMAA and no
upscaler: the game keeps one temporal history for both eyes, so a temporal AA blends each eye
with the other's last image (bout 244, 2026-12-09: FSR native AA under native stereo doubled the
picture; docs/NATIVE-STEREO.md B6). Since 2026-12-16 each eye has its own history by the card
(below, "XeSS and DLSS per eye"); the 2026-12-09 plan was: native stereo gets the GPU's own upscaler again: FSR at Quality on AMD (FSR 4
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

## FSR 4 per eye (`fsr per_eye`, 2026-12-09; headset-tested and native stereo's default since 2026-12-14)

Native stereo (`native_stereo.txt` `on`) renders the left eye and then the right in each tick,
but the game makes **one** FSR context, and an FSR context owns its history: so far FSR blended
each eye with the other's last image (bout 244's doubling), and the launcher writes SMAA. With
`upscale.txt` **`fsr per_eye`** (`fsr per_eye sharpen 0.3`; the launcher's Picture page,
Sharpness, "The game's FSR per eye ...: native stereo's default") the right eye gets its own context.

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
Automatic VR anti-aliasing, VR gets **the game's FSR native AA on any GPU** (FSR 4 from the
driver on an RX 9000; only FSR has a context per eye: DLSS and XeSS stay one history), the
launcher writes `upscale.txt` `fsr per_eye` (`NativeUpscaleText`), and the Graphics page says
why. (Before 2026-12-14: FSR at Quality, and only when `upscale.txt` already said `per_eye`;
else SMAA.) `vr_aa.txt` is still over all.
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
- **Other histories**: with the launcher's native stereo words (`history_eyes=1`, `fog_history=1`,
  below) the TAA's and the screen effect's targets and the volumetric fog's history are each
  eye's own too; the shadow mask is a CPU value kept for both (`shadow_frame=left`, B9).

### With native stereo's current words (2026-12-14)

The launcher's native stereo pick writes `on` (or `on fallback`) with `own_streams=1`,
`own_light=1`, `sky_query=1`, `eye_frustum=0`, `occlusion_own=1`, `present_key=frame`,
`pace=pair`, `fog_history=1`, `fog_rays=1`, `own_proxy=1`, `history_eyes=1`
(`LauncherCore.h NativeStereoChoices`). Checked against FSR per eye (static reading of our code):

- **Why it smeared without per_eye**: the game makes one FSR context, and an FSR context owns
  its history. With FSR native AA each render's dispatch blended the other eye's last image
  (the owner, 2026-12-13: "things get smeared ... like it could be anti-aliasing"). SMAA has no
  history, hence the stopgap `vr_aa.txt` `smaa`. `history_eyes=1` gives each eye the game's own
  TAA and screen-effect targets, but not FSR's: FSR's history is inside AMD's context, only a
  second context (`per_eye`) splits it.
- **`history_eyes=1`**: each eye's temporal update already gets its own last camera with it; FSR
  per eye banks the same cameras (`SyncStereoGame.cpp OnTemporal`: `bank` with per eye, else
  `ownPrev`; never both), so the motion vectors of each eye point at that eye's last image, which
  is what its context holds. Its first use writes a camera cut into the right render (its targets
  start empty): the right context starts fresh then too (the game's reset).
- **`present_key=frame`, `pace=pair`**: only the present and the cap; the router counts right
  renders (`g_rightRenders`, before the second render's calls), not presents.
- **`fog_history=1`, `own_proxy=1`, `own_streams=1`**: the right render's own fog history and
  buffers; nothing FSR reads across renders.
- **Skipped second renders** (busy, skinning): two lefts in a row, no reset; the right eye's next
  dispatch keeps its history when under 250 ms. A pause or AER: the game's context gets one
  reset, then both start fresh (`upscale_selftest` "router session": 5000 ticks with skips, a late
  right dispatch, pauses and cuts, no dispatch crosses to the other eye's context).
- **`vr_aa.txt`** is over the launcher's choice: `smaa` there blocks FSR per eye (the game has no
  FSR to split; the mod logs `upscale.txt says fsr, but the game does not use FSR`). The
  Graphics page now says so ("Sharpness asks for FSR per eye, which needs FSR ..."). `fsr` or
  `fsr_native` in it keeps per eye.
- **New log line**: `upscale: fsr per eye: the game dispatches on an FSR context without a right
  eye's context (...)`, once, when the game's FSR context was not made through the watch.

Still experimental: `kPerEyeHistory` stays false and the launcher's defaults stay SMAA until this
is seen right in the headset.

### Masks per eye, and the camp flicker (2026-12-15, fix/camp-flicker)

The owner (2026-12-15 ~08:40): "in camps some spots flicker/temporal, like fire tiki torches and
some tips of the wooden fence; looked like reprojection, so switching to FSR Quality helped".

**The masks (static RE, read-only copy, 2026-12-15).** The game's upscale dispatch is built at
`0x1404696D0` from its own per-render block: colour `+0x80`, depth `+0xA0`, motion vectors
`+0xB0`, **reactive `+0xD0`, transparency and composition `+0xE0`**, output `+0x90`, exposure
`+0xC0` (only when the byte `+0x40` is 0), jitter and motion-vector scale `+0x14`, pre-exposure a
constant, flags 0; then `ffxDispatch` (thunk `0x1404B8127`). The code holds no `0x10006`
(`ffxDispatchDescUpscaleGenerateReactiveMask`) or `0x10007` (upscale key-value) description: the
game binds its own masks and never asks AMD to make one. The router sends that description on
unchanged except `reset` and `frameTimeDelta`, so the right eye's context reads the masks the game
bound for the right render (the same textures as the left's, rewritten by each render before its
own dispatch, in order on one queue). Frame generation takes no reactive or transparency input at
all (SDK 1.1.4 `ffx_framegeneration.h`: the prepare takes depth and motion vectors only).

**What the log shows (session 08:22-08:33).** The mode change is in it: at 08:23:57 the game made
its upscale context `up to 2688x2880 -> 2688x2880` (native AA), at 08:25:36 `up to 1792x1920 ->
2688x2880` (Quality). In native AA `fsr framegen: 10 s` says 20.0-21.5 real pairs a second (each
eye's FSR frame time 44-52 ms); in Quality 31-34 real pairs (29-35 ms) in the same camp. Per eye
the FSR lines were clean in both (resets 0, out of step 0, failed 0, mv scale minus the render
size, both eyes on all eight jitter phases). The game's frame generation is FSR 3.1's (the driver
does not upgrade it) and makes one frame between each eye's real ones, so at 20 real pairs it
interpolates across ~50 ms of motion. Flames have no motion vectors and change every frame; fence
tips are thinner than a pixel at the distance: both are what optical-flow interpolation and a
temporal history get wrong first, and the error grows with the time between real images. That is
what Quality changed (two-thirds the pixels per eye, 1.6x the real images), not the masks.

**What is built.** `upscale: fsr per eye: masks 10 s: left ... | right ... | <verdict>`
(`Upscale.h` `MaskTally`): for each eye the dispatches with a reactive mask, with a transparency and
composition mask and with an exposure, their textures, how often each eye's textures were the
other eye's, how often the reactive texture changed, the flags, pre-exposure and motion-vector
scale (and how many were not minus the render size). The verdict says `BOTH EYES got the game's
reactive and t&c masks each dispatch`, `THE EYES DIFFER`, or `the game bound no reactive or t&c
mask`. If the headset run shows null masks in both eyes, the flames' answer is a reactive mask
the mod makes (AMD's generate-reactive pass needs an opaque-only colour the game does not keep);
if it shows them bound, the lever is the real rate (Quality, or the render's cost), not the masks.

**The second report (run from 08:56, Quality: 1792x1920 -> 2688x2880, 35.7-36.1 pairs/s, the
game's frame generation not used).** "Flower flicker in far dense fields, flicker at the top of
camp fence logs, toward the point." So at 36 real pairs and without frame generation it is still
there: the rate is not all of it. What the log and the code say:
- Per eye the FSR lines are clean (resets 0, out of step 0, mv scale minus the render size), and
  the jitter comes from the game's 8-frame table indexed by the frame counter, which steps once a
  tick, so both eyes take the same phase each pair and each sees all eight. Not the eyes differing.
- Far flowers and the points of fence logs are thinner than a pixel. The headset's view is 1.92 rad
  (the flat game's 0.9), so a pixel covers about twice the angle, and the profile draws more of
  that fine geometry further out (`flowers 2`, `far 1.5`, `lod 4`: LOD scales 4.219 against the
  game's 1.055). Each frame the jitter samples such a point or misses it; FSR's history averages
  that only when nothing in front of it moves, and in a headset the head always moves.
- Two sharpeners run in series on that: FSR's own (the game asks `on 0.60`, in every dispatch) and
  the mod's RCAS `sharpen 0.3` at the blit. Sharpening raises exactly the frame-to-frame difference
  of a sub-pixel point, so it turns a soft shimmer into a flicker.
- `noise_hold=1` keeps the shadows' dither still in screen space; with FSR per eye that is the case
  this file's B13 says to leave the game's turning pattern (FSR averages it). It is the owner's
  word; worth an A/B for the soft shadows on the logs, not the flowers.
- The game's texture mip bias for its upscaler: the code has a material option `MipLodBias`
  (`+0x118AB50`, a shader feature name), the value itself not found yet; not changed.

**Built: `game_sharpen`** (above): FSR's sharpening per eye, live, so the owner can A/B `0` against
the game's 0.60 without a restart. Not the shipped default until the headset says so.

### Headset test (2 minutes)

Needs: AMD Software's FSR switch on for the game (B above); the game folder's files as below.
Change only these, then start the game from the launcher (TsushimaVR.exe):

1. `vr_aa.txt` (Mod, Picture: VR anti-aliasing): **Automatic** (delete the file), or the line
   `fsr_native` to compare with the run that smeared (FSR native AA, no upscaler).
2. `upscale.txt` (Picture, Sharpness: "Testing: the game's FSR per eye ..."): exactly
   `fsr per_eye sharpen 0.3`
3. `native_stereo.txt`: unchanged (`on fallback` with the eleven words above).
4. The Graphics page must say `VR anti-aliasing: the game's FSR at Quality, because native stereo
   is on and Sharpness asks for FSR per eye ...` (with `fsr_native`: `... (vr_aa.txt, Mod,
   Picture), each eye its own FSR history ...`).

In the headset (about 90 s), outdoors: stand still 1-3 m from a fence or a tree, close the left
eye, then the right, while turning the head slowly; walk past the fence; turn quickly once.
Right: each eye sharp, no second faint copy beside edges, no smear trailing the turn. Wrong:
the smear of 2026-12-13 (the eyes' images in one history: send the log), a crash at load (the
twin), black or noise in one eye.

The log lines to send (`tsushimavr.log`):

- `upscale: the game's graphics at start: ..., AA FSR native AA` (or `upscaler FSR`), and
  `upscale: FSR ... with native stereo, each eye its own FSR context (upscale.txt fsr per_eye; testing)`
- `upscale: fsr: the game's upscaler is 4.x ...: FSR 4 from the driver`
- `upscale: fsr per eye: the right eye's context made ...` and `... the right eye's context is
  4.x ...` (both FSR 4). Bad: `NOT made`, or `without a right eye's context`.
- `upscale: fsr per eye: the first left-eye dispatch went to the game's context` and `the first
  right-eye dispatch went to the right eye's own context`
- every 5 s `upscale: fsr per eye: 5 s: left N ... right M ...`: N and M about equal (M a little
  lower with skipped second renders), `right twice 0`, `failed 0/0`, resets a handful at most
  (cuts, loads), `no own previous camera 0/0` while walking.

Back to the stopgap: Sharpness "Sharpen, medium" and `vr_aa.txt` `smaa`. Done 2026-12-14: the
owner found it right in the headset, so `fsr per_eye` is the default under native stereo
(`ChooseVrAa`, `NativeUpscaleText`; "The launcher's automatic choice" above).

### XeSS and DLSS per eye (built 2026-12-16, 🧪 not run on an Intel or NVIDIA card)

`render/PerEyeUpscale.h` (pure, `pereye_upscale_selftest`) and `render/PerEyeUpscaleGame.cpp`,
from the research below (docs/XESS-DLSS-RESEARCH.md). Only the game's import-table entries are
changed; Intel's and NVIDIA's signed DLLs are not touched, shipped or replaced.

- **XeSS** (`upscale.txt` `xess per_eye ...`, native stereo `on`): when the game makes its XeSS
  context, a twin on the same device; each `xessD3D12Init` goes to the twin too (without the
  game's temp heaps, so the two never share memory), `xessSetVelocityScale` is mirrored, and each
  `xessD3D12Execute` is routed by `EyeRouter` (right eye to the twin, the router's reset in a copy
  of the execute parameters). Ends with the game's. The game has no vendor check for XeSS, so it
  runs on any card with DP4a (the owner's RX 9070 XT included): XeSS per eye can be checked here.
- **DLSS** (`dlss per_eye ...`, native stereo `on`): the game's `slDLSSSetOptions` (fetched
  through `slGetFeatureFunction`) also goes to viewport 1; each `slSetConstants` is routed by a
  router (right render: viewport 1, a copy of the constants with that eye's reset, versions 1 and
  2 only); each DLSS `slEvaluateFeature` by a second router, the right eye's inputs a copy with the
  viewport handle (found by its GUID) pointing at viewport 1; `slFreeResources` frees viewport 1
  too. Nothing is routed until viewport 1 took the game's options. The constants' eye is checked
  against the evaluate's every call (`MISMATCHED` in the 10 s line).
- **DLSS frame generation** (always in VR): the game's `slDLSSGSetOptions` goes through the mod;
  asking for it on sends options with the mode off (`framegen: the game asked for DLSS frame
  generation ...: in VR the mod sends it OFF`), and a call that does not read as DLSSGOptions is
  not sent on. The debug panel shows `Frame gen: DLSS FG ON, held off in VR` in yellow.
- **Giving up:** 10 failed right-eye calls in a row (or the twin or viewport 1 never made) put the
  right eye back on the game's history and log `upscale: PER-EYE FAILED: xess|dlss ...`. The
  launcher reads that line from the last log and its Automatic uses FSR per eye at the next start.
- **The launcher by the card** (`ChooseVrAa`, `kAutoDlssPerEye`, `kAutoXessPerEye`): with native
  stereo, AMD and any other card FSR native AA with `fsr per_eye`; an NVIDIA RTX card DLAA with
  `dlss per_eye`; an Intel Arc card XeAA (`vr_aa.txt` `xess_native`) with `xess per_eye`. The VR
  upscaling pick (`vr_aa.txt`) is the manual override, and upscale.txt follows it.
- **A swapper** (OptiScaler) is a local test tool only, never shipped; when its module or settings
  file is there the log says `a third-party upscaler swapper is loaded ... a routing check only`.

Logs: `upscale: xess: watching the game's XeSS calls ...`, `xess per eye: the right eye's context
made`, `... took the game's init (0; ...)`, `xess per eye: 10 s: ... left N, right N ...`;
`upscale: dlss: watching the game's Streamline calls ...`, `upscale: dlss: the game fetched
slDLSSSetOptions`, `dlss per eye: viewport 1 options set`, `dlss per eye: 10 s: constants ...
routed left N right N; evaluates ...; N matched, 0 MISMATCHED ...`. Without `per_eye` the same
watch writes `upscale: xess: 10 s:` / `upscale: dlss: 10 s:` lines (one history), the control.

### DLSS and XeSS per eye (feasibility only, 2026-12-14)

The game imports both statically (`GhostOfTsushima.exe`'s import table, read-only):
`sl.interposer.dll` (NVIDIA Streamline: `slSetTag`, `slSetConstants`, `slEvaluateFeature`,
`slGetFeatureFunction`, `slGetNewFrameToken`, ...) and `libxess.dll` (`xessD3D12CreateContext`,
`xessD3D12Init`, `xessD3D12Execute`, `xessSetVelocityScale`, `xessDestroyContext`, ...).

- **XeSS: feasible, the same path as FSR.** An XeSS context owns its history; a twin from
  `xessD3D12CreateContext` + `xessD3D12Init` with the game's init parameters (copied at its call),
  `xessSetVelocityScale` mirrored, and each `xessD3D12Execute` routed by `EyeRouter` (its
  `resetHistory` and jitter per eye). Costs: the twin's VRAM and its init (pipeline builds) once.
- **DLSS: feasible, by viewport instead of a twin.** Streamline keeps one DLSS instance per
  viewport handle (its documented way to run several views, e.g. VR eyes): the right render's
  `slSetTag`, `slSetConstants`, `slEvaluateFeature` (and the DLSS options from
  `slGetFeatureFunction("slDLSSSetOptions")`) would get a second viewport id. Riskier: the tags
  and constants are per frame token and viewport, so every call of the frame must be moved
  together, and Streamline's own checks (and the frame-generation and Reflex plugins) must
  accept the second viewport. Not built; no NVIDIA card here to test.
- **Full research** (call sites, the plan, DLSS-G and XeSS frame generation, the launcher, a
  swapper as a test harness): docs/XESS-DLSS-RESEARCH.md.

## Frame generation in VR (2026-12-11, built, not headset-tested)

game-fg (2026-12-14): with `game_fg.txt` and native stereo with FSR per eye, the game's frame
generation now runs per eye instead ("The game's frame generation per eye" below); the hold-off
below stays for everything else (no switch, alternating eyes, no FSR per eye).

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
- **Only AMD's layout is read** (`render/FrameGenPolicy.h` `Decide`): the type, the layout's
  offsets and size (static asserts against SDK 1.1.x), the three yes/no fields only 0 or 1, a
  swapchain, flags in the low byte. The generation rectangle is only noted: after its first call
  the game sends one that is not a picture's (2026-12-14, with the driver's FSR 4 frame
  generation on); the call is still held off and the copy sends the rectangle empty
  (`framegen: the game's configure carries a generation rectangle that is not a picture's (...)`).
  A call that does not read as AMD's layout is NOT sent on in VR (`framegen: a frame-generation
  configure call was NOT READ and NOT SENT ON: <why>`): AMD's proxy starts in passthrough and keeps
  its last (held-off) configure, so it never makes frames in VR. The debug panel shows it in red.
  Before 2026-12-14 such calls went on untouched, and the odd rectangle turned the game's frame
  generation on in VR (2.00 presents a game frame, the eyes mixed).
- **The launcher** writes `FrameGen=0` and `DLSSG=0` for every VR start (`FrameGenOffForVr`), but
  the game's menu turns frame generation on live, so the hold-off is the guard while it runs.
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

## The game's frame generation per eye (`game_fg.txt`, game-fg, 2026-12-14, 🧪 shipped present, not headset-tested)

The owner, 2026-12-14 15:08, after the run of `fsr_framegen.txt`: "No, this frame gen is not
correct. I want you to look at the wiring, and we need to hook from the game. I should be setting
the game's frame gen on, and it should work." Now the game's own Frame Generation, switched on in
its Graphics menu (or by the launcher's VR Frame gen box), runs per eye in VR. It replaces the
hold-off ("Frame generation in VR" above) when its conditions hold; the mod's own path
(`fsr_framegen.txt`) stays available, off by default, and waits while the game's runs.

### The game's wiring (static RE, read-only copy of `GhostOfTsushima.exe`, 2026-12-14)

The game imports `ffxCreateContext`, `ffxQuery`, `ffxDestroyContext`, `ffxDispatch`,
`ffxConfigure` from `amd_fidelityfx_dx12.dll` (thunks at 0x1404B8115..0x1404B812D). One
frame-generation object (vtable around 0x14111A288) holds: AMD's FG context at +0x30, the proxy
swapchain's context at +0x60, the proxy at +0x68, the enable byte at +0x70, a "prepared" byte at
+0x14, the flags at +0x48, the frame ID at +0x78 and a lock at +0x80. Its calls:

| When | Function | FidelityFX calls |
|---|---|---|
| FG on in the menu | 0x14047B520 (vtable +0x288) | `ffxCreateContext` 0x30006 (swapchain for the window): the proxy. Thread: the game's present thread (log: 13524) |
| first prepare | 0x14047D600 (from the prepare) | `ffxCreateContext` 0x20001: the FG context (log: display 2688x2880, render up to 1792x1920, format 10 RGBA8, flags 0x8 depth inverted), on the render thread (log: 35916) |
| each render | 0x14047ADB0 (vtable +0x2A0), the prepare | frame ID + 1; `ffxConfigure` 0x20002 (0x14047DC00): the proxy, a present callback 0x14047C130 (the proxy's UI composition) when the UI is composed, NO frame-generation callback, the HUD-less colour only without the UI callback, flags 0, the frame ID; then `ffxDispatch` 0x20004 prepare with 0x2000A camera info chained: its command list, render size, jitter, motion-vector scale, frame time, near/far, FOV, metres, depth and motion vectors; sets +0x14 |
| each present | 0x14047A460 (vtable +0x2A8) | `ffxConfigure` 0x30002 (the UI resource to the proxy); `ffxQuery` 0x30003 (the proxy's interpolation command list) and 0x30004 (its interpolation texture, per made frame); `ffxDispatch` 0x20003 generation: presentColor the frame, outputs the proxy's texture, the frame ID |
| off / shutdown | 0x140478C60 | `ffxConfigure` 0x20002 off, `ffxDispatch` 0x30007 (wait for presents) |

That is AMD's documented use without the generation callback (SDK v1.1.4 `samples/fsrapi`): the
game dispatches the generation itself, into the proxy's interpolation command list; the proxy runs
it on its own queue and presents the made frame and then the real one from its own thread. The
driver's upgrade goes through the same context: on the owner's Radeon the game's FG context is
**1.1.3 (provider 0xF600000000401003), FSR 3.1 frame generation** (log 2026-12-14 13:50:41), while
the upscaler is 4.1.2 (FSR 4): the driver does not upgrade this game's frame generation now. The
per-eye twin is made through the same DLL with the game's description, so it gets whatever the
game's gets.

Why it broke in VR: native stereo renders and presents each eye; one context sees L, R, L, R and
interpolates between a left and a right image.

### What the mod does (`render/GameFrameGen.h`, `render/GameFrameGenGame.cpp`)

- **Two FG contexts:** the game's for the left eye, a twin for the right made at the game's
  create call with the game's own description and chain (as FSR per eye twins the upscaler).
- **Configure:** the game's context gets the hold-off copy (frame generation false: the proxy in
  passthrough, one present per game frame) without the HUD-less colour; the twin gets no swapchain,
  no callbacks, `FFX_FRAMEGENERATION_FLAG_NO_SWAPCHAIN_CONTEXT_NOTIFY`, generation on, the game's
  frame ID.
- **Prepare, routed:** each game prepare goes to its eye's context, the eye by the same rule as
  FSR per eye (`upscale::EyeRouter`, a second instance: a right-eye render started since the last
  call), with the eye's own frame time and a fresh history after a pause, a stale eye or no own
  previous camera. Outside native pairs (menus, cutscenes) the game's calls go on as they are.
- **Generation, per eye, the game's own call:** the game's present-time `ffxDispatch` 0x20003 is
  paired with its prepare by frame ID (`PrepareFifo`) and recorded on the mod's command list for
  that eye's context, with the eye's own captured image as presentColor and the mod's texture as
  the output. AMD's provider double-buffers the prepare's outputs by a toggle flipped at each
  prepare call (`ffx_provider_framegeneration.cpp`), so the generation must be recorded after its
  prepare and before the next: the game's own call, inside its lock, is that moment.
- **Each eye's own frame IDs (fix/vr-fg-refresh, the "ping pong", 2026-12-15):** the game counts
  its prepares one by one, so under native stereo each eye's context saw its frame ID jump by 2.
  AMD's frame interpolation treats a jump as a cut (`ffx_frameinterpolation.cpp`:
  `bFrameID_Skipped` sets `Reset`), and after a reset the made frame is a plain copy of the current
  image (`ffx_frameinterpolation.h`). Every "made" frame was therefore the new image, shown first
  with the halfway pose and then with its own, so the picture stepped back and forth. Each eye's
  prepare and dispatch now carry the eye's own count, one up per prepare (`EyeFrameId`).
  The 10 s line counts `one up` against `a jump` per eye. The XR loop logs `xr submit sample:`
  every 10 s for 8 loops in a row (per eye: real or made, pair sequence, ticket, layer and image
  pose, swapchain image).
- **Run at the eye's capture:** `FrameCapture.cpp` Submit copies the eye's image into the entry
  and runs the recorded list on the present queue before the slot's fence, so a slot that is ready
  has its made frame ready too (`capture::Frame::fgGame`).
- **Shown per eye in the headset:** the XR loop (`FsrFrameGenGame.cpp`, the same pacing as
  `fsr_framegen.txt`: `Pacer`, `Midway`) shows each eye's made frame between that eye's previous
  and new image, posed halfway, then the real pair. Each context only ever sees its own eye, so
  no made frame mixes the eyes. The headset's rate is never lowered or capped.
- **Not from the proxy:** AMD's proxy keeps one present sequence for one swapchain (one
  registered FG context, one pacing thread) and presents to the desktop window; in VR the images go
  to the headset. So the proxy stays in passthrough and the generation runs where the headset
  gets it.
- **Alternating eyes (AER):** held off (passthrough) with the reason logged: each game frame is
  one eye, so a per-eye made frame would span two game frames while the other eye is stale.
  Native stereo is the way to the game's frame generation in VR.
- **Needs:** `game_fg.txt` (shipped), native stereo `on` and FSR per eye at start (the launcher's
  automatic pick with native stereo), the game's Frame Generation ON. Otherwise the hold-off,
  with the reason in the log.

### `game_fg.txt`

The file being there is the switch (shipped present). Words: `debug=1` (AMD's tear lines and reset
marks on the made frames), `debug_view=1` (AMD's debug view), `real_only=` (far flicker A/B),
`shadow_hold=0` (his shadow's patch off: the A/B for the section below; live within a second).

### His shadow in the made frames (`shadow_hold=`, 2026-12-15, on by default; branch fix/fg-shadow-pingpong)

The owner, in the headset with FG per eye: "FG makes Jin's shadow ping-pong, like it has different
shadow maps."

**Cause.** Each eye's made frame is AMD's interpolation between that eye's last two real images,
from the game's motion vectors and AMD's own optical flow (AMD, frame interpolation, in Sources).
A shadow has no motion vectors of its own: its pixels carry the ground's, which only the camera
moves. His shadow is the one shadow that moves every frame (his body follows the headset, so the
head's sway moves it), so in the made frame it is left where the ground takes it, or doubled
(the earlier and newer place blended), while the real images on either side have it where it is.
Real, made, real, made at the headset's rate: it goes back and forth, and looks like two shadow
maps. **Not the shadow maps themselves** [log, 15:40-15:44 sessions]: `ns-right-radius 10 s:
shadow_probe=1: ... shadow/light matrices: 312 uploads compared, ... 0 with matrices that differ`,
casters per cascade equal left/right (`0.1 184/184 0, 0.2 171/171 0, 0.3 1248/1248 0`), `sun
cascades left: ... 0 with a fit that differed`, and `shadow frame left (N kept the left eye's)`:
both renders of a pair draw his shadow from the same maps and frame, and each eye's real images
show it alike. The made frames are what differs (`real_only=1` shows the real images only and is
the other A/B).

**Fix (render/FgShadowHold.h, shaders/fg_shadow_hold.hlsl).** After AMD's generation for an eye,
the mod draws a patch over the made frame: where his shadow is, in the earlier real image or the
newer one, the made frame takes the newer real image's pixels, turned from that image's camera
to the made frame's (the cameras' halfway, as the headset is given it: FsrFrameGen.h Midway),
with a 25 cm soft edge. The place comes from the capture of each image (CameraProbe.cpp
FgShadowCaster): his feet (the pose's root), head (the eye) and hands, and the direction toward
the game's sun or moon (render/SceneLight.h), laid on a flat ground at his feet: one capsule per
image from his feet to his head's shadow, 40 cm wide, wider to reach his hands' shadows (up to
1.6 m), the sun taken at least 0.25 up (a shadow at most ~4x his height). Anything else inside the
patch (his legs, a step) also comes from the newer real image, a little less smooth there. Not on
foot (the saddle, a jump: the head more than 2.6 m over his feet), no sun found, or a camera not
known: no patch. Riding is as before (the horse's shadow is not in it). The patch runs on its own
list right after AMD's, on the present queue, at the eye's capture; the headset's rate is not
touched. The shadow under a fast head turn: the patch's ground is the newer image's, half a real
frame of movement off at the patch's edge; the soft edge hides most of it.

**A/B:** `shadow_hold=0` in game_fg.txt (live): the made frames as AMD makes them.

**Logs.** At each read of game_fg.txt `game fg: shadow_hold=1 (...)`; once `game fg: shadow hold:
the game's sun (+0x14AD970 +0x90) found ...`, `game fg: shadow hold: the patch's pipeline made
(DXIL (SM 6.0), format N)` and `game fg: shadow hold: the first made frame with his shadow's patch
(the left eye)`. Every 10 s with the FG line: `game fg: shadow hold 10 s: shadow_hold=1: made
frames with his shadow's patch left L right R; without it: ... by shadow_hold=0, ... not on foot
or not known, ... no sun, ... not standing on the ground, ... no pipeline; his shadow's far end
moved X cm on average between an eye's real images (most Y, N images)`. X is what the made frames'
motion vectors miss: a few cm standing, more walking.

`game_fg_selftest` covers the word, the capsule (feet, the head's shadow, hands, the low sun's
cap, not standing, no sun), the shader's weight on the CPU (full over the shadow, none beside it
or above the horizon, the earlier place too) and the read from the newer image (exact when the
cameras only turn).

### Everything that went back and forth in the made frames (`overlay_hold=`, `shadow_hold=`, 2026-12-16; branch fix/fg-pingpong-all)

The owner, 2026-12-16 08:30 (FG per eye at 90 Hz): "Jin's shadow is fixed, but some soft shadows
and our weapon highlighting UI need the same fix to stop the ping-ponging in FG mode." The audit
of everything the mod draws or changes per frame, against the image AMD interpolates (each eye's
`presentColor`: the slot copy of the game's target from before its UI pass, render/HudSplit.h
CleanWorld, taken at the eye's capture; `hudLessColor` is sent empty, so FG never sees a UI):

| What | Drawn where | In FG's image? | Motion vectors? | Went back and forth? | Now |
|---|---|---|---|---|---|
| Weapon/scabbard/pickup highlights, finder markers, the horse's reins, the torso gadget's marker (`highlight::Draw`) | XR thread, over the shown image | no (after FG) | n/a | yes: drawn from the newer real image's projection over a made frame posed halfway | held halfway (`overlay_hold=`) |
| Gadget meshes (kunai, gourd, bombs, quiver, gear pickups; `gadgetmesh::Draw`) | XR thread | no | n/a | yes, same | rows halfway; light read where the newer image has it |
| Sparks, Chi-Homura fire (`sparks::Draw`, `flame::Draw`) | XR thread | no | n/a | yes, same (and their own motion) | halfway per spark / tongue; new ones moved by the turn |
| The game's world prompts out of a fight (UI pass pixels, `hudlayer::RecordEyes`) | XR thread | no | n/a | yes: the newer image's pixels | moved by the camera's turn to the made frame |
| Comfort vignette, combat sting, snap fades | XR thread, fixed to the view | no | n/a | no: the made frame's pose is as late for its time as the real one's | unchanged |
| Cutscene skip ring, calibration prompt, the VR menu drawn in the eyes | XR thread, from this frame's layer pose | no | n/a | no: drawn with the pose the layer is submitted with | unchanged |
| HUD quads, VR UI window, menu realm, debug panel | own OpenXR layers | no (composited by the runtime) | n/a | no | unchanged |
| Blade blood, gash decals, the realm's red tint, fortress smoke, ghost clones | the game's own draws (the mod only changes the game's state; no mod shader draws them) | yes | the game's own | as the game draws them | unchanged |
| His shadow on foot | the game | yes | no (the ground's) | yes (fixed 2026-12-15) | `shadow_hold=` |
| His and his horse's shadow in the saddle | the game | yes | no | yes (left out on 2026-12-15) | `shadow_hold=` now in the saddle too |
| Soft-shadow noise (`noise_hold`), screen-space shadows (`ss_shadows=0`) | the game | yes | no | the dither turns each tick under FSR per eye (not held then); a made frame blends two | unchanged |
| Enemies', foliage's shadows | the game | yes | no | half a step of the caster's own move, not a jump | see "Not done" |

**Overlays (`overlay_hold=`, on by default, live).** Nothing the mod draws is in FG's image: all
of it is drawn on the headset's thread over whichever image the eye shows. But each overlay was
projected with the NEWER real image's camera, and a made frame shows the world (and is posed)
halfway between the eye's two real images: every overlay was half a step ahead of the world under
it on each made frame and back on the next real one. Over a made frame each overlay is now drawn
halfway between where the eye's earlier real image had it and where the newer one has it
(render/FgOverlayHold.h), as AMD's interpolation places the world. New ones, or ones that moved
too far to be the same thing (another weapon in the finder's slot), are moved by the camera's turn
alone. When the headset's thread missed a pair, the made frame is later than halfway between the
two it has (`MadeAt`: 1 - 0.5/gap), and the made frame's pose follows the same `t`
(FsrFrameGen.h `Toward`). `overlay_hold=0` draws them where the newer image has them, as before.

**Shadows (`shadow_hold=`).** The patch now also works in the saddle (a capsule from the horse's
feet, `kRideRadius` 170 cm, to the rider's head's shadow) and reads the newer real image at the
ground point the made frame's pixel sees, the camera's MOVE turned out as well as its turn (the
turn-only read let the ground slide inside the patch at a gallop). `shadow_hold=foot` keeps the
on-foot-only patch of 2026-12-15; `shadow_hold=0` none.

**Riding: the bottom of the view warped (fix/fg-riding, 2026-12-16).** The owner, 10:35 (FG on):
"Bottom of screen warping a lot while riding the horse." The session's `shadow hold 10 s:` lines
show the saddle patch working while riding (10:22:15-10:24:45: 400-517 made frames a 10 s "in the
saddle"; the lines with 0 are the times on foot, matching the `legs: ... riding=` lines). That patch
was the cause: it reads every pixel in the capsule as the ground plane under him and turns out the
camera's move for that plane, but in the saddle the bottom of the view inside it is the horse's neck
and head and the rider's legs and hands, 1-2 m above the plane and moving with the camera. Read as
ground 2.5 m down, each made frame shifted them by the gallop's half step seen from the plane, and
the next real image put them back. The overlays are not it (the reins' marker is only shown on foot,
and the gadget meshes are held halfway, as the world). The game's own FG on the horse is not ruled
out for what may remain; the window's recording cannot show it (the desktop gets the real images
only). Now the game's depth of the newer image (copied at the same present for the gadget meshes:
game_depth.txt, or native stereo) gates each pixel of the patch: only where that image's surface is
the plane's point (within 25 cm or 12% of its distance, soft to twice that) does the patch take the
newer image; the horse, the rider and anything else above or below the plane keep AMD's made frame,
which has their motion vectors. In the saddle the patch is used only with that depth. The 10 s line
adds "N kept off the horse, the rider and anything above the ground by the newer image's depth" and
"N in the saddle without the game's depth".

**His body, the horse and the creator's look (`body_hold=`, on by default, live).** The owner, 10:55:
"Seems like the new looks we added through Samurai need the FG doubling fix, and that was the
warping I was seeing on the horse." The log fits both readings for that ride: from 10:22:15 he rode
with the creator's look (`hair topknot, ... look samurai_ink, mask fox`: `the look on the hero ...: 4
group(s) to show, 200 to hide`) and the saddle patch on; at 10:23:05 the look was reset to the
game's own (`0 group(s) to show, 0 to hide`) and he rode on to about 10:24:45. The window's
recording shows the real images only, so it cannot show which. What does not depend on the reading:
everything that moves with the camera (his body, the horse under him, what his hands hold, the
creator's groups, much of which the game simulates on the GPU: docs/DECAPITATION.md "Masked heads")
is kept in place in a made frame only by its own motion vectors, and where they are missing or wrong
AMD's frame moves it with the world under it: doubled or smeared, back on the next real image. So in
each made frame, every pixel that is near (2 m on foot, 3.2 m in the saddle, soft to 25% beyond) in
either of the eye's two real images, by the game's depth of each (copied at their presents into the
eye's own pair of textures), and is not the ground plane under him, comes from the newer real image
turned to the made frame's camera by the turn only (render/FgBodyHold.h, shaders/fg_body_hold.hlsl,
drawn after the shadow's patch). Things that move with the camera move with its place, so the turn
alone puts them where the made frame's pose wants them; where the earlier image had him and the
newer does not, the newer image's background is taken, so no ghost is left. The cost: near things
(also tall grass and a wall within reach) are shown at the real images' rate in the made frames,
turned but not interpolated. `body_hold=0` leaves them as AMD makes them. Every 10 s: `game fg: body
hold 10 s: body_hold=1: made frames with his body's patch left L right R (S in the saddle, N with the
newer image's depth only, N without the ground plane); without it: ... by body_hold=0, ... no depth
of the image, ... no camera, ... no pipeline; depths copied C, failed F`. It needs the game's depth
of each image (game_depth.txt, shipped, or native stereo's copy).

**Distant soft shadows warping as the head turns (`far_hold=`, fix/fg-distant-shadows, 2026-12-16).**
The owner, 11:45 (FG on, the session from 11:31 with the shipped profile `near 1`: splits 9.1 m and
30 m, `lod 6`): "Turning my head is warping soft shadows that are DISTANT." What the log and the exe
say about the four readings:
- **(b) the cascades' fit under a turn: not for the distant ones [static].** The sun view's fit
  `+0x653E50` calls `+0x64AFB0` -> `+0x648B00` once per cascade with r9 = a local box for cascade 0
  only (`+0x65460B: cmovne r9, r15`, r15 = 0, on the cascade index r14d). With r9 set (cascade 0, the
  nearest) the map's size is the light-space box of the frustum slice (`+0x6490E9..+0x649117`: the
  larger of its width and height), which changes as the view turns; without it (cascades 1 and on:
  30 m and beyond under `near 1`) the size comes from the camera's FOV `[camera+0x678]` alone
  (`+0x649120..`), the same for every heading, and the centre is snapped to the map's texels
  (`+0x649559..+0x6495FF`). So the distant cascades are the stable kind by design; a turn moves
  their centre a whole texel at a time. The two eyes' shadow and light matrices are the same in 81
  of the session's 94 lines (`ns-right-radius 10 s: ... 0 with matrices that differ`); in the other 13
  ONE matrix of the upload differs in some ticks (`up to 1`, a different index each time: #2, #4, #63,
  #94, #96, #106, #132, #246), not the sun's cascades as a set (`cascades=left`).
- **(c) the body or shadow patch: not by design** (the body patch takes what is within 2-3.2 m, the
  shadow patch a capsule round his feet, both by the game's depth), and an A/B: `body_hold=0`,
  `shadow_hold=0`.
- **(d) the screen-space shadows: off** (`ns-soft-shadows 10 s: ss_shadows=0: the screen-space shadows
  dropped in 486 renders, drawn in 0`).
- **(a) the made frames: the one left that a turn drives.** Far off, a made frame is AMD's
  interpolation of soft, low-contrast penumbrae and dither between two real images under the turn's
  motion vectors plus its optical flow; a soft edge is the kind of feature optical flow tracks worst.
So, `far_hold=` (on by default, live): in each made frame what is 50 m or more away in BOTH real
images (by the game's depth of each, the body patch's copies) comes from the newer real image turned
to the made frame's camera. Far off the turn is the whole of the camera's motion (a gallop's half
step is 0.2 degrees at 50 m), so this is what the made frame should show there, with no
interpolation left to warp it; a nearer thing's edge in front of it (a tree, a roof) stays AMD's
in either of its places. It is drawn in the body patch's pass (shaders/fg_body_hold.hlsl), so it
costs nothing more. `far_hold=0` leaves the far part as AMD makes it. The 10 s line: `game fg: body
hold 10 s: body_hold=1 far_hold=1: made frames with the patch ... left L right R (F with the far
part, ...)`. If the warping stays with it, it is in the real images too: then `real_only=1` (the
made frames hidden) should show it as well, and the next suspects are the soft shadows' per-frame
dither under FSR per eye at about 24 images a second per eye (`noise_hold=always` holds it: A/B)
and `near 3` against `near 1` (`stereo_profile.txt`).

**Cuts, and the road near him (fix/fg-holds-cuts, 2026-12-16).** The owner, 12:20 (FG on, the
session from 12:09 with `far_hold` and `body_hold`): distant soft shadows steady, but "now close
rendering is broken — Genjutsu changes road and sky, and road textures break." Two causes, both in
the body patch:
- **The road.** `body_hold` took what was within 2 m on foot (3.2 m in the saddle) and not on the
  plane at his feet from the newer image by the turn only. His eyes are 160-170 cm over the road, so
  the road ahead and beside him was within reach of that test; wherever it was not on the flat plane
  through his feet (a slope, a kerb, the camber, a step) it counted as his body and was turned with
  the head instead of interpolated: as he walked, its texture slid and broke at the made frames.
  `body_hold` now takes what is within 120 cm on foot (his hands out, his sleeves, a held blade) and
  220 cm in the saddle (the horse's head and neck; the road is 240 cm or more down), so the road is
  never in it; the plane test stays for what is left.
- **Cuts.** Genjutsu's swap (12:11:56: `THE SWAP ... (1.8 m apart)`) put the eye's two real images
  1.8 m apart. No made frame between them is right, and the patches (the turn only, the plane, the
  capsule) laid the newer image's pixels where they did not belong: the road and the sky jumped. Now
  a camera that moved over 120 cm, or turned over 25 degrees (600 degrees a second at 24 images a
  second per eye), between an eye's two real images is a cut (FgShadowHold.h `IsCut`; a gallop moves
  about 60 cm): the made frame is the newer image whole, turned to the made frame's camera (the body
  pass, also without a depth), the shadow patch is left out, and the overlays are the newer image's.
  Kage-Kubi's blink, teleports and recentres are cuts the same way. The 10 s line adds `cuts between
  an eye's images ... N, made frames that were the newer image whole there N, shadow patches left out
  there N`, and `fg overlays 10 s:` adds `across a cut (as the newer image has them) N`.
The sky is not a cause: its depth is 0 (reverse-Z), which reads as 100 km, far, and the turn alone is
exactly its motion.

The mask probe's walk (`mask_probe=1`) also follows the lookup's other branch now: in the 11:31
session every mask pass ended in `failed: no index` because the mask's record has no table index
and its entry is `[record+0x20]` itself (`+0x50183F`). All passes counted as the left eye's: the
right render's mask passes were not seen with the second render's flag set (open).

**Not done: other casters' shadows, and the game's shadow mask.** A generic hold ("take the newer
image where the shadow changed between the two real images") needs, per eye, either the sun's
shadow mask (written by `+0x64FB70` into `[+0x338AEF0]+0x48`, docs/NATIVE-STEREO.md B13) or the
game's motion vectors with both real images, so a change not explained by motion can be told from
motion. The mask is an engine texture object; the D3D12 resource behind it, its format and the
point in each eye's render where it is final are not known yet (static RE plus a live capture),
and a luminance heuristic without motion vectors would also take every moving thing (enemies,
water, foliage) from the newer image, losing FG's smoothness there. Enemies' and swaying foliage's
shadows move at their casters' own speed, so on a made frame they lag by half of that step (a few
cm), not by the camera-locked jump his own shadow made. Next step if the owner still sees one:
read the 10 s lines for which band it is, then locate the mask resource live.

**The sun's shadow mask per eye: what is known (2026-12-16, branch fix/fg-shadow-mask, research
only; static, build v1053.9.1110.1020, read-only copy of the exe).** The generic hold ("on a made
frame, take the newer real image where the two real images' sun masks differ") needs each eye's
mask. Found so far:
- **The pass.** `+0x64FB70(rcx, context rdx, camera r8, mask r9)` is queued once per drawn cascade
  by the sun view's draw `+0x6451C0`; r9 is the mask's 0x20-byte texture object (B13:
  `[+0x338AEF0]+0x48`). The engine is bindless: each input is turned into a descriptor index by
  `+0x7E0EF0` (SRV) and the mask by `+0x7E0FE0` (UAV, at `+0x64FCF7`, its index stored at
  constants +0xE0), and the pass records into the engine's own context, not straight into a D3D12
  list.
- **From the texture object to the D3D12 resource.** `+0x7E0FE0` makes a UAV every call: it takes a
  descriptor slot (`+0x505150`, `+0x4FF230` gives its CPU handle), makes sure the texture exists
  (`+0x4FCD50(+0x1CF4400, record)`), looks the resource up with `+0x501810(record)` and calls
  `ID3D12Device::CreateUnorderedAccessView` (vtable +0x98) with `[result+8]`. So:
  `record = *(u64*)(object+0x10)` (the object's +0x1C bit 0x4000000 says it is made);
  `+0x501810`: `i = *(i32*)(record+0x38)` (no resource when negative), `k = *(i32*)(record+0x3C)`
  when the dword `+0x149CEA8` is not 0 else 0, `entry = *(u64*)(*(u64*)(*(u64*)(+0x149CD38) + i*24)
  + k*8)`, and the `ID3D12Resource*` is `*(u64*)(entry+8)`. The record also holds the description
  from +0x40 (+0x40 the DXGI format, +0x44 the width, +0x48 the height, +0x50 the dimension, +0x54
  the mips, +0x78 flags; `+0x4FCD50` reads them to create it through `+0x414200`, a pooled
  allocator). The `k` index (two per record when the global is set) points at per-frame copies.
- **Two ways to name it live, both read-only:** (1) a mid hook after `+0x64FCF7` reading the chain
  above from the object r9 had at the pass's entry; (2) a hook on `CreateUnorderedAccessView` that
  takes the resource created on the pass's thread between `+0x64FCF7` and `+0x64FCFC` (no table
  walk, the D3D12 object itself).

**What is NOT known, and why nothing was built.** Copying the mask per eye means a `CopyResource`
on a D3D12 list at a point where the mask holds that eye's final mask, from the exact state it is
in there. Unknown: which list and where the engine's recording turns into D3D12 commands; the
mask's state after its last reader (the shadow filter `+0x643350` reads +0x48 and +0x50); whether
`+0x414200` aliases its memory with other transient targets later in the render (then the copy at
present, as native stereo's depth copy does, would read something else); and whether `k` flips per
render (two masks, one per eye, would make the copy unnecessary). A wrong state before a copy can
remove the device (a crash), so no copy was guessed. A luminance heuristic was not built either.

**The probe (`mask_probe=1` in game_fg.txt, read-only, branch probe/shadow-mask).** Nothing is hooked
until the word is first seen; then one mid hook at `+0x64FCFC` (right after the mask's UAV is made;
the bytes at `+0x64FCCF`, the call's target `+0x7E0FE0` and the lookup `+0x501810` with its two
globals are checked in memory first) walks the chain above with guarded reads only, never calling
the resource. Each pass is counted for the left render, the right render (the second render of a
pair tick) or "not a pair's". Every 10 s, per kind of render: `mask probe 10 s: left renders: N mask
passes; resources 0x... xN[, ...]; format F, WxH, dimension D; per-frame copies yes|no (k 0: a, k 1:
b; the other copy 0x...); failed: <step> n | none`, and `mask probe 10 s: pair ticks: the right
render's mask the SAME resource as the left's in S, a DIFFERENT one in D`. At the word: `game fg:
mask_probe=1 (...)` and once `mask probe: the sun's shadow mask pass (...) found and hooked`. While
a draw trace captures (draw_trace.txt saved), each pass adds `NOTE shadow mask eye=left|right
resource=0x... k=K counter=C` to the trace, in the trace's global order, so the barriers on that
resource in the lists after it are that eye's. `shadow_mask_probe_selftest` covers the word, the
walk and each step that fails, the 10 s numbers, and the places (made, and on the pinned exe with a
byte changed at each).

**Headset capture (one session, FG on or off, native stereo pairs running):**
1. Add `mask_probe=1` to game_fg.txt (live). Play outside in sun for 30 s. Log: `game fg: mask_probe=1`,
   `mask probe: ... found and hooked`, then `mask probe 10 s:` lines for left and right.
2. While still outside in pairs, save `draw_trace.txt` once (touch it: the next 4 presents, 2 pairs,
   are traced to `draw_trace_<n>.log` next to the DLL). Needs `draw_trace.txt` present at game start.
3. Remove `mask_probe=1`. Hand over tsushimavr.log and the draw_trace log.
From these: the mask's state at each eye's present and after its last reader, whether another
resource is aliased onto it (barriers of type ALIASING, writes to it after the shadow filter), and
whether each eye has its own copy (`k`, SAME/DIFFERENT). Then the copy goes where native stereo copies
the main depth, the previous copy is kept per eye, and the made frame takes the newer real image
where the two masks differ (dilated, feathered), as `shadow_hold=mask`.

**What the probe showed (the owner's sessions of 2026-12-16 up to 14:53, about 1,900 `mask probe` lines,
read only).** From the 12:09 session on (after the negative-index fix) every pass walked with `failed: none`:
- **One mask for both eyes, reused.** Each session has exactly one resource (e.g. `0x2058B6013D0`)
  for every pass of both renders, and every pair tick says `the right render's mask the SAME
  resource as the left's` (e.g. 325 of 325, DIFFERENT 0). `k` is always 0 (`per-frame copies no`):
  no second copy. So the right render overwrites the left's mask; a hold needs the mod's own copy
  per eye, taken before the next render's mask pass (at each eye's present, as the main depth is).
- **Format 61 (R8_UNORM), 1792x1920**, the render size per eye (FSR's input, 2/3 of 2688x2880).
- **The right render's passes are seen** (the 11:31 question is closed): left and right count the
  same (975/975, 972/972), three passes per render (one per drawn cascade, about 325 renders of
  each eye per 10 s).
- **Not answered: the mask's state at each eye's present, and whether anything else is written
  into its memory between its last reader and the present** (aliasing, a discard, a later write).
  No draw trace was saved today (`draw_trace.txt` was there at start, so the hooks were in, but
  it was never saved again in game), and a copy from a guessed state can remove the device. So
  `shadow_hold=mask` is still not built.
The draw trace's depth section now follows the mask too (branch fix/fg-shadow-mask): the
resource each `NOTE shadow mask` names gets a `shadow-mask 0x...` row with its NOTEs per eye,
every transition, UAV barrier, aliasing, discard and copy on it in execution order with the
queue each list ran on (`q=0x...(direct|compute|copy)`), and `----- present N: all=<state>`
at each present: the state a copy at present starts from. The raw `## trace` lines already
have all of it with the DLL from before this, only not sorted into execution order.

**The 1-minute capture that answers it** (native stereo pairs, FSR per eye, outside in the sun,
`mask_probe=1` in game_fg.txt, `draw_trace.txt` in the game folder at game start):
1. Stand outside in sun where the samurai's and an enemy's or a tree's shadow are in view for
   20 s (`mask probe 10 s:` lines with `failed: none`).
2. Save `draw_trace.txt` again (open it, save). The next 4 presents (2 pairs) go to
   `draw_trace_<n>.log` next to the DLL (log: `draw trace: armed, recording the next 4 frames`, then
   `draw trace: wrote ...`).
3. Do it once more 10 s later (a second trace, to see the same pattern twice), then quit or keep
   playing. Hand over `draw_trace_<n>.log` (both) and tsushimavr.log.
From the `shadow-mask` row: the state at each present (the copy's `before`), whether the right
eye's NOTE comes after the left eye's present (then a copy at the left present holds the left
mask), whether the mask is written, aliased or discarded after its last read and before the
present, and the queue (a compute queue's work needs the present's wait to be after it). Then
`shadow_hold=mask` is built with that state, as native stereo's `depth_state=` was measured.

**Logs.** At each change: `game fg: shadow_hold=1|foot|0 (...)`, `game fg: overlay_hold=1|0
(...)`. Every 10 s: `game fg: shadow hold 10 s: shadow_hold=...: made frames with his shadow's
patch left L right R (S of them in the saddle, with the horse's); without it: ... by
shadow_hold=0, ... in the saddle by shadow_hold=foot, ...` and `fg overlays 10 s: overlay_hold=1:
made frames with the overlays held halfway left L right R, as the newer image has them N
(overlay_hold=0), without the earlier image N; held / moved by the camera's turn only: highlights
and markers a/b, sparks a/b, fire a/b, gadget meshes a/b; the game's world prompts moved on N made
frames; the camera's turn on a made frame X px on average (most Y, N frames): what the overlays
were off by before; pairs the headset missed: made frame later than halfway N, not held N`.

`game_fg_selftest` covers the words, the riding capsule, the read with the camera's move turned
out (moved only and turned only), MadeAt, Between, CameraShift, each overlay kind (held, moved,
another thing, nothing), a whole view (another frustum not mixed) and Toward.

### The launcher

The VR profile's Frame gen box is the game's own Frame Generation now: ticked, Play writes the
game's `FrameGen=1` for VR where the mod runs it per eye (native stereo and an FSR pick), and
`DLSSG=0` always in VR (DLSS frame generation is not routed). The player's own settings (`own`)
keep `FrameGen` in VR the same way. The launcher no longer writes `fsr_framegen.txt`. The System
page's Before Play says "Game frame generation: per eye in VR" instead of the warning.

### Logs

- `game fg: game_fg.txt is there ...`, then `game fg: PER EYE: ...` or `game fg: held off in VR
  (passthrough, no made frames): <why>` whenever the mode changes.
- `framegen: the game's frame generation is 1.1.3 (provider ...): FSR 3.1's` (the game's
  context) and `game fg: the right eye's frame-generation context made with the game's own
  description (...)`, `game fg: the right eye's frame generation is X (provider ...): FSR 4 ...`
  or `FSR 3.1 frame generation (the driver did not upgrade it)`.
- `game fg: the game's frame generation is ON: per eye in VR (the proxy kept in passthrough)`.
- Firsts: `game fg: the first left-eye prepare went to the game's context`, `... right-eye ...
  the twin`, `game fg: the left eye's first generation recorded (0): frame N, 2688x2880, ...`,
  `game fg: the left eye's first image taken for its generation`, `fsr framegen: the made frames
  now come from the game's own frame generation per eye (game fg)` and `fsr framegen: the first
  made pair from the game's frame generation shown`.
- Every 10 s: `game fg: 10 s (per eye, the game's FG ON): prepares left L right R ..., generations
  recorded left / right, failed, without their prepare, no eye image yet, ring busy, size not the
  game's, sent on as the game's; captures left / right, recorded but never captured; FIFO dropped;
  recording CPU ...` and `fsr framegen: 10 s (made by the game's frame generation per eye (game fg)):
  ... real pairs/s, ... made pairs/s, ... added latency avg ... ms`.
- Debug panel: `Frame gen: game ON, per eye` (green).

### Headset test

Native stereo on, the launcher's automatic VR upscaling (FSR per eye), Frame Generation ON in the
game's Graphics menu (or the VR Frame gen box, then Play). Walk, gallop, turn by the stick. Expect:
eyes fused, no doubling between the eyes, smoother motion than with it off; the debug panel's
green line. In the log: `game fg: PER EYE`, the twin made, the first prepare and generation of
each eye, and the 10 s lines with prepares and generations about equal per eye, `without their
prepare` and `recorded but never captured` near 0, made pairs/s near real pairs/s. Then Frame
Generation OFF in the menu: `game fg: the game's frame generation is off`, nothing made.

### Sources

AMD FidelityFX SDK v1.1.4, MIT (https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK):
`ffx-api/include/ffx_api/ffx_framegeneration.h`, `dx12/ffx_api_dx12.h` (the types 0x20001-0x2000A,
0x30002-0x30007), `ffx-api/src/ffx_provider_framegeneration.cpp` (configure with no swapchain
notify, the prepare's toggle, the dispatch), `samples/fsrapi` (the use without the callback). The
game's calls: a read-only copy of the game's exe, addresses only. No other mod's code.
AMD GPUOpen, FidelityFX frame interpolation (FSR 3.1 frame generation: game motion vectors plus
optical flow): https://gpuopen.com/manuals/fidelityfx_sdk/techniques/frame-interpolation/

## FSR frame generation per eye (`fsr_framegen.txt`, 2026-12-14, 🧪 experimental, opt-in, not headset-tested)

The owner, 2026-12-14, after FSR 4 per eye under native stereo: "can we get frame gen working
next?", and on our own depth warp (`feat/vr-framegen`, kept for reference, not merged): "I want
the FSR4 frame gen because we want vectors from the game, not interpolation" (meaning frames made
from the game's own motion vectors, not guessed between images).

### What it does

- **One AMD frame-generation context per eye**, made by the mod through the game's own
  `amd_fidelityfx_dx12.dll` (the import table's original entry points, the same DLL and calls as
  the game, so the driver's FSR 4 / ML frame generation applies on a Radeon RX 9000). AMD's DLL
  is never patched. Each eye has its own history, and the eyes never mix.
- **FSR 4 when the driver offers it.** Before the first context the mod lists the DLL's
  frame-generation providers (`ffxQuery` GET_VERSIONS for the frame-generation create type) and
  asks for the first FSR 4 one (`4.x`) with a chained OVERRIDE_VERSION; if that is not made, the
  DLL's default. In VR it is the only frame generation: the game's own is held off (above).
- **The game's own inputs, per eye.** At each of the game's FSR upscale dispatches that FSR per
  eye routes to an eye (`UpscaleGame.cpp` `RouteDispatch`), the mod copies that eye's motion
  vectors and depth on the game's command list (ring of 4, under the eye's ticket), with the
  dispatch's jitter, motion-vector scale, frame time, near/far, vertical FOV and metres factor.
  The eye's present carries the ticket (`capture::Frame::fgTicket`), so the made frame gets the
  inputs of its own image. The camera (position, forward, right, up) comes from the camera hook
  (`RenderedView::camera`) and is chained as AMD's camera info.
- **No swapchain.** The context is configured with `FFX_FRAMEGENERATION_FLAG_NO_SWAPCHAIN_CONTEXT_NOTIFY`
  ("only run frame interpolation and not modify the swapchain"), and swapChain null. Each new real
  pair, on the headset's command list: the configure, the prepare dispatch (depth, motion vectors,
  camera), then the frame-generation dispatch with the eye's final image as `presentColor` and the
  mod's own texture as `outputs[0]`. This is the call order of AMD's sample when it does not use
  the swapchain's callback (`samples/fsrapi/fsrapirendermodule.cpp`, SDK v1.1.4).
- **Shown through our XR loop.** The made frame (the moment between pair N-1 and pair N) is shown
  first, with the pose halfway between the two pairs' (the runtime turns it to the live head),
  then pair N. The game's swapchain proxy is not used; the game's own frame generation stays held
  off in VR ("Frame generation in VR" above).
- **Pacing:** made frames take half the pair's headset frames, rounded down (at least one, and at
  least one for the real pair): at 24 pairs/s on 72 Hz it goes made, real, real; at 36 pairs/s
  made, real. When the pairs come at the headset's rate, nothing is made. The headset's rate is
  never lowered or capped.
- **Latency (the owner's choice, measured):** pair N is shown as many headset frames later as the
  made frame takes: at 24 pairs/s on 72 Hz, one frame (about 14 ms).
- **Needs** upscale.txt `fsr per_eye` with native stereo `on` (the right eye's FSR context), and
  matched pairs shown from the head. Otherwise nothing changes, and the reason is logged.

### `fsr_framegen.txt`

The file being there is the switch. Optional words: `debug=1` (AMD's tear lines and reset marks
on the made frames), `debug_view=1` (AMD's debug view in the made frames), `only=1` (tests: the
made frame for the whole pair's time).

### Logs

- `fsr framegen: fsr_framegen.txt is there (EXPERIMENTAL): ...`; `... but FSR per eye is not on`.
- `fsr framegen: the first copy of the left eye's inputs recorded (...)`, on the game's thread.
- `fsr framegen: frame-generation providers offered: <name (id), ...>; the FSR 4 one is asked for`
  (or `no FSR 4 among them ...`), once; `framegen: the game's frame generation is X (provider ...)`
  at the game's own context.
- `fsr framegen: the left eye's frame-generation context made (0): display ..., render up to ...,
  format 10, flags 0x8 ...` and `fsr framegen: the left eye's frame generation is X (provider
  0x...): FSR 4 from the driver` (or `not FSR 4`), the same for the right eye.
- `fsr framegen: the left eye's first made frame: configure 0, prepare 0, generate 0 (...)`; any
  failure the same way (the first 10).
- `fsr framegen: in use: ...` / `not used now: <why>` (each condition its own words) /
  `nothing made now: the runtime gives the mod only part of the headset's frames ...`.
- Every 10 s: `fsr framegen: 10 s: the runtime gives R Hz of the headset's H Hz [DIVIDED ...]; X real
  pairs/s, Y made pairs/s, Z headset frames/s (P/s of them a matched pair) of which W/s
  showed a made frame; added latency avg A ms (...); B headset frames a pair; the dispatches' CPU
  time ...; failed, no inputs, pairs at the headset's rate; game thread: copies, presents with
  one dispatch before N, with another count M`. The last two show whether each present got its
  own dispatch (M should stay 0).

### Headset test

Native stereo with `upscale.txt` `fsr per_eye ...` as the owner runs it, plus `fsr_framegen.txt`
(empty). Walk, gallop, turn by the stick, swing the blade. Expect smoother motion than without it,
eyes fused, no doubled edges between the eyes. Look for the provider line (`FSR 4 from the
driver`), the first made frame's `configure 0, prepare 0, generate 0`, and the 10 s line: made
pairs/s close to real pairs/s, added latency about one headset frame. Then `debug=1` once to see
AMD's markers.

### The first live run (2026-12-14 12:00-12:10) and fix/fsr-framegen-2

What the log showed:
- The inputs were copied, both eyes' FG contexts were made (`display 2688x2880, render up to
  2688x2880, format 10, flags 0x8`), and the first made frames went through: `configure 0,
  prepare 0, generate 0`. The provider was `1.1.3 (provider 0xF600000000401003)`: FSR 3.1 frame
  generation, not the driver's FSR 4 one.
- Nothing more was made because **the runtime halved the app's rate while pairs ran**: `xr:
  headset rate 72.0 -> 36.0 Hz (xrWaitFrame's display period)` came within seconds of each pair
  run (12:02:50, 12:06:46, 12:08:57, ...), and went back to 72 Hz when the pairs stopped
  (12:05:38, 12:07:04). The XR loop then ran at 35.8 fps (`xr: loop frame avg=27.94 ms`), with one
  pair every frame it got (`1.00 headset frames a pair`, `pairs at the headset's rate (nothing
  made) 330`). That is most likely Virtual Desktop's own spacewarp (Synchronous Spacewarp, SSW, on Automatic):
  the runtime fills the other 36 frames itself. The mod gets no frame between pairs to show a made
  one in, and it never lowers, caps or fights the runtime's rate. **For FSR's made frames, turn SSW
  off in Virtual Desktop** (or set it so it does not engage); then the app keeps 72 Hz, the pairs
  come about every second frame, and the made frame fills the other.
- `not used now: the eyes are not a matched pair shown from the head` was right each time: every
  one came as the pairs stopped (the sync stereo lines show 0 pairs/s just after). The line now
  names which condition held (`render/FsrFrameGen.h` `Decide`, `GateWhy`).
- `19.9 headset frames/s`: the count took only the frames that showed a matched pair, on a loop
  the runtime held at 36 Hz. It now counts every headset frame with the switch there, says how
  many showed a matched pair, and starts with `the runtime gives X Hz of the headset's Y Hz`
  (`DIVIDED ...` when the runtime's spacewarp has it).
- **FSR Quality (1792x1920 -> 2688x2880) is handled as AMD expects:** the prepare dispatch gets
  the game's render size, its motion vectors and depth at that size, the motion-vector scale the
  game gave its upscaler, and the made frame is at the display size. The FG context is now made
  for the game's quality mode's largest render size, and made again when the game makes its
  upscale context again (a quality change) or the render size grows past it
  (`... frame-generation context is made again: ...`). A right-eye frame time under 1 ms (the
  first dispatch's 0.1 ms) is replaced by the eye's last real one.

### Licence and sources

AMD FidelityFX SDK, MIT (https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK, v1.1.4:
`ffx-api/include/ffx_api/ffx_framegeneration.h`, `ffx_api_types.h`, `dx12/ffx_api_dx12.h`; the
provider `ffx-api/src/ffx_provider_framegeneration.cpp` and the sample read for the call order).
The mod takes only the layouts and constants (`render/FsrFrameGen.h`, with the notice in
`render/FfxApi.h`); AMD's DLL, loaded by the game as it always is, does the work. No other mod's
code.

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
- **DLSS and XeSS per eye**: feasible (XeSS as a twin context like FSR, DLSS by a second
  Streamline viewport; "DLSS and XeSS per eye" above), not built until FSR per eye is right in
  the headset.

## Tests

`build\bin\upscale_selftest.exe`: the words (`per_eye` too), the per-eye routing (`EyeRouter`:
left then right, skipped and lost dispatches, resets, frame times, routing off and back; a
5000-tick session with native stereo's current words where no dispatch crosses eyes), the start
line with per eye, RCAS on the CPU (flat stays flat, black and white,
the range), the advice, the FidelityFX layouts, frame generation held in passthrough in VR (`FrameGenPolicy.h`:
AMD's layout or left alone; where the cap waits, never twice a frame), and the sharpened blit on the software device
as DXIL and DXBC against the CPU (at most 1 of 255 apart).

`build\bin\fsr_framegen_selftest.exe` (39 checks): AMD's surface formats and resource states as
the mod hands them over (and to D3D12), the FG flags from the game's upscale flags, a texture's
description, the camera info; `fsr_framegen.txt`'s words; the pacing (3 headset frames a pair:
made, real, real; 2: made, real; 4: made, made, real, real; at the headset's rate nothing made; a
cancelled made frame; `only`); the halfway pose.
