# The game's depth for the mod's meshes: plan

> **Status (2026-12-10):** Built since: `game_depth.txt` is on by default. The plan below is kept as written.

Written 2026-12-03 (beta work). Nothing was run in the game for it. Tags as in RE-NOTES:
**[static]** read in code or the exe, **[live]/[screen]** measured before (cited), **[trace]**
read from `draw_trace_1.log` (4 frames, 2026-12-03 19:48,
`build/housekeeping/build/launcher/build/clips/draw_trace_1.log`), **[offline]** checked by a
self-test on the software device, **[guess]** not checked.

## 0. What the owner wants, and what is there today

The torso gadgets' meshes (`src/render/GadgetMesh.*`, `shaders/gadget_mesh.hlsl`) are drawn
over each eye's game image in the headset (`HeadTracking.cpp`, `gadgetmesh::Draw` after the
blit). They have a depth buffer of their own, and alpha-0 shapes of Jin's arms and torso
(`kOccluderBall`, `kOccluderTube`) so his body hides them. Nothing else of the game's does:
a gourd in the hand shows through a wall, an enemy or a fence. The goal: the game's own depth,
for everything.

## 1. Findings

### 1.1 The main view's depth buffer [trace]

| Resource (trace 1) | Size, format | Per frame | What it is |
|---|---|---|---|
| `0x15B8E623E10` | 2560x1440 `D32_FLOAT_S8X24_UINT`, 1 sample | cleared once, flags 3 (depth and stencil), ~369 draws (1476 in 4 frames; 108 indexed, 128 `ExecuteIndirect`), colour target `R16G16B16A16_FLOAT` 2560x1440 | **the main view (the scene)** |
| `0x15BBD97AB30` | 2560x1440 `D32_FLOAT_S8X24_UINT` | cleared late, flags 1 (depth only), ~138 draws, mostly 6-index instanced quads into `R8G8B8A8_UNORM` 2560x1440 | a late overlay pass (HUD, markers) [guess] |
| `0x15A2ADE4080` | 2560x1440 `D32_FLOAT_S8X24_UINT` | bound 9 times, no draw | a placeholder binding [guess] |
| `0x15BBE103440`, `0x15BBE10CEB0` | 3072x3072 `D32_FLOAT` | 3 clears, ~8 draws | sun shadow cascades |
| `0x15BBDA52820` / `0x15BBDA56A50` | 1024x1024 `D32_FLOAT`, alternating by frame | cleared, no draw seen | a shadow map per eye-frame [guess] |
| `0x15BBD933080` | 1280x720 `D32_FLOAT` | 2 draws | a half-resolution pass |

- The main depth is **one resource for both eyes**. The game renders one eye per frame,
  alternating (docs/XR-PIPELINE.md [live]); every frame clears and fills the same buffer. So
  at present it holds the eye that frame was rendered for, exactly as the backbuffer does, and
  the copy belongs in the same place as the colour copy (one per present, into that eye's
  capture slot).
- Its viewport is the whole 2560x1440 (399 of 553 viewports in the trace are `0,0
  2560x1440`) [trace]: no dynamic resolution seen.
- Its clear and its main pass run in lists executed on queue `0x15A67D23250` (38 of 50
  `ExecuteCommandLists` calls) [trace]. That is very probably the present queue: the next
  trace prints both (`capture: using present queue` in the log). If it is, a copy recorded at
  present on the present queue is ordered after the frame's writes and before the next frame's
  clear without any fence.
- The game recreates its depth-stencil views all the time (946,147 `CreateDepthStencilView`
  calls since start, handles reused) [trace header]. The main depth has to be found by its
  resource (pointer, size, format, clear flags), never by a descriptor handle.
- Also there: a 2560x1440 `R32_FLOAT` colour target (`0x15BBD964920`) drawn twice a frame
  with full-screen draws [trace]. It may be the game's own linear depth [guess]; the new
  trace follows it too (section 2). If it is, it is the easier source: no plane, no stencil.

### 1.2 Its state at present: not known yet

The first trace had no barriers. Depth-stencil textures are never promoted or decayed
implicitly (D3D12: they cannot be simultaneous-access), so every state they are in comes
from an explicit barrier the game records. The trace now records them (section 2). What the
next trace has to say, per present: the main depth's state (expected `DEPTH_READ` or
`DEPTH_READ|PIXEL_SHADER_RESOURCE` after post-processing has read it [guess]), whether its
memory is aliased or discarded before present (then its contents are gone by then), and
whether the game copies it anywhere itself.

### 1.3 The projection: reverse-Z, near 10 cm, far 1e7 cm [static, live]

From `View::RebuildProjection` (`+0x8083A0`, read in the pinned exe 2026-12-03): with
`n = view+0x664`, `f = view+0x668` (10 and 1e7 cm, RE-NOTES [live]), `tanH = +0x680`,
`tanV = +0x684`, it builds (row vectors):

```
row 0 = (1/tanH, 0, 0, 0)
row 1 = (0, 1/tanV, 0, 0)
row 2 = (0, 0, -n/(f-n), 1)
row 3 = (0, 0, n f/(f-n), 0)
```

then multiplies it by the window matrix of `+0x694` (x and y only). So clip `w` = `z`, the
distance along the view's forward axis in cm, and

```
depth = n (f - z) / ((f - n) z)        1 at the near plane, 0 at the far one (reverse-Z)
z     = n f / (n + depth (f - n))      about 10 / depth cm
```

The sky (cleared) is 0. The next trace records the clear value, which should be 0
(section 4 says what to do if it is 1).

The gadget meshes' own projection (`GadgetMeshData.h` `Project`) has clip `w` = the same
forward distance in cm (row 3 is `forward`), from the same camera and tangents the game image
was rendered with (`capture::RenderedView`). So the shader compares like with like: the
mesh pixel's `w` against `z` of the game's depth at the same place. Their own depth buffer
(forward-Z, near 3 cm, `LESS`) is not affected.

Where: the blit stretches the game's image over the eye's target, so a target pixel's
normalized place is the game image's, and the depth's (same 2560x1440 frame). The shader reads
`texel = floor(SV_Position.xy / target size * depth size)`.

### 1.4 Copying it at present [offline]

`CopyTextureRegion` from subresource 0 (the depth plane: one mip, one slice) of a
`D32_FLOAT_S8X24_UINT` texture into a mod-owned `R32_TYPELESS` texture works, bit for bit,
with no warning from the D3D12 debug layer, on the software device (`game_depth_selftest`,
`TSV_D3D12_DEBUG=1`). So does the copy through a buffer with the plane's placed footprint
(`R32_TYPELESS`). The shader reads the texture as `R32_FLOAT`.

The barriers the copy needs, around it in the same list:

```
game depth, subresource 0 only:  S -> COPY_SOURCE ... COPY_SOURCE -> S   (S = its state at present)
mod texture:                     PIXEL_SHADER_RESOURCE -> COPY_DEST ... COPY_DEST -> PIXEL_SHADER_RESOURCE
```

`S` must be exactly the state the game left it in; a wrong `S` is undefined behaviour, and
on NVIDIA a depth buffer's compression makes that the risky part. This is why the copy waits
for the trace. If `S` is already `COPY_SOURCE` no barrier is needed. Nothing of the game's is
written: the barriers return it to `S` before the game sees it again.

## 2. What was built (offline, `feat/game-depth`)

- **The trace, extended, still read-only** (`src/platform/DrawTrace.cpp`,
  `DrawTraceFormat.h`): it now also hooks `ResourceBarrier` (one record per barrier:
  transitions, aliasing, UAV, split flags), `ID3D12GraphicsCommandList7::Barrier` (texture
  barriers' layouts; only where the list is a List7 of the same vtable), `DiscardResource`,
  `CopyResource` and `CopyTextureRegion`, and records the depth and stencil a depth target is
  cleared to. Every hook calls the original with the same arguments. A new section at the end
  of the summary, `## depth targets: barriers, discards and copies in execution order, and
  the state at each present`, plays each list's barriers when the list is **executed** (not
  when it is recorded), and prints for every depth target (and every `R32_FLOAT` colour
  target): its size and format, binds, draws, clears with their flags and value, the
  transitions in order (with `MISMATCH` where a barrier's "before" is not what the trace had),
  aliasing, discards, copies to or from it, and **its state at each present**. The one with
  the most draws is marked `<MAIN VIEW? most draws>`. The vtable slots and the state, layout
  and format numbers are checked against the SDK's own headers at compile time
  (`tests/draw_trace_vtable.cpp`).
- **The math** (`src/render/GameDepth.h`): `DeviceDepth`, `LinearCm`, the shader's
  parameters (`x / (d * y + z)` with `x = n`, `y = 1 - n/f`, `z = n/f`; `w` = the bias in
  cm, or 1e30 for off), `Keep` (the shader's test, step for step), the texel mapping, which
  formats can be copied and how, and `game_depth.txt`'s parsing (there: on; text: bias cm,
  then near and far cm; default bias 3 cm).
- **The copy** (`src/render/GameDepthCopy.*`): `DepthCopy::Record(device, list, source,
  state, way)`: the barriers above, the depth plane into its own `R32_TYPELESS` texture
  (direct, or through a buffer), left in `PIXEL_SHADER_RESOURCE`. Not called in the game yet.
- **The shader** (`shaders/gadget_mesh.hlsl`): the game's depth at `t2`, `float4 depth` in
  the constants, and the mesh's forward distance passed from the vertex shader. Straight code
  (the NVIDIA rule in `render/ShaderSet.h`): `step` on the distance multiplies the alpha; no
  branch, no discard, no loop. `GadgetMesh::Draw` takes an optional `GameDepthInput`
  (texture and parameters); without one it binds a null view (reads 0, the sky) and `w` =
  1e30, so the meshes draw exactly as before. Nothing passes one yet: **the game is
  unchanged** unless `draw_trace.txt` is there.
- **Tests:** `game_depth_selftest` (67 checks; 88 with the debug layer): the projection
  rebuilt as the exe builds it, reverse-Z, the round trip to cm, the bias, the switch's text,
  the texel mapping, the copy of a `D32_FLOAT_S8X24_UINT` depth (two walls cleared at 30 and
  60 cm) bit for bit both ways and twice, and the gourd at 40 cm drawn over them with DXIL
  and DXBC: hidden behind the 30 cm wall (0 of 774 pixels), whole in front of the 60 cm one
  (775 of 775), and the same as before when off or not given. `draw_trace_selftest` 114
  checks (the barrier records' text, and the depth section on a made-up trace: execution
  order, the state at each present, a mismatch, a plane in a state of its own, aliasing, a
  discard, a copy, an `R32_FLOAT` target).

## 3. Next bout: the trace (heads-up for the owner)

**What it is:** one more draw trace, now with barriers. It changes nothing in the game; it
only writes a log. Two captures of 4 frames each, about 3 minutes in all.

**Before:** the deploy has `draw_trace.txt` in the game folder at start (the hooks are only
installed then), torso gadgets on as usual. The recording runs as for every test.

**What the owner does:**

1. Load into the game on foot, in daylight, outdoors. Take the gourd (or a kunai) in the hand.
2. **Capture A, a wall:** stand about 1 m from a wall, fence or tree, look at it, keep the
   gadget in view, and hold still. Say "ready". The agent saves `draw_trace.txt` again; 4
   frames are written to `draw_trace_<n>.log` (a short hitch the first time is the 64 MB
   record pool being made). Hold 3 seconds more.
3. **Capture B, an enemy:** in a fight, with an enemy 1 to 3 m in front (a standoff start is
   fine), say "ready" again and hold the guard for 3 seconds while the agent saves the file
   again.
4. Leave the game running; the test form asks: any hitch, flicker or black frame at either
   capture (none expected), and anything else seen.

**What the agent reads from the logs:**

- In `## depth targets`: the `<MAIN VIEW?>` depth is 2560x1440 `D32_FLOAT_S8X24_UINT`, its
  clears say `flags=3 depth=0` (reverse-Z confirmed), and its **state at each present**, the
  same at all four (the `S` of section 1.4). `aliased=0`, `discards=0`, `mismatches=0`.
- Which list executes its last barrier, on which queue, against the log's
  `capture: using present queue`.
- Whether the `R32_FLOAT` 2560x1440 target is written right after the main pass from the
  depth (a linear copy of the game's own), and its state at present.

## 4. Then: wiring, behind `game_depth.txt`

**Built 2026-12-05** for the headset's gadget meshes (GADGET-RENDER-PLAN.md section 3):
`draw_trace_2.log` gave the state at present, `NON_PIXEL_SHADER_RESOURCE` (0x40) at every
present, and steps 1 to 3 below (the window's painter excepted) are on, OFF unless
`game_depth.txt` is there at start. Step 4 is that plan's bout 1.

What the trace decides:

| The trace says | Then |
|---|---|
| main depth in one state `S` at every present, not aliased or discarded, main queue = present queue | copy at present (below) with `S` |
| its state differs from frame to frame | read the state from the trace's own barrier hook at run time (keep the last executed `after` of the main depth): the hooks stay installed with `game_depth.txt` |
| aliased or discarded before present | copy earlier: right after the barrier that moves it to a read state, in the game's list (a hook on `ResourceBarrier` that appends the copy) - more invasive, a plan of its own |
| clear value 1 (forward-Z) | only the parameters change: `x / (d * y + z)` with the forward formula; `GameDepth.h` gets a flag |
| main queue is not the present queue | a fence from the present queue's work, or copy on that queue |

The wiring (about a day):

1. **Find the main depth at run time** (read-only hooks, like the trace's, installed only
   with `game_depth.txt`): `ClearDepthStencilView` with flags 3 on a 2560x1440 (the
   backbuffer's render size) `D32_FLOAT_S8X24_UINT`, single sample: remember that resource
   (`AddRef` it; release on resize). Log it once.
2. **Copy at present** (`render/FrameCapture.cpp`, `Submit`): one `DepthCopy` per capture
   slot; in the slot's list, after the colour copy, `Record(device, list, depth, S)`. The slot
   then has the eye's colour and depth of the same frame.
3. **Use it** (`HeadTracking.cpp`, where `gadgetmesh::Draw` is called): pass
   `GameDepthInput{slot depth texture, gamedepth::ParamsFor(settings)}`. The same for the
   window's painter (`FrameCapture.cpp`, for recordings).
4. **Headset bout 2** with `game_depth.txt`: the gourd held in front of a wall shows; pushed
   into the wall it disappears where it goes in, not before; behind an enemy it is hidden;
   held in the hand, the fingers cover it where they wrap (the game draws Jin's hand); worn on
   the hip it is whole (bias); the sky and far hills never hide it; no frame-time change (a
   14.7 MB copy per frame). Then try 1 and 5 cm biases (`game_depth.txt` text).
5. When it holds: the occluder shapes (`kOccluderBall/Tube`) are not needed for depth any
   more (the game's depth has Jin's arms and torso); keep them until bout 2 shows that. The
   sparks and the highlight can use the same texture.

## 5. Risks

- **A wrong state in the barrier** (section 1.4): only after the trace, and only behind
  `game_depth.txt`.
- **Hair and foliage** write depth where they are alpha-tested: a gadget behind a bush is
  hidden by its leaves, as it should be. **Water, glass and particles** do not write depth:
  gadgets show through them, as the game's own opaque objects do.
- **TAA jitter**: the game's depth moves by under a pixel from frame to frame; the bias (3 cm)
  covers it at arm's length.
- **The head and near-eye joints the mod collapses** (`CollapseHead`, `CullNearEye`) are not
  in the depth, so they cannot hide a gadget. His hands and arms are, which is right.
- **A frame mismatch**: the meshes are projected with the camera of the image they are drawn
  over (`RenderedView`), and the depth is of that same frame, so they agree. They would not if
  the depth were copied at a different present than the colour; the copy goes into the same
  slot list for that reason.
