# Jin's head in his shadow, but not in the view: plan

**Built 2026-12-09: section 6** (`head_view.txt`, on by default), **confirmed in the headset**: the
view-only head is the system in 0.2 (hide radius 52 cm). Section 7 (his head follows the
headset, `follow`, on) is built, not yet confirmed. Sections 1-5 are the plan of
2026-12-02, kept for its reasoning; where they disagree, section 6 is right.

Written 2026-12-02 from static reading only (source, docs, and the exe with capstone).
Nothing was run. Tags follow RE-NOTES: **[static]** read in code or the exe,
**[screen]/[live]** already measured in earlier sessions (cited), **[guess]** not checked.

## 1. How the head is hidden today

- `src/game/CameraProbe.cpp:3943` `OnModelPoseDone` is a mid-hook at exe `+0xB2E6AC`
  (`kModelPoseDone`, line 439; signature `ModelPoseDone`, `src/core/Signatures.h:57`).
  `rbx` is the skeleton job and `rsi` its **model-space** joint buffer [static].
- `CameraProbe.cpp:695` `PrepareHeadJoints` picks joint 17 (`kSkullJoint`, line 428) and
  every joint below it (477 joints) [live, RE-NOTES "Jin's skeleton"].
- `CameraProbe.cpp:723` `CollapseHead` scales each of those matrices by 1e-4 and moves it
  onto neck-base joint 12 (`kNeckBaseJoint`, line 429). Called at lines 4082-4087 when
  `g_hideHead` (line 491) is on. `show_head.txt` turns it off (lines 8875-8880).
- The same pattern hides the whole body: `HideBody` (line 3013, thatch and saddle) and
  `CullNearEye` (line 4089/4107). Lines 523-525 say the saddle hide is off for the same
  reason: "it takes his shadow too".

## 2. Why the shadow loses it

- The edit is to the pose itself, before rendering. The job keeps the buffer at
  `[job+0xA8]` (`+0xB2E178`) and, right after the hook point, sets a dirty byte
  `[[job+0x80]+0x70] = 1` (`+0xB2E1E1` -> `+0x579F40`) [static]. So a render-side
  consumer reads this one buffer later [guess about who reads it]. Editing the world
  copy at `+0xB2E7F9` changes nothing on screen; editing this buffer does [screen].
- One pose per game frame feeds every pass of that frame: main view, sun cascades
  (CSM0-3), and the close-up character shadow (`ESM Closeup`, `ESM Mask Closeup`,
  `CHighresShadowSphere`, `USE_CLOSEUP_SHADOWS` strings) [static strings; pass use guess].
  With stereo, the game renders one eye per frame (XR-PIPELINE.md), so per-eye edits are
  per-frame edits, not per-pass [live].
- So any joint edit is seen by the shadow passes too. The fix has to act **per pass**
  (GPU side) or **per view** (engine side), not on the joints.
- Note: IK-BODY-DESIGN.md 8.1 ("Writer A ... game's shadows remain") means a *copy* of
  the matrix batch, not shadow rendering. It does not solve this.

## 3. Approaches, ranked

### A. Skip the head draws in the main-view passes only (recommended)

Stop collapsing the head. In the D3D12 command lists, drop the draws of Jin's head,
hair, helmet and mask when the bound depth target is the main view's depth buffer.
Shadow passes (shadow-map DSVs, the close-up ESM target) still draw them.

- Hooks needed (command-list vtable slots): `DrawIndexedInstanced` 13, `DrawInstanced` 12,
  `ExecuteIndirect` 59, `OMSetRenderTargets` 46, `IASetIndexBuffer` 43,
  `IASetVertexBuffers` 44, `SetPipelineState` 25; device `CreateDepthStencilView` 21 (`CreateRenderTargetView` is 20) to
  map DSV handles to resources. The per-vtable patch code exists already in
  `src/platform/Probe.cpp:1043-1160` (`ListOriginals`, one entry per list vtable;
  `OMSetRenderTargets` is hooked at line 1354). It is off by default (`hookList`,
  line 60, ini `[Probe] HookList`, line 1904) because it takes a global lock per call.
  The new hooks must be lock-free (thread_local per-list state).
- Skipping a draw is just not calling the original. No state change, no resource
  barriers, nothing to restore [static: D3D12 semantics].
- How to recognise the draws: key = (index buffer GPU VA, `StartIndexLocation`,
  `IndexCountPerInstance`, `BaseVertexLocation`). The head file `hero_head.xmesh` has
  30 submeshes (6 per LOD tier). From `C:\Apps\_tools\hero_runtime.glb`
  (`GhostArmature.013`), index counts at LOD1536 are 82452, 14715, 6624, 3996, 2712,
  1596; LOD2310 16488, 2937, 1317, 600, 540, 318 [static]. These are hints only: Blender
  may re-triangulate, and the game may split by material [guess]. Confirm each draw by
  skipping it and looking at the screen.
- Main-view pass: DSV resource equals the scene depth (render-resolution, D32/D24,
  array size 1). Shadow cascades use their own DSVs (square/atlas, maybe array) [guess].
  Key on the DSV, not on "has RTVs": the depth prepass has no RTV, the close-up ESM
  probably has a colour target [guess].
- Evidence the engine has GPU indirect draws: strings
  `CreateCommandSignature(... CMDSIGK_Draw / CMDSIGK_DrawIndexed / CMDSIGK_Dispatch)`
  and `ExecuteIndirect(...)` at `+0x1118F40..+0x1119030`, `+0x10F8E20` [static].
  **Biggest risk:** if Jin's head goes through `ExecuteIndirect`, a draw cannot be
  dropped on the CPU; the argument buffer is GPU memory. Then go to C.
- Other risks: the main depth must lose the head in *every* main-view pass (prepass,
  G-buffer, velocity, forward hair), or TAA/upscaler ghosts appear. Screen-space
  shadows on his shoulders from the head go away (they use main-view depth). Hair may
  be drawn in a separate translucent pass. LOD switches change the keys (keep all
  tiers in the list). Index buffers may be suballocated from a shared heap and move
  when streaming; re-identify by (count, start) within the hero's VA range if so.
- Bonus: the same filter fixes the body hidden on thatch and in the saddle (STATUS.md:
  "His shadow disappears while his body is hidden"; `g_saddleHide` stays off for this).

### B. Engine per-view culling (CView vs CViewShadowMap)

The renderer has separate view classes: strings `VIEW`, `VIEW_SHADOW_MAP`,
`VIEW_VISIBILITY`, `VIEW_IMPOSTER`, `VIEW_SPLIT_SCREEN` (table at `+0x17A3820`),
`CViewShadowMap`, `CViewVisibility` [static]. Objects already carry per-shadow-pass draw
flags: script commands `SKIP_DRAW_IN_LOW_RES_SHADOW` (setter `+0xBFBBE0`, getter
`+0xBF7D10`: bit 1 of byte `[[obj+0x2E8]+0x38]`) and `ONLY_DRAW_IN_FAR_SHADOW`
(`+0xCEF6B0` -> `+0x591F90`), registered at `+0xFCA27`/`+0xFCBA1` [static]. Bit 0 of the
same byte has setter `+0xBFC240`/getter `+0xBF7E10`, name not found [static].
Correction (2026-12-04, EYE-ANCHOR.md): in that registration function each handler is
written just before its name, not after, so the names above are one off:
`SKIP_DRAW_IN_LOW_RES_SHADOW` is `+0xBFC240` (bit 0) and `ONLY_DRAW_IN_FAR_SHADOW` is
`+0xBFBBE0` (bit 1) [static].
A "draw in main view: no" bit, or a hook in the main view's gather, could drop the head
object while shadow views keep it [guess]. Unknowns: whether the head, hair, helmet and
mask are separate objects from the body (separate xmesh and gear slots
`SET_DISPLAYED_GEAR_IN_SLOT` suggest yes [guess]), and where the main view gathers
objects. Cleaner than A if found (no GPU-side keys, no ExecuteIndirect problem), but
many more hours of RE. Next lead: readers of `[[obj+0x2E8]+0x38]` bit 1 (scan found
`+0x592364`, `+0x6360B2`, `+0x68F3A2`, `+0x68F66C`, `+0x76D7E9`); the one that tests bit 1
is the low-res-shadow filter, and the view kind is next to it.

### C. A second bone palette for the main view

Leave the game's pose whole (shadows correct). For Jin's main-view head draws, rebind
the bone-matrix root parameter (SRV/CBV or root-constant offset) to our own upload
buffer holding the collapsed head. Works even if the draws cannot be skipped, as long
as the bone binding is set on the CPU. Unknowns: how skin matrices reach the GPU
(RE-NOTES: camera-like data is in DEFAULT-heap buffers, not root CBVs [live]); whether
skinning is a compute pre-pass shared by all passes (then this fails) [guess]. Only if
A is blocked.

### D. Push the view's near plane out (cheap fallback, poor result)

The projection is per view, so shadows are untouched by construction. A near plane of
~12-15 cm would clip the inside of the head. But it also clips the hands, the bow
string at the cheek and the blade on guard, and long hair or a helmet brim beyond that
distance stays visible. The near-plane field is not known: `SetFov` (`+0x8073C0`) writes
FOV `+0x670`, aspect `+0x67C`, tangents `+0x680/+0x684` and `+0x678`, then calls vtable
`+0x150` [static]; the near value is not among them [guess: inside that call].

### Not worth it

Retiming the edit (collapse after the shadow passes have read the pose): one buffer per
frame, read once [static/guess]. Script `PUSH_INVISIBLE` (`+0x186A3F`): whole character,
probably shadows too [guess].

## 4. What a headset test must check (for A)

1. Looking straight down, up, left and right: no face, hair, helmet or mask in the view;
   nothing flickers when the LOD changes (walk away from a mirror-like surface, ride).
2. Sun behind Jin: the shadow has a head, with the hat or helmet and the mask that is
   equipped. Check close (close-up ESM) and at 10-30 m (cascades), at quality 2 and 3.
3. Fast head turns and riding: no ghost of the head from TAA or the upscaler.
4. Stereo on: both eyes the same.
5. Cutscenes and photo mode: the head is back (the filter must follow the same
   first-person gate as today's `g_hideHead`).
6. Frame time with the hooks on vs off (`hookList` cost was the reason it is off).
7. Enemies and NPCs keep their heads (keys must be Jin's only).

## 5. First step (a few hours, read-only)

**Built 2026-12-02** (not run yet): `src/platform/DrawTrace.cpp`, logic in
`DrawTraceFormat.h`, checked by `draw_trace_selftest`. It differs from the plan below:
one switch, `draw_trace.txt`, which must be there at start (hooks are installed only
then); saving it again in game records 4 frames to a text file `draw_trace_<n>.log` with
its own summary (passes by depth target, head-count draws, ExecuteIndirect per
signature, threads), so no reader script is needed. It also records Reset/Close,
viewports, ClearDepthStencilView, ExecuteBundle and PIX events/markers.

Implement the `DrawTrace.h` plan (main checkout, untracked `src/platform/DrawTrace.h`;
no .cpp exists yet) with no skipping:

1. Hook the slots in 3A for each list vtable, using `Probe.cpp`'s `ListOriginals`
   pattern but lock-free. Off unless `draw_hooks.txt` exists at start.
2. On `draw_trace.txt`, record 4 frames to `draw_trace_<n>.bin`: per draw the list,
   DSV resource + desc, RTV count/formats, PSO, IB VA/format, the draw arguments, and
   each `ExecuteIndirect` (signature, max count, arg buffer).
3. `tools/read_draw_trace.py`: group by pass (DSV), list draws whose index counts are in
   the GLB table above, and count `ExecuteIndirect` calls per pass.
4. In the same test, with the head shown (`show_head.txt`), stand still in third and
   first person.

It answers the two go/no-go questions: are Jin's head draws plain `DrawIndexedInstanced`
calls (A is possible), and which DSVs are the main view versus shadows. The second step
is a `skip_draws.txt` list applied only in main-view passes, checked on the flat screen
first, then in the headset with the list in section 4.

## 6. What was built (2026-12-09): `head_view.txt`

The owner (2026-12-09, headset): with `show_head.txt` his face, eyes and hair were in his own
view again; the view-only hide is the system now, the joint collapse only a fail-safe. Built on
`feat/head-view-only`; **confirmed in the headset** on 2026-12-09 (0.2). Code: `src/game/Headwear.h` (pure: the
sites, `HeadView`, the state and the collapse decision; `tests/headwear_selftest.cpp`),
`src/game/HeadwearGame.cpp` (the hooks and the log), `src/game/CameraProbe.cpp`
(`CollapseHeadNow`, `NoteEyeToSkull`).

### 6.1 Which approach: A, a per-pass draw skip, on the CPU side of the engine

Not at the D3D12 level: both draw traces (2026-12-03 and 12-05) found none of the head's index
counts and almost no character draws at all, so the plan's (IB, count) keys were dead. Instead
the skip is where the engine walks a draw list, before anything reaches D3D12: the headwear
feature's empty-mesh skips (docs/HEADWEAR.md, built 2026-12-06). There the game itself jumps
over a record whose mesh has no indices; a mid hook sets ZF on that `je` for a draw of his head
in the main view, so the game takes its own path to the next record. Nothing is posed
differently, so every shadow pass (sun cascades, the close-up character shadow) keeps the
whole head, and his pose keeps it for everything else.

- **His head's draws** [live, the headwear probe of 2026-12-08, `tsushimavr.9.log`/`.10.log`]:
  the record's binding `+0x68` is Jin (also `+0x20` = his `+0x500`/`+0x518`), and the mesh's key
  at `+0x50` is the `hero_*.xmesh` submesh key. The probe saw his face key
  `0xB08ACD5E2807DA27` and hair and helmet keys as built-in parts. `head_view.txt` hides every
  part of the table: face (the head file: face, scalp, eyes, teeth, brows), hair, masks, helmets
  and hats. Not his body (the keys "not in the table").
- **The pass** [static, this exe]: each draw-list function is called with a job `{context, list,
  first, end}`, and the list's first word is its camera (a View: the code reads its `+0x550`
  origin and `+0x430`/`+0x240` view-projection right after). The skip compares that camera with
  the main camera `[+0x1EF09D0]` (`MainView`, the one the mod poses). Each site's list is read
  from the stack slot its own next-record path reloads (A `[rsp+0x78]`, B `[rbp-0x80]`, D
  `[rsp+0x60]`, E `[rsp+0x70]`); those path bytes are checked at start. Shadow passes draw
  through their own cameras, so they are never touched.
- **Why the 2026-12-06 version never hid anything**: it took the view from the render context's
  `+0x2A60` and compared it with `[+0x1EF0D40]`. The probe shows `+0x2A60` holds the *address*
  `+0x1EF0D40` itself (image base + 0x1EF0D40 in both runs) for ~99% of his draws, so no draw was
  ever "main".
- **Sites**: A `+0x647341` and B `+0xAAFC74` (the two skinned draw lists that call the palette
  binder; the probe saw ~20,000 of his draws per 2 s there) are the skips. Two more draw lists
  with the same empty-mesh test, D `+0xAFC2F2` and E `+0xAFCDE3` (signatures
  `SkinnedDrawEmptyD/E`), are **only watched by the probe**: they take their matrices from the
  list itself (`+0x600`, `+0x580`), not from its camera, so they may be shadow lists (the
  close-up shadow?) whose camera word is the main camera, and skipping there could take the head
  out of the shadow. If the headset still shows part of his head, the probe's `D his N main N`
  / `E ...` counts say whether it is drawn there.
- **Both eyes**: native stereo renders the second eye with the same main camera object (B3), and
  alternate-eye rendering poses the same camera each frame, so both eyes are covered by one test.
- **Reflections**: the game has only SSR and baked probes (HEAD-MASK-HELMET-RESEARCH.md 2.5); SSR
  reflects only what the main view drew, so nothing of the head can be reflected anyway.
- Only through his eyes (play, and cutscenes from his eyes), as before: the 150 ms first-person
  stamp. Flat views, photo mode and the game's cutscene cameras show everything.

### 6.2 The switch: `head_view.txt` (on without the file; shipped as `on`)

| Word | What |
|---|---|
| `on` | (the default) his head, hair, mask and helmet out of the main view only |
| `off` | not hidden by the view; `show_head.txt` then decides, as before |
| `probe` | the headwear probe's lines (as `headwear_probe.txt`), now with the cameras and the sites |
| `radius <cm>` | only while the main camera is within this of his skull joint (10 to 300, 0 = any distance; default 52, 45 until 2026-12-09: the helmet's crest showed at some angles): a view that has left his body (room scale) sees his head again. **2026-12-11**: on foot only; in the saddle and in a cutscene from his eyes his head is always left out, and the distance is no longer read 100 times too large (that bug showed his helmet and face in the New Game intro); the log's `head view (...)` lines give the decision every 10 s through his eyes |

`show_head.txt` stays the opt-out of the old collapse. The collapse (`CollapseHead`, and the
`body_cull.txt`/`eye_sphere_hide.txt` ways in its place) now runs only when
`headwear::CollapseHead(showHead)` says so:

| State | When | The old collapse |
|---|---|---|
| working | a main-view draw of his head was found in the last second | off: his shadow keeps the head |
| waiting | hooked, none seen yet (the first frames through his eyes, or not through his eyes) | on until it has worked once this run, then off |
| LOST | through his eyes for over a second and no main-view draw of his head found | **on** (fail-safe) |
| NOT hooked | the sites, their lists, the main camera or Jin not found (another build) | **on** (fail-safe) |
| off | `head_view.txt` `off` | on unless `show_head.txt` |

The collapsed head's draws are still drawn (scaled, not emptied), so they are found and skipped
too: the first frame through his eyes turns the collapse off by itself. The collar cap
(`collar.txt`) stays on, since the neck opening is still out of the view.

### 6.3 Test (headset, start from the launcher, recording on)

The log at start:

    headwear: ... (D) found (+0xAFC2F2) / (E) found (+0xAFCDE3)
    headwear: the draw list's camera at each site (its next-record path): A found, B found, D found, E found
    headwear: the main camera found (+0x1EF09D0); Jin found (+0x34DBC30)
    headwear: head view ON: his face, eyes, hair, mask and helmet left out of the main view only ...
    headwear: the empty-mesh skips A +0x647341, B +0xAAFC74 hooked: his parts can be left out of the view

Then, the first time through his eyes: `headwear: head view WORKING: ... the old head collapse is
OFF, his shadow keeps his head`. Anything starting `HEAD VIEW FALLBACK` means the old collapse
is back; then add the word `probe` to `head_view.txt` (read twice a second) and play 30 s: the
`headwear probe: by site: A his N main N skipped N, ...` and `his cameras: ... (the main camera)`
lines say which part is missing (with `probe`, D and E are watched too, read only).

In the headset:

1. Look down, up, left, right, turn fast: no face, eyes, hair, mask or helmet (also with a hat).
2. Sun behind him: his shadow has a head, with the hat or helmet; close, and at 10-30 m.
3. Ride, fight, a finisher, the bow: hands, sword and bow string still there.
4. A cutscene from his eyes: the head stays out of the view; the game's own cutscene cameras
   and photo mode: his head is back.
5. Native stereo and alternating eyes: both eyes the same.
6. `head_view.txt` with `off` (live): his face comes back in the view (as with `show_head.txt`),
   delete it: gone again. With `radius 10` and a step away from him (room scale): his head shows.

## 7. His head on the camera (2026-12-09): `head_view.txt` `follow`

The owner (2026-12-09): "Make the camera Jin's head, basically ... the helmet and hair move with
it. Then cull his head completely." Built on `feat/head-on-camera`, in 0.2 on by default; **not confirmed in the headset yet**.
Code: `src/game/HeadFollow.h` (pure maths, `tests/head_follow_selftest.cpp`),
`src/game/CameraProbe.cpp` (`FollowHead`, in the pose hook after every edit but the hides).

- **How**: in the model-space pose (+0xB2E6AC), the skull joint 17 and its whole subtree (17 to
  493: face, hair, mask, helmet, hat) are turned rigidly about joint 17 so that his head joint
  (18: local z forward, local x up, from the cutscene logs) faces the way the headset's view
  faces. The hair and helmet are skinned to that subtree, so they go with it: they are, in
  effect, attached to the camera. Rotation only: his neck's place comes from the body (the lean
  and the anchor bubble already put it under the view).
- **Limits**: at most `neck_limit` (default 60 deg) from the game's own head, along the same
  turn; past 170 deg the game's head is kept; it fades on over 250 ms (no snap).
- **The cull**: unchanged, `head_view.txt`'s draw skip leaves every head part out of the main
  view, so only his shadow (and a view out of the radius, room scale) shows the turned head. The
  camera's head offset is read before any edit, so the turn cannot move the view.
- **Switch**: `follow on|off` (on by default, only while the head view is on) and
  `neck_limit <deg>` (5 to 90) in `head_view.txt`, read live.
- **Log**: `headwear: head view ON: ... his head follows the headset (neck limit 60 deg)`, then
  every 5 s `headfollow: the headset vs his skull: A deg on average (most B) from the game's
  head, C deg (most D) after the turn; N poses, M at the neck limit ...`. C should be ~0 unless
  the player looks past the limit.
- **Test** (sun behind him, look at his shadow): nod, shake, tilt: the shadow's head, hair and
  helmet do the same; look far down: the head stops at the limit and nothing tears at the neck.
  `follow off` (live): the shadow's head goes back to the game's.
