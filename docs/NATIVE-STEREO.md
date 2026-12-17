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
  B12-D: their object's only used-up values are set again by the second render's own pass;
  nothing to restore (`view_bank=probe` stays the measurement).
- **Skinning not ready** (`+0x1EF2340`): the spec skips the second render then; counted, and
  skipped with `skin_wait=1` (B11).
- **The right eye's geometry fixes** [spec]: the sky's celestial query projects a unit quad with
  +0x430 (with the fold it can fall behind the eye: no sun or moon in the right eye), fog builds
  rays without the origin (bent fog in the right eye), particle light planes are the left's,
  object fades snap (the fade word's frame stamp), CPU occlusion uses the other eye's depth.
  B12-B built the sky, fades and occlusion; B12-D the fog's rays (`fog_rays=1`) and the
  particles' camera (`particle_eye=1`, with `particles=1`).
- **Per-eye histories in the passes**: TAA history texture (AA_Resolve `+0x615010`), shadow mask,
  volumetric fog, screen effect: today both eyes' passes share one history texture, so with
  `eyes=1` the right eye blends the left's image (ghosting) even though the cameras are banked.
  The AA itself is SMAA (no history) or FSR per eye under native stereo; `history_cut=` (B11)
  makes the other passes start over at each eye instead (a stopgap, not per-eye histories).
  B12-C: `history_keep=left` keeps the TAA history the left eye's own (two histories not yet).
  B12-D: the volumetric fog's history is each eye's own with `fog_history=1`.
- **The per-eye projection**: the off-axis frustum (`EyeProjection`) is ready but not written;
  today both eyes use the game's symmetric frustum widened to cover both (correct, wasteful).
- **Size and pace**: render at the headset's per-eye size, cap the game to the headset's rate
  (one tick per pair), a hang guard for the next start. Built as `eye_size=1`, `pace=pair` and
  `hang_guard=1` (B12-C), not tried in the headset.
- **Present keying**: the right eye's record is keyed one present after the left's; if presents
  ever come out of step with ticks, an image can get the other eye's pose (the spec keys by the
  engine's frame id in its Present wrapper `+0x434AC0`). Built as `present_key=frame` (B12-C),
  not tried in the headset.

## B12-C. Per-eye history, present keying, size and pace (2026-12-12, workstream C)

Part of finishing native stereo (the owner, 2026-12-12: "Have a team of subs finish native
stereo please"); workstreams A (the right render's own CPU buffers, the banked view constants)
and B (the right eye's geometry, the off-axis projection) are written up in their own sections.
Five new words in `native_stereo.txt`, **each off by default**, read with the file (twice a
second, live; `eye_size=` at start only). Code: `src/game/StereoHistory.h` (pure, tested in
`stereo_history_selftest`), `src/game/StereoHistoryGame.cpp`; the call sites are marked `B12-C`.
Nothing here is installed without `native_stereo.txt` `on` at start with the second render's
calls found: AER without the file is exactly as before. **Not tried in the headset.**

**What our disassembly shows (build v1053.9.1110.1020) [static]:**
- **The TAA history.** AA resolve `+0x615010` (rcx the AA object `+0x338AF90`): its TAA path
  binds the render-target set `+0x8788`, resolves into it (`+0x7E8180`, given the main camera
  `+0x1EF09D0`), then binds the set `+0x640` and draws the resolved image into it with the game's
  full-screen copy `+0x7EAC40` (the call at `+0x615212`, source `[+0x8788 + 0x88]`), then calls
  `+0x4E0320` on it (`+0x7E4170` over each of its textures; a state change by our reading). So `+0x640` is the one TAA history both
  eyes share: each render overwrites it, and each eye blends the other eye's last image. The
  sets are 0x628 bytes (textures of 0xA8 from +0x88, their count at +0x618), all listed at AA
  `+0x1D498` (`+0x4EB310`) and made again by `+0x608230` when the AA changes (`+0x614160` sets
  `+0x12F21`). The AA object has no third set of that size free between the eyes, so two
  histories need a second set of the game's own making (not done: next step below).
- **The shadow mask** is not a GPU history: B9 found it is a CPU value eased over time, and
  `shadow_frame=left` (the default) already keeps one for both eyes [static, B9].
- **The screen effect** (`+0xAF9876`) uses its history only when its stamp `+0x3503698` is the
  frame counter - 1 and a byte at `+0x33A5528` is 0; B5 rewinds that stamp so the right eye
  takes it too. Its history resource and the **volumetric fog's** were not found in this pass:
  `history_cut=` (B11) stays their stopgap.
- **Present keying.** The Present wrapper `+0x434AC0` (slot 10 of the vtable at `+0x110BB68`)
  gives the latency markers 4 and 5 the frame id `[params+0]` (`mov ebx, [r14]` at `+0x435213`)
  around `IDXGISwapChain::Present` (`call [rax+0x40]` at `+0x435237`). The tick gives the same
  marker object (`+0x409300`, slot `+0x28`) the frame counter `+0x1A06750` for markers 0, 1 and 6
  (`+0x4C4850`, `+0x4C48BD`, `+0x4C4DB6`); the tick adds 1 to it at `+0x4C47ED`. One id per
  frame across one marker object: the present's id is the tick's counter. That last step is our
  reading [not verified live]; the 10 s line below measures it.
- **The pace** (our own code): with native pairs each tick presents twice (B7's health check),
  and `PaceGamePresent` (xr/FpsCap.h) puts every present on the headset's-rate grid when the
  eyes do not alternate. So under the cap the pairs ran at **half** the headset's rate.

**The words:**
- `history_keep=left`: a mid hook on the copy's call (`+0x615212`, checked with its 47 bytes
  and its target): in the second render the call is skipped (rip to `+0x615217`), so the TAA
  history keeps the left eye's own last image; the left eye's temporal update then gets the left
  eye's own last camera (its bank, as `eye_history=1` does, for the left eye only), so its
  reprojection matches. The right eye still reads the history: the left eye's image of this
  tick, measured from the left eye's camera (the previous camera store previous leaves it; our
  reading), so the TAA reprojects it across the 6 cm (a depth reprojection with its clamp), or with
  `history_cut=right` starts over. Only the TAA's history (the game's temporal AA, not SMAA,
  which has none); the fog's and the screen effect's are still shared. It is a step, not two
  histories: those need a second `+0x640` set.
- `present_key=frame`: the camera hook keeps each pair's left eye and the second render the right
  eye under the frame counter (`+0x1A06750`, checked by the tick's `inc`); a read-only mid hook at
  `+0x435216` (39 bytes checked) leaves the present's frame id on the presenting thread, and the
  present takes the record for (its id, its place: the id's first present the left eye, its
  second the right). Not found (no id on the thread, as with frame generation's presenter
  thread, or no record): the old count-based record, counted by reason.
- `pace=pair`: only a pair's first present waits on the cap's grid; its second goes at once. The
  cap stays the headset's own rate, fixed: one pair per headset frame. Nothing lowers it.
  Needs the wrapper's id (above); without it every present waits, as before.
- `eye_size=1`: with no `resolution.txt`, `native_stereo.txt` `on` gives the game the headset's
  own eye size (`resolution.txt` `eye`, docs/HEADSET-RESOLUTION.md; Borderless or Window). At
  start only. A `resolution.txt` of its own always wins.
- `hang_guard=1`: the crash guard (`native_stereo_try.txt`, B8) stays for the whole run instead
  of going after the first 1200 second renders: a hang or a crash at any time is seen at the next
  start (one retry, then the failure). A normal close does not count (B8's `exited=1`). Without
  the word too, a watch logs `sync stereo: B12-C HANG: the second render has run N ms without
  finishing` (and flushes the log) when one second render runs over 3 s.

**The log:** at start `sync stereo: B12-C places: TAA history copy (+0x615212) found and hooked;
Present wrapper's frame id (+0x435216) found and hooked; the frame counter (+0x1A06750) found`,
then `sync stereo: B12-C words (at start): ...` (and `(changed)` at each edit); every 10 s
`sync stereo: B12-C 10 s: history_keep=...: N left-eye copies into the TAA history, M right-eye
copies skipped, K left temporal updates given the left eye's own camera; present_key=...:
presents at place 0/1/2+ a/b/c, keyed ..., no id on the thread ..., no record for (id, place)
..., a third present ... (the last id - the newest record d); pace=...: P right-eye presents
not paced; hang_guard=...: H hangs logged (worst W ms)`. **Place 1 close to place 0** says each
pair's two presents carry one id (the keying works); **d = 0** says the id is the tick's
counter. Place 1 near zero while pairs run: the second render's present has an id of its own
(send the log: the keying needs another rule).

### `history_eyes=1`: each eye its own temporal targets (2026-12-12, second pass)

**What our disassembly shows [static]** (corrects two readings above):
- The TAA resolve's history is **`+0x19320`**: AA resolve passes its first texture to the
  resolve (`[rsp+0x20]`, `+0x6151C4`) and, after it, draws the frame's image into it
  (`+0x615236..+0x615282`), so the next resolve reads this frame's. `+0x640` (the copy of the
  resolved image) is the AA's output copy, kept for the next frame's other passes (it is in the
  pass resources gathered at `+0x6178F0`); it is temporal too. `history_keep=left` only skips
  the `+0x640` copy, so on its own it does not stop the TAA's blend of the other eye.
- The **screen effect's** histories are AA sets too: `+0x19948` (it copies its result in at
  `+0xAF997D`) and `+0x19F70` (`+0xAF9A24`); the byte at `+0x33A5528` is AA `+0x1A598`, set
  from the main camera's cut word by `+0xAF9D40`.
- **How they are made:** every AA set is made once, in the AA's init `+0x617AC0` (its one
  caller `+0x4C460F`) and the screen effect's `+0xAF9BA0` (its one caller `+0x6184B4`, inside
  that init): `+0x640` by `+0x4DDA30(the template pool +0x1CD60B0, 5, 0, set)` (the pool's set
  5 gives its size and formats), `+0x19320` by `+0x4DE6B0(set, 1, 1, {0x81}, 0x29, 0, 0, 1, 1)`,
  the screen effect's by the same with `{[+0x1A20610] & ~0xC}` and `{0x41}`; sets start empty
  by `+0x4DBB90`. `+0x608230` (the AA changed) remakes only the sets from `+0x11618`. **No
  resolution change remakes them**: each set's size class (`+0x8`) is followed every frame by
  `+0x4E03A0`, over the AA's list `+0x1D498` (`+0x617130`, from frame begin) and, for
  `+0x19320`, inside AA resolve (`+0x61523D`). At shutdown `+0x615E10` releases the list and
  `+0x19320`.

**What it does:** with `history_eyes=1` (live), the right eye's own copy of each of the four
is made once, the game's own way (the same calls and arguments, each place checked by its
bytes and its call's target; `+0x640`'s and the screen effect's copies pushed on the AA's list
with `+0x4EB310` as the game does, so they follow the size each frame and are released with
the rest; `+0x19320`'s not, as the game's). A copy is used only with as many textures as the
game's set and when neither set holds a pointer into itself (they are moved byte for byte).
The TAA's two and the screen effect's two are used as two groups. For the whole second render
(between the right eye's `RunCalls`; all its passes are recorded before its step 46 waits for
them, B11) the copies are swapped into the AA object, so every pass that holds a pointer to
the AA's set sees the right eye's; after it they are swapped back. The first use writes a
camera cut for that render (the copies start empty). Each eye's temporal update then gets its
own last camera (both banks, as `eye_history=1`). `history_keep=left`'s skip stands aside
while it works.

**Not verified:** that no pass keeps a set's textures (rather than the set's address) from one
render to the next, nor that `+0x4DDA30` and `+0x4DE6B0` are safe to call after the init (the
game calls `+0x4DE6B0` at run time in `+0x608230`, not `+0x4DDA30`). If the picture breaks,
take the word out (live). The **volumetric fog's** history was not found: searched the exe's
strings (only the settings' names and log, `+0x429590`, `+0x460D8F`: quality at settings
`+0x94`), the AA's set list, B5's history stamps (none is the fog's) and the render frame's
parity readers (`+0x149F3F8`: the lighting at `+0x63D2E1..+0x63DC0B`, `+0x9E58AE..` tables in
the AA object at `+0x12F24`); `history_cut=` stays its stopgap. The launcher's
`kPerEyeHistory` stays false until this is seen in the headset.

**Log:** at start and each change `sync stereo: B12-C words (...): history_eyes=N (...)`; at the
first use `sync stereo: B12-C history_eyes: the right eye's <set> made (N textures, the game's
N)` for each, then `the TAA's targets each eye its own|shared, the screen effect's ...`; every
10 s `B12-C 10 s: history_eyes=N: R right renders with their own targets (TAA own|shared,
screen effect own|shared), F swaps that FAULTED`.

### Headset test (about 3 minutes, after A's and B's steps)

`native_stereo.txt` as for B11 (`on fallback`). Start from the launcher, load a save outdoors.
Edit the file while playing, about 30 s a step:

1. Add `present_key=frame`. Nothing should change on screen. In the log, `B12-C 10 s:` must show
   place 0 and place 1 about equal and `keyed` about their sum (and `d` 0). If the eyes ever
   looked swapped or doubled for a moment before, watch for it now.
2. Add `pace=pair`. The headset should feel smoother: `second render 10 s:` pairs/s close to
   the headset's rate (72, 90 or 120) where it was about half before, if the GPU keeps up; the
   `fps cap:` line keeps the headset's rate. If it stutters, take it out.
3. Only if the game's AA is TAA (not the launcher's SMAA): add `history_keep=left`. Close each
   eye in turn while turning the head near a fence: the left eye sharp and steady without a
   ghost; the right eye no worse than before. Then also `history_cut=right` (B11) and compare.
4. Add `hang_guard=1`, play on; close the game normally. The next start must run `on` as asked
   (the normal close does not count).
5. `eye_size=1` (needs a restart, and no `resolution.txt`): the log says `resolution: ... eye`;
   the picture sharper, the frame rate lower (each eye drawn at the headset's own size, twice a
   tick).
6. `history_eyes=1` (live; best with the game's AA set to TAA or FSR native AA in the game's
   own menu, since SMAA has no history): the log must say both groups `each eye its own`. Close
   each eye in turn while turning near a fence and a moving horse: each eye sharp, no ghost of
   the other eye, no flicker in the screen effect (the glow and blur after hits). Anything
   broken (black, garbage, a crash): take the word out and send the log.

Send the log; the lines: `sync stereo: B12-C places`, `B12-C words`, `B12-C 10 s:`, any
`B12-C HANG`, and `second render 10 s:`.

## B12-A. The buffers the two renders share (2026-12-12, `own_streams=`, `own_light=`, `view_bank=`)

Workstream A of finishing native stereo: the real fix behind B11's `gpu_wait`, and the likely
cause of the leaf-shadow flicker. Code: `src/game/StereoBuffers.h` (the places and pure helpers),
`src/game/StereoBuffersGame.cpp` (the game side), five marked `// B12-A` call sites in
`SyncStereoGame.cpp`; `stereo_buffers_selftest`. Three new words, all off by default; without
`native_stereo.txt` at start nothing here runs (AER as before). **Not tried in the headset.**

**What the exe says** [static, our disassembly of build v1053.9.1110.1020; the selftest checks
every byte pattern below in the pinned exe and refuses a moved call or global]:
- **Two kinds of parity.** The frame counter `+0x1A06750` is added to once a tick (the tick's
  start), so both renders of a tick see the same counter. Frame end (`+0x577980`) flips the
  render frame's parity words (`+0x149F3F0` +8 and +0xC, each := 1 - itself, `+0x5779ED`..
  `+0x577A04`) at every call, so what follows those words (for example `+0x33C7F58` and
  `+0x33C7FA0`) already alternates between the left and the right render: no fix needed there.
- **The AA object's instance streams follow the frame counter, not the parity words.** The 24
  pointers at AA `+0x338AF90` + `0x1D4B0` are indexed `counter % 2 * 12 + stream` (`and eax,
  0x80000001`) in the reset (`+0x6179BD`), the writer (`+0x607648`, under the stream's SRW lock
  and a `lock xadd` cursor) and the binder (`+0x609080`). The scheduler's begin (frame begin
  `+0x577AB1` -> `+0x4D7EB0`) resets them at `+0x4D82CF` (`lea rcx, AA; call +0x617940`: each
  cursor to 0, its first buffer mapped again), in both renders. So the right eye's instance data
  is written from offset 0 over the left eye's, in the same upload buffers, while the GPU may
  still be drawing the left eye: this is the race B6 named.
- **A stream** is 0x38 bytes, made by the AA object's init (`+0x618B10`: `+0x4BE1A0(0x38)`),
  +0x00 cursor, +0x04 buffer in use, +0x08/+0x10/+0x1C the buffers' array, count and room (the
  grow `+0x4EB310`), +0x18 the qword 5, +0x20 an SRW lock, +0x28 the mapped pointer, +0x30 the
  stride, +0x34 0x40000 / stride. A stream with no buffer gets its first from the reset itself
  (`+0x6179E7`: constructor `+0x7E2340`, the spec's "engine constructor", which only clears a
  0x20-byte buffer object; allocator `+0x7E2A20` with flags 4, tag 0x2D); a full one gets
  another (`+0x6075D0`). Only the init writes the slots; nothing frees a stream.
- **The shadow/light buffers** at `+0x33C8010` are two 0x20-byte buffer objects of the shadow
  manager (`+0x33B3080` + `0x14F90` and + `0x14FB0`), made once (`+0x653AE1`: allocator with
  0x40, 0x100, 0x40, flags 4, tag 0x27: 256 matrices of 64 bytes), picked by `counter & 1` in the
  upload (`+0x643E80`, the tick's call at `+0x4C4FEF`, so the second render calls it too: it
  copies the CPU array `[+0x33C7FF8]`, count `+0x33C8000`, into this parity's buffer) and in the
  binds (`+0x64D2B9`, `+0x664AF2`). Same buffer in both renders.
- **Also seen, not fixed:** the object `+0x34B78D0` (a worker thread `+0x7873B0`) keeps per-parity
  arrays at +0x3120 (`counter & 1`) and 12 buffers at +0x3180 it grows (`+0x7E23A0`, then
  `+0x7E2A20`); not followed further.
- **The used-up view values** [spec]: **not verified**. No instruction addresses `+0x34B73D0`
  +0x3270, `+0x1EF1370` or `+0x1EF13B0`, neither directly nor as a displacement from a `lea`'d
  global or a `this` passed in `rcx` (two scans of the whole `.text`). The only +0x3318 is a
  per-run counter of `+0x34B78D0`'s worker (zeroed at the start of each run, `+0x78742C`), not of
  `+0x34B73D0`; the only +0x2E8 near it is `[r12+0x2E8]` at `+0x781C85` (a pointer, r12 not
  followed). Their sizes are not known. So `view_bank` is built to measure first.

**The words** (`native_stereo.txt`, read twice a second, live; each off by default):
- **`own_streams=1`**: the right render gets its own 12 streams per parity (2 x 12, made by the
  mod exactly as the init makes them, empty, with the game's stride and room), put into this
  parity's 12 slots at the second render's scheduler begin (a mid hook on `+0x4D82CF`, just
  before the reset; refused if a slot is null, already ours, or a stride differs), so the game's
  own reset and grow make their buffers and the right eye writes and binds only those. The
  game's 12 are put back at the next tick's frame end hook (a whole left render later, which
  used the other parity); a slot the game wrote in between is kept. If that was missed, they go
  back at the left render's own scheduler begin of that parity (counted as late).
- **`own_light=1`**: the right render gets its own two shadow/light buffers (the game's
  constructor and allocator, with the manager init's arguments, on the game's thread at the
  hook; a fault or no resource: logged once, off for the run). This parity's 0x20-byte object is
  swapped by content at the same hook and back at the next frame end (what the game added to
  ours while it was in, its descriptor index, is kept in ours); a buffer the game made again in
  between is left alone.
- **`view_bank=probe|restore`**: the five spec values, each a 0x40-byte window, banked at the
  left render's scheduler begin and compared just before the second render's calls. `probe` only
  counts the 4-byte words that changed; `restore` writes them back, except in an 8-byte word that
  looks like a pointer (high half 1..0x7FFF). Use `probe` first; `restore` only if the probe shows
  changes, since what these are is not known.

**The log:** at start `sync stereo: B12-A the AA object's streams (...) found and hooked; the
shadow/light buffers (...) found`; at each change of the words `sync stereo: B12-A words:
own_streams=N (...), own_light=N (...), view_bank=... (...)`; every 10 s while a word is on:
`sync stereo: B12-A 10 s: own_streams=N: R right renders on their own streams (F refused), put
back B (K slots ... kept, L put back late), E engine buffers on them; own_light=N: ...; S second
renders seen at their frame begin (parity p)`, and with `view_bank`: `... view_bank=probe: T
ticks compared (U unread), W words put back; +0x34B73D0+0x2E8: N ticks changed (up to M words,
first at +0xOFF, P in pointers); ...`.

`stereo_buffers_selftest`: the words (and that ParseSwitch is not changed by them), the parities
(the game's signed `% 2`), the slots, a new stream's bytes, the 12-slot swap and its undoing
(refusals; a slot the game rewrote kept), the object swap (the descriptor index kept, a remade
buffer left), the view windows (restore, pointers left), and the places on the pinned exe (each
pattern, and a moved AA object, reset call, counter, stream size, light buffer, allocator call
or shadow manager refused).

### Headset test (about 4 minutes)

`native_stereo.txt` with `on fallback`, outdoors in the sun under trees (dappled leaf shadows on
the ground), near a few people or a horse (instanced and skinned things). Edit the file while
playing, about 20 s a step, standing still, then turning the head slowly:
1. **As it is** (no new words): leaf shadows, grass and foliage: flicker? Close one eye, then the
   other.
2. **Add `own_streams=1`.** Grass, foliage and the leaf shadows steadier? Anything missing or
   wrong in the right eye only (grass or trees gone, smeared or doubled)?
3. **Add `own_light=1`.** Sun and leaf shadows steadier? Any shadow missing in the right eye?
4. If 2 or 3 helped, **take `gpu_wait=1` out** (if it was in): does it stay steady? Note the
   frame rate (the point of these is to no longer need the wait).
5. **Add `view_bank=probe`** for 20 s (nothing changes on screen), then take it out.
6. **Back to AER**: `on fallback` -> `off`: compare.

Send the log. Lines: `sync stereo: B12-A words:` (each word found and hooked), `B12-A 10 s:`
(own streams and light buffers used each tick with 0 refused, the engine buffers on them, the
view windows' changed words), and any `FAULTED`, `could NOT be made`, `health:` or `NATIVE STEREO
FAILED`. Steps that help become defaults of `on` (each keeps its word); the view probe's numbers
decide whether `view_bank=restore` is tried at all.
## B12-B. The right eye's geometry and the per-eye projection (2026-12-12, `sky_query=`, `eye_frustum=`, `occlusion_own=`, `fade_keep=`)

Workstream B of the owner's "Have a team of subs finish native stereo please" (B6's "right eye's
geometry" and "per-eye projection"). Branch `feat/ns-geometry`. The code is in
`src/game/StereoGeometry.h` (pure, tested by `stereo_geometry_selftest`) and
`src/game/StereoGeometryGame.cpp` (the hooks); `SyncStereoGame.cpp` has only marked call sites.
Both words are off by default and do nothing without `native_stereo.txt` `on`, so AER is as
before. **Not tried in the headset** (built and self-tested only).

**1. The sun and moon query: built, `sky_query=1`** [static]. The occlusion query pass
`+0x611830` (its buffers are named "Resolved Occlusion Queries" and "Occl Visibility Pct" at
`+0x796E18`) calls `+0x796FA0(queries, context, camera, index, &direction, size, ...)` twice per
sun or moon object (`+0x611A08`, `+0x611A38`; `+0x7E9510` hands out the direction and size).
`+0x796FA0` builds a quad from the direction alone (`+0x9778C0` makes a basis; the centre row
gets w = 1, the three axis rows w = 0), multiplies it by the camera's `+0x430`..`+0x46F`, sets each
row's z to 0 (the far plane in reverse-Z), and hands the four rows on at `+0x7972A6` (`call
+0x7968F0`, the centre row at `[rsp+0x60]`). It never subtracts the origin `+0x550` (its
positional twin `+0x797330` does, at `+0x7973B6`). Under the fold (B3) the right eye's `+0x430`
carries the eye offset, so the quad, one unit from the left eye, is 6 cm beside the right eye:
the query fails and the sun or moon goes missing in that eye [spec, the symptom]. The fix: a mid
hook at `+0x7972A6`, only in the right eye's render and only on the main camera, adds back to the
centre row what the fold took (c = d0 row0 + d1 row1 + d2 row2 of the stored `+0x430`; the axis
rows have w = 0 and carry none). The quad is then a direction seen from the right eye; nothing in
the camera is written. The selftest checks the corrected quad lands where the right eye sees a
point 10 km along that direction. All the bytes are checked in the exe at start
(`CheckSkyQuery`); not found: logged, the word does nothing.

**6. The per-eye off-axis frustum: built, `eye_frustum=1`** [static for the places, B2/B3]. At
SetViewProj's entry from slot 43 (the fold's hook), in a pair tick, each eye's VP is made its
own: slot 43's VP = V * P (P the camera's `+0x200` then), and the eye's `EyeProjection` Pe
differs only in columns 0 and 1, so V * Pe = VP with column 0 made a col0 + b col3 and column 1
a' col1 + b' col3 (a = Pe00 / P00, b = (Pe20 - a P20) / P23; the game's jitter kept as it is).
The left eye's in the first render, the right eye's in the second (before the fold, with which
it commutes). A VP that is not slot 43's product of `+0x140` and `+0x200` (error over 1e-3) is
left as it is and counted. SetViewProj then writes the absolute VP, the inverse and the culling
planes from it. The headset's projection layer is given the same frustum for that image
(`ShownEyeFrustum` in `xr/HeadTracking.cpp`, only for a pair's image and while the latch is
fresh; bars around the 3D view widen it about its centre). Left as before: the camera's `+0x200`
and its tangents `+0x680`/`+0x684` (CPU culling keeps the union, which covers both eyes). [guess]
A pass that rebuilds view positions from `+0x200` instead of the inverse VP would be slightly
off in each eye's outer edge; the headset test looks for that.

**5. CPU occlusion: built, `occlusion_own=1`** [static for the places; the effect is a guess
until the headset]. Frame view calls `+0x9E5840` on the game's occlusion object (+0x1EAB0) at
`+0x5A0A10`, then `+0x9E5EF0` at `+0x5A0A28`, which hands the cull to a job. The depth read-back is
written by `+0x60E984` at the render frame's parity index p = `[+0x149F3F8]` (frame end flips it):
sizes at `+0x338AF90` + 0x12F24 + p * 0x34, texture at `+0x339DEB4` + p * 0x34, and a generation
`+0x33A837C` raised. The CPU cull reads the other index, 1 - p, at four places, each a `sub reg,
[+0x149F3F8]` from 1: `+0x9E58AE` (sizes), `+0x9E596E` (the mapped buffer `+0x339DF50` + i * 0x20,
kept at +0x40 and +0x110), `+0x9E59E7` (0x20 bytes of the sizes to +0xF0), `+0x9E6003` (the job's
`+0x339DED8` + i * 0x34). With two renders a tick, each render therefore reads the other eye's depth.
**The cut path** (`+0x9E5883`): with the camera's cut word set, the object's +0x30 gets the current
generation, so the test at `+0x9E58E5` sees no new read-back, +0x34 is 0 and `+0x9E5EF0` hands out
no job (`+0x9E5F10`): on a cut the CPU cull uses no depth at all. That is not a per-eye fix, so the
pin was chosen: with pairs in the tick before, p in the left render is the left eye's own parity
(its read-back of one tick back) and 1 - p in the right render the right's, so `occlusion_own=1`
makes each of the four reads p instead of 1 - p (a mid hook right after each `sub`), only when the
last tick had a second render (`OwnDepthReady`, else the game's read and counted). Parity was not
banked around the render instead, because the same word also picks the buffers this render writes.
[guess] The job's +0x118 (the current parity's buffer, set at `+0x9E5916`/`+0x9E5C2B` when a new
read-back is there) is not read yet; with the pin it names the same buffer as +0x110. Two GPU-side
readers of the same 1 - p texture (`+0x62AAD6`, `+0x79B3D9`) are left as they are.

**4. Object fades: built, `fade_keep=1`** [static]. The candidate is confirmed: `+0x785320`
(called at `+0x784088`; its view's camera is `[rbp+0x6E8]`) walks the proxy instances and keeps a
frame stamp each (`[rsi+0x78][i]`): the frame counter `+0x1A06750` when the instance is in range
(`+0x785A22`), else, when the camera's cut byte +0x7DC (read at `+0x785793`, kept at `[rsp+0x23]`
at `+0x7857A1`) is set, counter - n - 1 (`+0x785A34`, n = (0x7D + `[+0x34B78B0]`) / `[+0x34B78B0]`).
It fades while counter - stamp <= n (`+0x785A51`). **Ruled out: a double advance.** The stamp is
the counter itself, which the second render does not advance, so a pair tick cannot move it twice.
**What does snap it** is a cut in a render: our `history_cut=` (B11) writes the cut byte before the
right eye (or both), and every instance out of range then gets counter - n - 1, its fade ended at
once (B11 already warned "objects that fade in after a cut may pop"). `fade_keep=1` hides only our
own cut from this walk (the cut byte read as 0 at `+0x7857A1`, on the main camera, in the render
whose cut we wrote); the game's own cuts are left.

**2. Fog rays and 3. particle light planes: not found** (searched, time-boxed):
- The fog's names ("VolFog::Final", "::Light", "::ShadowAccum0/1", "::LocalAccum0/1") are used
  only where its textures are made (`+0x6077F9`..`+0x6079A3`, in `+0x607730`, called once from the
  renderer's set-up at `+0x61820F`); nothing else in the code names them.
- The ~40 readers of a camera's inverse VP (`+0x4B0`) and their constant pools: corner constants
  at `+0x74087C` (-1, -1) and `+0x63C4D5` (0.5 / 2 UV to NDC); neither is tied to the fog.
- `+0x60FF9C` (in `+0x60FB40`) copies the origin +0x550, the rows +0x140, -(+0x150), +0x160,
  near, far, the FOV +0x670 and an 8-frame jitter table (`+0x33A4230`) into a constant block: a
  "rays from the camera's basis" set-up that would ignore the fold (it uses the left eye's origin
  and the union FOV), but which pass it feeds is not known, so nothing is written.
- Particle light planes: no name or camera read was found to start from.

**The log:** at start `sync stereo: B12-B: the sky's sun and moon query (+0x796FA0, hand-on
+0x7972A6) found and hooked ...`; at each change `sync stereo: B12-B words: sky_query=N (...),
eye_frustum=N (...)`; every 10 s, after B11's line, `sync stereo: B12-B 10 s: sky_query=N: R
right-eye queries given back the fold (worst c), L left, O on another camera, U unread;
eye_frustum=N: made left A right B, refused ...; shown left C right D; L (l r u d) R (l r u d)`,
and `sync stereo: B12-B 10 s: occlusion_own=N: reads made the eye's own a b c d, E left as the
game's (no pair the tick before); fade_keep=N: H of our cuts hidden from the fades, G game cuts
left`.

### Headset test (about 3 minutes)

`native_stereo.txt`: `on fallback`, plus the line under test. Load a save outdoors.
1. **`sky_query=1`**, by day: stand where the sun is in view (or its glare at the edge). Close one
   eye, then the other: is the sun (its glow and lens flare) in both eyes now? Take the line out:
   does the right eye lose it? At night do the same with the moon. Log: `right-eye queries given
   back` above 0 and `on another camera` near 0.
2. **`eye_frustum=1`**: look at a post or a fence 1-3 m away, then far trees. Any doubling, a
   tilt or a scale difference between the eyes, or a seam at the outer edges? Compare with the
   line taken out: the image should look the same but a little sharper in the middle. Look at
   ambient occlusion and reflections at the outer edge of each eye (dark halos that move with
   the head would be the [guess] above). Log: `made left` and `right` about equal and `refused`
   near 0, `shown` for both eyes.
3. **`occlusion_own=1`**: walk through a village and past rocks, turning the head. Do objects
   (houses, rocks, people) blink out or pop in at one eye's edge without it, and not with it? Log:
   the four "reads made the eye's own" counts about equal and "left as the game's" near 0 while
   pairs run.
4. **`fade_keep=1`** with `history_cut=right`: ride so trees and grass fade in at the distance.
   Without `fade_keep=1` do they pop in at once; with it do they fade? Log: "our cuts hidden"
   above 0.
5. All the lines together. Send the log; the words that help become defaults later, each still its
   own word.

## B12-D. The last open items: fog, proxy buffers, particles, view constants (2026-12-12, `fog_history=`, `fog_rays=`, `own_proxy=`, `particle_eye=`)

The owner (2026-12-12) wants native stereo fully done. This pass closes B6's remaining items.
Code: `src/game/StereoFinish.h` (the places and pure helpers, tested by
`stereo_finish_selftest`), `src/game/StereoFinishGame.cpp` (the hooks); `SyncStereoGame.cpp`
has only call sites marked `B12-D`. Four new words, **each off by default**, read with the file
(twice a second, live). Without `native_stereo.txt` `on` at start nothing here is hooked: AER is
exactly as before. **Not tried in the headset** (built and self-tested only). Every place below
is checked by its bytes at start (`finish::CheckPlaces`); a part not found is logged and its words
do nothing.

**1. The volumetric fog [static].** B12-B's candidate `+0x60FB40` is **not the fog**: it is the
upscaler's dispatch. It runs only for the upscaler modes (`+0x1A07108` +0x188 in 4..6, or +0x13C
= 1), and hands a parameter block (`[rsp+0x50]`: the render size and offsets, the frame counter,
the 8-frame jitter table `+0x33A4230`, near, far, FOV, the cut, the camera's origin and its rows
+0x140, -(+0x150), +0x160) to two interfaces of the service table `[+0x19AD000]` (+0x118 slot
`+0x50` at `+0x61005D`, +0xE8 slot `+0x30` at `+0x610096`): the camera data an upscaler or frame
generation takes. Its other path draws the game's own resolve (`+0x638380`). The fog is this:
- **Its textures**: `+0x607730(AA object +0x338AF90)` makes six 3D textures (the names
  `VolFog::Final`, `::Light`, `::ShadowAccum0/1`, `::LocalAccum0/1` are its arguments) at AA
  +0xF030, +0xF050, +0xF070, +0xF090, +0xF0B0, +0xF0D0 (0x20-byte texture objects, through
  `+0x568E10`), once from the renderer's set-up (`+0x61820F`) and again from the AA's reset
  (`+0x617988`, when its byte +0x1D411 is set: a quality change). Only the fog pass reads the four
  "Accum" ones; Final and Light are also read by the composite (`+0x741D3B`, `+0x9AE999`,
  `+0x9AFEF1`).
- **Its pass and history**: `+0x63C230(camera, context, async context, ...)`, called from
  `+0x60DD48` (async compute) or `+0x60DD75` with rcx = `[+0x1EF09D0]`, the main camera. Its
  constants (0xCD0 bytes) are written right there; it takes p = `[+0x149F3FC]` (the render frame's
  +0xC parity word, which frame end flips at every call), reads ShadowAccum[p] and LocalAccum[p]
  as its history and writes ShadowAccum[1-p], LocalAccum[1-p], Final and Light. It uses the
  history only when the stamp `+0x14AD820` is the frame counter - 1 and the camera's cut word is
  0 (`+0x63D33E`), then stamps the counter (`+0x63D377`): this is B5's "lighting" stamp, so B5's
  rewind already lets the right eye take history.
- **So the history is shared, in a ping-pong**: with two renders a tick the parity flips between
  them, and each eye reads what the other wrote (the left eye the right's of one tick back, the
  right eye the left's of this tick). `history_cut=` (B11) was its only cover.
- **Its rays**: it loads the camera's inverse relative VP `+0x4B0..+0x4EF` (`+0x63C4D5..`), keeps
  only the xyz of rows it makes from it (no divide by w: `[cb+0x19C..+0x1BF]`), the reprojection
  +0x2C0 (clip to previous clip, from the temporal update), and the origin +0x550 into the
  constants (`+0x63CA81`) and into the sun's shadow set-up (`+0x63CE21`; `+0x64F260` subtracts
  the cascade's origin from the camera's +0x550 itself). Under the fold (B3) the inverse is
  inv(VP) T(d): positions relative to the LEFT eye's origin, and the rays' xyz carry d once per
  unit of w, so the right eye's fog rays start at the left eye and lean by d over the depth.

**`fog_history=1`**: each eye its own pair. The right eye's four textures are made once (game
thread, before a second render) by the game's own `+0x607730` called on a block of ours (it
writes only this + 0xF030..+0xF0EF; the extra Final and Light are released again at once with
`+0x7E1140`, as the game releases its own), and made again when the game made its own again
(their pool handles change). At the fog pass's start (a mid hook at `+0x63C2A3`, rcx the main
camera), in the right eye's render, ours are swapped into the four AA slots by content and put
back at its end (`+0x63D54B`, its one way out); the left eye keeps the game's. Since each eye
then always gets the same parity, each eye's pair is laid out before its pass so that slot p
holds what that eye wrote last (`FogSwapWanted`: swapped when it read slot p last time too). The
right eye's first pass, or one after a tick without a second render, starts its history over
(the stamp set to counter + 1, as the game's own test does for a missed frame).
`history_cut=` is no longer needed for the fog (it still cuts the other temporal passes).

**`fog_rays=1`**: in the right eye's render only, the pass gets the right eye as an unfolded
camera, in registers (the camera in memory is not written; other passes may read it on other
threads at the same time): each inverse row's xyz minus d times its w (exactly inv(VP), checked
in the selftest) after `+0x63C4ED`, and the origin + d at both of its reads and in `+0x64F260`
while the fog pass runs on that thread (only with r8 the main camera). The reprojection +0x2C0
is clip to clip and stays as it is. [guess] The fog's light lists (`Vol Fog Light Bitarrays`)
are built from the left eye's origin, 6.4 cm off; not changed.

**2. The particles' camera [static], `particle_eye=1` (with `particles=1`).** B12-B found no
start. The particle step `+0x74E5F0` (B5: left out of the second render unless `particles=1`)
calls `+0x74F2F0(particle system)` at `+0x74E751`. It reads the camera `[+0x1EF09D8]`: its
culling copy of the world matrix +0x850..+0x88F (the position row into xmm10 at `+0x74F366`,
minus it into xmm7 for the planes it derives), the cut byte, FOV, near and the origin +0x550
(`+0x74F666`), and writes them and those planes into the particle system's constants
`[obj+0x498]` (+0x00..+0x3F the matrix, +0x80..+0xBF the planes, +0x100 the origin, +0x4D0..
+0x50F the previous matrix, +0x510 the cut). Without `particles=1` the right eye's particles keep
all of the left eye's; with it they get the left eye's again (the fold leaves +0x850 and +0x550
the left eye's). `particle_eye=1` adds d to the position row and to the origin in the right
eye's render, only when that camera is the main camera (else counted: `[+0x1EF09D8]` is not
otherwise identified). [guess] That these planes are the spec's "particle light planes": they
are the only camera planes the particle code builds; the particle light lists
(`Particle Light Bitarrays`, `+0x5834B4`) are culled by the light manager `+0x1ED1450` without a
direct camera read (`+0x580330`), not followed further.

**3. The used-up view constants [static]: nothing used up, no restore.** The object
`+0x34B73D0` is a screen-tile list (32-pixel tiles): `+0x781480` (the tick's call at
`+0x4C4509`, the simulation half) sizes its bit arrays from the render size and frees its tile
lists +0x358 once a tick. Its render pass `+0x77E910` (`+0x60E7E0`) sets +0x1B0 (its constants)
and +0x1D8 and makes this parity's indirect-argument buffer again (+0x1E0 + (counter & 1) * 0x20,
released and allocated, `+0x77EDD8`/`+0x77EDFC`); `+0x77F440` (the tick's `+0x4C5013`) fills them
and zeroes +0x1B0 and +0x1D8 (`+0x77F8E6`). Those are the only values the first render uses up,
and the second render's own pass sets them again before its `+0x77F440` reads them. The spec's
+0x2E8, +0x3270, +0x3318, `+0x1EF1370`, `+0x1EF13B0` have no reader (B12-A). So no real reader of
a consumed per-view value was found, and `view_bank=` stays the measurement (`probe`), with no
restore added. [guess] The per-render release of +0x1E0's buffer relies on the engine releasing
it after the GPU is done (as for any frame); not changed.

**4. The other per-parity object `+0x34B78D0` [static]: one unsafe share, fixed by
`own_proxy=1`.** It draws the proxy instances (its jobs walk them, `+0x784000` -> the fade walk
`+0x785320`; the last job calls its prepare `+0x783850`, which wakes its worker thread
`+0x7873B0`).
- **Safe**: its per-parity arrays (+0x3120: two 0xF0000-byte arrays of each type's offsets,
  `counter & 1` at `+0x7843FC`/`+0x787496`; +0x30D0: two 0x104000-byte record arrays) are CPU
  memory read and written only by its own jobs and worker. Both renders of a tick use the same
  half, but the second starts only after the first render's step 46 (`+0x4DBAA0`) waited for every
  job and then for the object's own handles (its tail call `+0x788340(+0x34B78D0)` at
  `+0x4DBB7C`). Its 12 grown buffers (+0x3180, flags 0x20002) are written by its compute job
  (`+0x783220`) and read by the GPU only, in queue order; grown through the engine's release, as
  in any frame.
- **Not safe**: four CPU-written upload buffers, single (no parity), persistently mapped
  (`+0x7E3020` returns `[obj+8]+0x30`) and rewritten from offset 0 by every render: +0x30E0 "RPS
  Array" (0x5000 x 0x22C), +0x3100 "RPS Range Array" (0x5000 x 8), both filled by the prepare
  (`+0x7838FE`, `+0x78391C`); +0x3158 "GroupFLarge" (0x40000 x 4), filled by the walk from a
  cursor the prepare zeroes (`+0x785019`, `+0x78390C`); +0x3338 "Proxyset Cull Inst Count"
  (0x5000 x 4), filled by the worker (`+0x7873F5`). The right render rewrites them while the GPU
  may not yet have drawn the left eye's proxies: the same race B12-A found for the AA streams.

**`own_proxy=1`**: the right render gets its own four, made once with the game's constructor
`+0x7E2340` and allocator `+0x7E2A20` with the init's own arguments (`+0x7880C1`, `+0x7880EC`,
`+0x78813C`, `+0x7881DC`), swapped in by content just before the second render's calls and back
right after them (all its jobs, the worker included, are done by its own step 46). A buffer the
game made again in between is left as the game's (counted).

**What is still not found (and where we looked):** the fog's light lists and the particle light
lists are built per render from the camera's origin by the light manager `+0x1ED1450`
(`+0x580330`, `+0x5805C0`, `+0x580CB0`; its buffers named at `+0x583525..+0x5835C8`); no camera
read in them was followed. B12-B's "particle light planes" is our reading of `+0x74F2F0` above
[guess]. Nothing else is open in B6 except the headset.

**The log:** at start one `sync stereo: B12-D places:` line per part (`the fog pass (+0x63C230,
its textures +0x607730, its parity +0x149F3FC) found and hooked`, `the fog's rays (...) hooked`,
`the proxy upload buffers (+0x34B78D0) found`, `the particles' camera (+0x74F2F0) found and
hooked`); at each change one `sync stereo: B12-D words: <word>=N (...)` line per word; at the
first use `B12-D fog_history: the right eye's four fog history textures made` and `B12-D
own_proxy: the right render's four proxy upload buffers made (...)`; every 10 s, one line per word
that is on: `B12-D 10 s: fog_history=1: L left passes (A laid out again), R right passes on their
own textures (B laid out again, S started over), K not made yet or the game's remade, M made
again, O on another camera`; `fog_rays=1: U right passes unfolded (C cascade origins)`;
`own_proxy=1: I in, B back, X refused, Y the game's remade`; `particle_eye=1: P positions, Q
origins, Z on another camera`.

`stereo_finish_selftest` (35 checks): the words (off by default, `on` alone sets none,
ParseSwitch unchanged), the fog's ping-pong over 40 ticks with skipped ticks (each eye reads only
its own last write; the game's shared pair reads the other eye's at every pass), the unfolded
inverse (equal to inv(VP) to 1e-4, the same world point from either eye, the folded ray's lean of
d * w gone), the proxy table, and the places on the pinned exe, each part refused on a copy with
one byte changed or a call moved.

### Headset test (about 4 minutes, after A's, B's and C's steps)

`native_stereo.txt` with `on fallback`. Load a save outdoors where there is fog or haze with
light shafts (morning or evening, a forest or a valley), with grass and bushes nearby. Edit the
file while playing, about 30 s a step, standing still, then turning the head slowly:
1. **As it is.** Close one eye, then the other: is the fog the same in both? Fog that smears or
   ghosts when you turn (each eye blending the other's) or light shafts that sit differently in
   the right eye?
2. **Add `fog_history=1`.** Turning the head: fog steadier in each eye, no ghost of the other
   eye's fog? A moment of noisier fog in the right eye when the line goes in is expected (its
   history starts over). Log: `right passes on their own textures` about equal to `left passes`,
   `made again` 0.
3. **Add `fog_rays=1`.** Right eye alone: light shafts and the fog's edge at the same depth as in
   the left eye (no fog leaning or sliding as you look up and down)? Log: `right passes
   unfolded` about equal to the right passes, `on another camera` 0.
4. **Add `own_proxy=1`.** Walk past bushes, grass and small rocks (the proxy instances): anything
   flickering, missing or doubled in one eye before, steady now? Anything missing in the right
   eye only would be a fault of this word: take it out. Log: `in` and `back` each 4 per pair,
   `refused` 0.
5. **Add `particles=1` and `particle_eye=1`.** Near a fire, falling leaves or dust: particles in
   the right eye the same as in the left (not flat, not sorted wrongly)? Log: `positions` and
   `origins` about one per pair, `on another camera` 0 (if it is all "another camera", the
   particles' camera is not the main one: say so).
6. **Back to AER** (`on fallback` -> `off`) and compare.

Send the log; the lines: `B12-D places`, `B12-D words`, `B12-D 10 s:`, and any `could NOT be
made`, `FAULTED`, `health:` or `NATIVE STEREO FAILED`.

## B12-E. Doubling at 15-30 m: the occlusion's camera (2026-12-12, `occlusion_off=`)

The owner, in the headset with native stereo (`on fallback`, `own_streams=1`, `own_light=1`,
`sky_query=1`, `eye_frustum=1`, `present_key=frame`, `pace=pair`, `fog_history=1`, `fog_rays=1`,
`own_proxy=1`, `history_eyes=1`; `occlusion_own=1` until 12:02, then 0): "there seems to be a 30
meter radius where as I walk things render in and that's how the flickering starts", "a little
bit of flickering in my right eye of a boulder coming from the left eye", "if I get close to the
object the doubling goes away". Not in AER; not the AA or Virtual Desktop's SSW (the owner);
`history_eyes=1`, `own_proxy` and `gpu_wait=1` changed nothing.

**What was ruled out [static, this pass].** Every distance test the render makes reads the same
camera in both renders of a tick: the fold keeps the left eye's world matrix +0x140, its origin
+0x550 and the culling copies +0x850..+0x8CF (frame view's `+0x5A05F4..+0x5A065D` copies +0x140
and +0x100 there in each render), so LOD and range choices are the same for both eyes:
- the proxy instances' walk `+0x785320` takes its range from `[view+0x6E8]` +0x8C0 (the culling
  copy of +0x130) scaled by 1/+0x688 (`+0x809FE0`), and per-type distances of 19.84 b^2 m
  (`+0x114BC0C`, the byte at the type's +6); its fade stamps are the frame counter, the same in
  both renders (B12-B.4);
- the proxies' records (`+0x784500`) put the instances relative to +0x550 and copy +0x430 (each
  render its own, `own_proxy=1` its own buffers);
- the grass's constants (`+0x79B056..`) take `[camera+0x6E8]` +0x130 minus +0x550 and the planes
  +0x4F0..+0x52F;
- the per-tick stamp at `+0x784FCE` (a copy cached once a tick in the frame allocator) is read
  back intact by the right render: frame end's flip (`+0x4D9A7B..+0x4D9A9F`) gives each render
  of a tick the other half of the allocator;
- the display side: the right image is declared with the left's orientation and the fold's
  offset (`cameramath::EyeSample`), the same as drawn; `ShownTangents` matches `EyeProjection`.
So no geometry is placed from one eye's camera and drawn by the other.

**What does differ by eye, and by distance: the CPU occlusion [static].** Frame view (step 36)
calls `+0x9E5840` on the occlusion object (the game `+0x1ED1FD0` + 0x1EAB0 = `+0x1EF0A80`) in each
render. Besides the read-back (B12-B.5) it stores the camera the read-back is tested with, into
the object's +0x60..+0xEF: in the steady state (the byte `+0x1819080`, 1 in the file and written
by nothing, and a read-back the frame before) the main camera's **previous** relative VP
+0x380..+0x3BF and previous origin +0x560 (`+0x9E5ACC..+0x9E5C13`); only on the first new read-back
after none its current +0x430 and +0x550 (`+0x9E5C3E..+0x9E5D85`). The game pairs them because
the read-back it reads is the last render's depth, drawn with the last render's camera, which is
what store previous leaves in +0x380. Its readers in the render: the proxy walk (`+0x785735`:
`+0x9E5E50` then `+0xB02150`; an occluded proxy set is skipped before its fade stamp, which both
eyes share), the proxies' GPU cull (`+0x7838C4` -> `+0xB033B0`), the grass (`+0x79AEB6`; its
+0xB0 is the read-back it binds), and `+0x624E95`, `+0x6266C4`, `+0x62AA7F`, `+0x786C48`,
`+0x79889D`; and `+0x9E5EF0` hands out the cull job from it. Small, far boxes are the ones the
low-resolution read-back can hide; near ones cover many of its texels and stay (our reading). So:

| `occlusion_own` | `history_eyes` | depth read | camera it is tested with | |
|---|---|---|---|---|
| 0 | 0 | the last render's (the other eye) | the last render's (the other eye) | the game's pairing |
| 1 | 1 | this eye's, a tick back | this eye's, a tick back (its bank) | paired [guess: if its temporal update runs before frame view] |
| 1 | 0 | this eye's, a tick back | the other eye | **not paired** (11:42-11:44) |
| 0 | 1 | the other eye | this eye's, a tick back | **not paired** (since 12:02) |

Not paired, each eye culls with one eye's depth seen through the other eye's camera: 6.4 cm off,
and with `eye_frustum=1` the other eye's off-axis frustum (its centre about 0.24 NDC across). Far
objects (a boulder at 15-30 m, the proxy instances) are then occluded in one eye and not the
other, and through the shared fade stamps the other eye's verdict fades them in and out a tick
later: an object in one eye only looks like a faint copy, and it flickers. Neither word changed
it on its own because each one alone unpairs what the other pairs. This is the cause by our
reading; that it is what the owner sees is **not verified live** (the test below decides).

**`occlusion_off=1`** (native_stereo.txt, live, off by default): a mid hook on the cut word's
test (`+0x9E5883`, `cmp dword [r12+0x7D8], 0`) sends both renders of a pair tick (the right
eye's, and the left eye's when the tick before had a second render) to the game's own cut path
(`+0x9E588E`: the object's +0x30 := the read-back generation `+0x33A837C`). The object then sees no
new read-back, +0x34 is 0, `+0x9E5E50` hands out no object (`+0xB02150` says visible) and
`+0x9E5EF0` no cull job (`+0x9E5F10`): nothing is occlusion-culled, so both eyes draw the same
objects. It costs draw calls (the GPU draws what the occlusion would have skipped); the frame
rate may drop. A tick without a pair, menus and AER are as before. Checked at start with the
occlusion's places (`CheckOcclusion`: the test's 9 bytes, its `je`, the generation's rel32 and the
write to +0x30); not found: logged, the word does nothing. [guess] The grass's GPU pass still
binds the 1 - p read-back with its "use the occlusion" flag (`+0x514`) 0.

**The log:** at start `sync stereo: B12-E: the CPU occlusion's cut path (test +0x9E5883, path
+0x9E588E) found and hooked ...`; at each change `sync stereo: B12-E words: occlusion_off=N (...)`;
every 10 s `sync stereo: B12-E 10 s: occlusion_off=N: culled without the read-back left L right R,
K left as the game's (no pair the tick before)`.

`stereo_geometry_selftest` (84 checks): the word (off by default, any case, a comment after,
off again, nothing without the file), the renders it takes (the right; the left only while pairs
run), and the cut path on a made image and on the pinned exe (another camera word, another
generation word, a write elsewhere refused).

### Headset test (about 2 minutes, while walking)

`native_stereo.txt` as it is now. Walk on open ground toward rocks, trees and houses 15-40 m
away, then stand and turn the head slowly; close one eye, then the other.
1. **Add the line `occlusion_off=1`** and save (read within half a second). Walk 30 s the same
   way. Do the boulders and the "things rendering in" at about 30 m stop flickering, and is the
   copy in each eye gone? Note the frame rate (`second render 10 s:` pairs/s).
2. **Take it out**: does it come back?
3. If 1 helped: with `occlusion_off=1` out, try the paired settings instead (occlusion kept):
   `occlusion_own=1` together with `history_eyes=1`, or both `0`. Steady too? Then that pair can
   become the default and `occlusion_off` stays a fallback.
4. If 1 did not help: occlusion is ruled out. Then, live, `eye_frustum=0` (on all session, never
   switched): does the doubling change?

Send the log; the lines: `B12-E words`, `B12-E 10 s:` (left and right about equal to the pairs,
`left as the game's` near 0 while pairs run), `second render 10 s:`.

## B12-F. One LOD radius for both eyes (2026-12-12, `lod_eye=`, `lod_scale=`)

The owner, in the headset (B12-E's settings, `occlusion_own=1`, `history_eyes=1`, `eye_frustum=1`):
"there's a radius difference between the left eye and the right eye ... both of them I just
think need to be expanded to the same radius. And they're probably too short right now, and
that's what's causing the flickering." The radius is about 15-30 m. **Live, 12:36:46:**
`eye_frustum=0` and the two eyes' radii match. So the per-eye off-axis VP (B12-B.6) is what
makes them differ. Branch `fix/ns-lod`.

**Where the distances come from [static].**
- **The camera's own LOD scales** `+0x688`, `+0x68C`, `+0x690` are written only by `+0x808C90`.
  It is the camera's settings callback: the camera's constructor hands it out at `+0x801C15`,
  and it runs when the graphics settings change, not each frame. It multiplies four inputs:
  - the setting object `+0x1A07108`'s FOV (`+0x1C4`) against the camera's `+0x678` (a
    correction, clamped by 1.1 and 0.5);
  - the quality preset's row (`+0x149AF84` + 20 * `[+0x1A28AC8]`);
  - the setting's triplet (`[+0x194]`'s row, words 0, 1 and 2);
  - the globals `+0x33A8740`, `+0x33AABE0` and `+0x33AAC00`.

  None of these reads the projection, the VP or the tangents, so both eyes have the same scales.
  Each scale is clamped to at least 0.05.
- **Readers.** `+0x809FE0` and `+0x80A020` make (1/s, 1/s, 0.6/s, 0.6/s). It is multiplied into
  (box - camera `+0x8C0`), squared, and tested against the type's 19.84 b^2 (the proxy walk at
  `+0x7857A8`; also `+0x784B00`, `+0x58C8AE`, `+0x9DA283`, and `+0x9E6432` in the occlusion job).
  `+0x806160` (`+0x688`, at least 0.1) is read by the grass (`+0x798802`, `+0x799527`,
  `+0x79A080`) and at `+0x625154`, `+0x627860`, `+0x6289FD` and `+0x633B30`. `+0x806150`
  (`+0x690`) is read at `+0x612224`, `+0x641E89` and `+0x74F846`. A larger scale makes the
  measured distance shorter, so detail reaches farther. **This is the game's own LOD scale.**
- **The origin** of every distance is the culling copy `+0x8C0` and `+0x550`. Under the fold it
  is the left eye's in both renders (B12-E).
- **What `eye_frustum=1` changes per eye.** SetViewProj (`+0x807010`) writes the VP `+0x430`,
  its inverse `+0x4B0`, the absolute VP `+0x240`, the six planes `+0x4F0` (through `+0x804040`)
  and the flag `+0x770`, and nothing else. Store previous copies `+0x430` to `+0x380`. Of the
  selection code, the only reader of these found is **the CPU occlusion**. `+0x9E5840` gives the
  occlusion object (`+0x60`..`+0xEF`) the camera that the depth read-back is tested with. In the
  steady path (its first instruction is at `+0x9E5ACC`) that camera is the previous VP `+0x380`
  and the previous origin `+0x560`. On the first read-back after none (`+0x9E5C3E`) it is the
  current `+0x430` and `+0x550`.

  The read-back is low-resolution, so it hides small, far objects: proxies, rocks, and the
  grass (through its GPU test via the object's `+0xF0` record). Near objects cover many of its
  texels and stay. The proxy walk's fade stamps are shared, so one eye's verdict fades an object
  in the other.

  With `eye_frustum=1` each read-back is one eye's off-axis image (its centre 0.27 NDC to the
  side). It is tested through `+0x380`, which may hold the other eye's camera: whether
  `history_eyes=1` puts the eye's own camera there before frame view is B12-E's open [guess].
  Where the read-back and the camera do not match, that ring is where the eyes disagree. With
  `eye_frustum=0` the two eyes' images are 6.4 cm apart and nearly agree.

  [guess] A GPU pass that picks detail from the VP in its constants is not ruled out. The
  screen-size scale of the per-eye VP is the same in both eyes (columns times 1.24 and 1.19,
  with the eyes' tangents mirrored), so such a pass would move both eyes' radii alike.

**`lod_eye=left`** (native_stereo.txt, live, off by default). In both renders of a pair tick,
the occlusion takes the left eye's depth read-back and the camera that drew it, so both eyes get
the same verdict at the same distance:
- **The read-back.** The four parity reads (B12-B.5) read p in the left render (the left eye's
  own, a tick back) and 1 - p, as the game does, in the right render (this tick's left). The
  choice follows the parity that the source render wrote.
- **The camera.** At `+0x9E5ACC` and `+0x9E5C3E`, r12 is the main camera, which is read there
  only for the VP and origin. It is pointed at a copy whose `+0x380`/`+0x430` hold that render's
  VP and whose `+0x560`/`+0x550` hold its origin. Every render keeps its own `+0x430`/`+0x550`
  and parity for the next.

The drawing (VP, planes, origin) is not touched; `eye_frustum=1` stays as it is. The left eye
of a tick without a pair, menus and AER are as before. `lod_eye=left` comes before
`occlusion_own=`, and `occlusion_off=1` still wins over both (no read-back at all). **`lod_eye=own`**
makes each eye use its own read-back with its own camera. That is paired exactly, but the eyes
can still disagree a little (parallax).

**`lod_scale=x`** (0.5 to 4, 1 = the game's; live, off by default). Every render writes the main
camera's `+0x688`, `+0x68C` and `+0x690` as the game's value times x. A value that is not the
one we wrote is taken as the game's new one (its settings callback). Back to 1 (or the line
taken out) writes the game's value back. With x = 2 every LOD, proxy and grass boundary moves
twice as far out in both eyes. **It costs GPU time:** more detail is drawn far away. Never lower
the headset rate for it; if the frame rate drops, use a smaller x.

**The log.**
- At start: `sync stereo: B12-F: the occlusion's camera (+0x9E5ACC, +0x9E5C3E) and the camera's
  LOD scales (+0x808C90: ...) found and hooked ...`. The bytes are checked in the exe file
  (`CheckLod`); if they are not found, that is logged and both words do nothing.
- At each change: `sync stereo: B12-F words: lod_eye=left (...), lod_scale=2.00 (...)`.
- Every 10 s: `sync stereo: B12-F 10 s: lod_eye=left: occlusion tested with the left eye's
  camera: left L right R (P reading p), N pair renders without it, M renders not a pair's, O on
  another camera; lod_scale=2.00: +0x688 a -> b, +0x68C c -> d, +0x690 e -> f, W writes`.

`stereo_geometry_selftest` covers both words (off by default, any case, a comment after, clamps,
an odd value, no file). It checks the places on a made image (a jump elsewhere, another origin
word, another store and another constructor target are each refused) and on the pinned exe. It
checks the choice for each render (left and own, a stale camera, the other eye's camera, a
flipped parity, no pairs) and the scale's tracking of the game's value.

### Headset test (about 3 minutes, while walking)

Keep `native_stereo.txt` as it is now (with `eye_frustum=0`), and walk on open ground toward
rocks, trees, grass and houses 15-40 m away. Close one eye, then the other.
1. **Put `eye_frustum=1` back and add `lod_eye=left`**, then save (the file is read within half a
   second). Walk 30 s. Is the radius now the same in both eyes, with no flicker between the eyes
   at 15-30 m? Log: `B12-F 10 s:` left and right about equal to the pairs per 10 s, `without it`
   near 0.
2. **Take `lod_eye=left` out** (leave `eye_frustum=1`): does the per-eye difference come back?
   If it does, the occlusion was the cause.
3. **Add `lod_scale=2`**: does the boundary move out to about twice as far? Note the frame rate
   (`second render 10 s:` pairs/s); try `lod_scale=1.5` or `3`. Log: `+0x688 a -> 2a`.
4. If 1 did not help: the cause is a GPU pass [guess above]. Send the log; `eye_frustum=0` stays
   the safe setting.

## B13-radius. One occlusion verdict for both eyes (2026-12-14, `lod_eye=right`)

The owner, in the headset (2026-12-12 and 2026-12-13, with `eye_frustum=0`, `occlusion_own=1`,
`history_eyes=1`): "Native stereo still has glitches due to that radius": things at about
15-30 m render in, a boulder flickers in one eye, "a copy in the other eye", gone up close.
Branch `fix/ns-radius`. **Not tried in the headset** (built and self-tested only).

**What the log says (2026-12-13 16:29-16:54).** Pairs every tick in the open world (about 30
pairs/s, `0 not a pair's left eye`); `occlusion_own=1: reads made the eye's own N N N N, 0 left
as the game's`; `history_eyes=1` gives each eye's temporal update its own last camera. So since
B12-E each eye tests its own depth read-back with the camera that drew it: paired, but each eye
its own verdict.

**Why the radius differs between the eyes [static, the cause by our reading].** Every choice of
what is drawn is made from one place in both renders of a tick (B12-E, B12-F, re-read this pass
at the proxy walk `+0x785735..+0x785A65`): the range test is (box - camera `+0x8C0`) times the
camera's LOD scale `+0x688` (`+0x809FE0`) against the type's 19.84 b^2 (`+0x114BC0C`; b = 4..7 is
the 15-30 m ring), a second distance test against the type's b^4 (`+0x114BC14`), and the
fade stamp is the frame counter. All of these are the same in both eyes. The one per-eye input is the **CPU occlusion**
(`+0x785735`: `+0x9E5E50` then `+0xB02150`; an occluded set is skipped before its range test and
its stamp). It tests boxes against a low-resolution depth read-back. For small far boxes
(a boulder, a proxy set, the grass) sitting on the ground at 15-30 m, the ground is nearly level
with their bottoms in a few texels, so the verdict is marginal: two eyes testing two read-backs
(6.4 cm and one render apart) flip apart, and the object is drawn in one eye only. That looks
like a copy or a flicker in that eye at the boundary, and it is gone up close, where a box
covers many texels. `eye_frustum=1` made it worse (B12-F): the two read-backs were then two
off-axis images.

**Why `lod_eye=left` and `lod_eye=own` (B12-F) do not remove it.** `own` is the current
setting's pairing (two verdicts). `left` tests the left render with the left read-back of a tick
back, and the right render with this tick's left one: one render of motion apart, still two
verdicts.

**The fix: `lod_eye=right`** (also `lod_eye=same`; live; nothing changes without the line). In
both renders of a pair tick the occlusion takes **the last right render's** read-back and the
right camera that drew it. It is the one read-back both renders of a tick can read alike:
- In the left render it is the game's own read (index 1 - p), which this render does not write.
- In the right render the read is pinned to p (B12-B.5's four parity reads). The left render of
  the tick wrote the other index, and the right render writes this one only after its CPU cull
  has read it (all its reads are done by step 46, before its frame end submits).
- The camera: at `+0x9E5ACC` / `+0x9E5C3E` r12 points at a copy holding that right render's VP
  (`+0x430`) and origin (`+0x550`), as `lod_eye=` already does (B12-F).

Same depth, same camera, the same boxes from the same origin, so the same verdict, object for
object, in both eyes; with `eye_frustum=1` too (the camera is the one that drew the depth). The
drawing (VP, planes, projection) is not touched. Without pairs in the tick before, and in menus
and AER, everything is as before. `occlusion_off=1` still wins (no read-back at all). `lod_eye=`
decides before `occlusion_own=`, so `occlusion_own=1` can stay in the file.

**Cost and limits.** No extra GPU work. The read-back is one render older in the left eye than
the game's own (in the right eye the same as `own`): something that comes out from behind a
wall appears one render later, in both eyes together. [guess] The grass's and the proxies' GPU
tests bind the same read-back (`+0x9E5E50`'s object `+0xF0`); in the right render that texture
is the one the render writes later. This is the same as `occlusion_own=1` in the right render
today. If they ran after that write, the right eye's grass would differ a little (the log cannot
show it; the headset test can).

**The log.** At each change `sync stereo: B12-F words: lod_eye=right (both eyes' occlusion: one
depth and one camera (the last right eye's), one verdict), ...`. Every 10 s `sync stereo: B12-F
10 s: lod_eye=right: occlusion tested with the last right eye's camera: left L right R (P reading
p), N pair renders without it, M renders not a pair's, O on another camera; ...`. While walking
with pairs, L and R are about the pairs per 10 s, P about R, N and M near 0.

`stereo_geometry_selftest`: the word (`right`, `same`, any case, a comment after, off again,
nothing without the file) and the choice: both renders of a tick read the same read-back index
and the same camera, the left render without pairs as before, an old or a left camera not taken,
and the read follows the source's parity.

### Headset test (2 minutes, while walking)

`native_stereo.txt`: keep it as it is now (`on fallback`, `own_streams=1`, `own_light=1`,
`sky_query=1`, `eye_frustum=0`, `occlusion_own=1`, `present_key=frame`, `pace=pair`,
`fog_history=1`, `fog_rays=1`, `own_proxy=1`, `history_eyes=1`). Load a save outdoors with rocks,
trees, grass and houses 15-40 m away.
1. **Add the line `lod_eye=right`** and save (read within half a second). Walk toward the rocks
   for 30 s, then stand and turn the head slowly. Close one eye, then the other. Is the boulder
   or the "rendering in" at 15-30 m now the same in both eyes, with no copy and no flicker in one
   eye?
2. **Take the line out** (or `lod_eye=off`): does the one-eye flicker come back? If it does,
   this was the cause.
3. With `lod_eye=right` in, **change `eye_frustum=0` to `eye_frustum=1`**: is the radius still
   the same in both eyes (it should be now), and is the image a little sharper in the middle?
4. Look at grass 15-30 m away with one eye, then the other: if only the grass still differs
   between the eyes, that is the [guess] above; say so.

Send the log; the lines: `B12-F words`, `B12-F 10 s:` (left and right about equal to the pairs,
`reading p` about equal to right, `without it` and `not a pair's` near 0), `second render 10 s:`.
If 1 helped, `lod_eye=right` can become the default.

## B13-perf. The frame rate: where a pair's time goes (2026-12-14, `shadow_all=`, `perf_log=`)

The owner (2026-12-14): native stereo measured about 39 pairs/s at the headset's full size
(Window mode, `resolution.txt` `eye`) against about 55 at 1440p; "optimise it". The rule stands:
nothing lowers the headset's rate, no dynamic caps or backoffs, and nothing changes what an eye
sees without its own word. Code: `src/game/StereoPerf.h` (pure, `stereo_perf_selftest`),
`src/game/StereoPerfGame.cpp`, the call sites marked `B13` in `SyncStereoGame.cpp`, and a
present timer in `platform/Probe.cpp` (`SetPresentTimer`; null unless native stereo is `on`
with its calls found). **Not tried in the headset.**

### What the logs already say (the owner's runs, 2026-12-12/13, RX 9070 XT, 72 Hz)

From `sync stereo: second render 10 s:` (the second render's time is its calls on the game's
thread; a pair is the whole tick, since each tick is one pair):

| Eye size (`resolution.txt`) | Pixels an eye | Pairs/s | A pair | Second render | First half (simulation + left eye) |
|---|---|---|---|---|---|
| 2560x1440 (the game's own) | 3.7 M | 50-60 | 17-20 ms | 8-9 ms | 9-11 ms |
| 2688x2880 (`eye 100`) | 7.7 M | 38.6-39.0, steady for minutes | 25.8 ms | 12.9-13.2 ms | 12.8 ms |
| 2960x3168 (`eye 110`) | 9.4 M | 25-36 (as the scene changed) | 28-40 ms | 13-20 ms | 14-20 ms |
| 3496x3744 (`eye 130`) | 13.1 M | 15-29 | 34-65 ms | 17-21 ms | about the same |

- **The two renders cost the same**, and a render grows with its pixels: a line through the
  first two rows gives about **3.5-4 ms a render that does not depend on the size, plus about
  1.2 ms a million pixels** [estimate: two sizes, one scene each]. At 2688x2880 that is about
  4 + 9.3 ms an eye: roughly 70% of a pair is each eye's own pixels.
- **Not the waits we added**: `jobs waited for` is 0.00 ms in every line, `gpu_wait=0` (no
  fence wait), `skin_wait=0`, no skipped second renders; the cap's `waited=0.00 ms` (the pairs
  are below the headset's rate, so `pace=pair` never sleeps). The steadiness at 100% (38.8 to
  0.3 over minutes) looks like the GPU holding the pace [our reading, not measured until now].
- **Where the game's thread blocks is not in the tick's own calls** [static, our disassembly of
  v1053.9.1110.1020]: following the direct calls of frame begin (`+0x577A80`), frame end
  (`+0x577980`) and the render half, the only waits are an input poll with a zero timeout
  (`+0x419FB0` under `+0x4F8130`) and what reads as the CRT's static-init guard (`+0xD1A940`); so a GPU wait,
  if there is one, is behind a virtual call (the device or the driver) or a spin. The B13 line
  below times each call to find it.
- **The shared (eye-independent) part is small and known in one place**: the sun's four
  cascades and frame view's three other shadow views are fitted once for both eyes already
  (`cascades=left`, B10: `0 with a fit that differed` in nearly every 10 s line) but drawn twice;
  the particles' step is already run once a pair (`particles=0`, B5). Everything else in the
  render half reads the eye's camera (culling, the occlusion, LOD, fog rays, the per-pixel
  passes) and must run per eye.

So at the headset's size the big lever is fewer pixels per eye (the FSR per eye of
`fix/ns-fsr`), not sharing; sharing can take the shadow passes off the right eye. **90 Hz needs
11.1 ms a pair**: by the estimate above, 2 x 4 ms of the fixed part leaves 3.1 ms for both eyes'
pixels, about 1.3 M pixels an eye. It is out of reach at 2688x2880 by sharing alone; it needs the
upscaler and a smaller fixed part (which the new line measures).

### Budget (estimated, 2688x2880, one pair)

| Part | Now | With `shadow_maps=left` | With `shadow_all=1` | How sure |
|---|---|---|---|---|
| Left eye's pixels | ~9.3 ms | same | same | estimate (two sizes) |
| Right eye's pixels | ~9.3 ms | same | same | estimate |
| Left render, size-independent (CPU half, shadows, compute) | ~3.5-4 ms | same | same | estimate |
| Right render, size-independent | ~3.5-4 ms | -0.7 to -1.5 ms | -1 to -2 ms | guess (shadow passes' share not measured) |
| A pair | 25.8 ms (38.8/s) | ~24.3-25.1 (40-41/s) | ~23.8-24.8 (40-42/s) | |
| At 1440p | 17-18 ms (55-58/s) | ~16-17 (59-62/s) | ~15.5-17 (59-64/s) | |

The guesses become numbers with the headset test below: `B13 10 s:` gives the right image's GPU
time and the second render's calls before and after each word.

### What is new

**The 10 s line (always while `on` runs; `perf_log=0` leaves it out).** Two lines after
`second render 10 s:`:

```
sync stereo: B13 10 s: N ticks with a second render: a pair every P ms (worst W) = R pairs/s;
  the game's thread: first half (simulation + left eye) F ms, second render S ms (its calls C,
  our own work around them O, the checks before K, the hook before H); its steps (ms a render):
  <the six slowest calls by name and their average>
sync stereo: B13 10 s: M presents (X in the second render, G on the game's thread): the mod's
  present work A ms, Present itself B ms (worst B2); the GPU behind at Q% of them (done L ms
  after the present on average, worst L2): while behind, the GPU took GL ms a left image (n) and
  GR ms a right image (m), so the GPU alone allows Z pairs/s; held back by <the GPU | the game's
  thread | both by turns>
```

- Each of the second render's calls is timed (two clock reads a call, about 60 calls). The
  slowest six show where its time goes: a call that waits for the GPU (frame begin's device
  frame, frame end's submit, the jobs' wait, step 46) shows its wait there; a CPU-heavy one
  (frame view, the renderables, the view constants) its work.
- **The GPU, without a GPU profiler**: just after each real Present returns, the presenting
  thread signals a fence of ours on the game's present queue (`probe::PresentQueue()`) and a
  thread of ours notes when the GPU passes it. A present whose fence passes more than 1 ms after
  the signal found the GPU still drawing (`behind`); between two such presents the GPU never ran
  dry, so the time between them is the GPU's time for that image (left or right, by whether the
  present came inside the second render). Behind at 80% or more of presents: the GPU holds the
  pairs back; at 20% or less: the game's thread does.
- `Present itself` is the swapchain's Present call; a long one means DXGI held the thread for a
  free buffer (a GPU-bound sign). `the mod's present work` is our own (the capture copy, the
  cap's wait, the head tracking's per-image work), paid twice a pair.
- If presents are not on the game's thread (`G` 0), the left/right split is not reliable (the
  total and the verdict are).

**`shadow_all=1` (live, off by default):** frame view's four shadow views (the sun's
`+0x33B2E80` and `+0x33C8370`, `+0x33B2C50`, `+0x33C8580`, SyncStereo.h `kShadowViews`) are
left off the second render's list of views to draw, at the same place as B10's
`shadow_maps=left` (`+0x5A07D0`): the right eye samples the maps the left eye drew a moment
before. Only while `cascades=left` (the default) holds and the left render's fit of this tick
was taken, that is while both eyes have one fit, so the maps are the ones the right eye would
draw; otherwise they are drawn again (counted). Includes the sun's (as `shadow_maps=left`).
**Not verified**: that the three other views draw into textures of their own that nothing
redraws between the eyes (the sun's are two fixed textures, B10; the others were not followed),
and that the right eye's lighting finds their matrices without their draw. If a shadow is
missing, wrong or flickers in the right eye only, take the word out (live).

**Log:** at start `sync stereo: B13 (frame rate): ... timed`, at the first present `B13: a fence
on the game's present queue times the GPU`, at each change `sync stereo: B13 words: shadow_all=N
(...), perf_log=N`; the cascades part of `second render 10 s:` ends with `shadow_all=N: K kept
by it, D drawn again all the same (no one fit in that tick)`.

`stereo_perf_selftest`: the words (defaults, case, comments, the last line wins, unknown values),
shadow_all's rule (one fit, no left fit, cascades=each, another view), the steps' clock and its
top list (ties by order), the tick window, the GPU window (GPU-bound with each eye's time,
CPU-bound, both, too few presents, a window across the clear) and the pairs the GPU allows.

### Headset test (2 minutes)

`native_stereo.txt` as it is now (`on`, the B12 words), plus nothing. Start from the launcher at
the size you play (`resolution.txt` `eye 100` is the reference), load a save outdoors in the sun
near trees, stand still and look at the same view the whole time (the numbers compare only in
one scene). Edit the file while playing (read within half a second); 30 s each step:

1. **As it is.** Nothing to do: the log takes `B13 10 s:` (where the time goes, GPU or CPU).
2. **Add `shadow_maps=left`.** Close one eye, then the other: the same leaf shadows in both
   eyes, none missing in the right eye?
3. **Add `shadow_all=1`.** The same check, and look at Jin's own shadow and a shadow indoors or
   under a roof if one is near: anything missing, wrong or flickering in the right eye only?
4. **Take both out** for the last 20 s (the A/B's other half).

Send `tsushimavr.log`. The lines: `sync stereo: B13 10 s:` (two a window: the pairs/s, the
slowest calls, the GPU's left and right times, held back by), `second render 10 s:` (`shadow_all=`
counts, `sun maps left (N cascades not drawn again)`), `B13 words`, and any `FAULTED` or
`NATIVE STEREO FAILED`. A step whose shadows look right and whose `GPU took ... a right image`
drops becomes a default of `on` (it keeps its word); one that breaks a shadow stays off.

## B13. What the two renders still share: an audit (2026-12-14, `noise_hold=`)

Beta week, wave 1, item 4 ("other per-eye glitches: leaf-shadow flicker, particles, anything
else still shared"). Branch `fix/ns-artifacts`. The LOD and occlusion radius is `fix/ns-radius`'s
and is not in here. Code: `src/game/StereoArtifacts.h` (the places and pure helpers, tested by
`stereo_artifacts_selftest`), `src/game/StereoArtifactsGame.cpp` (the hooks); `SyncStereoGame.cpp`
has only call sites marked `B13`. One new word, **off by default**, read with the file (twice a
second, live). Without `native_stereo.txt` `on` at start nothing here is hooked. **Not tried in
the headset.**

**The evidence before this pass (the log of 2026-12-13 16:29-16:54, `on` with the shipped
words).** Every 10 s line says `sun cascades left: 319 second renders compared, 0 with a fit that
differed from the left eye's (0 of 2552 cascades, worst 0)` and `sun maps each`. So the right
eye's cascade fit is bit for bit the left eye's (B10's `cascades=left` never had to put one
back), and **`shadow_maps=left` has never been tried in the headset**: no log has `sun maps
left`. The right render still draws every sun map again, into the textures the left eye's
lighting sampled a moment before.

### The audit

Each thing the game keeps from one frame to the next, what writes it, how often under native
stereo, and whether the eyes share it. "Per render" means it runs again in the second render.

| State | Written by | Under native stereo | The eyes | Status |
|---|---|---|---|---|
| Frame counter `+0x1A06750` | the tick's start | per tick | one value | fine: every stamp and `counter & 1` agrees in both renders |
| Parity words `+0x149F3F0` +8, +0xC | frame end | flip per render | left p, right 1 - p | fine for double buffers; ping-pong histories below |
| Clock dt's `+0x149EDF0` | Clock_Update (simulation) | per tick | frozen in the second | done (B5) |
| History stamps (fog, shadow frame, screen effect, AA) | each pass | per render | rewound for the right | done (B5) |
| Shadow frame (the player's box, eased) | frame view, step 36 | per render | the left eye's | done, `shadow_frame=left` (default, B9) |
| Sun cascade fits | frame view `+0x5A06A0` | per render | **measured equal** (0 of 2552) | `cascades=left` (default, B10) |
| Sun shadow maps `+0x33B32E8`, `+0x33B3910` | the cascades' draws | **drawn again by the right render** | one pair of textures | `shadow_maps=left` built (B10), **never tried**: test first |
| Frame noise frac((n % 233) x 0.618) | `+0x638820`, inline at `+0x6501BF` and `+0x63CB8B` | per tick | one value, new every pair | **new: `noise_hold=`** (below) |
| AA instance streams | the AA object | per render | own with `own_streams=1` | on (B12-A) |
| Shadow/light buffers `+0x33C8010` | upload `+0x643E80` | per render | own with `own_light=1` | on (B12-A) |
| Proxy upload buffers | `+0x34B78D0` | per render | own with `own_proxy=1` | on (B12-D) |
| TAA `+0x19320`, `+0x640`; screen effect `+0x19948`, `+0x19F70` | AA resolve, screen effect | per render | own with `history_eyes=1` | on (B12-C) |
| Fog ShadowAccum/LocalAccum | fog pass `+0x63C230` | per render, ping-pong on +0xC | own with `fog_history=1` | on (B12-D) |
| Fog rays and origin | fog pass | per render | the right eye's with `fog_rays=1` | on (B12-D) |
| The camera's previous frame `+0x380`.. | store previous, temporal update | per tick / per render | each eye's bank with `history_eyes=1` | on (B12-C) |
| Sky's sun and moon query | `+0x796FA0` | per render | fixed with `sky_query=1` | on (B12-B) |
| Object fade stamps | proxy walk `+0x785320` | the counter: per tick | one | fine; `fade_keep=1` only with `history_cut=` (B12-B) |
| CPU occlusion, LOD radius | `+0x9E5840` | per render | the other eye's depth | `fix/ns-radius` (B12-E, B12-F) |
| Exposure: luminance set AA `+0x11618`[p], values AA `+0x115F4`[p] | `+0x63B580`, `+0x6190E0` | per render, ping-pong | each eye reads the other's last | **not fixed**: the same scene 6 cm apart, and the right render's adaptation runs with the frozen dt; no visible difference expected [static, not measured] |
| Particles: the step `+0x74E5F0` and their camera `[obj+0x498]` | the left render only | per tick | the left eye's camera | `particles=1` + `particle_eye=1` built (B12-D), **never tried** |
| Particles' shadow records (shadow manager +0x14EF8[p]) | baked into the particles' constants by the left render (`+0x74FB0D`) | per tick | the left render's parity | fine: the right render writes the other parity, so the left's stay valid |
| Wind and the grass's time (step 41 `+0x665F90`: +0x190 += game dt) | per render | game dt 0 in the second | one value | fine |
| Per-call counters: step 41's +0x198, step 29's round robin +0x480 (`% +0xF8`, `+0x631C75`) | per render | advance twice a tick | one shared result | harmless by our reading (a GPU marker's version; a time-sliced refresh that runs twice as often) [not verified] |
| Shadow filter `+0x643350` (the shadow manager's screen pass, called at `+0x609B0A`) | per render | reads the sun's mask `[+0x338AEF0]`+0x48, +0x50 and pool sets 9, 0x1E; writes pool 0x1B for the lighting `+0x663CDF` | a history in it **not confirmed** (its cut path zeroes its distance fade +0x220/+0x224 and, with a debug byte `+0x1CD5D1D`, clears +0x50 and 0x1E to white) | open |
| Other passes that test the camera's cut (so may keep a history): `+0x609CF0`, `+0x60C950`, `+0x610E20`, `+0x621360`, `+0x673020`, `+0x673710`, `+0x678154`, `+0x74A548`, `+0x9BBA8F`, `+0xA465F0`, `+0xA58269` | per render | not identified | `history_cut=right` (B11) is their stopgap | open |

**The frame noise [static].** The game makes one noise value per frame, x = frac((counter % 233)
x 0.618034), the golden ratio's R1 sequence (`imul 0x8CA29C05; sar 7` is the division by 233; the
float at `+0x113CDD0`). Three places make it: the function `+0x638820` (called by the shadow filter
`+0x643350` into its constants +0x198, the lighting `+0x663CDF`, `+0x666BD0` and the screen effect
`+0xAF7170`); inline at `+0x6501BF` in the sun's shadow mask `+0x64FB70` (the pass that reads the
depth and the sun's maps and writes the mask; x goes to its constants +0x220, the rotation of the
soft shadows' samples); and inline at `+0x63CB8B` in the fog pass. The game counts on its temporal
AA to average the turning pattern: in AER (the game's TAA or FSR) the soft edges look smooth. Under
native stereo the picture is SMAA (no history), and the counter moves once a pair, so every pair
both eyes get a new pattern: the edges of every soft shadow, the dappled leaf shadows most, crawl
at the pair rate. Both eyes get the same pattern, so the crawl sits on the screen, not in the
world. **This is a shimmer that native stereo with SMAA shows, not a difference between the eyes.**

**`noise_hold=shadows`** (or `1`; `all` adds the fog's; `0` the game's): a mid hook right after
each of the three counter loads (`+0x638826`, `+0x6501C5`, `+0x63CB91`) gives the noise the
counter 77 (x = 0.589) instead, while pairs run (a second render this tick or the one before; the
left render of a pair tick too, so both eyes match). Menus, a pause and AER get the game's sequence
back within two ticks. The dither then stands still. With a temporal AA per eye (the game's TAA or
SMAA T2x with `history_eyes=1`) the game's own turning pattern averages out better: leave the word
out then. Each site is checked in the exe at start (`CheckNoise`: the bytes, the counter's rel32,
the golden ratio's rel32); not found: logged, the word does nothing.

**The log:** at start `sync stereo: B13 places: the frame noise (+0x638820, the sun's shadow mask
+0x6501BF, the fog +0x63CB8B; frac((counter % 233) x 0.618)) found and hooked ...`; at each change
`sync stereo: B13 words: noise_hold=shadows (...)`; every 10 s, while the word is on, `sync stereo:
B13 10 s: noise_hold=shadows: held reads A shared, B sun's shadow mask, C fog; as the game's (no
pairs) D, E, F`. While pairs run, A and B are a few per pair and D, E near 0.

`stereo_artifacts_selftest`: the word (off by default, any case, a comment, the last value, a bad
value, ParseSwitch unchanged), the model of the sequence (range, period 233, a new value every
counter, the held value), which sites each value holds, the "pairs run" rule (a skipped tick, three
without, the counter's wrap), the three sites on a made image and on the pinned exe (another
global, another divisor, another constant refused at each site).

**What decides the next step.** If one eye flickers and the other does not, it is a per-eye
difference: `shadow_maps=left` is the first suspect (a redraw that overlaps the left eye's reads),
then the shadow filter's inputs above. If both eyes crawl the same, it is the noise: `noise_hold`.

### The fog cards and the particle freeze (2026-12-15, `fog_still=`, `particle_camera=`)

**The owner, in the headset:** "when I move my head up and down, there's certain effects that
rotate and warp. Like the volumetric fog card." And with `particles=1` and `particle_eye=1` added,
the game froze at 09:25:51.860: the mod made a smoke bomb at the onryō's feet (`smoke at a point:
ammo 19 MADE ... its smoke prefab (+0x6C0) EMPTY`), then from frame 21478 on `B12-C HANG: the second
render has run 3000 ms without finishing (803 second renders so far)`, never ending.

**The freeze [log; static].** `particles=1` runs the whole particle step `+0x74E5F0` (step 38) a
second time in the tick: it waits on the particle system's own job handle (`+0x577510` on
`+0x349C0D0`+0x2C0), hands out the simulation's jobs (`+0x59F7A0`) and walks the systems' spawn
lists (`+0x749E70`), all meant to run once a tick after the simulation half. It ran 803 times
without trouble, and stopped at the first tick that made a new system (the smoke bomb's, its
prefab not resolved yet). Which wait never ended is not known [guess: a job or a load that the
simulation half finishes]. The HANG line now names the call it is stuck in (`in its call 38
particles`). **Do not use `particles=1`.** What the right eye needs from the step is only its
camera: `+0x74F2F0(system)` writes the camera's matrix, planes, origin, FOV and cut into the
system's constants `[system+0x498]`, which are CPU memory (`+0x9A1F80` -> `+0x4BE830`), read when
the draws are recorded, so writing them in the second render does not touch what the left eye's
command lists already took. **`particle_camera=1`** runs only that function, where step 38 would
run, in the second render (it wins over `particles=1`); with `particle_eye=1` (B12-D) it is the
right eye's position. Nothing is simulated, spawned or waited for twice. [guess] The system's
previous matrix (+0x4D0) is then the left eye's for the right eye's particles: their motion
vectors are 6 cm off (nothing reads them under SMAA). Checked at start (`CheckParticleCamera`: its
prologue, the step's call of it with the system in rdi, the tick's step 38).

**The fog cards [static; the cause a guess until the headset].** Without `particles=1` the right
eye's particles keep the left eye's camera, which has the same orientation as the right eye (the
fold is a translation), so a camera-facing card cannot turn differently in one eye. The one
effect here that blends a history of itself through the camera's clip-to-previous-clip matrix
(+0x2C0) is the volumetric fog: under native stereo its history is each eye's own
(`fog_history=1`), its rays unfolded (`fog_rays=1`) and its previous camera each eye's bank
(`history_eyes=1`). If any of the three disagrees while the head pitches, the history slides
against the new image and the fog's slices show as tilted sheets that swim with the head.
**`fog_still=1`**: while pairs run, the fog's history stamp `+0x14AD820` is set to a value its test
(`+0x63D336`: stamp == counter - 1) never passes, before the right render (after B5's rewind) and
after it (for the next left render): both eyes' fog is drawn from this tick alone, grainier but
unable to swim. Checked at start (`CheckFogStamp`: the test's bytes and both rel32s, the pass's
own write `+0x63D377`). If it ends the cards, the next step is which of the three words is wrong
(the test below says).

**The log:** `sync stereo: B13 places: the particles' camera (+0x74F2F0, called by the particle
step +0x74E5F0) found ...`, `B13 places: the fog's history stamp (+0x14AD820, its test +0x63D336)
found ...`; at each change `B13 words: particle_camera=N (...)`, `B13 words: fog_still=N (...)`;
every 10 s `B13 10 s: particle_camera=1: N second renders ran only the particles' camera` and
`B13 10 s: fog_still=1: the fog without history in R right and L left renders, 0 writes FAILED`.

### Headset test (about 4 minutes)

Keep `native_stereo.txt` as it is now (without `particles=1`). Edit it while playing (read within
half a second), about 30 s a step. Close each eye in turn at every step.

**A. The fog cards first.** Stand where the fog card was seen (fog or haze, morning or evening, a
forest or a valley). Nod the head slowly up and down, then tilt it.
1. **As it is:** the cards rotate and warp? In one eye or both?
2. **Add `fog_still=1`.** Do the cards stop swimming (the fog may look a little grainier)? Log:
   `B13 10 s: fog_still=1: ... R right and L left` both about the pairs per 10 s.
3. If 2 helped: take `fog_still=1` out again, and instead change **`fog_rays=1` to `fog_rays=0`**:
   gone? Back to 1, then **`fog_history=1` to `fog_history=0`**: gone? Back to 1, then
   **`history_eyes=1` to `history_eyes=0`**: gone? The one that ends it is the culprit; say which.
4. If 2 did not help: the cards are particles. Go to B, then nod again.

**B. The particles (no freeze).** Near a fire, smoke, falling leaves or dust:
5. **Add `particle_camera=1` and `particle_eye=1`** (never `particles=1`). Nod and turn: the cards
   and sprites the same in both eyes, not rotating? Throw a smoke bomb and use the spirit start
   if it is at hand: no freeze. Log: `B13 10 s: particle_camera=1: N` about the pairs per 10 s,
   `B12-D 10 s: particle_eye=1: P positions` above 0. A freeze: send the log (the HANG line now
   says which call).

**C. Leaf shadows** (outdoors in sun, under trees, dappled shadows 2-5 m away, head still, then a
slow turn):
6. **Add `shadow_maps=left`.** Flicker in one eye gone? Log at the change `sun shadow maps: the
   right eye samples the left eye's, not drawn again (shadow_maps=left)`, every 10 s `sun maps
   left (N cascades not drawn again)` with N above 0.
7. **Add `noise_hold=1`.** Do the soft edges stand still (a fixed fine grain instead of
   crawling)? Log `B13 words: noise_hold=shadows`, then `B13 10 s: ... held reads` above 0. Then
   `noise_hold=all`: the fog's grain still too, and no worse?

Send the log; the lines: `B13 places`, `B13 words`, `B13 10 s:`, `sun cascades left: ... sun
maps`, `B12-D 10 s: particle_eye`, any `B12-C HANG` (with its call), `FAULTED`, `health:` or
`NATIVE STEREO FAILED`. A line that helped becomes a default of `on` later (each keeps its word).
## B13-profile. Native stereo's own profile: distance over fidelity (2026-12-14, `stereo_profile.txt`)

The owner, in the headset with native stereo on: "I'm noticing shadows only get drawn about 3
meters in front of me ... We need it 10 times that. So let's see if we can increase performance
in a way that we can reduce fidelity, but increase draw distance and shadow draw distance." And
(10:00): "Grass shadows are definitely cut completely. I see what it looks like in settings, then
when I get in game it disappears." Code: `src/game/StereoProfile.h` (pure,
`stereo_profile_selftest`), `src/game/StereoProfileGame.cpp` (the hook), the reads in
`CameraProbe.cpp` and `lod_scale=`'s default in `StereoGeometry*` (marked `B13-profile`).
**Not tried in the headset.**

### The 3 m: the sun's near cascades shrink with the headset's view [static]

The cascade fit (`+0x653E50`) takes the sun view's split distances (`[view+0xF4]`, count at
`+0x100`; the sun's view `+0x33B2E80` is made by `+0x63EC60` with **910 and 3000 cm**) and at
`+0x6541CD` multiplies each by `0.9 / fov`, `fov` being the camera's `+0x678` rounded up to the
next of 0.35, 0.9, 1.1, 1.5 (`+0x113CF58`), or itself above 1.5. The flat game's view is 0.9 rad:
factor 1, the sharp cascade to 9.1 m and the next to 30 m. The headset's is **1.92 rad** (the
foliage probe's `view fov 1.920`): factor **0.469**, so the sharp cascade ends at **4.3 m** and
the next at 14 m. The same factor is the view's second LOD scale (`LOD scales 1.055 0.469`). Small
casters (grass blades, leaves) show only in the near cascades, so in the headset their shadows end
a few metres out, and the game's settings preview (the flat view) shows them further: the
owner's two reports. It is the same under alternate eyes (the view is as wide); there it is left
as it is. Not the screen-space shadows (the owner turned them off at 10:12: no change), and not
foliage.txt (its draw hook leaves a view without a perspective tanV alone, `AlignFactor`).

The shadow distance (`shadow_distance.txt`, CSM2 `+0x14AD844`) is only the last cascade's end;
it never moved the near ones.

**The fix (`near`):** a mid hook at the first store after the multiply (`+0x6541E2`; the 36
bytes from `+0x6541CD` checked at start) takes the `0.9 / fov` back out of the sun view's (kind 0,
`[view+0x1C0]`) splits and multiplies them by `near`: `near 1` is the flat game's (9.1 m, 30 m),
`near 3` (the profile's default) 27 m and 90 m, the owner's 10x. A split stays under 60% of the
last cascade's end and in order. The map's size is unchanged, so near shadows get softer in step
(3x the flat game's texel at `near 3`); `near 2` or `1.5` are the sharper steps. The other three
shadow views are left alone. Both eyes fit from the same splits, so `cascades=left` keeps working.

### The profile

While native stereo's pairs run (`PairsPerTick`), `stereo_profile.txt`'s values replace the
alternate-eye files'; alternate eyes keep foliage.txt and shadow_distance.txt as they are. No file:
the defaults below (shipped written out). Live (read with foliage.txt, about twice a second); the
layers ramp at the view's pace as foliage.txt's do.

| Word | Default | Alternate eyes today | What |
|---|---|---|---|
| `grass <1..4>` | 2 | 4 | the detailed blades' ring |
| `flowers <1..8>` | 2 | 6 | the shader's second range (flower heads suspected) |
| `far <0.5..3>` | 1.5 | 1.5 | the grass's far end |
| `bushes <0.5..3>` | 1.5 | 1.5 | every mesh's LOD (LOD_ADJUST) |
| `shadows <0.5..4>` | 1 | 2 | the sun's shadow distance (250 m; the last cascade) |
| `near <0.25..6>` / `near game` | 3 | game (4.3 m) | the sun's near cascades, times the flat game's |
| `lod <0.5..4>` | 3 | - | `lod_scale=` when native_stereo.txt has none (that file's wins) |
| `off` | | | native stereo uses the alternate-eye files |

`lod 3`: the owner's 09:57 "increase it up another notch" (`lod_scale=3` live). Its cost could not
be told from the log: around the change (09:56 at 2, 10:01-10:02 at 3) the pairs ran 29.5-31 and
29.6-33.3 a second and the GPU took 15.5-17.3 ms an image in both, in different views.

### What it should cost (estimates)

The 10 s lines at 2960x3168 an eye (10:01-10:02, standing): 30-33 pairs/s, **held back by the GPU**
(behind at 80-100% of presents), the GPU 15-16 ms a left image and 16-17 ms a right one; the
game's thread 15-17 ms a second render, of it the renderables 10-11 ms. So both the GPU and the
game's thread are near 31/s, and only a cut on both raises it. [guesses, not measured]:

- grass 4 -> 2 and flowers 6 -> 2: the detailed ring's area a quarter, the second range's a ninth.
  Grass is the biggest piece of the GPU's frame in open fields: about 1.5-3 ms an image, and some
  of the renderables' 10 ms.
- shadows 2 -> 1: the last cascade covers a quarter of the area: about 0.5-1 ms an image (the
  right eye draws the maps again, `shadow_maps=each`), and fewer casters on the game's thread.
- near 3: the first two cascades cover 6.4x the headset's area today, with more casters each:
  about +0.3-1 ms an image.
- Net about -2 to -3 ms an image: from 31 to about **35-38 pairs/s** in the same field. The
  headset's rate is untouched (no caps, no backoffs).

### The shadow pop with `history_cut=right`: the shadow filter's distance fade (`fade_keep=1`)

The owner (10:34-10:38): `history_cut=right` with `fade_keep=1` ends the side-to-side warp of
shadows at 10-15 m, "but now we have a small pop-in for shadows when I move my head left and
right". [static] The shadow filter `+0x643350` writes the sun shadows' distance fade into its
constants (`+0x220` a scale, `+0x224` an offset, from the last cascade's range at
`[+0x33B2E98] + (quality - 1) * 0x100 + 0x70`), then, when the main camera's cut byte `+0x7DC` is
set (`+0x6439B1`), zeroes both (`+0x6439C9`). It keeps no history of its own there: a cut just
takes the fade away for that render. With `history_cut=right` that is every right render, so the
right eye's far shadows lost their fade: the pop. **`fade_keep=1` now also covers it**: a mid hook
at `+0x6439B1` skips the zeroing (to `+0x6439BA`) when the cut is ours (`history_cut=`, the same
rule as the object fades), the game's own cuts left. Not a word of its own: the owner has
`fade_keep=1` on with `history_cut=right` already. Log: at start `sync stereo: B13: the shadow
filter's distance fade on a cut (+0x6439B1) found and hooked ...`; the `B12-B 10 s:` line ends
`the shadows' distance fade: N of our cuts kept from zeroing it, M game cuts left`. So the filter
is not the shared history behind the warp; which of the other passes that test the cut is
(`+0x609CF0` ... `+0xA58269`, the B13 table) is still open, and `history_cut=right` stays its
stopgap.

### The forearm's dark grass

The owner's 10:10 "grass shadows on my forearm" was the game's ambient occlusion (the owner found
it at 10:14 with AmbientOcclusionQuality on; the baseline has it at 0). Screen-space AO darkens a
very near surface from the depth behind it; whether the right render's AO reads its own depth and
camera was not followed here (not in the volumes' 353 values: no AO entry there to clamp). Followed
in B13-cut (`ao_fresh=`).

### Log

At start `stereo profile: the sun cascades' splits (+0x6541E2, times 0.9 / fov) hooked (`near`)`
(or NOT as known). At each change `stereo profile: IN FORCE (native stereo's pairs run); grass
2.00, flowers 2.00, far 1.50, bushes 1.50, sun shadows x1.00, near cascades x3.00 (sharp to 27.3
m, next to 90 m), lod 3.00 ...` (or `waiting` / `off`), and foliage.txt's own `foliage: layer
grass scale 4.00 -> 2.00 ...`, `shadows: scale=1.00, game 25000 cm ...`. Every 10 s while the
fit runs: `stereo profile: 10 s: near x3.00: N sun fits, N changed (fov 1.920 rad, the game's
factor 0.469: the game's splits 4.3, 14.1, 0.0 m -> 27.3, 90.0, 0.0 m) ...`; with `near game` the
same line gives the game's own splits (the measurement of the 3 m). `B12-F words: ... lod_scale=3.00
(not in the file: stereo_profile.txt's lod (B13-profile))`.

### Headset test (5 minutes, native stereo on, outdoors in the sun on grass)

Edit `stereo_profile.txt` in the game folder while playing (read within half a second); the
layers ramp in at the view's pace, so turn the head after each change.

1. **As shipped** (`grass 2`, `flowers 2`, `shadows 1`, `near 3`, `lod 3`; or no file). Grass
   blade shadows on the ground: how far out now (about 27 m)? Pairs/s in `B13 10 s:`.
2. **`near game`**: the shadows should end a few metres out again (the A/B: this is the 3 m).
3. **`near 2`**, then **`near 1.5`**: sharper near shadows, shorter (18 m, 14 m). Pick one.
   The owner's 10:25 "distant things 20-30 m+ cause issues": watch where that band is at each
   `near`. If it moves with it (the cascades end at 4.3 and 14 m at `near game`, 18 and 60 m at
   2, 27 and 90 m at 3), it is a cascade's end, and the value that puts it where it shows least
   is the pick.
4. **`grass 4` and `flowers 6`** (today's): the GPU's `a left image` ms and pairs/s against step 1.
5. **`off`**: everything as alternate eyes have it, for the last 30 s.

Send `tsushimavr.log`: `stereo profile:` lines, `B13 10 s:` (pairs/s, the GPU's ms an image,
held back by), `foliage: probe:` (the ring and ranges), `shadows: scale=`.

## The hang of 2026-12-14 10:17 and the hang guard (fix/ns-hang-jobs)

**What happened.** `shadow_maps=left` was added live during the pause menu (10:16:35). The first
pair after the menu closed (10:17:16) never finished: `B12-C HANG ... in its call 46 jobs`, then
the game crashed at 10:18:40. It was the first time `shadow_maps=left` ran a pair.

**The evidence (both minidumps, read from copies).** Two JobWorker threads faulted at the same
place, `+0x9B60DA` (`mov rcx, [r8 + rcx + 8]` with `rcx = 0`; reads of 0x75C88 and 0x56688). The
stack of the first: `+0x9B6030` called from `+0x647A63` (in `+0x647950`), run by the job runner
`+0x4DAC02` / `+0x57712A` / `+0x577303`. The objects being drawn were the sun view's cascades 2
and 1 (their draw objects `[cascade+0xE8]`). The game's thread waited in step 46 (`+0x4DBB09`,
the scheduler's condition variable): jobs made 35, jobs done 7. The faulting threads sat in the
unhandled-exception path (the mod's dump, then Windows' dump), so their contexts never closed.

**The root cause.** `shadow_maps=left` left the sun's cascades off frame view's list
(`+0x5A07D0`), so their draw objects were not prepared in the second render (the per-draw
table at `+0x13B0` stays null). But the cascades are drawn by another path, which tests only the
draw object's byte `+0x18`, still set by the left render: `+0x644EF8` / `+0x6452D5` ->
`+0x641210(cascade)` opens a context with the callback `+0x652A00`, whose jobs
(`+0x647B70` -> `+0x647950` -> `+0x9B6030`) read the null table. Not FSR per eye, not the load.

**The fix.** A cascade left off the list in the second render is not drawn either: a hook at
`+0x641210`'s entry returns at once (its own `ret`, `+0x6413A0`) for the cascades that render
kept, as the game's callers do for a cascade with no draw object. The three hooks (fits, list,
draw) are made all or none. The 10 s line says `sun maps left (N cascades not drawn again, N of
their draws skipped, ...)`.

**The hang guard, the whole run.** A second render still running at 10 s: `HANG GUARD: ...
FALLING BACK to alternating eyes (AER) for the rest of this run`, and the debug panel shows
`NATIVE STEREO HUNG`; if it returns, `HANG GUARD: the hung second render returned ...`. Still
running at 60 s: it cannot return (the game's thread is inside the game's own wait), so
`native_stereo_failed.txt` is written for the next start and the game is closed with the player
told (`NATIVE STEREO FAILED`), as `Fail` does.

## The crash of 2026-12-14 11:38: `shadow_maps=left` refused (fix/ns-shadowmaps-2)

**What happened.** As at 10:17: `shadow_maps=left` added live in the pause menu (11:37:15), the
menu closed (11:37:59), the first pair crashed (11:38:00). This time the cascade draws were
skipped (fix/ns-hang-jobs), step 46 passed, and the second render's **frame end (call 55)
faulted** (caught by `RunCalls`, which did not keep the address then). 2 ms later a JobWorker
crashed at `+0x504B90`.

**The worker crash is the frame end's echo [minidump + static].** `+0x5048E0` (run as the job
`+0x504F60`) is the resource cache's sweep (the cache at `+0x1CF4E20`, its lock `+0x1CF4F60`,
items unused for 1000 frames freed). It faulted at `mov r14, [rbx]` with `rbx = [cache+8] = 0`
while that list's count was 35 (`rdi = 0x118 = 35 * 8`), holding the lock (its owner 0x96C0 =
the faulting thread); a second sweep (thread 37028) and the game's thread (in frame begin,
`+0x4F5150`) waited on it. Why a null list with a count: the render frame's job batch at
`+0x1CF4DD8` has one entry's room (its entries at `+0x1CF4E00`, the cache right after). Frame
begin (`+0x577A80` -> `+0x4F8130`) appends the sweep to it; the flip (frame end, `+0x4D9A27` ->
`+0x502B80`) waits for it and resets it. In the dump the batch has **2 entries**: the second,
written at `+0x1CF4E18`, put `+0x504F60` at the cache's `+0` and 0 at `+0x8` (that list's
pointer), and two sweeps ran at once. So a frame begin ran without the flip's reset before it:
the second render's frame end faulted before its flip got there, and the next tick's frame
begin appended again.

**The cause.** A cascade left off the second render's list has no per-render state prepared
(its draw object's tables, its draw's context and jobs). fix/ns-hang-jobs found the first reader
of that state (the draw `+0x641210`); frame end holds another (not identified: the fault's
address was lost, and the game's thread stack in the dump no longer reached that deep).
Leaving cascades out is a chase of every reader.

**The fix.** `shadow_maps=left` and `shadow_all=1` are **refused** (`SyncStereo.h
kLeaveCascadesOutSafe`, `LeavesCascadesOut`): the cascades are drawn again (`shadow_maps=each`),
from the left eye's fit (`cascades=left`). Logged at each change: `sun shadow maps:
shadow_maps=left REFUSED: ...` and `B13 words: shadow_all=1 (REFUSED: ...)`; the 10 s line says
`sun maps each (shadow_maps=left refused)`. `RunCalls` now keeps a caught fault's code,
instruction and address: `sync stereo: the second render's fault in call N ...: (0xC0000005 at
GhostOfTsushima.exe+0x..., reading 0x...)`. The safe design, if the right eye must sample the
left eye's maps: keep the game's whole path and draw the right render's cascades into a
throwaway pair of textures (the sun's maps `+0x33B32E8`, `+0x33B3910`), so nothing is left
unprepared. Not built.

**The right eye's radius (the owner, 11:3x: "Left eye looks good and the right eye has the same
radius issue", tree shadows on and off at a radius, `near 3.75`).** What is known:
- The split hook (`+0x6541E2`) is inside the fit (`+0x653E50`); it runs in both renders' fits,
  and before the `cascades=left` compare and copy (`+0x5A0766`, after the four fits). The hook's
  result does not depend on the fov (`split / factor * near`), so both eyes get the same splits.
- The 10 s lines with pairs: `0 with a fit that differed from the left eye's (0 of 2104
  cascades)`, every window. The right eye's cascades are the left eye's, camera and splits.
  So the difference is not in the fit or the split hook.
- What the right render does that the left eye does not see: it draws the sun's maps again with
  its own caster lists, and its lighting reads them. A caster missing from the right render's
  lists past a distance would give exactly this. One input that is set per render: the main
  camera's LOD scales (`+0x688`/`+0x68C`/`+0x690`, read through `[camera+0x6E8]`): `lod_scale=`
  writes them **3 times a render** (1605 writes in 10 s = 535 renders), so something puts the
  game's values back before every render, and they are ours again only from the occlusion hook
  (`+0x9E5ACC`). Any reader before it sees the game's scale (x1.055 / 0.469, not x3.16). Whether
  the shadow casters' readers (`+0x641E89` in the shadow manager's update, the proxy walk
  `+0x7857A8`) run before it in one render and after it in the other is not measured [guess].
  The test below separates the two.

### Headset test (3 minutes, under trees in the sun, `near 3.75` as now)

1. Add `shadow_maps=left` live (as at 11:37). Log: `sun shadow maps: shadow_maps=left REFUSED`;
   pairs keep running, no crash; the 10 s line `sun maps each (shadow_maps=left refused)`.
2. Take `lod_scale=3` out of native_stereo.txt and set stereo_profile.txt's `lod` to 1 (the
   game's LOD scales, never written). Walk 30 s: does the right eye's tree-shadow radius match
   the left eye's now? If yes, the LOD scale's timing is the cause.

## B13-cut. Which pass shares a history: our cut narrowed (2026-12-14, `cut_pass=`, `ao_fresh=`)

The owner, native stereo on: "when I turn my head side to side ... some shadows are being
temporally warped left and right ... 10 to 15 m". `history_cut=right` ends it, so a pass that
reads the camera's cut keeps one history for both eyes; but the same cut also resets the right
eye's FSR history every frame. Code: `src/game/StereoPassCut.h` (pure, `stereo_pass_cut_selftest`),
`src/game/StereoPassCutGame.cpp`; call sites in `SyncStereoGame.cpp` marked `B13-cut`. **Not tried
in the headset.**

**The readers [static].** Every instruction in the render code that reads the main camera's cut
word `+0x7D8` or byte `+0x7DC`: 32 reads in 29 functions ("passes", numbered 1-29; the log lists
them at start). B11's ten and B13's eleven are among them, plus `+0x4DB1A0`, `+0x60FB40`,
`+0x614AFA`, `+0x618E90`, `+0x631B11`, `+0x63C230`, `+0x63D5C0`, `+0x63DA60`, `+0xA747F1`,
`+0xAF76E0`, `+0xAF9D40`. Left to their own words: the shadow filter's fade `+0x6439B1` and the
object fades `+0x785793` (`fade_keep=1`), the CPU occlusion `+0x9E5883` (`occlusion_off=`). What is
known of each: 6 and 8 the exposure's luminance history, 7 the TAA's reset flag (AA `+0x1D40E`), 11
the volumetric fog's history weight, 12 and 13 the lighting's exposure weights, 15-17 a view's
history by the cut's kind, 20 the particles' camera, 27 and 28 the SSAO (below); the rest by what
they do on a cut (`StereoPassCut.h kPasses`).

**The game's ambient occlusion [static].** `+0x60DDC0` picks it by AmbientOcclusionQuality: 0 none,
1-2 SSAO `+0xAF76E0` (the "screen effect" of B12-C: its histories AA `+0x19948`, `+0x19F70` are
each eye's own with `history_eyes=1`; its history is used only when its stamp AA `+0x1C008` is the
last tick's and there is no cut, and its resolve's flag AA `+0x1A598` comes from the cut,
`+0xAF9D40`), 3 XeGTAO `+0x60D540` (no history; its noise index is AA `+0x1C010` & 63), 4 HBAO+
`+0x60C0E0`. Each is given the main camera and reads the render's own depth, so the right render's
AO already reads the right eye's depth and camera. A fade by view depth near the eye would be in
their shaders (no constant for it in the SSAO's: the depth unpack, the camera's `+0x400` rows,
sizes): not built. What the forearm may show instead is the SSAO's temporal history (camera-only
reprojection: a hand that moves on its own keeps the grass's AO from where it was): `ao_fresh=1`.

**The words** (native_stereo.txt, live):
- `cut_pass=all` (the default): every reader sees `history_cut=`'s cut, as before.
- `cut_pass=<list>`: only these passes see it (`1-14,20`, or a pass's address `610E20`); every other
  hooked reader reads the camera as the game had it (no cut), so its history and FSR's (if its
  reader is not chosen) carry on. `cut_pass=none`: no hooked reader sees it. A list with a typo is
  ignored (the last good value stays). Our cut only: a cut of the game's (a load, a cutscene) is
  never hidden, nor a cut the left render had.
- `ao_fresh=1`: while pairs run, the SSAO's two readers (27, 28) read a cut in every render: the
  SSAO draws without its history (grainier AO, nothing carried between frames or eyes).

How: a mid hook on each reader; while the cut it reads is ours (history_cut= wrote it for this
render in this tick and the game's word was 0) and on the main camera, a reader not chosen gets
the flags or the register of a camera without a cut and skips the instruction (the flags are
checked against the CPU's own compare in the self-test). Each reader is checked by its bytes at
start; one not as written is not hooked (logged).

**The log:** at start `sync stereo: B13-cut places: 32 of 32 readers of the camera's cut (29
passes) found and hooked` and one line per pass `sync stereo: B13-cut pass N: +0x... what`; at each
change `sync stereo: B13-cut words: cut_pass=... (...)` and `... ao_fresh=N (...)`; every 10 s
while our cuts are written or a word is set `sync stereo: B13-cut 10 s: cut_pass=...: R renders
with our cut (G where the game had its own: nothing hidden); reads S seen, H hidden; passes reached
(reads, h hidden): 2:84 7:84h ...; ao_fresh=N: F SSAO reads given a cut`. The passes reached are
the only suspects: a pass never reached in a right render with our cut cannot be the warp.

**Also fixed:** the debug panel's alert came back every few seconds after its time was over (the
panel's own text, or the layer hidden, set its drawn mark to 0 and the same alert looked new):
"NATIVE STEREO: TRYING AGAIN" kept coming back after the crash guard had passed. An alert now
shows once per call, and the retry's alert is taken down when the crash guard is removed
(`xr::debugpanellayer::ClearAlert`).

### Headset test (about 5 minutes, outdoors in the sun, where the warp showed at 10-15 m)

Start with the owner's words (`on`, ..., `history_cut=right`, `fade_keep=1`). Turn the head side to
side at each step, about 20 s; watch the shadows 10-15 m out.

1. **Add `cut_pass=all`** (as now): no warp. Log: `B13-cut places: 32 of 32`; the 10 s line's
   passes reached (copy it: these are the suspects).
2. **`cut_pass=none`**: the warp must come back (if not, the warp's reader is not hooked: say so).
   The `upscale: fsr per eye` 5 s line: the right eye's resets should drop to a handful.
3. **`cut_pass=27,28`** (the SSAO only; with AmbientOcclusionQuality on). Warp gone? Then that is
   it: keep these words, FSR keeps its history.
4. If not: halves of the passes reached in step 1, e.g. `cut_pass=1-14`, then `15-29`; the half
   without the warp holds the culprit; halve it again (3-4 more steps). Say the last list that
   ends the warp.
5. **AO and the forearm:** hold the forearm 30-50 cm in front of the eyes over grass. **Add
   `ao_fresh=1`**: does the dark grass on the arm go (the AO grainier)? The 10 s line: `ao_fresh=1:
   F SSAO reads given a cut` with F about two per render.

Send the log; the lines: `B13-cut places`, `B13-cut words`, `B13-cut 10 s:`, `upscale: fsr per
eye`, and the list that ended the warp.

## B13-async. The two eyes in parallel (2026-12-14, `jobs_help=`, `gather_log=`; branch feat/ns-async)

The owner (2026-12-14): "Is the issue that the game isn't async? Or our thread isn't async?",
then "Build it async. We need all the optimization we can get." Code: `src/game/StereoAsync.h`
(pure, `stereo_async_selftest`), `src/game/StereoAsyncGame.cpp`, the call sites marked `ns-async`
in `SyncStereoGame.cpp`. **Not tried in the headset.**

### The answer: the game is async inside a render, but its tick is serial [static]

- **The game has a real job system.** Two job queues (`+0x1ED0F60`, 0x58 bytes each), each with
  its own worker threads: the cores minus 1, at least 4, at most 10, for each queue (`+0x577360`).
  The worker's loop (`+0x577050`) takes the next entry of its queue's first batch and runs it.
  The render's jobs (the scheduler `+0x1A1F850`'s contexts, `+0x4DA180`) go on queue 1
  (`+0x4DA1C7`) as entries `+0x4DABF0`, which count jobs done (`+0x2B5C64`) and wake step 46 when
  done = made (`+0x4DA310`).
- **The render half is driven from one thread.** The tick runs its ~55 render calls in series on
  the game's main thread; the calls hand work to the jobs and wait for them. Our second render
  replays the same calls on the same thread after the first render's frame end. So both: the
  game is async within a render, and the two renders (and the next tick's simulation) are in
  series on one thread, because the engine was built for one view a tick.
- **The game's thread already helps the workers while it waits**, in step 43 (`+0x748B40`: TryPop
  `+0x576E30` on queue 1, RunEntry `+0x577310`, `+0x748B90..+0x748BB5`) and in every batch wait
  (`+0x577510`). **Step 46 (`+0x4DBAA0`) is the one wait that does not:** it sleeps on a condition
  variable (SleepConditionVariableCS, 1 ms, `+0x4DBB03`) until done = made.
- Step 42 (renderables, `+0x59FBC0`) runs the scene modules' gathers in series on the game's
  thread (`call [rax]` on each module of the lists game+0x1EA30 and game+0x1EA18, one shared
  gather context `+0x9B32C0` built from the main camera), compacts those lists in place while it
  walks them, then kicks one job per view (`+0x9B7CB0`), which step 46 waits for.

### The options

| Option | What | Gain (a pair, when the game's thread holds the pairs back) | Risk | Effort | Verdict |
|---|---|---|---|---|---|
| (a) Pipelining | the right render of tick N on a worker while tick N+1 simulates | up to the whole second render, ~11-15 ms | very high | weeks (a rebuild) | **not safe this week**: see below |
| (b) Parallel renderables | step 42's module gathers for both eyes at once, or on job threads | up to ~5-6 ms (step 42 of one eye) | high | days, after measuring | **measured first**: `gather_log=1` says which modules cost |
| (c) Step 46 helps | the game's thread runs queued render jobs while it waits, as step 43 does | 0-1.5 ms a render [estimate: step 46 is 1.2-2.5 ms, and one more thread on 4-10 workers] | low (the game's own pattern, its own functions) | built | **built**, `jobs_help=` |
| (d) Others | frame begin, frame end, the first half | none on the CPU | - | - | frame begin's 0.3-3.9 ms is the GPU (frame latency); frame end's 5-7.7 ms at 36 pairs/s is the pace's wait in Present; the first half is the game's simulation |

**Why (a) is not safe this week [static + the crashes of 2026-12-14]:**
- The scheduler has one pair of counters (made `+0x2B5C60`, done `+0x2B5C64`) and the render frame
  one batch with room for one entry (`+0x1CF4DD8`): the right render's frame end (its flip) and
  tick N+1's frame begin would run at once on two threads. That is exactly the 11:38 crash's
  class (a frame begin without the flip before it).
- The render code allocates from a per-thread allocator (`gs:[0x58]`, the TLS slot's `+0x18`,
  e.g. `+0x59FE00`, `+0x9B3447`): frame-scoped memory made on a worker would come from another
  thread's allocator.
- Step 42 compacts the scene modules' lists in place (`+0x59FCE5`, `+0x5A0315`) while tick N+1's
  simulation adds and removes modules; the camera object is one object, written by the
  simulation's SetPose and read by the right render's slot 43.
- So the right render would need a copy of the whole render world (the modules' per-frame
  state, the lists, the camera, the streams and light buffers of B12-A) and its own render frame
  and scheduler: a second engine instance, not a hook. Gain is also capped: at FSR Quality the
  pairs already reach 36/s (pace=pair at 72 Hz), and at 2688x2880 the GPU alone allows 23-35
  pairs/s (B13 lines of 12:0x), so a CPU-only win shows only where the B13 line says `held back
  by the game's thread` or `both by turns`.

### CPU or GPU: what holds the pairs back (the owner's logs, 2026-12-14)

- 11:53, full size (2688x2880): `the GPU behind at 100% ... 15.05 ms a left image and 16.86 ms
  a right image, so the GPU alone allows 31.3 pairs/s; held back by the GPU`. The 20 ms `first
  half` there includes the game's thread waiting for the GPU (frame begin's 2-4 ms, and the
  present's back-pressure), not CPU work. The mod's own work in the second render is ~0.04 ms.
- 12:04-12:10, FSR Quality (1792x1920 rendered): 36.0 pairs/s, the cap (pace=pair at 72 Hz;
  Virtual Desktop also runs the app at 36 Hz with its SSW while pairs run). The game's thread
  then spends ~20 ms a pair (first half 12.4 + second render ~8 without the pace's wait).
- So **a CPU-only saving does not raise pairs/s today**: at full size the GPU holds them, with
  FSR the cap does. It pays only where the CPU is the limit (a busy town, a fight, a slower CPU
  than the owner's: the B13 line then says `held back by the game's thread` or `both by turns`),
  and as head room under the cap. What raises pairs/s at full size is less GPU work per pair:
  work shared between the eyes on the GPU. The safe form of that is in "The crash of 2026-12-14
  11:38": keep the right render's whole shadow path but draw its sun cascades into a throwaway
  pair of textures, so nothing is left unprepared, and let its lighting read the left eye's
  maps (the B10 fit is already one for both eyes). Expected: the shadow passes' GPU time of one
  eye (not measured; B13-perf guessed 0.7-2 ms). Not built here: it is a GPU-side change to the
  sun's targets, a separate task (it needs the targets' descriptors at `+0x33B32E8`,
  `+0x33B3910` followed, and a headset check of the right eye's shadows).

### What is built

**`jobs_help=` (live, `0` by default, EXPERIMENTAL).** A hook at step 46's entry (`+0x4DBAA0`),
on the game's thread and the scheduler only. While jobs made != jobs done, it takes entries of
queue 1 with the game's TryPop and runs them with the game's RunEntry, exactly as step 43 does;
when the queue is empty (every job left is already running on a worker) or after 8 ms or 4096
jobs in one wait, the game's own wait runs as before. The same jobs, the same counts, the same
wait at the end; no frame begin or frame end is touched.
- `jobs_help=0`: as the game. `jobs_help=right`: only the second render's step 46.
  `jobs_help=1` (or `both`): both renders' step 46.
- Checked at start by bytes (the wait's head with its counters, TryPop's and RunEntry's heads,
  step 43's calls to both, the scheduler's batch on queue 1 of context jobs); anything different:
  `NOT found: jobs_help= does nothing`.

**`gather_log=1` (read at start; off by default).** Ten marks inside step 42 (its entry, each
module's gather by its vtable, the particles' gather `+0x74A340`, the finish and the views' jobs,
the tail, its end), all or none, on the game's thread. Every 10 s, one line an eye: how long step
42 took, how much of it the modules' gathers, and the 8 slowest parts (a module by its vtable
RVA and how many times a gather it ran). This is the data option (b) needs: a module that costs
most of the 5-6 ms is the one to split or to gather once for both eyes. Both of the 3D
world's paths are marked (the one taken when the byte game+0x80F08 is set, `+0x59FED9`, too).

**Log:** at start `sync stereo: B13-async places: the job help (...) found and hooked`; at each
change `sync stereo: B13-async words: jobs_help=N (...)`; every 10 s while on,
`sync stereo: B13-async jobs_help 10 s (the tick's own render | the second render): step 46
entered N times with jobs left (M with none); jobs run on the game's thread in K of them: J jobs,
X ms a wait (the longest job Y ms), B stopped at a bound`, and with `gather_log=1`,
`sync stereo: B13-async gather 10 s (the left eye | the right eye): step 42 ran N times, X ms
each; the modules' gathers Y ms (K kinds); the slowest parts (ms a gather): ...`.

### What it should save (estimates, not measured)

- `jobs_help=1`: step 46 is 1.2-2.5 ms a render. The game's thread is one more thread on 4-10
  workers of queue 1, and it takes only jobs still queued: about 0.2-1 ms a render when the
  queue is deep, nothing when every job is already running. The B13 line's `46 jobs` (the second
  render) and `first half` (the left) show it; the jobs_help line shows how much ran on our
  thread.
- A job taken just before the render's last one ends can run past it (the longest job is logged).
  If `the longest job` is several ms, the help costs more than it saves: take the word out.

### Headset test (3 minutes, native stereo `on`, one scene, standing still)

1. `native_stereo.txt` as it is, plus `gather_log=1` (it is read at start: start the game after
   adding it). Stand 30 s outdoors (the B13 and gather lines).
2. Add `jobs_help=1` live. 30 s.
3. Take it out (or `jobs_help=0`). 30 s.

Send `tsushimavr.log`. The lines: `B13-async places`, `B13-async words`, `B13-async jobs_help 10
s`, `B13-async gather 10 s`, `B13 10 s:` (`46 jobs`, `42 renderables`, the first half, pairs/s),
and any `FAULTED`, `HANG` or `NATIVE STEREO FAILED`. If the image looks the same and `46 jobs`
drops, `jobs_help=1` can become a default of `on`.

## B13-right-radius. The right eye's shadow radius: a probe of what the renders give the maps (2026-12-14, `shadow_probe=`)

The owner, native stereo on (12:0x): "Left eye looks good, and the right eye has the same radius
issue": tree shadows switch on and off at a radius in the right eye only; then "Right eye still
doesn't match left and almost looks like it's not getting FSR anti-aliasing; it looks pixelating,
and radius still has issues." Branch `fix/ns-right-radius`. Code: `src/game/StereoShadowProbe.h`
(pure, `stereo_shadow_probe_selftest`), `src/game/StereoShadowProbeGame.cpp`; call sites in
`SyncStereoGame.cpp` marked `ns-right-radius`. **Not tried in the headset.**

**The pixelation: settled by the log.** `history_cut=right` reset the right eye's FSR history on
every right render (12:07:01: `right 180 (its own); resets ... right 180`): the upscaler's
dispatch (`+0x60FB40`, B13-cut pass 4) reads the camera's cut. From `cut_pass=none` (12:07:48)
every `upscale: fsr per eye` line says `resets left 0 right 0 (by the mod 0/0; no own previous
camera 0/0)`: no other path resets the right FSR context.

**`fade_keep=1` with `cut_pass=none`: still in force.** Its two hooks read the camera's cut byte
themselves, not through `cut_pass=`: 12:10:03 `374705 of our cuts hidden from the fades ... the
shadows' distance fade: 360 of our cuts kept from zeroing it`. But with `cut_pass=none` our cut
reaches no hooked reader, `fade_keep=` and `occlusion_off=1` neutralise the other three, so
`history_cut=right` now does nothing but feed any reader not found (a copy of the cut word, a
reader on another camera). Taking it out is the cheapest A/B (the test below, step 1).

**What is the same in both renders [static, this pass and B10-B13]:** the fits (0 of 2880
cascades differed at 12:10:03); the splits; the cascade camera's LOD camera (`+0x64AFEB`: the
fit sets the cascade camera's `+0x6E8` to the main camera, so the proxy walk's range and the
object fades of every shadow view use the main camera, the left eye's origin under the fold); the
caster volume's planes (`+0x649F10..`, `+0x64AE96`: from the main camera's frustum, 6.4 cm apart,
`eye_frustum=0`); the four views' kinds (sun 0, `+0x33C8370` 1, `+0x33B2C50` 2, `+0x33C8580` 3;
`+0x643140` keeps 1-3 always on); the frame counter's per-tick caches (`+0x784FCE`, read back
intact). Two things are per render and were never compared:
- **The cascade's "draw it" byte**, its camera's `+0x19B4`: cleared by the fit's start
  (`+0x64B048`), set by its paths (`+0x649F58`, `+0x64AEAB`, `+0x64B74A`, `+0x64CA66`), read by
  the list (`+0x64CB50`), the draw (`+0x6412DE`), the draw's callback (`+0x652A3F`) and the sun's
  mask (`+0x64FF0F`, `+0x650059`, `+0x65018A`). `cascades=left` compares `+0x100..+0x69F`,
  `+0x660..+0x69F` and `+0x920..+0x97F` of that camera, never `+0x19B4`.
- **The cascade's casters**: the renderables step's list for each cascade, a range in its draw
  object (`[cascade+0xE8]` +0x15D4 first, +0x15D8 end; read by the callback at `+0x652A9B`;
  written by the list code `+0x97F7C3`, `+0x97FF30`, `+0xB093E3`, `+0xB1EE9C`).
- Also per render, compared here for completeness: the shadow and light matrices the render
  uploads (the manager's `+0x14F78`, count `+0x14F80`; `+0x643E80`), and the proxy instances
  (trees and rocks) the walk accepts for each kind of view (`+0x785A6E`, the view's flags r13d).
- Kinds 1 and 2 draw into a pair of textures picked by the render frame's parity (`+0x64E7DE`:
  `+0x33C7308` + p * 0x628), so the left eye always draws and reads one, the right eye the other;
  the sun (kind 0) into `+0x33B32E8` / `+0x33B3910` by the cascade's `+0xA8` & 1. A kind-1/2 map
  not drawn in the right render would be read stale by the right eye only [guess: the probe's
  `drawn left only` says it].

**`shadow_probe=1`** (native_stereo.txt, live; read-only; nothing without the line). Hooks: the
draw callback at `+0x652A94` (rbx the cascade) and the upload's entry `+0x643E80`, made with the
other native stereo hooks (a few calls a render); the proxy accept `+0x785A6E`, made at the first
`shadow_probe=1` (thousands of calls a render while the word is on; nothing when it is off).
Each pair tick: each cascade's `+0x19B4` after the fits, its caster count in each render, the
matrices' count and which differ, the proxy items by view kind. Compared when the next tick
starts (both renders' jobs are done by then). Each place is checked by its bytes at start.

**The log:** at start `sync stereo: ns-right-radius places: the cascade draw's caster range
(+0x652A94) hooked; the shadow/light matrices' upload (+0x643E80) hooked; the proxy walk's
accept (+0x785A6E) found ...`; at each change `ns-right-radius words: shadow_probe=1 (...)`; every
10 s `sync stereo: ns-right-radius 10 s: shadow_probe=1: T ticks compared (...); shadow/light
matrices: ...; casters per cascade (view.cascade: left/right a tick, ticks differing, worst L/R,
drawn left only/right only): 0.0 a/b n, 0.1 ...; proxy items accepted by view flags (...): 0x...
a/b n, ...; <verdict>`. The verdict: `the renders DIFFER ...` (the cascade, the matrices or the
view kind named above is the cause's place) or `the renders give the shadow maps the same` (the
maps are the left eye's; the cause is in the right eye's sampling: the sun's mask `+0x64FB70` and
the lighting). The main view's proxy kind (flags with bit 0) may differ by a few items: its
frustum is the right eye's, 6.4 cm over.

### Headset test (3 minutes, under trees in the sun, where the right eye's radius shows)

`native_stereo.txt` as now, plus the line `shadow_probe=1`. Walk 30 s toward and away from trees
15-40 m away, closing each eye in turn, after each step:
1. **Take `history_cut=right` out** (it no longer cuts anything with `cut_pass=none`). Does the
   right eye's radius match the left now?
2. If not: **`own_proxy=0`**, 30 s, then back to 1. Then **`own_streams=0`**, 30 s, back to 1.
   Then **`own_light=0`**, 30 s, back to 1. Say which one (if any) made the right eye match.
Send the log; the lines: `ns-right-radius 10 s:` (one per step), `B12-A 10 s:`, `B12-D 10 s:`.

## B13-shared-shadows. One shadow tile cache for both eyes, and why the sun's maps cannot simply be shared (2026-12-14, `tile_left=`; branch feat/ns-shared-shadows)

Code: `src/game/StereoSharedShadows.h` (pure, `stereo_shared_shadows_selftest`),
`src/game/StereoSharedShadowsGame.cpp`; call sites in `SyncStereoGame.cpp` marked
`ns-shared-shadows`. **Not tried in the headset.**

### The shadow tile cache (view kind 3) and `tile_left=1` [static + the probe]

The probe of B13-right-radius (12:52) saw view 3 (`+0x33C8580`) drawn in alternation: the left
render its even entries, the right the odd ones. View 3 is made with kind 3 (`+0x35804`: `mov
edx, 3`), and frame view's fit `+0x653E50` sends kind 3 to `+0x6561C0` (`+0x653EC4`). That is not
a cascade set but a cache of 256 shadow tiles (an 8 x 32 grid, one array texture, the tile as the
slice: `+0x64E690`'s kind-3 branch, one struct for both renders). Each fit releases the view's
entries, then (the usual case) takes the next dirty tile after a round-robin cursor `+0x14AD920`
(`(cursor + 1) & 0xFF`, dirty bits at `[view+0x1D0]`) and sets it up (`+0x656600`); the drawer
`+0x6456A0` clears its bit once drawn. So under native stereo **each render refreshes a tile of
its own**: within a pair the right eye sees one tile more than the left (k + 1), the cursor runs
twice as fast, and which eye's render (its proxy items, its LOD) drew a tile alternates tile by
tile. The probe saw only the first 8 tiles (its table), so the alternation happens far more often
than its `drawn 3/0` counts. The tiles cover the world beyond the sun's cascades: **this is the
first suspect for a tree-shadow radius that differs in the right eye, and for flicker there**.
The probe's one differing uploaded matrix (70% of ticks, index changing) fits it too: the right
render uploads another tile's matrix [guess].

`tile_left=1` (off by default, live): in the second render a hook at `+0x6562AC` (after the
release, before any pick) goes to the function's end `+0x6565A2`, the game's own exit when
nothing needs a refresh. The right render sets up no tile, draws none (as on a clean frame), and
the cursor does not move: only the left render refreshes the cache, one tile a pair, and both eyes
of a pair sample one cache. The right render also stops drawing a tile (a little GPU saved).

Log: at start `sync stereo: ns-shared-shadows places: the shadow tile cache ... found and hooked`;
at each change `ns-shared-shadows words: tile_left=N (...)`; every 10 s while on `ns-shared-shadows
10 s: tile_left=1: tile fits L left, R right (S right picks skipped); round-robin tiles picked P
left, Q right (last a, b)`. With pairs running, S is about R and Q is 0.

### The sun's maps cannot be shared as B13 planned [static]

The plan (the crash of 11:38, above) was to let the right render draw its cascades into a
throwaway target and sample the left eye's maps. The two maps (`+0x33B32E8`, `+0x33B3910`,
3072 x 3072 D32, created by `+0x64DAF0` -> `+0x64D980(struct, 0x1800002, size)`) are **scratch
textures used in turn**, not a cache:
- `+0x6451C0` (the sun view's draw) lists the drawable cascades, then queues for each cascade i a
  **screen-space mask pass** `+0x64FB70` (the eye's depth + cascade i's map -> the sun's shadow
  mask `[+0x338AEF0]+0x48`) right after its draw, and makes the draw of cascade i wait for the mask
  of cascade i - 2 (`rdx = list[i-2]+0xF8`): cascade i draws into map (i & 1) only after the
  mask pass that read cascade i - 2 from that map.
- The draw traces agree: map A is cleared and drawn twice a frame, map B once (3 cascades drawn),
  each time between DEPTH_WRITE and SRV transitions.

So after the left render the maps hold only its last two cascades. A right eye that samples them
gets cascade 2's map in place of cascade 0's: the nearest shadows wrong. Sharing needs one texture
per cascade. The way that keeps the game's own path:
1. Make two more sun maps with the game's own code (`+0x4DBB90` constructs a struct, `+0x64D980`
   creates it as A and B are made), and send cascades 2 and 3 to them at `+0x64E87B` (after
   `+0x64E690` picks A or B by `[cascade+0xA8] & 1`), in both renders while pairs run. Each
   cascade then has its own map, and the right render's mask passes find the left's maps intact.
2. In the right render, drop only the GPU work of the sun maps' draws at the D3D12 level (the
   clear and the draws while a sun map is the bound depth target; every barrier, list and CPU
   preparation kept): a CreateDepthStencilView hook maps a DSV to its resource, the maps'
   resources come from the structs' texture objects.
Not built: it costs 75 MB of VRAM and D3D12 hooks on every draw, and its gain is not measured.
**Measure first**: the B13 line's `GPU took Y ms a right image` with the sun's draws dropped in
the right render (a diagnostic word that leaves the right eye's sun shadows wrong for the test).
The budget guess (B13-perf) is 0.7-1.5 ms of the right image's ~17 ms.

### Other GPU work both eyes repeat

| Work | Per render now | Same for both eyes? | Share how | Saving (guess) |
|---|---|---|---|---|
| Shadow tile cache (view kind 3) | one tile a render | yes (world tiles) | `tile_left=1` (built) | one tile draw a pair, small |
| Sun cascade maps | 3-4 x 3072^2 depth | yes (one fit, `cascades=left`) | four maps + D3D12 skip (above) | 0.7-1.5 ms |
| Other shadow views `+0x33C8370` (kind 1-2, parity textures), `+0x33B2C50` | per render | yes | as the sun's, after it | small (few casters: `1.1 2/2`) |
| Particles' simulation | once a pair (B5) | - | done | - |
| Wind and grass time (step 41) | per render, dt 0 in the second | yes | already cheap | ~0 |
| Sky's sun/moon query | per render | fixed (`sky_query=1`) | done | - |
| Sky/atmosphere LUTs, cloud shadows | per render | yes (one sun) | not found yet | 0.1-0.3 ms |
| Light culling (clusters) | per render | no (each eye's frustum) | no | - |
| The sun's shadow mask, fog, lighting, post | per render | no (each eye's pixels) | no | - |

### Headset test (3 minutes, outdoors in the sun, trees at 30-100 m)

1. `on` as now plus `shadow_probe=1`, stand still 20 s: note the right-eye radius/flicker.
2. Add `tile_left=1` live. Close one eye, then the other: the same tree shadows at a distance in
   both eyes, no flicker in the right eye? Log `ns-shared-shadows words: tile_left=1`, then the 10
   s line: `S right picks skipped` about the pairs, `Q right` 0; the probe's line: the `3.x drawn`
   counts only on the left (`drawn n/0`), and fewer ticks with a differing matrix.
3. Take it out for 20 s (the A/B's other half).
Send `tsushimavr.log`.

## B13-own-histories. Our cut kept from the right eye's own histories (2026-12-14, fix/ns-right-fsr-missing)

The owner, native stereo on (13:2x): "The right eye is a little pixelated: is it still the FSR
being dropped?" and "Right eye still missing the canopy light". **Not tried in the headset.**

**The FSR dispatch is not dropped [the log, 13:12-13:21].** In every 5 s window where pairs ran
the two counts match (13:19:33 146/147, 13:19:38 151/151, 13:19:43 149/148, 13:19:48 149/150),
with `resets right 0` and `right kept from native stereo's own cut` equal to the right count. Each
window with `right 0` is one without pairs: the `second render 10 s:` line there says `0.0
pairs/s` and `N of N 3D ticks had no pair (the camera not posed)`: a cutscene, the world map, the
pause menu or the VR menu's pause (13:19:50.9 VR menu shown, 13:19:55 game menu). A window like
13:19:53's `left 250, right 68` spans play and then the menu.

**What changed since about 12:07 [the log]:** `cut_pass=` is no longer in native_stereo.txt, so it
is `all` again (13:12:38 `B13-cut words: cut_pass=all`). B13-right-radius's test ran with
`cut_pass=none`. With `all`, our cut (`history_cut=right`) reaches 17 passes in every right render
(the 10 s line: `2 3 4 5 6 8 9 10 11 14 18 19 21 22 23 27 29`). Three of them hold a history that
is already the right eye's own:
- **Pass 11, the volumetric fog** (`+0x63C230`; `fog_history=1` gives the right eye its own four
  textures). On a cut its history weight is not written as 0.95 (`+0x110AD84`) but xmm10
  (`+0x63D346..+0x63D35C`, `[constants+0x380]`): the right eye's fog, and with it the sun's
  light shafts through the canopy (the fog's ShadowAccum), drew from one frame's samples in every
  right render. That is our reading of "missing the canopy light" [not verified in the headset].
- **Pass 27, the SSAO** (`history_eyes=1`'s screen effect targets): drew without its history in
  every right render (grainier AO in the right eye only).
- **Pass 4, the upscaler's dispatch**: its reset was already dropped by the router (ns-pairs-drop,
  `right kept from native stereo's own cut`), but the dispatch's other cut constants (the frame
  time: `frame time from the mod 0/148`) were still the cut's.

**The fix:** a reader whose history is the right eye's own never sees our cut, whatever
`cut_pass=` says: pass 4 while FSR per eye's twin exists, pass 7 and passes 27-28 while
`history_eyes=1` swapped their group in (not at its first use, when it starts empty), pass 11
while `fog_history=1` swapped the fog's textures in for that very pass (read live in the pass). Our
cut is there to stop two eyes blending one shared history; an eye's own history has nothing to
blend. The other passes (exposure, the composite, the unknown ones) see it as before. A cut of the
game's (a load, a cutscene) is never hidden. Code: `StereoPassCut.h` (`OwnHistories`, `OwnMask`,
`HiddenWithOwn`; `stereo_pass_cut_selftest`), `StereoPassCutGame.cpp`, `finish::FogOwnNow`,
`stereohistory::RightOwnGroups`; the call site in `SyncStereoGame.cpp` marked
`fix/ns-right-fsr-missing`.

**The log:** at the first pair and at each change `sync stereo: B13-cut own histories: the right
render's own 4,7,27-28 (FSR twin 1, TAA 1, SSAO 1; ...)`; the 10 s `B13-cut 10 s:` line ends with
`own histories kept (...): K (4:R 11:R 27:R)`, R about the right renders; its `passes reached`
then shows `4:Rh 11:Rh 27:Rh`. The 5 s `upscale: fsr per eye` line: `right kept from native
stereo's own cut 0` and `frame time from the mod 0/0` while pairs run (the game's own frame time).

**Still open:** pass 18 (`+0x741A99`, the fog's composite [guess]) puts a texture's index (from
`[+0x1ECEE30]+0x18`) into its constants `+0xC0` on a cut, zeros otherwise; not a history we know
of, so it still sees our cut. If the canopy light is still missing in the right eye, try
`cut_pass=` without 18 (all the reached passes but 18: `2-17,19-29`).

### Headset test (2 minutes, in a forest in the sun, light shafts through the trees)

As it is now (no change to the files). Close each eye in turn:
1. Leaves and grass at 2-10 m: the right eye as smooth as the left (no pixelation)?
2. Light shafts through the canopy: in both eyes now?
Send the log; the lines: `upscale: fsr per eye: 5 s:` (equal counts while paired, `kept from native
stereo's own cut 0`), `B13-cut own histories`, `B13-cut 10 s:` (its `own histories kept`).

## B13-canopy. The fog composite's shadowing, the held sun, and the left eye's periodic flicker (2026-12-14, `fog_composite=`, sunshine.txt `still`; branch fix/ns-canopy-light)

**Not tried in the headset.** Both words are off by default.

**The fog composite reads the other eye's fog shadowing [static].** The composite `+0x7414A0`
(rbx the camera) is the one reader of the fog's Accum textures outside the fog pass (B12-D named
only Final and Light): at `+0x741D6F` it loads ShadowAccum[1 - p] (AA `+0xF070` + (1 - p) * 0x20,
p = `[+0x149F3FC]`), the sun's shadow accumulation the fog pass of the same render wrote, and
puts its index into its constants `+0x3D8`; the same function writes the scattering's phase
constants (`+0x340`, `+0x344`, from `+0x9AEA70`): the sun's light shafts. With `fog_history=1` the
right eye's own textures are in the AA slots only while its fog pass runs (`+0x63C2A3` ..
`+0x63D54B`), so the right render's composite, later, reads the game's slot back: with the parity
flipped between the renders that is the LEFT eye's ShadowAccum of the tick before. The right eye's
shafts are drawn with the other eye's, older, shadowing. **`fog_composite=1`** (native_stereo.txt,
live; needs `fog_history=1`): a mid hook at `+0x741D93` (the two loads done) gives that composite,
in the render whose fog pass had the right eye's textures in (the same frame counter and parity),
the right eye's texture of that slot. Checked at start (`CheckComposite`: the prologue, the load,
the parity's rel32, r15 the image base, the index call `+0x7E0EF0`, the camera, the cut byte).
Counted with `fog_history=1` whether the word is on or not (the probe). Log: `ns-canopy places:
the fog's composite ... found and hooked`; `ns-canopy words: fog_composite=N (...)`; every 10 s
`ns-canopy 10 s: fog_composite=N: ... L left renders (the left eye's own), R right renders given
the right eye's own, W right renders reading the LEFT eye's ...`. With the word, W is 0 and R about
the pairs; without it, W is about the pairs.

The composite's cut path (B13-cut pass 18, `+0x741E87`): on a cut it puts the index of a texture
of the defaults table (`[+0x1ECEE30]+0x18`) into its constants `+0xC0`, else 32 zero bytes (a block
nothing writes). Under `history_cut=right` the right eye always took the cut path, the left never.

**The held sun saws [static + the log].** sunshine.txt `hour 12` writes the clock back each time it
has run two game seconds: during play the log's `clock writes so far` rises about 13 a second
(13:49:58 727, 13:50:07 848), the clock between 0.50000 and 0.50004. (The steady 12:42 the probe
showed at 13:48-13:49 was a menu: 0 pairs, the camera not posed, the gate closed.) The game takes
the sun's direction from the sun object (`[+0x33C8BA0]`, its matrix `+0x150..+0x180`) at every
fit (`+0x653FAE`), and the far shadow tile cache marks all 256 tiles dirty whenever the sun's
direction moved more than 1e-4 in an axis from the one it kept (`+0x656254..+0x65629B`, `+0x90E220`
on `+0x1C8`, the kept direction `+0x1E0`). Two game seconds are 1.45e-4 rad of sun, so the saw
straddles that threshold. **sunshine.txt `still`** (with `hour`): the sun's override is pinned at
the held hour too, so the clock's steps no longer move the sun (the same override `sun 12` uses).
Log: `sunshine: sunshine.txt ON: the world's clock held at 12:00, the sun pinned there (still)`,
then `sunshine: sun: the game's sun override taken ...: still: ...`.

**The left eye's periodic flicker (the owner, 13:52-13:55) [the log].** The flicker of the soft
tree shadows in the left eye, every few seconds while moving, started after `history_cut=none`
(13:47:21); the session began at 13:45 with `history_cut=right` and the own-histories fix. In the
play windows since, no second render was skipped and no tick was without a pair (`skipped 0`,
`0 not a pair's left eye`), the noise was held on every read (`as the game's 0`), and FSR reset
neither eye; `tile_left=0` did not end it. With no cut, every pass that keeps a history the two
renders share (B13-cut: 2, 3, 5, 6, 8, 9, 12-17, 19-26, 29; the shadow filter `+0x643350` is a
suspect) reads in the left render what the right render wrote. And with `history_cut=right` the
canopy light was wrong although passes 4, 7, 11, 27-28 no longer saw the cut: of the readers
reached, 18 (the composite above) is the one on the canopy light's path.

**The left eye's flicker: found by the owner (13:57): `near game` ends it.** stereo_profile.txt
`near 3.75` (the split hook `+0x6541E2`) made the left eye's soft tree shadows flicker every few
seconds while walking; `near game` ended it completely. The game's own stabilisation of the near
cascades in the fit (`+0x653E50`, per cascade `+0x64AFB0`; it quantises with floorf/ceilf at
`+0x64BA42`/`+0x64BA9C` on the cascade's `+0x54`) is not yet made to follow the scaled splits [not
found in this pass]. **The shipped default is now `near game`** (ShippedDefaults.h,
StereoProfile.h); `near 3` and the rest stay words to try. The history_cut= steps below stay as
the next A/Bs for anything left.

### Headset test (5 minutes, under trees in the sun, walking)
0. stereo_profile.txt as shipped now (`near game`): no periodic flicker in either eye. Log
   `stereo profile: ... near cascades game (as the game makes them)`.
1. **`history_cut=right` and `cut_pass=1-17,19-29`** (every reader but the composite's): the left
   eye's flicker gone, and the canopy light still in both eyes? Log `B13-cut words: cut_pass=...`.
2. If the canopy light goes: add **`fog_composite=1`**. Log `ns-canopy 10 s: ... R right renders
   given the right eye's own` about the pairs.
3. If the flicker stays in 1: halve the list (`cut_pass=2,3,5,9`, then `6,8,12-17`, then
   `19-26,29`) and say which ends it.
4. **sunshine.txt: add a line `still`.** Walk 30 s: shadows steadier? Log `the sun pinned there`.
Send the log; the lines `B13-cut 10 s:`, `ns-canopy 10 s:`, `sunshine:`.

## B13-ship-flicker. The held sun pinned by default (2026-12-14, fix/ship-flicker)

The owner (16:20, ship candidate 0dc6087b): "Left eye shadow flickering at this location. Flicker
looks like the sun light map", then "Right eye also flickering". **The log [16:17:44-16:18:13, the
last play before the pause menu]:** sunshine.txt held the clock at 12:00 without `still`; `clock
writes so far` rose about 15 a second (1092 at 16:17:48, 1450 at 16:18:12), the clock read
0.50000..0.50004: the saw of B13-canopy, straddling the tile cache's 1e-4 test, so all 256 far
shadow tiles were marked dirty again and again and refreshed tile by tile, the left render the even
picks and the right the odd ones (the probe: `3.0 drawn 2/0, 3.1 drawn 0/2, ...`): each eye saw
another half-refreshed cache. Pairs ran 29-31 a second, none skipped; the cascade fits matched
(`0 with a fit that differed`). From 16:18:16 on the game was paused (GameMenu, 0 pairs), so the
`still` set at 16:19:32 was not yet seen in play.

**The fix:** `still` is now the default with `hour` (Sunshine.h `Settings::still = true`): the
sun's override pinned at the held hour, so the clock's write-backs no longer move the sun and the
tile cache is no longer dirtied. The override is given back whenever the world look's gate closes
(a cutscene, a load, a menu), as before; Mushin's night still takes it. `sun free` (sunshine.txt)
brings the old saw back for an A/B. Log: `sunshine: sunshine.txt ON: the world's clock held at
12:00, the sun pinned there (still)`, then in play `sunshine: sun: the game's sun override taken
...: still: the held clock's steps no longer move the sun`.

**Second step (the coordinator's timeline):** the flicker was reported on a fresh launch at
16:14, before `still`, and the 14:22 "clear" build predated the canopy merge (7f8abc7c). So:
- **The fog composite's mid hook (`+0x741D93`) is now made only while `fog_composite=1`** and taken
  out at `fog_composite=0` (it was always installed since 7f8abc7c, read-only with the word at 0).
  Log at start `ns-canopy places: the fog's composite ... found (hooked only while
  fog_composite=1)`; at each change `ns-canopy: the fog composite's hook (+0x741D93) made` /
  `taken out`. With the word at 0 there is no `ns-canopy 10 s:` line any more.
- **`still` keeps the sun's override through a load or a menu** (`KeepSunThroughGate`, the gate's
  `ClosedForLoad`): no more sun snaps from the held hour to the world's clock and back at each menu
  (16:20-16:23: 12:00 -> 13:30, 13:54, 14:00, 14:05). A cutscene, the title or the prologue still
  give it back. Log: `held back: ... (a load); the sun's override kept at the held hour`.
- **The weather request is kept through a load or a menu too** (fix/weather-through-menus,
  2026-12-16, `KeepWeatherThroughGate`). The owner, 12:20 and 13:00 (FG on): "road textures break",
  "the road and sky change". The 12:48 session's recording (bout359, t = 290 s, 12:52:55) shows the
  path near him glossy and wet, with puddles, under a clear sky, the same in both eyes: in the real
  images, so not frame generation (the made frames never reach the window). The log before it:
  `world look: CLOSED (a load)` at 12:48:40, 12:51:14, 12:51:26, 12:51:35, 12:52:50, 12:53:09 (the
  map and menus: neither play nor the menu camera is a "load"), each followed by `sunshine: weather:
  our Clear request N taken away: the game's weather picks its own again`, and the request asked
  again, blended, when play resumed. The game's own weather there was rain (the title's probe:
  `1 request(s) [prio 1 id 0 Thunder ...]`): every map or menu let it rain for its length, the
  wetness (the rain's puddles on the paths, `WETNESS_PUDDLE`) built up and dried only slowly after,
  and the sky changed with it. Now our request stays through a load or a menu, as the sun's
  override does; a cutscene, the title or the prologue still get the game's own weather. Log: `held
  back: ... (a load); the sun's override kept at the held hour (no sun snap); our weather request
  kept (no rain or wet roads from the game's own weather)`, and no `taken away` line at a menu.
  Mushin's storm still asks for Thunder at priority 100 (its rain and wet roads are its own).
- Note: sunshine.txt with no `hour` line is still `hour 12` (the default), so "no hour line" never
  meant a moving sun: the log says `the world's clock held at 12:00`. `hour off` lets it move.

## B13-popin. The tree tops' shadow flicker: `shadows 1` (2026-12-14, fix/ns-popin)

The owner (14:12-14:20), native stereo with the good setup and stereo_profile.txt `grass 4`,
`flowers 6`, `far 1.5`, `bushes 1.5`, `shadows 2`, `near game`, `lod 3`: "Native stereo still has
some pop-in", in the left eye, "like soft shadow pop-in", then "related to shadow shapes on the
ground from the tree tops". **Settled live (14:22): `shadows 1` instead of `2`: "clear now, looks
great".** `shadows` stretches the sun's last cascade (250 m at 1, 500 m at 2) on a map of the same
size, so its texels are twice as wide and cover four times the area; the leaf cards of the tree tops
in that cascade then shimmer as the cascade moves with the head. The profile's shipped default was
already `shadows 1`; the owner's file had 2. **Shipped now (StereoProfile.h, ShippedDefaults.h):
`grass 4`, `flowers 6`, `far 1.5`, `bushes 1.5`, `shadows 1`, `near game`, `lod 3`** (the owner's
setup with `shadows 1`).

**A lead left open (not built): the LOD scale is ours only part of each render [the log].**
`lod_scale=` (or the profile's `lod`) writes the camera's `+0x688`/`+0x68C`/`+0x690` at the
occlusion's hook (`+0x9E5ACC`, frame view), and the 10 s line counts 3 writes a render in every
window (14:10:23: 1776 writes for 592 renders; 14:11:23, a menu: 2160 for 720): the game puts its
own value back before every render. The foliage probe, read at another moment, saw both: 14:10:15
`LOD scales 1.055 0.469 1.055`, 14:10:20 `3.164 1.406 3.164`. So any reader that runs before frame
view's occlusion hook in a render (the shadow manager's `+0x641E89` reads `+0x690` through
`+0x806150`; the grass's `+0x806160` readers) can see x1 in one render and x3 in another. The
writer is most likely the camera's settings callback `+0x808C90` (its only writes; handed out by
the constructor at `+0x801C15` as a watcher at camera `+0x790`); what calls it each render was not
found. The fix, if pop-in at the LOD boundaries remains: a mid hook at its end (`+0x808DCC`, `rbx`
the camera) that multiplies there for the main camera, so every reader sees one scale; the
occlusion hook's write stays as the backstop (its writes then drop to about 0). The probe line
`ns-right-radius 10 s:` already shows the shadow views' proxy items differing between the renders
(14:10:23: flags 0x2 left 509, right 516 a tick, 244 of 296 ticks differ), which fits it [not
verified: its counts go by the render flag at the time a job ran].

### Headset test (2 minutes, under trees in the sun, walking)
1. stereo_profile.txt as shipped (`shadows 1`): the tree tops' shadows on the ground steady in both
   eyes. Log `stereo profile: IN FORCE ... grass 4.00, flowers 6.00, ... sun shadows x1.00, near
   cascades game ...`.
2. A/B: `shadows 2` for 20 s (the flicker should come back), then `shadows 1` again.
3. If pop-in at a distance is left (objects or grass switching detail): `lod 1` for 20 s. If that
   ends it, the open lead above is the next fix.

## ns-soft-shadows. Soft shadows that move with the headset (2026-12-15, `noise_hold=` gated, `ss_shadows=`; fix/ns-soft-shadows)

The owner (2026-12-15 ~09:15, native stereo, FSR 4 per eye): "Building and environment soft
shadows can move with the headset in different places: off distant mountains, at right angles on
buildings, and at tips." **Not tried in the headset.**

**The log of 08:56-09:17.** `B13 words: noise_hold=shadows` (the launcher's words since
2026-12-14 write `noise_hold=1`), `held reads ~2000 shared, ~2000 sun's shadow mask` every 10 s
while pairs run; `upscale: FSR ... each eye its own FSR context (upscale.txt fsr per_eye)`, `fsr per
eye: the right eye's context made ... each eye its own history`. Sun cascades: `0 with a fit that
differed from the left eye's` in every line, `shadow frame left`. The game's registry (read
2026-12-15): AmbientOcclusionQuality 4 (HBAO+: the launcher's VR value took), ScreenSpaceShadows 3,
AA 5 (FSR native AA). The SSAO's per-eye history lines (`own histories ... SSAO 1`) only say its
readers are hooked; with HBAO+ that pass does not run.

**Root cause, best evidence: `noise_hold` held with FSR per eye [log + static].** B13 says it
outright: the held noise is for SMAA (no history); "with a temporal AA per eye ... leave the word
out". The defaults of 2026-12-14 baked `noise_hold=1` in and switched the anti-aliasing to FSR per
eye the same day. The held value is one fixed rotation of the soft shadows' samples (the sun's
mask `+0x6501BF`, constants +0x220) and of the shadow filter's and the lighting's (`+0x638820`)
for every pixel: the dither is fixed to the screen. FSR carries its history in the world by the
motion vectors, and the game counts on the rotation turning every frame so that history averages
it into a smooth penumbra. Held, each new frame adds the same screen-fixed grain; where FSR throws
its history away (depth edges: a ridge against the sky, a building's corner, the tips of leaves and
roofs; and the wide penumbrae of a distant mountain's shadow) only that grain is left, and it stays
on the screen while the world turns: soft shadows that move with the head, at exactly those places.

**The fix:** `noise_hold=1` / `shadows` / `all` now hold only while no eye keeps a temporal
history of its own: with FSR per eye (`SetPerEyeUpscale`, the twin made) the game's own turning
sequence runs. With SMAA they hold as before. `noise_hold=always` (and `always_all`) is the old
hold whatever the anti-aliasing: the A/B. The launcher's words are unchanged (`noise_hold=1`), so
the owner's file needs no edit.

**The other candidate: the game's screen-space shadows [static].** ScreenSpaceShadows (registered
at `+0x460F6E`, field 0x98) is read through the graphics settings `+0x1A07108` by `+0x4D4E90`
(`[+0x1A4] != 0`). `+0x64CC00` asks it (and two engine bytes); its only caller, the render step
`+0x611340`, then calls the pass `+0x652010` or clears its target (pool texture 0x1F) to white,
the game's own Off. The pass takes the sun's direction (`[+0x33C8BA0]+0x150`) times the main
camera's relative view-projection `+0x430`, a screen-space light position, and builds up to four
compute dispatches that march the render's own depth toward it (a dispatch list of 64 or 256
wide waves): per pixel, no history and no frame noise. So it is per eye already (each render's
camera and depth; with `eye_frustum=0` the relative VP is even the same matrix in both), but it
is screen-space by nature: an occluder off one eye's screen or hidden behind an edge casts nothing,
so at depth edges the two eyes' contact shadows differ and slide as the head moves. Nothing to
make per eye; `ss_shadows=0` drops it while pairs run (the check's answer made "no" at
`+0x611361`, so the game takes its own Off path; the sun's maps still shadow everything). Last
resort only, if the A/B shows it.

**The AO [static, B13-cut].** HBAO+ (`+0x60C0E0`) is given the main camera and reads the render's
own depth; no history: not a suspect. **The sun's tile cache** (view kind 3, the shadows beyond the
cascades: the distant mountains) refreshes one tile per render, the eyes in turn (B13-shared-
shadows): `tile_left=1` (built, never tried) is the third A/B word for "off distant mountains".

**Log:** at start `sync stereo: ns-soft-shadows places: the screen-space shadows (...) found and
hooked ...` and `ns-soft-shadows: the game's settings at start: AmbientOcclusionQuality 4 (HBAO+
(no history)), ScreenSpaceShadows 3 (drawn in each render, no history) ...`; when FSR per eye
starts `ns-soft-shadows: FSR per eye on: noise_hold=shadows leaves the soft shadows' noise to the
game now ...`; at each change `B13 words: noise_hold=shadows (...; FSR per eye runs now: NOT held
...)` and `ns-soft-shadows words: ss_shadows=N (...)`; every 10 s `B13 10 s: noise_hold=...: held
reads 0 shared, 0 sun's shadow mask, 0 fog; ... as the game's (FSR per eye) N` (N large), and with
`ss_shadows=0` `ns-soft-shadows 10 s: ss_shadows=0: the screen-space shadows dropped in N renders`.

`stereo_artifacts_selftest`: the words (`always`, `always_all`, `ss_shadows`), `HoldNow`, the
check's answer, the AO names, and the screen-space shadows' places on the pinned exe (each of
eight bytes changed: refused).

### Headset test (a sunny village, 3 minutes)

Stand near a building with a sharp corner, a distant mountain ridge in view; turn the head slowly
left and right.
1. As installed (`noise_hold=1`, now not held with FSR per eye): do the soft edges at the corner,
   the ridge and the roof tips stay put in the world?
2. Add `noise_hold=always` live (the old hold): do they move with the head again? Back to
   `noise_hold=1`.
3. If edges still slide at corners/tips: add `ss_shadows=0` live: gone? (the contact shadows then
   come from the sun's maps only.)
4. If only the distant mountain's shadow still moves: add `tile_left=1`.

## Far flicker: FG or LOD, 2026-12-15 (`lod_at=`, `real_only=`, `lod` up to 8; branch research/far-flicker)

The owner, 2026-12-15: "Research if the remaining flicker is frame-gen related on distant objects,
or if we need to increase the scale of render distance." Earlier that day: dense flower fields and
the tips of fence logs far away flickered; `lod 3` -> `lod 4` (stereo_profile.txt) made it better.
Setup: native stereo, FSR 4 per eye, stereo_profile.txt `grass 4, flowers 2, far 1.5, bushes 1.5,
shadows 1, near game, lod 4`, native_stereo.txt `lod_eye=right noise_hold=1 ss_shadows=0`.

### 1. Frame generation is not running, so it is not what flickers now [log]

Every log of the day (tsushimavr.8.log down to tsushimavr.log, 07:48-13:21):

| Session | lod | The game's frame generation |
|---|---|---|
| 07:48 | 3 | not made (`the game's frame-generation context was not seen made`) |
| 08:03 | 3 | ON, per eye: 2399 / 2397 made frames (left / right) in 100 s |
| 08:22-08:33 | 4 | ON, per eye: made in 30 of 67 windows of 10 s (6464 / 6424) |
| 08:56, 09:44, 10:23, 11:38, 11:59, 12:42, 13:17 | 4 | **not made**: no FG context and no FG swapchain all session |

Since 08:56 the game never made its frame-generation context, and its proxy swapchain was not made
either. That is how the game behaves when FrameGen is off in its settings. The launcher writes
`FrameGen 0` in VR: commit 21977a06a ("VR frame generation not offered for v0.3.3"),
`gameFgPerEye = false && ...` in src/launcher/Launcher.cpp. So **all the flicker since 08:56
happened with frame generation off.** Each eye ran 26-34 real frames a second (`second render 10
s:`, 32.5 on average), and the headset showed each real image for about three of its 90 Hz frames.

In principle, FG can make thin, distant detail shimmer. FSR 3.1's frame interpolation builds the
made frame from the game's motion vectors and its own optical flow. Sub-pixel detail has neither a
stable flow nor a reactive or UI mask, so a made frame can lose or double a fence tip that the
real frames have (AMD, FidelityFX frame interpolation, in Sources). That would show only in the
made frames, between the real ones. It may have added to what the owner saw at 08:03-08:33, but
FG is not what is left.

**A/B: `real_only=` (game_fg.txt, live within a second, while the game's FG runs).** `real_only=1`
(or `both`) keeps the made frames made, so the GPU work stays the same, but each eye shows only
its real images. `left` and `right` hold them back in one eye. `0` (or no line) shows them as
before. One eye with made frames and one without is uneven for that one headset frame, so use
`left` or `right` only to compare the two eyes side by side. FG must first run at all: with the
launcher's `FrameGen 0`, turn frame generation on in the game's own graphics menu after launch.
The log says `game fg: the game's frame generation is ON: per eye in VR` when it does.

### 2. LOD: our scale reaches some readers only partway through a render [log + static]

**What the log shows.** `B12-F 10 s: ... lod_scale=4.00: +0x688 1.055 -> 4.219, ... 2058 writes`
in a window with 343 pairs: 6 writes a pair, so 3 scales in each of the 2 renders. `ApplyScale`
writes only when the value is no longer the one it wrote. So **before every render the game had
written its own scale back.** This holds in every session since lod 4 (12:42: 1722-2064 writes
per 10 s at 26-34 pairs/s).

**Where it comes from [static].** The game has one writer: `+0x808C90`. Its only reference is the
camera constructor's `lea` at `+0x801C15` (no call, no pointer elsewhere). B12-F read it as "when
the graphics settings change", but FoliageLayers.h already notes that one of its inputs (the
environment's LOD_ADJUST) is blended by the world volumes as Jin moves, and `bushes` writes it.
Whatever fires the callback, the log shows that it runs once per render.

Our scale is written at the occlusion's camera (`+0x9E5ACC` / `+0x9E5C3E`), partway through the
render. **A reader before that point sees the game's own 1.055, and a reader after it sees our
4.22, inside the same render.** The readers are `+0x809FE0` / `+0x80A020` (the proxy walk's range
vector; also `+0x784B00`, `+0x58C8AE`, `+0x9DA283`, `+0x9E6432` in the occlusion job), `+0x806160`
(the grass and the passes at `+0x625154`, `+0x627860`, `+0x6289FD`, `+0x633B30`) and `+0x806150`
(`+0x612224`, `+0x641E89`, `+0x74F846`). Statically we do not know which of them run before the
occlusion. The occlusion job's own reads run on job threads, which could see either value
depending on timing. Two passes that choose an object's detail at distances a quarter apart draw
it differently (one pass has the detailed mesh, the other the proxy or nothing), and that is a
flicker at the boundary. If the order changes from frame to frame, it comes and goes [guess: the
probe below says whether it happens].

**`lod_at=write`** (native_stereo.txt, live; the default since 2026-12-16, see "Pop-in at every
distance"; `lod_at=occlusion` the old behaviour). It applies lod_scale= at the callback's single exit, `+0x808DCC` (`movaps xmm6,
[rsp+0x30]`, after the three stores and their 0.05 clamps; rbx is the camera, the main camera only).
From then on every reader in the render sees our value. The occlusion's hook then finds its own
value and writes nothing. The callback's own `+0x690 = f() * +0x688 * g` still uses the game's
+0x688, as before, and +0x690 is then scaled by x like the others, so the three keep the same
ratio as under `occlusion`. The bytes are checked in the exe file (`CheckFarLod`). If they are not
found, `occlusion` stays.

**The probe** (always on, read-only). The callback's end counts its runs on the main camera, how
many of them ran on the occlusion hook's thread, and how many got our scale there. The two range
readers (`+0x809FEF`, `+0x80A02F`: the `divss` of +0x688 and +0x68C, rax the camera) count what
they saw: ours, the game's own, or something else. With `lod_at=occlusion`, any count under "the
game's" is a reader that saw the unscaled value in a render where our scale was meant to apply.

**Why lod 3 -> 4 helped (our reading).** Every LOD switch and fade ring moves farther out by a
factor of 4/3, where an object covers fewer pixels, so its pop is smaller. That points at LOD
transitions (the proxy walk's fades, B12-B.4, and the mesh LOD switches), not the draw-distance
end, as the source of the flicker. **The per-eye choice is not what differs:** `lod_eye=right` gives
both renders one occlusion verdict (`B12-F 10 s: ... left 343 right 343 ..., 0 pair renders
without it`), and the ranges and fades come from the left eye's origin in both renders (B13-radius).

**Beyond 4.** The game clamps each scale only from below (at least 0.05, `+0x808DA0`). The grass's
own reads clamp +0x688 to 2 (FoliageLayers.h), and the grass hooks take the scale back out, so
above 4 only meshes, proxies and the passes' distances move out. The flat game runs at 2.25. In
the headset the game's own value is 1.055, because its FOV term (0.9 / 1.92 = 0.469) treats the
wide view as low detail per object, although the headset has about as many pixels per radian as
the flat game. So `lod 4` (4.22) is 1.9x the flat game's, and `lod 8` would be 3.75x. **`lod_scale=`
and stereo_profile.txt's `lod` now go up to 8** (they stopped at 4). The default is unchanged. It
costs GPU and CPU time: more detailed meshes far away in both eyes, and possibly streaming. Try
5, then 6, and keep the headset's rate: if `second render 10 s:` pairs/s drops, step back.

**`far` (1.5)** is the grass's far end only (21000 cm x 1.5 = 315 m, where grass tiles stop being
drawn). It is not the flower heads and not the meshes, so raising it does not help the fence tips.
The flower heads use `flowers` (the second shader range, 5-25 m, x2 under native stereo and x6 with
alternate eyes; 6 made the flower shadows flicker). Past about 50 m they fade at sub-pixel size. If
the flower fields still flicker, try `flowers 4`.

### 3. Other causes

- **FSR's inputs.** In both eyes, the `fsr per eye: masks 10 s:` line shows `reactive 0,
  transparency+composition 0`: the game sends FSR no masks at all, not even in flat play. The
  render size is 1792x1920 -> 2688x2880, a 1.5x upscale (Quality), although the menu line says
  "native AA". A fence tip or a flower head thinner than a render pixel lands on a different sample
  under each jitter, and the history settles it over many frames. At 26-34 frames a second per eye
  that takes about 0.3-0.5 s, and head motion keeps disturbing it: that is shimmer. Native AA (1x)
  is the strongest fix, but it costs 2.25x the pixels.
- **Double sharpening.** FSR's own RCAS runs at the game's 0.60 (`the game's sharpening on 0.60`),
  and then the mod's blit sharpens again with `sharpen 0.30` (upscale.txt). Sharpening makes the
  difference between two jittered frames on a thin edge larger. A/B: `game_sharpen 0` (live), then
  `sharpen 0`.
- **Mip bias.** FSR wants a texture LOD bias of log2(render / display) - 1 (AMD, in Sources). The
  game sets its own for the same 1.5x ratio as flat Quality [guess, not read]. There is no word for
  it, and it is not the first suspect.
- **FG on a low real rate.** Made frames add no new samples, so FG cannot help the history, but it
  does not hurt it either: FSR's history is updated by the real frames only.

### Town windows (the owner, 13:38: "Also check window flicker occurring in town")

The session from 13:29, in town 13:32-13:35. The game's frame generation was **not running** (`the
game's frame-generation context was not seen made`), so FG is not the cause here either. Each eye
ran 31-34 frames a second while pairs ran. In both eyes the `masks 10 s:` line shows `reactive 0,
transparency+composition 0`, with FSR's sharpening at 0.60 plus the mod's 0.30. `history_eyes=1`
gave every right render its own TAA and screen-effect targets (`0 swaps that FAULTED`), and the
fog had its own textures per eye. So there is no per-eye history mix-up in the pairs.

The candidates, most likely first:
1. **The shoji lattice is alpha-tested, sub-pixel detail**, the same family as the fence tips. At
   a few metres a lattice bar is about one render pixel wide at 1792x1920. It lands on different
   samples under each jitter, and the two sharpenings raise the contrast between frames. A/B:
   upscale.txt `game_sharpen 0`, then `sharpen 0`.
2. **Translucent or glowing paper with no reactive mask.** FSR has no mask that tells it to trust
   the history less there, so lit paper that changes (lamp flicker, or the light behind it
   through the lattice) can smear or pulse. There is no word for this: the game sends no mask
   [static: none of its dispatches carries one]. If 1 does not change it, it points here.
3. **Windows switching LOD on the buildings** (a flat card far away, the lattice mesh near). This
   comes and goes at a set distance as you walk. A/B: native_stereo.txt `lod_at=write`, then
   stereo_profile.txt `lod 6`.
4. **Ticks without a pair.** In town there were bursts of `WARNING: N of M 3D ticks ... had no
   pair (the camera not posed: a menu, the pause screen or a cutscene)`: 13:32:10, 13:33:10,
   13:34:01, 13:34:11 and 13:34:53 (talking, menus). During those, the one FSR history takes the
   eyes one after the other. Flicker that shows only right after a dialogue or menu, and settles
   within a second, is this, not the windows.
SSR on the windows is not ruled in or out by the log (no SSR line) [guess].

### The most likely cause, by the evidence

1. **LOD transitions at distance** (fades and mesh switches), made worse by the scale reaching some
   readers only partway through a render. Lod 3 -> 4 helped, and the scale is rewritten every
   render (6 writes a pair). `lod_at=write` and the probe answer this.
2. **Sub-pixel shimmer under Quality FSR at ~32 fps per eye, with two sharpenings.** This fits the
   fence tips and flower heads. `game_sharpen 0` and `sharpen 0` answer it.
3. **Frame generation: ruled out for what is left.** It has not run since 08:56 (the launcher
   writes `FrameGen 0`), and the flicker remained.

**The 10 s line** (with the B12-F line): `sync stereo: far flicker 10 s: frame gen: the game's
<runs per eye | is not running ...>, <made frames recorded | nothing made>; made pairs shown left
L right R, held back by real_only=<none|both|left|right> left l right r | LOD: lod_scale xS (from)
applied at <occlusion|write>: the game's callback ran C on the main camera (T on the occlusion's
thread, W given our scale there), O on others; F of M renders found the game's own scale at the
occlusion; range reads (+0x688) ours a, the game's b, other c; (+0x68C) ...; +0x688 base ->
applied | profile in force: far, flowers, bushes, grass | FSR: game_sharpen ..., the mod's sharpen
...`. At start: `sync stereo: far flicker: the LOD scales' callback end (+0x808DCC) and the range
reads (...) found and hooked`. At each change: `sync stereo: far flicker words: lod_at=...` and
`game fg: real_only=...`.

`stereo_geometry_selftest` covers `lod_at=` (default, write/game, back, unknown value, no file),
the clamp at 8, AtWrite with NextScale (the occlusion leaves our value, a live change, scale 1),
Seen, and CheckFarLod on a made image (another callback end refused, another reader refused) and on
the pinned exe. `game_fg_selftest` covers `real_only=`, and `stereo_profile_selftest` covers
`lod 6` (accepted) and `lod 9` (refused).

### Headset test (5 minutes, standing still, a flower field or fence 30-100 m away)

Look at the same distant spot each time, and change one word at a time (each file is read again
within a second).
1. **As now**, 1 minute. Note the flicker. Log `far flicker 10 s:`: `F of M renders found the
   game's own scale` (expected: F about M), and `range reads (+0x688) ... the game's b` (b > 0
   means a reader saw 1.055 instead of 4.22).
2. **native_stereo.txt: add `lod_at=write`.** Is the far flicker less? Log: `F` near 0, `W` about
   `C`, `the game's b` 0.
3. **stereo_profile.txt `lod 6`** (with `lod_at=write`). Do the pops move farther out or fade?
   Check `second render 10 s:` pairs/s against step 1. If it falls, go back to `lod 5` or `lod 4`.
4. **upscale.txt: add `game_sharpen 0`**, then also `sharpen 0`. Is the edge shimmer less?
5. **Flower fields only:** stereo_profile.txt `flowers 4`.
5b. **In town, at the windows** (stand 3-10 m from a shoji wall and turn slowly): `game_sharpen 0`,
   then `sharpen 0` (the lattice). If the flicker is still there, walk toward and away from a house
   with `lod_at=write` and then `lod 6` (window LOD). Note whether it happens only just after a
   dialogue or menu (the `had no pair` warning).
6. **FG (optional):** turn frame generation on in the game's graphics menu. Then add
   `real_only=1` to game_fg.txt and remove it again. If the flicker is there only without
   `real_only=1`, the made frames cause it. Log: `made pairs shown` vs `held back`.

## Pop-in at every distance, 2026-12-16 (`lod_steady=`, `lod_at=write` the default, both eyes' scales pinned; branch fix/fg-pingpong-all)

The owner, 2026-12-16 08:40 and 08:55 (FG per eye): "pop-in of far (~100 m) buildings and their
soft shadows, and pop-in at medium (~50 m)", then "also close, at about 10 m, and extremely far, at
about 500 to 1,000 m".

**What the log shows (08:28-08:32 and 08:37-08:40, lod 4).** The game's own LOD scale moves while
pairs run: `B12-F 10 s: ... +0x688 1.055 -> 4.219` at 08:38:03, `1.572 -> 6.289` at 08:38:13, then
`1.582`; 08:29-08:30: 1.055, 1.115, 1.079, 1.580, 1.566. The foliage probe in between reads LOD
scales 4.22, 4.27, 4.30, 5.60, 6.32, 6.16, 5.42: a blend, not a step. That value is the FOV term
(0.469 in the headset) times the world volumes' LOD_ADJUST (2.25 in the open, 3.37 here; FoliageLayers.h),
blended as Jin walks. Every LOD distance (meshes, proxies, the far proxies and the passes'
distances) grows and shrinks with it, so while it blends down every band moves in at once by up to
a third: a switch to lower detail at 10 m and at 1000 m alike, the buildings' shadows switching
with them [guess: their shadow-casting LOD follows the same scale]. On every range reader the probe counted, the scale was
ours (`range reads (+0x688) ours 1.3-1.9 million, the game's 0`), and `lod_eye=right` gave both
renders one occlusion verdict (`left 379 right 379 ..., 0 pair renders without it`).

**Per band, against the three readings asked:**

| Band | (a) a real LOD switch the game makes too | (b) the eyes disagree | (c) our scale applied late |
|---|---|---|---|
| ~10 m (props, small meshes; grass morph, flower range) | yes: mesh LODs follow the moving scale; the grass ring and far end too (they read +0x688); the flower range does not (the shader's own distance) | the scale could differ between the left and right render of a tick (each render rewrites it); now pinned. Occlusion: one verdict (`lod_eye=right`) | not seen on the counted readers; `lod_at=write` closes the rest |
| ~50 m, ~100 m (buildings and their shadows) | yes, the same scale | as above | as above |
| 500-1000 m (far proxies, distant tiles) | yes, the same scale (the far proxies' range reads are the counted `+0x809FEF/+0x80A02F`) | as above | as above |

FG does not make a pop: each eye's made frame interpolates between that eye's own two real images,
so a switch between two ticks becomes a one-frame cross-fade (softer, not new). The pops also
happen while FG is held off (the `far flicker 10 s:` lines alternate "runs per eye" and "held off").

**The fixes (all on by default, live in native_stereo.txt):**
- **`lod_steady=1`**: while pairs run, the game's own scale is held at the highest it wrote since
  they began (never above the flat game's 2.25, so the cost stays bounded), and our `lod` multiplies
  that. The distances only ever move out while playing; a pause, menu or cutscene starts it over.
  `lod_steady=0` gives the game's moving value. The 10 s line says how many renders were held up.
- **`lod_at=write`** is now the default: the scale is applied where the game writes it, so every
  reader in a render sees one value, also any reader before the occlusion. It costs one hook per
  render that was already installed for the probe. `lod_at=occlusion` is the old way.
- **Both eyes alike**: the right render of a pair tick gets the scales the left render of the same
  tick got (`PinToLeft`), so the two eyes choose every LOD the same, with `lod_at` either way.

**Values to try (not changed in the shipped files).** `lod 4` (the owner's file) is 1.9x the flat
game's distances with the base at 1.055, and with `lod_steady=1` up to 2.8x where the base reached
1.58. If pops remain at a band after this: `lod 5`, then `lod 6`, watching `second render 10 s:`
pairs/s (30/s per eye at 08:29-08:30). `far` is the grass's far end only (315 m at 1.5), not the
buildings: leave it. A pop only when turning the head past a wall or a corner, at any distance, is
the occlusion's one-tick-old depth (both eyes test the last right render's depth): A/B with
`occlusion_off=1` (more GPU), which this change does not touch.

**Logs.** At each change: `sync stereo: LOD words: lod_steady=1 (...)` and `sync stereo: far
flicker words: lod_at=write (...)`. Every 10 s, in `sync stereo: far flicker 10 s:`: `+0x688 a
(lod_steady=1: scaled from b, the game's own held up in N renders) -> c; right renders given the
left render's scales P (their own differed in D: the eyes' LOD would have been apart)`.
`stereo_geometry_selftest` covers the words (lod_at write by default, lod_steady), Steady (taken,
held up, started over, the 2.25 cap, off), NextScale and AtWrite with it, and PinToLeft.

## One set of radii, 2026-12-16 (the grass's clamp, the ride tune held off, `near 1`, `lod 6`; branch fix/qa-lod-shadows)

The owner, 10:16-10:35 (native stereo, `lod 6` live, lod_steady=1, lod_at=write): pop-in "a bit
better" but still at ~10 m, 50-100 m and 500+ m; "a sharp transition of sharp shadows right into
blurry shadows"; "distinct PATCHES of grass are not rendering"; "it's like we have CONFLICTING
radii on draw distance and details". Evidence: tsushimavr.log 09:53-10:19 (kept as
tsushimavr.1.log), bout354 parts 2, 4 and 10.

### 1. The missing grass patches: the ride tune drew the grass in [log + static]

- **Not lod 6, not a cap, not occlusion.** lod 4 -> 6 changed no grass distance: `foliage: probe`
  at 10:15:59 (lod 6) says ring 66.7 m, far end 420 m, as at lod 4 (09:55-10:09). The tile census
  never found a tile missing (`tiles: 1621 listed, 1216 looked at, 1216 loaded, 0 not loaded`), and
  no caster or proxy count sat at a ceiling (`ns-right-radius 10 s:` casters 1279-4484 in the last
  cascade, proxies 300-1206, all moving freely).
- **What changed at 10:16:13 was the first ride of the session.** `foliage: layer far scale 1.50
  -> 2.00` and `bushes 1.50 -> 2.25` (the ride tune at 4 m/s), and the ride probe shows the grass
  going IN: `s 6.329 ... ring 66.7 m, far end 420 m` -> `s 9.493 ... ring 44.4 m, far end 372 m`
  (10:16:13-10:16:29), and out again when the horse stopped (10:16:42, 10:18:34).
- **Why [static]:** both grass passes clamp the view's scale to 0..2 (`minps` at `+0x79882C` in the
  tile pass, `+0x79A09C` in the draw pass, the constant 2.0). Under native stereo `+0x688` is
  lod x the game's, 4..9, so the grass always sees 2: the bushes layer's share is already gone.
  FoliageLayers.h then took bushes out of that 2 again (`s * far / bushes`, `s * grass / bushes`).
  Raising bushes for the ride (1.5 -> 2.25) therefore drew the detailed ring in by 22 m and the far
  end in by 48 m over 3 s, rows of tiles at once, and back at each change of pace.
- **The log's "flowers end 16.9 m" was wrong.** `Measure` passed the unclamped s (4.2-9.5) to
  `AlignFactor`, which refuses s over 4 and returns 1. The draw hook gets the clamped 2, so the
  flowers really ended at 66.7 m (44.4 m riding).

**Fix (FoliageLayers.h `GrassBase`):** the grass's scale without the bushes' share is
`min(raw / bushes, 2)`, `raw` the view's unclamped `+0x688`, read in the tile hook through
`[[r13] + 0x6E8] + 0x688` (the pass's own path, `+0x7987D1`/`+0x7987E5`/`+0x806160`) and in the
draw hook from the view at `[rbp-0x60]`. When raw does not agree with the clamped register (another
view, not read) the old rule stays. Under 2 (alternate eyes: s 0.703) nothing changes. Under native
stereo the words now mean plain distances: **ring = 25 m x grass, flowers end = 50 m x flowers, far
end = 420 m x far**, whatever bushes is. foliage_layers_selftest covers it (the 10:16 ride: ring and
far end held; no raw: the old rule; the log's 16.9 m gone).

**The ride tune is held off while the profile is in force** (CameraProbe.cpp, the foliage block).
Its `bushes x1.5` on top of `lod 6` took every mesh band (and their shadow casters, below) from
6.3 to 9.5 at each start and back at each stop: the "conflicting radii". Those were also the
session's dearest windows (10:16:20-10:16:40: 22.0-22.3 pairs/s, the GPU 22.0-23.4 ms an image).
Log: `foliage: ride: the riding distances held off: native stereo's profile is in force (one set of
distances, walking or riding)`; the ride probe then says `tune off` in the saddle. Alternate eyes
keep the tune as before.

### 2. The sharp-to-blurry line: the headset's near cascades [static, as B13-profile]

With `near game` the headset's splits are 4.3 and 14.1 m (`stereo profile: 10 s: near game: ... the
game's splits 4.3, 14.1, 0.0 m`), then the last cascade runs to the sun's 200 m. The last cascade
is 14 times the second's size, so at 14 m the shadows go from sharp to blurry in one step, and the
grass's small casters stop there. The flat game's splits are 9.1 and 30 m (a 6.7x step). No blend
band between cascades was found: the shadow filter's only distance constants (`+0x643350`, `+0x220`
scale and `+0x224` offset) fade the last cascade's end, not a split; the game's two other split
rules (`+0x654160`: x0.64 and x1.97 by a setting) move splits, not a blend. So the line is moved and
the step made smaller: **`near 1`**, the flat game's 9.1 and 30 m, the splits the game's art and
stabilisation are made for. The sharpest cascade's texels are about 2x the headset's own (9.1 m
instead of 4.3 m on the same map). `near 3.75` once made the left eye's soft tree shadows flicker
(2026-12-14 13:57, before the sun was pinned by `still`); if that comes back, `near game` is the
way back, and `near 2` (18 m, 60 m) the next step out. Cost not measured yet (the first two
cascades cover about 4.4x their area; the ride tune's hold-off frees more than that on horseback).

### 3. Do the shadow casters have their own LOD? No [static + log]

The shadow manager's caster test (`+0x641E89`) reads `+0x690` (`+0x806150`: `[view+0x6E8]+0x690`).
The game makes `+0x690` from `+0x688` in the same callback (`+0x808D88`), and `lod_at=write`
scales all three alike: `B12-F 10 s: ... +0x688 1.338 -> 8.015, +0x68C 0.469 -> 2.813, +0x690
1.338 -> 8.015`. So meshes and their sun-shadow casters switch at the same radius. Shadows can still
end apart from their meshes at the sun's distance (200 m): beyond it the far tile cache (view 3)
carries the shadows, refreshed tile by tile.

### The radii now (native stereo, the shipped stereo_profile.txt)

`s` below is the main camera's `+0x688`. In the headset the game's own is 0.703 (the quality row
1.5 x the FOV term 0.469); bushes 1.5 makes it 1.055; flat play is 1.5 (2.25 with bushes 1.5).

| Radius | The game's in the headset | The flat game's | Our factor | Now | Before (10:16, owner's file) |
|---|---|---|---|---|---|
| Meshes' LOD switches (and their shadow casters, `+0x690`) | s 0.703 | s 1.5 | bushes 1.5 x lod 6 | s 6.33 (2.8x the flat game's 2.25; held up by lod_steady) | 6.33 walking, 9.5 riding |
| Grass detailed ring (15 -> 7-point blades, whole tiles) | 8.8 m | 18.8 m | 25 m x grass 2.7 | 67.5 m | 66.7 m walking, 44.4 m riding |
| Grass morph end | 4.2 m | 12.5 m | aligned to the ring | 67.5 m | as the ring |
| Flowers (second range) | 1.7-8.5 m | 5-25 m | 50 m x flowers 1.35 | 13.5-67.5 m | 66.7 m (logged as 16.9), 44.4 riding |
| Grass far end (tiles not drawn) | 148 m | 315 m | 420 m x far 1 | 420 m | 420 m walking, 372 m riding |
| Sun cascade 1 (sharp) | 4.3 m | 9.1 m | near 1 | 9.1 m | 4.3 m |
| Sun cascade 2 | 14.1 m | 30 m | near 1 | 30 m | 14.1 m |
| Sun shadows' end (last cascade) | 200 m | 200 m | shadows 1 | 200 m | 200 m |
| Past the sun's end | far shadow tile cache | | | as the game | as the game |

The order is details inside their parents: flowers and detailed blades end together (67.5 m)
inside the grass's far end (420 m); meshes and their casters share one scale; the sharp cascades
(9.1, 30 m) sit inside the sun's 200 m. The one detail past its shadows is the detailed blades from
30 to 67.5 m (their tiny shadows are drawn only in the near cascades), as in flat play past 30 m.
Nothing moves with the horse's pace any more, and nothing but lod_steady's hold moves at all.

**Shipped `stereo_profile.txt`:** `grass 2.7, flowers 1.35, far 1, bushes 1.5, shadows 1, near 1,
lod 6`. An installed file with the old words (`grass 4, flowers 2, far 1.5`) now gives 100 m,
100 m and 630 m under native stereo: replace it with the shipped one.

**Cost (the 09:53-10:19 session, GPU-bound, 90 Hz headset loop held by FG at 84-90/s):** lod 4
on foot 22.1-28.8 pairs/s, the GPU 16.8-23.0 ms an image; lod 6 on foot 23.4-26.0 pairs/s, 18.0-22.0
ms (10:16:10, 10:18:51); lod 6 riding (s 9.5) 22.0-22.3 pairs/s, 22.0-23.4 ms, the session's top.
With the ride tune held off, riding costs what walking does. `near 1`: not measured.

### Headset test (5 minutes, sun, open grass with a field of flowers, then on the horse)

1. Deploy; the shipped stereo_profile.txt (`grass 2.7 ... near 1, lod 6`). Log: `stereo profile:
   IN FORCE ... near cascades x1.00 (sharp to 9.1 m, next to 30 m), lod 6.00`; `stereo profile: 10
   s: near x1.00: ... -> 9.1, 30.0, 0.0 m`.
2. Stand still, look at the ground 5-40 m ahead: the sharp-to-blurry line should be ~30 m out,
   softer. Any periodic shadow flicker? If yes: `near game` (and tell).
3. Ride at a gallop and stop, several times: no rows of grass going and coming at 40-70 m or far
   away, no band of meshes popping at each start. Log: `foliage: ride: the riding distances held
   off`, ride probe `tune off` with `ring 67.5 m, flowers end 67.5 m, far end 420 m` throughout.
4. Check `sync stereo: B13 10 s: ... pairs/s` and `the GPU took X ms a left image` against 22-29
   pairs/s and 17-23 ms; `xr refresh: 10 s: the loop ran` 84-90.

## Sources

- AMD GPUOpen, FidelityFX Super Resolution 3 (upscaling): reactive and transparency-and-composition
  masks, RCAS sharpening, texture mip bias log2(render / display) - 1:
  https://gpuopen.com/manuals/fidelityfx_sdk/techniques/super-resolution-upscaler/
- AMD GPUOpen, FidelityFX frame interpolation (FSR 3.1 frame generation): optical flow plus game
  motion vectors, the UI and HUD-less inputs:
  https://gpuopen.com/manuals/fidelityfx_sdk/techniques/frame-interpolation/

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

## Defaults, 2026-12-14

The owner, after a headset session (about 14:00): native stereo "looks good", "bake it in". The
tested setup is now what the launcher and the shipped defaults give:

- **`native_stereo.txt`**: both Graphics-page picks ("On" and "On, alternating eyes if it
  fails"; `on` / `on fallback`) write `own_streams=1 own_light=1 sky_query=1 eye_frustum=0
  occlusion_own=1 present_key=frame pace=pair fog_history=1 fog_rays=1 own_proxy=1
  history_eyes=1 lod_eye=right noise_hold=1 occlusion_off=1 history_cut=none fade_keep=1
  tile_left=0`, one a line (`LauncherCore.h TSV_NATIVE_STEREO_WORDS`). Not in it:
  `shadow_probe` (diagnostics) and `fog_composite` (not headset-tested yet).
- **`stereo_profile.txt`** (shipped, and `StereoProfile.h Settings`): `grass 4`, `flowers 6`,
  `far 1.5`, `bushes 1.5`, `shadows 1`, `near game`, `lod 3` (`shadows 2` made the tree-top
  shadow shapes flicker: the owner, 14:22).
- **Anti-aliasing**: FSR 4 per eye (the owner: "looks great"). With native stereo the launcher's
  Automatic VR anti-aliasing is the game's FSR native AA, and `upscale.txt` becomes
  `fsr per_eye sharpen 0.3` (docs/UPSCALE.md "The launcher's automatic choice"). SMAA stays
  selectable (`vr_aa.txt`, which stays over all). Alternate eyes are unchanged (SMAA,
  `sharpen 0.6`).

## The floor's holes at lod 6 (2026-12-16, the owner's live A/B; `lod_only=`)

The owner, in the headset: whole patches of the ground missing past about 15 m, moving with the
player, worse on head turns, in both eyes and in the real images (`real_only=1` and `far_hold=0`
changed nothing; `occlusion_off=1` made it worse). Live, one word at a time (13:33-13:42):

| Setting | Floor | Pop-in |
|---|---|---|
| lod 6 (all three scales) | patches missing | good |
| lod 6 on +0x688 only (`lod_only=688`) | patches missing | worse |
| lod 6 with grass 1, flowers 1, far 1 | patches missing | - |
| lod 1 (the game's own) | whole | bad |
| lod 2 | whole | bad |
| **lod 4** | **whole** | **acceptable** |

So the mesh-detail scale +0x688 past about x4 drops whole ground patches. Its readers (the
proxy walk's 1/s, +0x784B00, +0x58C8AE, +0x9DA283, the occlusion job +0x9E6432, and +0x806160's
+0x625154, +0x627860, +0x6289FD, +0x633B30) were not narrowed down further [the A/B only]; the
leading reading is that the detail asked for at x6 reaches past what the game streams or budgets
for the ground. The shipped `stereo_profile.txt` is now `grass 1, flowers 1, far 1, bushes 1.5,
shadows 1, near 1, lod 4`. `lod_only=688+68c+690` (or any of them; `all` by default) in
native_stereo.txt picks which of the three scales take `lod_scale=`, for the next A/B.

**Update 13:49-13:55:** lod 4 lost the floor again after a while; lod 1 (the game's own scale) stays whole and, in the owner's words, "looks the best". The shipped profile is now lod 1. The over-tuned multipliers (lod 6, grass 2.7, flowers 1.35) were chasing pop-in and broke the ground; the one non-1 value left is bushes 1.5 (LOD_ADJUST).
