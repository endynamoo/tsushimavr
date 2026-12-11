# Native (synchronous) stereo: research, the chosen path, and the first step

> **Status for 0.2, the Samurai update (2026-12-09):** 0.2 renders with **alternate eye
> rendering (AER)**, one eye per game frame (`stereo_on.txt`). Part B's `on` mode (SyncStereo,
> the tick's render half run twice) is an **early same-frame test, not true native stereo**: its
> second render re-fits the sun's shadow cascades from the right eye's own camera, so leaf and
> soft shadows flicker (B9's `shadow_frame=left` did not end it). It stays **off by default** (no `native_stereo.txt`; not in the shipped defaults,
> `src/core/ShippedDefaults.h`), and the launcher's Picture page names it "Both eyes in each
> frame (early test, not true native stereo yet)". True native stereo (both eyes from one
> moment, each with its own shadow and history state) is planned for the next update. What
> depends on it today (FSR per eye, docs/UPSCALE.md) is a test with it, not a 0.2 feature.
>
> **2026-12-11 (B11):** branch `feat/native-stereo-2` brings B10's sun cascades in and adds three
> opt-in words for the flicker and ghosting (`gpu_wait=`, `skin_wait=`, `history_cut=`), each
> logged, with a 3-minute headset A/B. The aim: `on fallback` as an opt-in experimental mode,
> AER still the default. Not tried in the headset yet.

Two ways, one switch file: **part A** (sections 1-7) makes both eyes from one rendered view and
its depth; **part B** (2026-12-06, after section 7) renders both eyes in one game tick, the
engine running its render half twice. Part B's places are all checked in our exe.

Written 2026-12-03; brought onto main 2026-12-05 (branch `feat/depth-stereo`, section 4b).
Part B's `on` has since run in the headset (B7 to B9). Tags as in
RE-NOTES: **[static]** read in code or the exe, **[live]/[screen]** measured before (cited),
**[trace]** read from `draw_trace_1.log` (2026-12-03 19:48, 4 frames), **[offline]** checked by
a self-test on the software device, **[web]** a public source (listed at the end; treated as
claims, not facts), **[guess]** not checked.

**The switch, `native_stereo.txt`, is OFF by default** (no file, no change at all: no hooks, no
pipeline, no copy). It is not tested in the headset. Without the file at start the mod does not
even read it again while the game runs.

**2026-12-08: no trace is missing.** Part A's one value, `depth_state`, was measured by the
barrier trace on 2026-12-05 (`draw_trace_2.log`, bout A of section 6): the main depth
(2560x1440, format 20, last clear flags 3, `aliased=0 discards=0 mismatches=0`) is
`NON_PIXEL_SHADER_RESOURCE` at all four presents, so **`depth_state=0x40`**. The gadget meshes'
depth copy (`game_depth.txt`, `gamedepth::kMeasuredState`) has used it since, with no device
removed (2026-12-08's log: 259,902 copies). Part B (`on`) needs no trace at all; it was blocked
by the check of its places, which looked at memory, where the mod's own camera hook had already
changed RebuildProjection's first bytes. It now checks the exe file's bytes, and `on` renders
both eyes in each tick (B7).

## 1. The problem

Today the game renders one eye per frame (alternate-eye rendering, AER): the camera hook moves
the view by half the eye distance, alternating (`stereo_on.txt`, `g_pairStereo` in
`src/game/CameraProbe.cpp`), and the headset shows matched pairs (`ShowingPair`,
`src/xr/HeadTracking.cpp`; `pair` numbers in `src/render/FrameCapture.cpp`). Without
`stereo_on.txt` both eyes get one image (mono, no depth). AER:

- halves each eye's rate (the game must run at twice the headset's rate);
- the two eyes of a pair are one frame apart in time (a moving sword or enemy is in two places);
- the game's temporal AA and upscalers (TAA, DLSS, FSR) blend each frame with the previous one,
  which is the OTHER eye: history shared across 6.4 cm of parallax (docs/FSR4.md on
  `feat/fsr4`: per-eye history is the long-term fix). This is the shimmer in the recordings.

The goal: both eyes from the same moment, every frame.

## 2. How other mods do it

| Mod / engine | What it does | Notes |
|---|---|---|
| **UEVR** (Unreal 4/5) **Native Stereo** | Turns on Unreal's own stereo path (`IStereoRendering`): the engine renders two views per frame itself. | "Fully synchronized eye rendering", usually the fastest, TAA intact; crashes or bugs in some games [web: UEVR docs]. Only possible because the engine has a stereo path built in. |
| **UEVR Synchronized Sequential** | Renders two frames on the same engine tick, one per eye. "Skip Draw" skips the viewport draw on the next tick; "Skip Tick" skips the tick entirely. | Slower than native, TAA ghosts (shared history), particles may run at the wrong speed [web: UEVR docs]. This is "call the frame twice with the camera changed". |
| **UEVR AFR** | Alternates eyes, game time advancing in between. | Eye desync, "usually nausea"; last resort [web: UEVR docs]. What this mod does today. |
| **R.E.A.L. VR** (Luke Ross; Cyberpunk, RDR2, Elden Ring ...) | AER, "AER v2" (2023) with less ghosting; DLSS ray reconstruction in some games [web: MIXED]. | No public source found for a "synchronized" mode; the public descriptions are all AER. Not confirmed either way. |
| **REFramework** (praydog; RE Engine) | AER/AFR in at least some titles ("left and right eyes aren't synced") [web: VRto3D wiki]. PureDark's fork adds **AFW**, alternate frame warping: AER with the missing eye made by warping, "fixed DLSS wobbling", volumetrics differ between eyes, ~500 MB VRAM [web: PureDark release notes]. | AFW's mechanism is not published in those notes. |
| **Cyberpunk VR port** (local clone `C:\Apps\cyberpunk-vr-port`, docs/CYBERPUNK-PARITY-PLAN.md) | Default: engine side-by-side, two eye cameras cloned in one frame (`src/Stereo/EngineStereo.cpp`). Alternative: a real second engine view (VRCAM). Fallback: AER + **OSR**, the other eye reconstructed every frame from the drawn eye's colour and depth plus that eye's previous real frame (`docs/osr-20261104.md`, `src/Render/Osr.cpp`, after OFXR-Bridge's OSR). | OSR: 4 compute passes, ~0.4-0.6 ms; the hard part was holes beside near hands (150-250 px wide) and history from moving objects. |
| **vorpX "Z-Buffer 3D"** | One image, depth from the z-buffer, two eyes made from it; "Geometry 3D" renders twice. | Z-buffer mode is cheaper and "can look flat"; Geometry is the higher quality [web: vorpX review]. |
| **Stereo shading reprojection** (Meta, Unity) | Renders depth for both eyes, shades one eye and reprojects its pixels into the other, re-shading where the depth test fails. | Artifacts at object edges; threshold depth test [web: Meta blog]. |

The pattern: the best results use an engine's own stereo or second view. Where none is
available, mods either render sequentially (half rate, shared TAA history), alternate (AER), or
make the missing eye from colour and depth (Z-buffer 3D, OSR, AFW).

## 3. Feasibility in this engine (Nixxes' PC port of Sucker Punch's engine, D3D12)

### 3a. A second view per frame (true native stereo)

What is known:

- One main view, `View` at `+0x1EF09D0` (vtable `+0x1155820`), posed by `View::SetPose`
  `+0x8072C0`; 11 callers [static/live, RE-NOTES "Main view and camera"]. Camera updates pair
  one to one with presents [live].
- The renderer has view kinds: strings `VIEW`, `VIEW_SHADOW_MAP`, `VIEW_VISIBILITY`,
  `VIEW_IMPOSTER`, **`VIEW_SPLIT_SCREEN`** (table `+0x17A3820`), classes `CViewShadowMap`,
  `CViewVisibility` [static, HEAD-SHADOW-PLAN.md 3B]. So several views are rendered per frame
  (the sun cascades are views), and the engine once knew split screen [guess: Sucker Punch's
  engine is shared with the inFAMOUS games; Legends is online only, so the path may be dead].
- "Built-in side-by-side stereo" settings at `+0xBC..+0xC8`: not saved, no drawing code found
  [static, RE-NOTES "Open or unsuccessful"]. "Second view in the same frame: not found";
  the loop at `+0x642BEB` poses extra views but how a view is submitted is unknown [static].
- The frame [trace]: ~550 draws, ~41 `ExecuteIndirect` (GPU-driven argument buffers), 27-31
  command lists from ~18 threads, one main depth (2560x1440 `D32_FLOAT_S8X24_UINT`) and one
  scene colour (`R16G16B16A16_FLOAT`) for both eyes; camera constants in DEFAULT-heap buffers,
  not root constants [live, RE-NOTES probe]. So there is one set of view targets and one TAA
  history per frame.

What each variant would take:

- **Engine second view** (UEVR native-style): find how a main-quality view is submitted (the
  `+0x642BEB` loop, `VIEW_SPLIT_SCREEN`'s users), give it its own targets and history, and
  feed it the second eye's pose. Real per-eye culling, lighting, post and TAA. **Unknown
  existence; weeks of RE** (the CP plan timeboxes it to six weeks and says so). Highest quality,
  highest risk (crashes in the job system, VRAM for a second G-buffer, every screen-space effect
  checked per eye).
- **Render twice per tick** (UEVR synchronized sequential): split the frame update
  (`+0x59E000`/`+0x59E670`, RE-NOTES) from the render kick-off, run the render half twice with
  `SetPose` changed, without advancing simulation. Exact eye sync, but half the rate (the same
  GPU cost as AER at the same headset rate) and the TAA history is still shared between eyes
  (UEVR says it ghosts). Also unknown RE: where simulation ends, what state the render half
  consumes and double-buffers.
- **Replay the command lists** with the other eye's camera: GPU-driven indirect draws and
  culling depend on the camera, the constants live in GPU buffers the game writes; the CP
  plan's verdict, "do not pretend D3D12 command replay is equivalent", holds here.

(2026-12-06: the "render twice per tick" variant is now mapped and started: part B.)

Verdict: **not the first step.** Keep a timeboxed RE task (who reads `VIEW_SPLIT_SCREEN`, how
the `+0x642BEB` views are submitted) in parallel.

### 3b. Depth reprojection of one rendered view into both eyes

Render the **middle** view (no eye offset) every frame and make both eyes from it and its depth,
each moved half the eye distance to its side.

- Both eyes from the same frame, at the game's full rate (no doubled-rate requirement).
- The game's camera never alternates: TAA/DLSS/FSR keep one consistent history. This removes
  the AER shimmer and the shared-history problem at the root (no per-eye contexts needed).
- Holes (what one eye sees behind an edge that the middle did not) are half as wide as warping
  one eye into the other.
- Everything it needs is built or measured: the colour copy at present
  (`render/FrameCapture.cpp`), the depth-plane copy (`render/GameDepthCopy.*`, on
  `feat/game-depth`, merged into this branch), the reverse-Z math (`render/GameDepth.h`, from
  `View::RebuildProjection` `+0x8083A0`), and the main depth's identity [trace].
- Cost: one 14.7 MB depth copy per frame and a warp of ~1-2 ms GPU per frame at the default
  grid (section 4) [guess, to measure].
- Limits: the depth is synthetic stereo (each surface keeps its middle-view shading; specular
  and reflections are the same in both eyes); things without depth (water surfaces, particles,
  smoke, glass, some hair) take the depth of what is behind them; near things (the hands at
  30 cm) have a large disparity (~110 px per eye at 2560 wide) so the holes beside them are
  wide and filled by stretched background; the outer edge of each eye lacks a strip for near
  things. This is vorpX's "Z-buffer" mode done per pixel, not CP's OSR (no history yet).

Verdict: **feasible now, low risk, the first step.**

### 3c. Keep AER, render at twice the rate

Already there (`stereo_on.txt`; its launcher text says "needs twice the headset's rate"). At
90 Hz the game must hold 180 fps at 2560x1440; the pose trace measured ~140 fps [live] in one
scene. Even at 2x the TAA history is still shared and the eyes are 5.5 ms apart. Stays as the
fallback. A later hybrid (AER + the missing eye reconstructed each frame from the drawn eye and
the other eye's last real frame, like CP's OSR or PureDark's AFW) reuses the warp built here but
does not fix the shared TAA history; 3b does.

## 4. What was built (offline, behind `native_stereo.txt`)

First built on `feat/native-stereo` (local); now on `feat/depth-stereo`, cut from main
(`be4f2d6`), where `feat/game-depth` was already merged. Section 4b says how it meets main's
newer per-eye features.

- **`src/render/NativeStereo.h`**: the switch's parsing and the warp's math, no D3D12. Parallel
  eyes; a texel at image x, forward distance z (cm), tangent tanH, seen from an eye `offset` cm
  to the right is at `x' = x - offset / (z tanH)`, y unchanged. `Warp()` is the vertex shader
  step for step.
- **`shaders/stereo_reproject.hlsl`**: a grid over the game image, one vertex per `grid` texels,
  two triangles per cell, no vertex buffer (`SV_VertexID`). Each vertex loads the game's depth
  (reverse-Z) and moves by `shift / z`. The mod's own depth buffer (`D32_FLOAT`, cleared to 0,
  `GREATER_EQUAL` on the game's depth values) keeps the nearest where cells fold over each other;
  culling off. A cell whose far corner is more than `edge` (10 %) farther than its near corner is
  an **edge cell**: it is drawn behind at its far corner's depth and in that corner's colour, so
  the stretch over a hole shows background, not a smear of the foreground. Straight code (the
  NVIDIA rule in `render/ShaderSet.h`): no loops, branches, discard or constant indexing; DXIL
  built by dxc, DXBC kept as the fallback.
- **`src/render/StereoReproject.*`**: the painter (root signature, pipeline, its own SRV heap and
  depth buffer). Made by the headset's lazy pipeline maker as overlay `stereo_reproject` (first
  in the list, only when the hooks are on), with its own `no_stereo_reproject_pipeline.txt` like
  the others (`core/LaunchProgress.h`).
- **`src/render/MainDepth.*`**: the switch's state, and two read-only hooks, installed only when
  the file is there at start: `ID3D12Device::CreateDepthStencilView` (21) remembers which
  `D32_FLOAT_S8X24_UINT` resource each depth-view handle is; `ClearDepthStencilView` (47) adopts
  the resource of a clear with depth AND stencil. The trace says that is the main view's depth;
  the late overlay's same-size buffer is cleared depth-only and the shadow maps are `D32_FLOAT`
  [trace, GAME-DEPTH-PLAN 1.1]. Each hook calls the original first, with the same arguments.
- **`src/render/FrameCapture.cpp`**: with `depth_state=` given, each present also copies the main
  depth (same size as the backbuffer only) into the capture slot's own depth texture, after the
  colour copy, in the same list on the present queue (`gamedepth::DepthCopy`, its barriers
  `S -> COPY_SOURCE -> S` on subresource 0 only). The slot's `Frame::depth` says it has one.
- **`src/game/CameraProbe.cpp`**: while copies are being made (`maindepth::Active()`: one in the
  last second), matched pairs are not used: the camera renders the middle view.
- **`src/xr/HeadTracking.cpp`**: when the newest image has its depth, the warp pipeline is ready
  and the image is a VR one (not menus, cutscenes or the panel), each eye is drawn by the warp
  instead of the blit, and each eye's projection view gets the pose of the middle view moved
  half the eye distance (`cameramath::EyeSample`) with the image's frustum. Anything missing
  falls back, per frame, to what the mod showed before. Logged once each way.
- **Tests:** `stereo_reproject_selftest` (84 checks; 118 with `TSV_D3D12_DEBUG=1`, debug layer
  clean): the parsing; the geometry; cells, corners and constants; `Warp()` on flat, edge and sky
  cells; and on WARP, both shader kinds, grids 1 and 2: a red square at 50 cm before a wall at
  500 cm moves +8.2 px in the left eye and -8.2 px in the right (measured 105..167 and 88..150
  against 96..159), heights unchanged, no black pixel inside, the uncovered strip is the wall's
  colour, a far stripe moves under 2 px, `show_holes` tints only the filled strip, and with no
  eye distance the image comes back (edge cells take up to `grid` texels off a near object's
  far-side outline). On main: 90 checks (124 with the debug layer), with the near plane and
the world UI's move (4b); all 96 self-tests pass; `tools/check_formats.ps1` passes.

### `native_stereo.txt`

There at game start: hooks and pipeline. Its lines (`key=value` or `key value`, `#` comments):

| Line | Meaning | Default |
|---|---|---|
| `depth_state=0x..` | **Required.** The main depth's `D3D12_RESOURCE_STATES` at present, from the barrier trace: **0x40** (measured 2026-12-05, `draw_trace_2.log`). Without it nothing is copied and nothing changes. `DEPTH_WRITE` 0x10, `DEPTH_READ` 0x20, `NON_PIXEL_SHADER_RESOURCE` 0x40, `PIXEL_SHADER_RESOURCE` 0x80, `COPY_SOURCE` 0x800 (combine by adding). | none |
| `grid=N` | Texels per cell, 1-8. 1 is the sharpest edges and ~4x the vertices of 2. | 2 |
| `edge=F` | Relative depth step that makes an edge cell. | 0.10 |
| `ipd_scale=F` | 0 is flat (both eyes the middle), 1 the headset's eye distance, up to 3. | 1 |
| `show_holes=1` | Tints the filled edge cells magenta (debug). | off |
| `copy=buffer` | Copies the depth plane through a buffer instead of directly (if a driver dislikes the direct copy). | direct |

Read again twice a second: edits apply live; deleting the file returns to what the mod did before
(`stereo_on.txt` pairs, or one image) within about a second; putting it back resumes (the hooks
stay installed).

### 4b. On main: the newer per-eye features (2026-12-05)

Main moved a lot after the first step. Each feature that knows about eyes, and what it takes
while the eyes are warped (`g_reproject` in `xr/HeadTracking.cpp`):

| Feature | Middle view or warped eye | Why |
|---|---|---|
| **Eye tag** (`eye_tag.txt`, `render/FrameCapture.cpp`) | Neither: not drawn | It marks AER images (`view.pair != 0`). The camera renders only the middle view, so the window has one image per frame and no eye to tag. |
| **Desktop window** | Middle view, every frame | The camera hook skips the eye offset while copies run (`maindepth::Active()`), in play and in POV cutscenes. The window shows a steady, non-alternating middle view: good for streaming and recordings (no `righteye.py` cut needed). |
| **HUD split, clean world** (`render/HudSplit.h`) | Middle view, then warped | The slot holds the world from before the UI pass when the split works; that is what is warped, with the depth of the same frame. So the subtitles and HUD are no longer warped as scene. The HUD's quads are layers of their own and are unchanged. |
| **World UI in the eyes** (`xr/WorldUi.h`, out of a fight) | Middle view, moved as if 2 m away | The game drew its prompts and markers once, from the middle. Left as they are they would sit at infinity, behind what they cover. Each eye's copy is moved by the disparity of 2 m (`NativeStereo.h` `kUiCm`, `FixedDepthShiftPx`). Not exact per marker: next step, warp it with the depth too. |
| **Near plane** (`game/ViewNear.h`, 16.5 cm by default) | Warped eye (needs the value) | The reverse-Z depth turns into distance with the near plane the image was rendered with. The camera hook reads View `+0x664` at pose time into `RenderedView::nearCm`, and the warp uses it. The first step's fixed 10 cm would have made everything 1.65x too near, with too much depth. |
| **Matched-pair hold** (`hold: right eye reused`, `CameraProbe.cpp` `ReuseLeftPose`) | Not used | It reuses the left eye's pose for the right image of a pair. With no pairs (`pair = 0`, `g_cameraEye = -1`) it never runs, and the log has no `hold:` lines. Nothing to hold: both eyes are one frame. |
| **Floating screen** (menus, map, flat cutscenes) | Middle view, as before | The warp runs only for images shown from the head (`showVr`). The screen layer is unchanged. Copies continue under menus (harmless), and the camera stays in the middle. |
| **Vignette, cutscene skip ring** | Warped eye | They take each eye's view while warped. They were drawn with the right eye's view in both eyes when the image was mono. |
| **Calibration prompt, VR menu, proxy body** | Warped eye | They already took the eye's own view (`overlayView`). |
| **Highlight, gadget meshes, sparks** | Middle view (known gap) | They are in image coordinates of the middle view, with no depth, so they look far away (section 5). |

## 5. Risks

- **The depth state** (the one value that can break things): a wrong `depth_state` makes the
  barriers lie to the driver. On NVIDIA and AMD a depth buffer is compressed (Z-planes, HTILE);
  the transition to `COPY_SOURCE` is when the driver decompresses. Wrong: garbage depth at best,
  device removed (TDR) at worst. Only the barrier trace gives it; nothing copies without it.
- **The queue**: the copy assumes the game's main pass runs on the present queue (38 of 50
  executes in the trace went to one queue [trace]; the barrier trace prints which, against
  `capture: using present queue`). If not, the copy may read a depth the game is still writing.
- **Two buffers taking turns**: if the clear hook adopts two different buffers, the log says
  "the main depth is ..." more than twice; the copy then may pair a colour with the wrong depth.
- **Lifetime**: the mod holds a reference to the adopted depth; on a resolution change the old
  one is released when the new one is first cleared, and the copy refuses a size that is not the
  backbuffer's.
- **Performance**: copy ~15 MB/frame (small); the warp at grid 2 draws ~5.5 M vertices per eye
  (11 M per headset frame, each with 4 texture loads) [guess: 1-2 ms on an RTX 4070/RX 7800
  class GPU, more on older]. `grid=4` quarters it. The headset's thread already waits for its own
  GPU work every frame, so a slow warp lowers the headset's rate, not the game's.
- **NVIDIA shader compiler**: straight-code shader as the others, built on first use after the
  game image is shown, named in `tsushimavr_progress.txt`; a crash there writes
  `no_stereo_reproject_pipeline.txt` like the other overlays and the next start leaves it out.
- **Image quality**: halos/stretched background beside near objects (hands, sword, bow), objects
  without depth at the wrong depth (water, smoke, particles, fog cards), a missing strip at
  each eye's outer edge for near things, and specular/reflections without parallax. The game's
  UI is not warped while the HUD split gives the clean world (4b); without it (no split, or
  `no_clean_world.txt`) the UI is in the image and is warped as if at the depth behind it. The
  scabbard highlight, the gadget meshes and the sparks are drawn at their middle-view place in
  both eyes (no parallax yet), so they look far away, behind the hand that holds them.
- **Upscaling**: the copy needs the main depth at the backbuffer's size (the trace's 2560x1440
  at 100 % render scale). With DLSS/FSR or a render scale under 100 % the depth is smaller, every
  copy is refused (`misses` grows) and the headset shows the images as before.
- **Crashes**: two vtable hooks (only with the file at start), one copy on the present queue, one
  pipeline on the headset's thread. Nothing writes the game's memory or its command lists.

## 6. Headset test plan (for the owner)

Two short bouts. Bout A only writes a log; Bout B is the first try of the new stereo. Record
both, as for every test, with `sync_marks.txt` on. Start the game from the launcher. Use render
scale 100 % with no DLSS/FSR upscaling (section 5).

### Bout A: find `depth_state` (about 3 minutes; GAME-DEPTH-PLAN.md section 3)

**Done 2026-12-05** (`draw_trace_2.log`): `depth_state=0x40`. The game folder's
`native_stereo.off` already has the two lines of bout B (`depth_state=0x40`, `grid=2`).

1. Deploy with `draw_trace.txt` in the game folder, and no `native_stereo.txt` yet.
2. On foot, outdoors, in daylight. Stand still and say "ready". The agent saves
   `draw_trace.txt` again, which writes 4 frames to `draw_trace_<n>.log` (a short hitch).
   Hold still for 3 s. Do it once more somewhere else.
3. The agent reads it. In `## depth targets`, the `<MAIN VIEW? most draws>` line should show
   2560x1440, `fmt=20`, last clear `flags=3 depth=0`, and `aliased=0 discards=0 mismatches=0`.
   Its state at each present should be the same in all four frames: that state is `S`. Its
   queue should match the log's `capture: using present queue`.
   If the state changes between frames, or the buffer is aliased, discarded or on another
   queue: stop. Bout B needs a different copy point first.

### Bout B: the image (about 15 minutes)

1. Deploy with `native_stereo.txt` (two lines, `S` from Bout A in hex):
   ```
   depth_state=0x<S>
   grid=2
   ```
   Add `stereo_on.txt` as usual, for the A/B in step 5. Remove `draw_trace.txt`.
2. The agent checks the log, in this order:
   - `native stereo: native_stereo.txt is there; depth_state=0x..`
   - `depth view hook on` and `depth clear hook on list vtable ...`
   - `the main depth is ... (2560x1440 format 20)`, once or twice only
   - `the warp's pipeline is ready`
   - `the headset makes both eyes from the middle image and its depth`
   - every 10 s: `copies=N misses=0 ... ACTIVE`
3. **Look at depth.** Find a fence or tree 1-3 m away with hills behind. Is there depth, and
   is the scale right? Close one eye, then the other: each should look normal on its own.
   Glance at the desktop window: it should show one steady image, with no eye flicker.
4. **Edges and UI.**
   - Hold the sword 30-50 cm from the face and sweep it sideways slowly, then a hand. Look for
     halos or cut-out edges. Add `show_holes=1` (live): the filled spots turn magenta. Remove it.
   - Walk up to an interact prompt or objective marker: does it sit at a sensible depth?
5. **Motion, A/B.** Turn quickly, walk, ride.
   - Rename the file to `native_stereo.off`; the log says `shows the images as before`. Look
     20 s, then rename it back.
   - Do that three times. Which is smoother, which has better depth, which is more comfortable,
     and which has less foliage shimmer?
6. **Tuning (live).**
   - `ipd_scale=0`: this must look flat. Then try `1` and `1.5`: which scale looks right?
   - `grid=1`, `2`, `4`: compare edges against smoothness.
7. **Hard cases.** Water, smoke, fire, fog, grass, falling leaves and a lantern: does anything
   look painted on? Then open the map and a menu, and watch a cutscene: the screen should look
   as before.
8. Leave the game running for the test form.

The form asks about:
- hitches, flicker, black frames or crashes (and when);
- depth (yes/no) and its scale;
- edges on the sword, hands and foliage;
- the depth of the prompts;
- shimmer and comfort against AER;
- the best `grid` and `ipd_scale`;
- hard cases that looked wrong.

**The agent also reads:**
- `misses`, and how many times `the main depth is` appears;
- `xr: app frame avg` with the file on and off;
- any `pipeline:`, `device removed`, `the GPU did not finish` or crash lines;
- that there are no `hold:` lines while it is on.

**If it goes wrong:** delete `native_stereo.txt` (live). After a crash, start without the file
and send the log and `dred.txt`.

## 7. Next steps (by result)

- Depth right and comfortable, edges acceptable: make it the default stereo after a second
  bout; then give the overlays (highlight, gadget meshes, sparks) per-eye projection, and
  submit the game's depth to OpenXR (`XR_KHR_composition_layer_depth`) for the runtime's own
  reprojection.
- Edges too visible near the hands: add the CP/OSR ideas: a background-only fill search along
  the row, and the previous frame as history for holes; or render Jin's hands/sword with
  `grid=1` locally.
- Things without depth too wrong: keep AER for those scenes, or blend toward ipd 0 for
  translucent-heavy views.
- In parallel, the timeboxed RE for a real second view (3a).

# Part B: both eyes rendered in one tick (2026-12-06)

The owner (2026-12-06): "Start implementing native stereo, we need to find both eye camera
addresses." This part is the "render twice per tick" variant of section 3a, which section 3
had left as unknown RE. It is built in a clean room: the only source about another mod's
approach is a facts-only specification written by a separate reviewer (addresses, layouts, call
order and pitfalls, no code). **Every address here was checked again in our own exe** (build
v1053.9.1110.1020, static disassembly only; the game was not run), and is checked by its bytes
again when the mod starts. Tags as above; **[spec]** marks a claim taken from the specification
and not yet checked by us.

## B1. The idea

The game's tick (`+0x4C47E0`) simulates the world once, then renders it once, and ends the
render with the CPU frame's end (`+0x577980`). Right after that call returns, the render half
of the tick can be called a second time, with the game's clock frozen and the camera set for
the other eye. Both eyes then come from the same moment (no AER), at the headset's rate (one
tick per pair, not two), each with the game's full renderer (lighting, shadows, fog, TAA). The
cost is a second full render (GPU roughly doubles, plus 5-7 ms of CPU [spec]). It does not use
depth reprojection (part A) at all; the two can share `native_stereo.txt` but not run together.

## B2. Verified places (build v1053.9.1110.1020) [static]

All of these are in `tools/signature_targets.txt` (18 new targets, each with a unique signature
in `src/core/Signatures.h`), in `src/game/SyncStereo.h` with the bytes the mod checks, and in
`tests/sync_stereo_selftest.cpp`, which checks them in the exe when it is there.

| Place | RVA | What our disassembly shows |
|---|---|---|
| Main camera pointer | `+0x1EF09D0` | (known) the main `View`; its class `+0x1155820` |
| Second camera class | `+0x1195E28` | its vtable slot 43 is the same function as the first class's |
| **Camera slot 43** ("frustum update") | `+0x808180` | vtable slot 43 of both classes. Reads the world matrix `+0x140` (rows forward F, left L, up U) and the projection `+0x200`..`+0x23F`, builds a rotation-only view (columns: right = -L, up = U, forward = F), multiplies it by the projection (row vectors), puts the position `+0x170` (w = 1) at `[rsp+0x20]` and the product at `[rsp+0x30]`, and calls the next function at `+0x80834E` (returns to `+0x808353`) |
| **Set view-projection and frustum** | `+0x807010` | `(camera, origin[4], relative VP[16])`: origin to `+0x550`, VP to `+0x430`..`+0x46F`, its inverse to `+0x4B0`, the absolute VP to `+0x240`..`+0x27F`, culling planes from `+0x4F0` (through `+0x804040`) |
| World update | `+0x808660` | writes `+0x140`..`+0x17F` from the pose, copies it to `+0x850`..`+0x88F`, then calls slot 43 (`call [rax+0x158]`). Our RE-NOTES had `+0x8081F0` here: that is the June build's place, now corrected |
| **Temporal update** | `+0x809360` | first tests the cut word `+0x7D8`; with a cut, previous := current. Then saves the window `+0x694`, sets it to identity and calls slots 42 and 43 (`[rax+0x150]`, `[rax+0x158]`), then restores it and calls them again |
| **Store previous** | `+0x808A40` | `+0x140` block to `+0x1C0`, `+0x100` block to `+0x180`, `+0x430` to `+0x380`, `+0x470` to `+0x3C0`, `+0x550` to `+0x560`, `+0x670` to `+0x674`. (The `+0x3C0` block, the previous unjittered VP, is not in the spec.) |
| Rebuild projection | `+0x8083A0` | (known) P00 = 1/tanH (`+0x680`), P11 = 1/tanV (`+0x684`), row 2 = (0, 0, -n/(f-n), 1), row 3 = (0, 0, nf/(f-n), 0), then times the window's matrix |
| Window to matrix | `+0x804E50` | rect (x0, y0, x1, y1) to scale 2/(x1-x0), 2/(y1-y0) and offset -(x0+x1)/(x1-x0), -(y0+y1)/(y1-y0) in row 3, so the offset lands in P20/P21 (with P23 = +1): that is where the TAA jitter is. RE-NOTES had `+0x8049E0`: the June place, corrected |
| Set cut | `+0x806D80` | `(camera, value)`; 0 clears the cut word `+0x7D8` and the cut byte `+0x7DC` |
| **Game tick** | `+0x4C47E0` | first adds 1 to the frame counter `+0x1A06750` |
| Frame begin | `+0x577A80` | called by the tick at `+0x4C49B7` with the render frame `+0x149F3F0` and 3; returns to `+0x4C49BC` |
| **Frame end** | `+0x577980` | called by the tick at `+0x4C507C` with the same render frame; **returns to `+0x4C5081`**, the hook's place (9 bytes, `xor edx, edx; lea rcx, game`, nothing jumps into them) |
| World mode | `+0x5A05B0` | `movzx eax, byte [rcx+0x80F09]; ret`, called on the game `+0x1ED1FD0` just before frame end; 2 and up is a 3D world |

The camera's fields used, all confirmed by the code above: `+0x140` world matrix, `+0x170` its
position, `+0x180`..`+0x1FF` previous pose and world, `+0x200` projection (P20/P21 the window
offset), `+0x240` absolute VP, `+0x380` previous relative VP, `+0x430` relative VP, `+0x470`
unjittered relative VP, `+0x4B0` inverse VP, `+0x550` origin, `+0x560` previous origin,
`+0x664`/`+0x668` near/far, `+0x670` vertical FOV, `+0x674` previous FOV, `+0x67C` aspect,
`+0x680`/`+0x684` tanH/tanV, `+0x694` window, `+0x7D8` cut word, `+0x7DC` cut byte, `+0x850`
culling copy of `+0x140`.

The tick's render half, as our disassembly lists it (the spec's step list matched every call
and argument we read): after frame begin and the simulation, a block at `+0x4C4BDE` or
`+0x4C4CA0` (the second when `bl` is 0 and the clock's `+0x149EE18` is not 0), then from
`+0x4C4D11` 50-odd calls on fixed globals ending in the world's mode check, frame end, and a
tail (`+0x59F850(game, 0)`, a stack of AA scopes, `+0x605C30`, `+0x7C7DF0(+0x34D5FA0)`, ...).
`+0x3A3F40`, called often in between, is an empty function (`ret 0`). Whether
`+0x149EE18` is non-zero decides `+0x59C870` (store previous's caller) and the `+0x59E160`
calls with 4, 8, 0x10 and 0x20.

Spec addresses that did not check out: none. The three "inferred" ones (world update `+0x808660`,
set cut `+0x806D80`, window matrix `+0x804E50`) are right. Our own `+0x8081F0` and `+0x8049E0`
were June values (now fixed in RE-NOTES).

## B3. The eyes

How each eye's camera is made (`src/game/SyncStereo.h`, tested in `sync_stereo_selftest`):

- **One camera object, posed twice.** The left render keeps today's camera path (View::SetPose
  with the left eye, as the matched pairs do). For the right render the camera is **not** moved:
  the renderer works relative to the camera's origin (`+0x550`), and what the first render's
  simulation half gathered is relative to that origin [spec]. So the right render keeps the left
  eye's origin, and the eye's offset d = right - left is folded into the relative VP as a
  translation: VP' = T(-d) VP (row 3 minus d . rows 0-2). The origin plus VP' is exactly the
  right eye (`FoldOffset`, checked to 1e-4 on four points). The place to do it is the entry of
  `+0x807010` when it is called from slot 43 (return address `+0x808353`) on the main camera
  during the right render: the VP is slot 43's own stack copy, passed in `r8`.
- **Projection**: each eye's off-axis frustum from the runtime's four angles, P00 = 2/(r-l),
  P11 = 2/(u-d), P20 = -s(r+l)/(r-l) plus the game's own P20 (its jitter), P21 likewise, the
  depth rows kept, refused unless |P23| = 1 (`EyeProjection`). Not used by the first gate: the
  game's symmetric frustum, widened to cover both eyes as today (`OnRebuildProjection`), is
  declared to OpenXR as it is.
- **Culling** reads `+0x850` (the game's matrix) and tanH/tanV; with the left eye there and
  the union of both eyes' tangents (as today), the right eye is 6.4 cm off: fine for a start.

## B4. Phase 1: the probe (built)

`native_stereo.txt` with the word `probe` (a line of its own) at game start:

- `src/game/SyncStereoGame.cpp` checks every place of B2 by its bytes (at its place, else by its
  generated signature), logs each `found at its place` / `found by its signature` / `NOT
  found`, the links between them, and what the code says (frame counter, render frame, the
  game, the world's mode byte). Anything missing: no hooks at all, the game as before.
- Four read-only mid hooks: where frame end returns into the tick (`+0x4C5081`), and the first
  instruction of slot 43, the temporal update and store previous (each only counts the calls on
  the main camera); the temporal update's also puts back each eye's previous camera, with `on`
  only). When the second render's calls are all found (B5), two more that do nothing until
  `on`: SetViewProjFrustum's first instruction and frame end's grass release.
- Per frame (the first 300 after start or after each edit of the file; `probe_frames=N`,
  `probe_every=N`), in a 3D world, two lines: the camera as the first render left it
  (`slot43 xN temporal xN store-prev xN cut`, position and forward, `+0x550` and how far it
  moved since the previous frame, `+0x850`, P00 P11 P20 P21 P22 P32 P23, tanH tanV FOV aspect
  near, the window rect, and `+0x430 vs slot 43's product`: the largest difference between
  the stored VP and the one recomputed from `+0x140` and `+0x200`); then the eyes (the AER eye
  drawn, half the eye distance, both eye positions and d, each eye's tangents and off-axis
  P00 P11 P20 P21, the union tangents, and `fold`: the fold's error on a point 5 m ahead).
- Every 10 s: `sync stereo: probe 10 s: ...` (frame ends, frames outside a 3D world, the range
  of calls per frame, cuts, the worst `+0x430` difference).
- The depth reprojection (part A) stays off with a file that has only the word (no depth hooks,
  no warp pipeline): `render/MainDepth.cpp` checks `syncstereo::SyncOnly`.

What the probe answers before phase 2 writes anything: that the hook runs once per tick (frame
ends = ticks), how many times slot 43 runs on the main camera per tick (the spec says 5-6), that
the temporal update and store previous run once each, that the window carries the jitter (rect
off identity, P20/P21 small and changing), that `+0x430` is exactly slot 43's product (error near
1e-6: our reading of slot 43 is right, so the fold will be), and that `+0x550` is `+0x170`.

### Test (for the owner; nothing changes on screen)

1. `native_stereo.txt` in the game folder with one line: `probe`. Start from the launcher, load
   a save, walk 20 s outdoors, turn, ride a few seconds.
2. The log must have: 12 `sync stereo: ... found at its place` lines, `links: ... yes` six
   times, `camera vtables ... are slot 43 (found)`, `sync stereo: hooked (...)`, then
   `probe frame N:` and `probe frame N eyes:` lines with consecutive N, and `+0x430 vs slot 43's
   product` near 1e-6, then `probe window done`, then a `probe 10 s:` line every 10 s.
3. Any `NOT found` or `NOT installed`: send the log; the game ran as before.

## B5. Phase 2: the second render (`on`), built, not run yet

`native_stereo.txt` with `on` (instead of `probe`) at game start; the probe's lines come too.
Everything below is checked at start in the tick's own bytes (`CheckPlan`: 67 calls with their
targets, arguments, `edx` values and contexts, 6 history stamps where the game compares them,
the scheduler's counters, the grass release), **only on the pinned build**; any difference:
`sync stereo: the second render NOT available: <step> (<why>)` and `on` only probes.
`sync_stereo_selftest` runs the same check on the exe (67 steps found, and a moved call refused
by its name).

What runs, after the tick's frame end returns (`+0x4C5081`), on the game's thread, only in a 3D
world, with the main camera found:

1. **Not now**: the first render's command contexts are not all closed yet. The job scheduler
   (`+0x1A1F850`) counts jobs made (`+0x2B5C60`) and jobs done (`+0x2B5C64`); step 46
   `+0x4DBAA0` waits inside the tick until they are equal. But frame end's scheduler flip
   (`+0x5779E8` calls `+0x4D8850`) reads jobs made (`+0x4D89E2`), submits that many and sets jobs
   made to 0 (`+0x4D9AA3`), while jobs done is set to 0 only by frame begin (`+0x4D7EB0`, at
   `+0x4D832A`) [static]. So after frame end `made == done` is never true (made 0, done the
   frame's count): until 2026-12-09 that test skipped every tick (`ran 0`) and the health check
   fell back after ~10 s, in every run. Now a hook at `+0x4D89E2` keeps what the flip read, and
   the second render starts when jobs done has reached it and jobs made is still 0
   (`JobsAfterFlip`, tested); its own frame begin starts a fresh count. Skips are counted by
   reason: jobs still running after `wait_ms`, a job opened after frame end, no flip seen.
2. **The clock frozen** (`+0x149EDF0`, read in Clock_Update `+0x56EE80` [static]): real dt
   [0] = 1e-4, game dts [2] [6] [14] = 0, [10] = [12] x 1e-4 (not 0: the tick's "time moves"
   test, `ucomiss [+0x149EE18], 0`, gates store previous and four `+0x59E160` calls), the
   particles' step [18] = [20] x 1e-4; the six restored afterwards.
3. **History stamps** that equal the frame counter set to counter - 1 (each found where the game
   compares it with counter - 1 [static]): lighting `+0x14AD820` (`+0x63D33E`), shadow mask
   `+0x33C8CEC` (`+0x65F705`), screen effect `+0x3503698` (`+0xAF9882`), AA object `+0x338AF90`
   +0x1C008/+0x1C00C/+0x1C010 (`+0xAF7D2D`, `+0x614B4E`).
4. **The camera cut** of the first render (read at its temporal update) written again when the
   second has none.
5. **Each eye's previous camera** (ours, from the spec's "eye chain"): what each eye's render left
   in the camera (+0x100, +0x140, +0x430, +0x470, +0x550, +0x670) is kept, and written as the
   previous camera (+0x180, +0x1C0, +0x380, +0x3C0, +0x560, +0x674: what store previous would
   write) at the entry of that eye's temporal update. So TAA, motion vectors and the grass/tree
   wind measure each eye against its own last image. Dropped across menus, loading and a change
   of mode; a change of mode also raises a camera cut (word >= 1, byte 1, as set cut does).
6. **The calls**: the three tail calls between the eyes (`+0x59F850(game, 0)`, `+0x605C30`,
   `+0x7C7DF0(+0x34D5FA0)`), frame begin (render frame, 3), the prep block the tick runs when no
   simulation step was taken (`+0x4C4CA0`..; its audio call `+0x5B2E00(+0x20B6AD0)` left out),
   then the render half from `+0x4C4D11` to frame end (53 calls; the particle step `+0x74E5F0`
   left out unless `particles=1`; step 44 only when `[+0x33B09C0]` is set; step 54 only in a 3D
   world). Each is the tick's own call with its own arguments. A fault in any of them: logged by
   name, the second render off for the rest of the run, the first goes on.
7. **The grass buffers**: frame end's last call (`+0x79ACD0(+0x34CB3A0)`, releases +0x98 and
   +0xB8 through `+0x7E23A0` [static]) is skipped in the first render's frame end (a mid hook at
   `+0x577A54` sets rip to `+0x577A60`, only when frame end was called by the tick and a second
   render is wanted) and made by the second's; if the second does not run, the mod makes it.
8. **The eyes**: without `eyes=1` (the default, **the first gate**) the second render uses the
   same camera, and the camera hook makes no matched pairs while it runs (one view per tick):
   success is an unchanged picture with two presents per tick. With `eyes=1` each tick is a whole
   pair: the camera hook poses the left eye (as the matched pairs do, a new pair every tick), the
   second render's slot 43 calls get the offset folded in (B3) at `+0x807010`'s entry, and the
   pair's right-eye view (head = the right eye of the same sample) is recorded for the second
   image (`camera::RecordSecondEye`, keyed one present after the left), so the headset's
   matched-pair path shows the two images as one pair.

Log lines: `sync stereo: the second render's 67 calls and checks found (...)`, at the first
`the second render ran for the first time (frame N, 67 calls, X ms, the same camera as the
first | the right eye folded in)`, every 10 s `second render 10 s: ran N (avg X ms, worst Y
ms on the game's thread), skipped M (jobs still running)`, and on a fault `FAULTED in call
<name>; it is off for this run`.

### Test of the first gate (for the owner)

1. `native_stereo.txt` with one line `on`; no `stereo_on.txt` needed (pairs are off while it
   runs). Start from the launcher, load a save outdoors.
2. Look for the lines above. Then 10 minutes of play: walk, ride, a fight, open the map and a
   menu, a cutscene. Success: the picture as without the file (no flicker, no smear, grass and
   shadows steady), no hang, `ran` close to the frame count each 10 s, `skipped` small.
3. Compare frame rate and `avg ms` with `probe` (the second render's CPU cost) and the GPU time.
4. Only then `eyes=1` on a second line (live: the file is read twice a second): depth should
   appear, both eyes from one moment. Expect wrong things listed in B6.

## B7. 2026-12-08: `on` turned on (branch `feat/native-stereo-on`)

The probe ran on every start from 2026-12-06 to 12-08 (`native_stereo.txt` = `probe`) and
answered B4's questions: slot 43 runs 5-7 times a tick on the main camera (mostly 6), the
temporal update and store previous once each, `+0x430` is slot 43's product exactly (worst
`0.00e+00` over hours), the window carries the jitter (rect off identity by 3e-4, P20/P21 changing
every frame), the fold's error 1.5e-5. But every start logged `RebuildProjection NOT found` and
`the second render NOT available: the places (not all found)`: the camera's projection hook
(`CameraProbe.cpp`, `kRebuildProjection`) is made before sync stereo looks, and its jump is over
the function's first bytes. What changed:

- **The places are checked in the exe file** (`FileText`, `TextOfFile` in SyncStereo.h; the file
  mapped read-only at start, its `.text` matched to the running image's by RVA and size). The
  calls still go to the functions in memory, hooks and all. The log says which places the mod
  hooked first (`in memory, hooked first by the mod: RebuildProjection +0x8083A0`). Without the
  file (another layout), memory as before.
- **`on` is both eyes** (`eyes=1` is the default; `eyes=0` is the first gate, the same camera
  twice). Each tick is a pair: the first render the left eye, the second the right eye folded in
  at slot 43. A tick whose first render was not a pair's left eye (menus, cutscenes, the panel)
  renders once, as before.
- **The previous camera is the other eye's** by default: the eye banks (5 in B5) are only written
  with `eye_history=1`. The TAA history texture is one for both eyes (B6), so it holds the other
  eye's image; the previous camera that matches it is the other eye's, which is what store
  previous leaves (as with alternating eyes). Banked cameras with a shared texture reproject the
  other eye's image as if it were this eye's last one: 6 cm of doubling.
- **The jobs are waited for** (`wait_ms=3`, 0-8): the second render starts when the job scheduler
  has closed every context frame end's flip submitted; after `wait_ms` the tick is skipped. The
  10 s summary says how many ticks waited and how long (avg, worst).
- **The camera hook leaves the main view alone during the second render** (a SetPose there keeps
  the first render's pose and runs none of the hook's once-a-tick work); counted in the summary.
- **The fail-safe, back to alternating eyes (AER)**, logged `PAUSED for N s (pause K): <why>`
  or, for the rest of the run, `FALLING BACK to alternating eyes (AER) for this run: <why>`.
  While paused or off (or when it cannot run at all), the camera alternates eyes with `on` as
  `stereo_on.txt` does, so the headset keeps its depth. A single skipped tick only repeats the
  last pair. A pause ends with `the pause is over: the second render tries again`; each pause is
  twice the last (10, 20, 40, 80, then 160 s; a good health window starts over at 10 s)
  (`Backoff`, tested). Skipped ticks retry for the whole run; the other health verdicts give up
  after 3 pauses. It stops for the run on the failures below; since 2026-12-09 a failure is
  never silent (B8): the player is told and the game closes, or with `on fallback` the run goes
  on in AER with a message in the headset:
  - a fault in any call (as before);
  - the health check, twice in a row over windows of 300 ticks (`Judge`, tested), pausing first
    as above: under half the
    ticks had their second render (jobs still running), fewer presents than the ticks plus half
    the second renders (the second render makes no present of its own), more than 1.25 times the
    renders (the eyes cannot be told apart), or under half the headset's frames showed a pair;
    a bad window logs `health: ...` first;
  - **the crash guard**: `native_stereo_try.txt` is written when the second render first runs
    and removed once it has run 1200 times (about 20 s of pairs; or when it stops on its own, or
    `on` is turned off). Found at the next start, see B8: counted only when it is the last
    start's and that start did not close normally; one retry, then a failure.
  - the second render's calls not all found (another build), or its hooks not made;
  - the pairs stopped: 30 s of 3D ticks in play without a pair (B8).
- **The frame rate**, every 10 s: `sync stereo: second render 10 s: T 3D ticks/s, R second
  renders/s = R pairs/s (each eye R fps), P presents/s; of A asked: ran N (avg X ms, worst Y ms
  on the game's thread), skipped M (a jobs still running after 3 ms, b a job opened after frame
  end, c no scheduler flip seen), d no clock; jobs waited for in W (avg, worst ms); K not a
  pair's left eye; headset H fps, S% of them pairs; SetPose in the second render Z[; PAUSED for
  N s more | ; OFF for this run: why]`. T counts only ticks in a 3D world with the camera found;
  P counts every present (menus and loading too), so P can be far above T after a load. Compare
  with `xr: loop frame avg` and `game: present fps`.

**Bout 244 (2026-12-09), the first run with the second render: "a sort of doubling".**
`native_stereo.txt` had `eye_history 1` and the launcher had written FSR native AA (temporal).
Banked cameras against the game's one history texture are the 6 cm doubling above, and even
without them a temporal AA blends each eye with the other's last image. Now: `eye_history=1` is
not used while the game's AA is temporal (`sync stereo: WARNING: eye_history=1 is NOT used ...`),
the launcher writes SMAA under native stereo too (docs/UPSCALE.md), and the log warns every 10 s
while 3D ticks pass without a pair under a temporal AA (`sync stereo: WARNING: N of M 3D ticks in
the last 10 s had no pair (reasons) ...`). In that run the pairs stopped at 10:18:25.5 because the
owner pressed START (the pause screen): the camera hook was not called (no `camlock` lines, the
floating screen on), so those ticks had no left eye to pair; the 10 s summary now says how many of
its "not a pair's left eye" ticks were the camera not posed. The camera hook's eyes are
`PairEyes` (SyncStereo.h, tested): with native pairs every pose is a left eye and the next pose
after a native tick starts a pair even when the eyes go back to alternating (before, a pause
right after a native tick made its first alternating pose a right eye).

The new keys of `native_stereo.txt` (after the word `on`): `eyes=0` (the first gate),
`eye_history=1`, `wait_ms=N`, `shadow_frame=left|each` (B9), `cascades=left|each` and
`shadow_maps=left|each` (B10), `gpu_wait=1`, `skin_wait=1`, `history_cut=none|right|both`
(B11), and as before `particles=1`,
`probe_frames=`, `probe_every=`.
Tests: `sync_stereo_selftest` 149 checks (the eyes and the no-pair warning added) (the jobs after the flip and the backoff added) (the words and keys, a hooked first instruction refused
in memory, `TextOfFile` on a made PE and on the exe, the health verdicts and the twice-in-a-row
rule, the plan's 67 steps in the exe).

### Headset test (about 2 minutes of play)

1. `native_stereo.txt` with one line: `on`. Keep `stereo_on.txt` (it does not matter while `on`
   runs, and it is the same AER if it falls back). Start from the launcher, load a save outdoors.
2. Stand still 10 s, look at a fence or tree 1-3 m away with hills behind; close one eye, then
   the other. Then walk 20 s, turn quickly, ride 20 s.
3. The log, in order:
   - `sync stereo: the places are checked in the exe file's bytes ...`
   - `sync stereo: in memory, hooked first by the mod: RebuildProjection +0x8083A0`
   - `sync stereo: the second render's 67 calls and checks found ...`
   - `sync stereo: native_stereo.txt is there: on (... eyes=1 ...): BOTH EYES rendered in each tick`
   - `sync stereo: the second render ran for the first time (... the right eye folded in: both
     eyes in this tick)`
   - `xr: showing matched stereo pairs`
   - every 10 s `sync stereo: second render 10 s: ...` (the frame rate), and after a minute
     `the crash guard (native_stereo_try.txt) removed: the second render held ...`.
   - Bad: `FAULTED`, `health: ...`, `NATIVE STEREO FAILED: <why>` (the headset says why and the
     game closes, B8; send the log).
4. If the eyes look swapped or doubled (each eye alone looks right, together wrong):
   `pose_latency.txt` with `1` (live) shifts which present each pose belongs to.
5. If it hangs or crashes: start again (that start tries once more, with a message; a second
   stop in a row is a failure, B8), send the log and
   `dred.txt`; `native_stereo.txt` with `on` and `eyes=0` is the first gate, `wait_ms=8` waits
   longer for the jobs.

## B8. No silent fall-back (2026-12-09)

The owner: "Native stereo is falling back to AER. When native stereo is on and it doesn't work,
we should kick out - quit the game and show an error message - because people would think they
have it on and they don't."

**What happened (bout 249, 14:31:35).** The start found `native_stereo_try.txt` and ran the whole
session in AER, with only a warning in the log every 10 s. The guard was left by the start of
11:08:13: its second render ran once, then only menus and cutscenes followed (no pair at all for
the rest of that run), so the old rule (removed a minute after it was written, at a second render)
never removed it. Two starts came between (one of them flat, where native stereo is not
installed), and the start before 14:31 was force-closed while switching from flat mode. The
guard was then taken for a crash of the second render.

**Now** (`SyncStereo.h`, tested in `sync_stereo_selftest`; `SyncStereoGame.cpp`):
- **A failure is told.** With `on`: the second render stops for the run (the eyes alternate
  while the message is up), the reason goes to `native_stereo_failed.txt`, the headset shows
  `NATIVE STEREO FAILED` and "Native stereo failed: <reason>. The game will close. Start again to
  retry, or set Native stereo off in the launcher." straight ahead (the debug panel's layer,
  larger, whether `debug_panel.txt` is on or not: `debugpanellayer::ShowAlert`), a Windows
  message box says the same, and after it was in the headset 8 s (or 20 s when the headset never
  showed it) the game gets WM_CLOSE (its own close: saves, `ExitGuard`); 20 s later the process
  ends anyway (`QuitDue`, `kCloseWaitMs`). Log: `sync stereo: NATIVE STEREO FAILED: <why>; ...`,
  then `sync stereo: closing the game (native stereo failed): WM_CLOSE sent ...`.
- **`on fallback`** (or `fallback` on a line of its own; `quit` turns it off again): the old way,
  the eyes alternate (AER) for the rest of the run, with the headset's message for 8 s and the
  launcher's note; no message box, no close.
- **The failures**: the places or calls not found (another build) or a hook not made, at start or
  when `on` comes in the run; a fault in the second render; the health after its 3 pauses; the
  crash guard twice in a row; the pairs stopped (`PairStall`: 30 s of 3D ticks in play that
  should have had a pair and had none, skipped or off; ticks the camera hook did not pose
  (menus, the pause screen, cutscenes, loading) and the health's own pauses neither count nor
  start it over; one tick adds at most 250 ms; a pair starts it over).
- **The crash guard** now names its start (`started=`, as `tsushimavr_progress.txt`) and how many
  starts in a row it stopped (`tries=`). At the next start (`DecideGuard`): no guard, or one not
  from the last start (an older start's, an old build's without `started=`: flat starts came
  between), or the last start closed normally (`exited=1` without a crash: the player, the
  launcher, a plain `taskkill`): `on` as asked. Else (a crash, a hang, a forced close): one more
  try, with `NATIVE STEREO: TRYING AGAIN` in the headset for 8 s; the start after that one stops
  too: a failure. It is removed once the second render ran 1200 times since it was written
  (about 20 s of pairs), and then `native_stereo_failed.txt` goes too (`on` held).
- **The launcher** shows `native_stereo_failed.txt` once when it next opens ("Native stereo failed
  at the last start (time): reason ... Turn Native stereo off now?"; Yes sets `native_stereo.txt`
  aside as `native_stereo.txt.off`), marks it `seen=1`, and keeps it on the System page (Native
  stereo). Skip launcher does not count down while it is unseen. Mod settings, Picture: **Native
  stereo** is a choice: Off (no file), On (`on`: the game says why and closes), On, alternating
  eyes if it fails (`on fallback`).

## B9. Shadows flickering (2026-12-09, `shadow_frame=`)

The owner, in the headset with `on` (0.2 release candidate): "The shadows are flickering really
bad. Soft shadows are flickering as well."

**Cause (static, `GhostOfTsushima.exe`):** the stamp B5 calls "shadow mask" (`+0x33C8CEC`) is not
a GPU history. It guards a CPU value in frame view (step 36, `+0x5A0950`, its call at
`+0x5A0B5A` of `+0x65F310`): a box fitted over the player's parts, aimed at from the camera's
`+0x550` (each eye's own), and two values eased over time toward the new ones, a scalar at
`+0x14ADF68` and the aim at `+0x33C8CF0`, by `min(game dt x 8, 1)` (about 16% a tick at 50 fps).
From the aim it writes a matrix (`+0x33C8CA0..+0x33C8CDF`), read at `+0x9A72FE` (the spec
names this piece the shadow mask; what it projects is our reading, not verified live). With
game dt 0 (the second render's frozen clock, B5 step 2) the easing is skipped
(`comiss dt, 0; jbe`) and the value is the raw one. So every tick the right eye took the raw aim
from its own position, 6 cm off and with every small head motion, and the next left eye eased only
16% away from that: the two eyes' shadow frames differed each tick and the game's smoothing was
gone. The game's one temporal AA history (FSR native AA in that run: the launcher in the game
folder was older than the SMAA choice, docs/UPSCALE.md) then blends the two.

**Fix:** `shadow_frame=left` (the default) skips that call in the second render (a mid hook at
`+0x5A0B53` moves rip to `+0x5A0B5F`), so the right eye draws with the left eye's frame (one
shadow for the world, as the game makes one) and the left eye's easing runs on unbroken; the
shadow mask's stamp is then not rewound (`RewindsStamp`). `shadow_frame=each` is the old way.
Read twice a second, so it can be changed live. Checked in the exe's bytes at start
(`CheckShadowFrame`); not found: the old way, logged. The 10 s summary ends with `shadow frame
left (N kept the left eye's)`. `sync_stereo_selftest`: the words, the stamps, the exe's call.

Also: `sunshine.txt` `hour 12` let the clock run a game minute (about 10 s) before it set it back,
so the sun stepped 0.25 degrees every ~10 s and every shadow stepped with it. It now sets it back
after two game seconds (`kHoldStep`, Sunshine.h): the sun stands still.

**A/B (headset):** native stereo on, outdoors in sun, stand near a fence or trees and look at the
shadows on the ground and on Jin's arms, turn the head slowly. Edit `native_stereo.txt` while
playing: add a line `shadow_frame=each` (the old way), save, look 20 s; change it to
`shadow_frame=left`, save, look 20 s. The log says `sync stereo: shadow frame: ...` at each change.
If both flicker the same, try `native_stereo.txt` `off` live (the eyes alternate): flicker that
stays is not native stereo's.

## B10. The sun's cascades (2026-12-09 evening, `cascades=`, `shadow_maps=`)

The owner, in the headset with `on` and B9's `shadow_frame=left`: the sun's shadows, the dappled
shadows of tree leaves most, still flicker badly; every graphics setting (AA including SMAA,
bloom) made no difference. Native stereo switched `off` live (the eyes alternate): the leaf
shadows were steady. So it is the second render, not the shadow distance (`shadow_distance.txt`
was not there: the mod's default 2x) or the sun (sunshine's hold).

**What the second render does to the sun's shadows [static]:** frame view (step 36) calls
`+0x5A06A0` at `+0x5A0B20`, which fits the cascades of four shadow views from the main camera,
`+0x653E50(view, camera)` at `+0x5A0734..+0x5A0761`: `+0x33B2E80` (the sun's: type 0 at +0x1C0,
its light from `+0x33C8BA0`, the CSM split distances through `+0x807F20`/`+0x806BD0` on the
camera's near/far), `+0x33C8370`, `+0x33B2C50`, `+0x33C8580`. A view's cascades are at
[view+0x18] (0x100 bytes each, [view+0x20] of them); each has its own camera at +0xE0. The fit
(`+0x64AFB0` -> `+0x648B00`) takes the main camera's frustum slice (slot 41, `+0x8042C0`: the
planes from the culling copy +0x850 and tanH/tanV), boxes it in the light's space and snaps the
centre to the map's texels (`cvttss2si` by the map's size), then sets the cascade camera's
+0x19B4, which `+0x64CB50` reads when `+0x5A07C0` puts the cascade on the tick's list of views
to draw. The sun's maps are two textures (`+0x33B32E8` even cascades, `+0x33B3910` odd), not
one per frame parity. In the second render all of it runs again: a new fit, and every sun map
drawn again into the very textures the left eye's lighting has just sampled. By our reading the
fit's inputs are the same in both renders (the right eye differs only in its VP, which the fit
does not read), but that is not measured; anything that differs there (the fit, the draw list,
the casters' wind, a pass the GPU overlaps) gives each eye a different leaf pattern every tick.

**The fix, two words in `native_stereo.txt` (read twice a second, live):**
- `cascades=left` (the default): a mid hook at `+0x5A0766` (after the four fits, before anything
  reads them). The first render keeps its cascades (the cascade's light matrix and distances, its
  camera's matrices, planes and box: `kCascadeSpans`, `kCascadeCameraSpans`); the second render
  compares its own with them and, where they differ, puts the left eye's back. Both eyes then
  look up one fit. `cascades=each` only compares (the old way).
- `shadow_maps=left` (off by default): a mid hook at `+0x5A07D0` (the test of `+0x64CB50`'s
  answer) leaves the sun view's cascades off the second render's list: the sun's maps are not
  drawn again, and the right eye samples the maps the left eye drew (nothing redraws them in
  between). Also saves the second render's shadow passes. `shadow_maps=each`: drawn again.
- Both places are checked in the exe at start (`CheckCascades`: the four fits and their views,
  the manager's update, the list's test); not found: each eye its own, logged.

**The 10 s line** (`second render 10 s: ...`) now ends with `sun cascades left: N second renders
compared, M with a fit that differed from the left eye's (a of b cascades, worst X (view v
cascade c, its camera +0xOFF)), K cascades put back, ...; sun maps each|left (S cascades not drawn
again)`. `M = 0` means the two fits were the same and the flicker is in the maps' drawing: use
`shadow_maps=left`.

**A/B (headset):** native stereo `on`, outdoors in sun under trees (dappled shadows on the
ground), stand still, then turn the head slowly; 20 s each, editing `native_stereo.txt` live:
1. as it is (`cascades=left`, the default): flicker?
2. add `shadow_maps=left`: flicker?
3. `cascades=each` and `shadow_maps=each` (the old way), to confirm it comes back.
The log says `sync stereo: sun cascades: ...; sun shadow maps: ...` at each change.

`sync_stereo_selftest`: the words, the shot's layout and offsets, the float gap (NaN, infinity),
take / compare / put back on a made memory (other counts, other cameras, unreadable memory and a
cascade without a camera are never written), the sun-only map rule, and the places in the exe
(a moved view or a moved test refused).

## B11. Toward an opt-in mode for the update (2026-12-11, `gpu_wait=`, `skin_wait=`, `history_cut=`)

The owner (2026-12-11): "Can we also get native stereo working? Before the update release?" The
goal for tonight: `native_stereo.txt` `on` good enough to ship as an **opt-in experimental mode**,
with AER (alternate eye rendering) still the default. Nothing here changes the default path:
without `native_stereo.txt` at start the mod makes no native stereo hook at all (B4), and every
new word below is off by default. **Not tried in the headset** (built and self-tested only).

**What this branch (`feat/native-stereo-2`) has:**
- **B10's sun cascades are merged in** (`fix/sun-shadow-maps`, f47a8f48, not tested in the
  headset before today): `cascades=left` (the default) puts the right eye's cascade fit back to
  the left eye's; `shadow_maps=left` (opt-in) does not draw the sun's maps again for the right
  eye. This is the fix aimed at the flicker that B9's `shadow_frame=left` did not end.
- **`gpu_wait=1`**: the race on the CPU-written buffers both renders share (B6: the AA object's
  instance streams, the shadow and light buffers) [spec, not verified by us]. Before the second
  render starts, a fence is signalled on the game's present queue (`probe::PresentQueue()`) and
  the game's thread waits until the GPU has passed it, at most `kGpuWaitMostMs` (25 ms); a wait
  that runs out lets the second render go on (counted). The right eye's CPU half then cannot
  rewrite a buffer the GPU has not yet read for the left eye. Its cost is the overlap of the CPU
  and the GPU within a pair (the frame rate may drop): it is an A/B to tell whether the race is
  what flickers, not the final fix (that is the right render's own buffers, B6). The 10 s line
  also says how many command lists the game submitted between frame end and the wait: if that is
  0 and the wait is always 0 ms, the left eye's lists were not yet on the queue when it waited
  (the wait then proves nothing; say so).
- **Skinning not ready** (B6) [static]: the bone job `+0x59EC90` (handed out by `+0x59F7A0`)
  takes the list of skinned objects at `[+0x1EF2340]` (count at `+0x1EF2348`), spins on each
  object's byte `+0x3B` until it is not 0, then writes its bones relative to the camera's
  `+0x550`. Every second render now first counts the objects not ready (always on, logged), and
  **`skin_wait=1`** skips such a tick's second render (it shows the last pair, as any skipped
  tick). Checked in the exe at start (`CheckSkinList`); not found: not counted, logged.
- **`history_cut=right|both`**: the ghosting of the game's own temporal passes. Today's picture
  under native stereo is SMAA (no history; the launcher writes it, docs/UPSCALE.md) or FSR per
  eye, so the anti-aliasing does not blend the eyes any more; the passes that still keep one
  history for both eyes (volumetric fog, the screen effect, the lighting's history; B6) do.
  `history_cut=right` writes the game's own camera cut (the word `+0x7D8` and the byte `+0x7DC`,
  as set cut `+0x806D80` does) before each right eye's render, so its temporal passes start over
  instead of blending the left eye's image; `both` does it before each eye (no temporal history
  at all). [static] The cut byte is read by about ten render functions (`+0x60CA75`, `+0x61925B`
  by AA resolve, `+0x642538`, `+0x6439B1`, `+0x741E87`, `+0x74F4E7`, `+0x77352B`, `+0x7845B0`,
  `+0x785793`, `+0xB00C11` by the screen effect), and the tick clears the word and the byte at
  step 47 (`+0x59F410` on the game's camera `[+0x1ED1FD0 + 0x1EA08]`), after step 46 has waited
  for the render jobs: a cut written before a render lasts through all of its passes.
  What each pass does on a cut is the game's own [guess: as at a cutscene's cut];
  expect noisier fog, and with `both` perhaps a jumpier exposure; grass or objects that fade in after a cut may pop. `none` (the
  default) as before.

**The log:** at start `sync stereo: the bone job's list (+0x1EF2340, ...) found ...`; at each
change of the words `sync stereo: B11 words: gpu_wait=N (...), skin_wait=N (...),
history_cut=... (...)`; every 10 s, after the `second render 10 s:` line, `sync stereo: B11 10 s:
gpu_wait=N: waited W (avg X ms, worst Y ms, T ran out at 25 ms, C could not wait), S submits per
wait after frame end; skin_wait=N: K ticks with skinning not ready (J skipped), U list unread;
history_cut=...: cuts L left, R right`.

**Not done tonight** (B6 stays the list): the right render's own buffers (the real fix behind
`gpu_wait`), the used-up view constants, the right eye's geometry (the sky's sun and moon query,
the fog's ray origin, particle light planes, object fades, CPU occlusion), per-eye histories in
the passes (instead of `history_cut`), the off-axis projection per eye, size and pace, present
keying by the engine's frame id.

### Headset test (about 3 minutes)

Before: `native_stereo.txt` in the game folder with these lines (the launcher's Picture page,
"Both eyes in each frame": "On, alternating eyes if it fails", writes this line):

```
on fallback
```

Start from the launcher, load a save outdoors in the sun, near trees (dappled shadows on the
ground) and a fence or a post 1-3 m away. Edit `native_stereo.txt` while playing (it is read
twice a second); about 20 s per step, standing still, then turning the head slowly:

1. **As it is** (`on fallback` only; B10's `cascades=left` is the default). Look at the leaf
   shadows on the ground and on Jin's arms. Close one eye, then the other: each eye sharp, no
   double edges? Flicker?
2. **Add `shadow_maps=left`.** Leaf shadows steadier?
3. **Add `gpu_wait=1`.** Flicker gone? Note the frame rate (the debug panel or the feel). If
   it drops badly, take it out again.
4. **Add `history_cut=right`.** Look at the right eye alone (close the left): does the ghost or
   smear behind moving things (Jin's sword, grass, a horse) go? Fog noisier? Then try
   `history_cut=both`, then take it out.
5. **Add `skin_wait=1`**, walk past people or a horse: any stutter? (It only skips ticks whose
   skinning is not ready; the log says how many.)
6. **Back to AER**: change `on fallback` to `off`: the eyes alternate. Was native stereo better
   or worse?

Send the log (`tsushimavr.log`). The lines to look at: `sync stereo: second render 10 s:` (pairs
per second, the headset's fps, the sun cascades' part: how often the right eye's fit differed),
`sync stereo: B11 10 s:` (the waits, the skinning, the cuts), and any `FAULTED`, `health:`,
`PAUSED` or `NATIVE STEREO FAILED`. With `on fallback` a failure goes back to AER with a message
in the headset instead of closing the game.

What decides the shipped words: the steps that helped become the defaults of `on` (each still
its own word), those that did not stay off.

## B6. What remains (in order)

- **Run in the headset** (2026-12-09, the 0.2 release candidate): both eyes render, but the
  sun's shadows flicker (B9), so 0.2 ships on AER and this list is the road to true native
  stereo. (Before: the first gate was `eyes=0`.) The first gate decided whether the call list is complete:
  the spec's order of findings says hangs and crashes came first from repeating the wrong calls.
  The prep block's role is our reading of the tick (the spec names it but does not list it).
- **Shared CPU-written buffers** [spec, not verified by us]: the AA object's instance streams
  (+0x1D4B0, 24 pointers by parity) and the shadow/light buffers (`+0x33C8010`) can be
  overwritten by the second render before the GPU drew the first. Frame end flips the render
  frame's parity words (`+0x149F3F0` +8 and +0xC [static]), so the two renders may already use
  different halves; whether the streams follow that parity or the frame counter is not known.
  The spec's fix: the right render's own 2 x 12 streams and its own two buffers (engine
  constructor `+0x7E2340`, allocator `+0x7E2A20`), or a wait for the left eye's GPU fence.
  The wait is built as `gpu_wait=1` (B11, an A/B); the own buffers are not.
- **The used-up values** [spec]: view constants `+0x34B73D0` +0x2E8/+0x3270/+0x3318 and
  `+0x1EF1370`/`+0x1EF13B0`, banked at the first frame begin and restored before the second: not
  done (no direct reference to the last two found in the code; their sizes not known).
- **Skinning not ready** (`+0x1EF2340`): the spec skips the second render then; counted, and
  skipped with `skin_wait=1` (B11).
- **The right eye's geometry fixes** [spec]: the sky's celestial query projects a unit quad with
  +0x430 (with the fold it can fall behind the eye: no sun or moon in the right eye), fog builds
  rays without the origin (bent fog in the right eye), particle light planes are the left's,
  object fades snap (the fade word's frame stamp), CPU occlusion uses the other eye's depth.
- **Per-eye histories in the passes**: TAA history texture (AA_Resolve `+0x615010`), shadow mask,
  volumetric fog, screen effect: today both eyes' passes share one history texture, so with
  `eyes=1` the right eye blends the left's image (ghosting) even though the cameras are banked.
  The AA itself is SMAA (no history) or FSR per eye under native stereo; `history_cut=` (B11)
  makes the other passes start over at each eye instead (a stopgap, not per-eye histories).
- **The per-eye projection**: the off-axis frustum (`EyeProjection`) is ready but not written;
  today both eyes use the game's symmetric frustum widened to cover both (correct, wasteful).
- **Size and pace**: render at the headset's per-eye size, cap the game to the headset's rate
  (one tick per pair), a hang guard for the next start.
- **Present keying**: the right eye's record is keyed one present after the left's; if presents
  ever come out of step with ticks, an image can get the other eye's pose (the spec keys by the
  engine's frame id in its Present wrapper `+0x434AC0`).

## Sources

- UEVR documentation, rendering methods: https://docs.uevr.io/ (moved from
  https://praydog.github.io/uevr-docs)
- PureDark REFramework RE9 AFW release notes:
  https://newreleases.io/project/github/PureDark/REFramework/release/RE9_AFW_v1.0-beta.3
- VRto3D wiki, REFramework (AER only in that title): https://oneup03.github.io/VRto3D/wiki/REFramework
- MIXED, R.E.A.L. VR (AER, AER v2, DLSS RR): https://mixed-news.com/en/real-vr-mod-dlss-ray-reconstruction/
- Meta, Stereo Shading Reprojection: https://developers.meta.com/vr/blog/introducing-stereo-shading-reprojection-for-unity/
- vorpX Z-buffer vs geometry (2014 review): https://mellottsvrpage.com/?p=2134
- Cyberpunk VR port, local clone: `docs/osr-20261104.md`, `src/Stereo/EngineStereo.cpp`,
  `src/Render/Osr.cpp`; this repo's docs/CYBERPUNK-PARITY-PLAN.md section 4.1.
- This repo: docs/RE-NOTES.md (main view, open questions), docs/HEAD-SHADOW-PLAN.md (view
  classes), docs/GAME-DEPTH-PLAN.md (main depth, reverse-Z, copy), docs/XR-PIPELINE.md,
  docs/CAMERA-INJECTION.md (stage C: "camera ownership is independent of stereo").
