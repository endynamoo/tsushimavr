# Jin's head in his shadow, but not in the view: plan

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
