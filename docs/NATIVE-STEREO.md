# Native (synchronous) stereo: research, the chosen path, and the first step

Written 2026-12-03; brought onto main 2026-12-05 (branch `feat/depth-stereo`, section 4b).
Nothing here has been run in the game or the headset yet. Tags as in
RE-NOTES: **[static]** read in code or the exe, **[live]/[screen]** measured before (cited),
**[trace]** read from `draw_trace_1.log` (2026-12-03 19:48, 4 frames), **[offline]** checked by
a self-test on the software device, **[web]** a public source (listed at the end; treated as
claims, not facts), **[guess]** not checked.

**The switch, `native_stereo.txt`, is OFF by default** (no file, no change at all: no hooks, no
pipeline, no copy). It is not tested in the headset. It needs a value that only the barrier
trace can give (section 6, bout A) before it does anything. Without the file at start the mod
does not even read it again while the game runs.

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
| `depth_state=0x..` | **Required.** The main depth's `D3D12_RESOURCE_STATES` at present, from the barrier trace. Without it nothing is copied and nothing changes. `DEPTH_WRITE` 0x10, `DEPTH_READ` 0x20, `NON_PIXEL_SHADER_RESOURCE` 0x40, `PIXEL_SHADER_RESOURCE` 0x80, `COPY_SOURCE` 0x800 (combine by adding). | none |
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
