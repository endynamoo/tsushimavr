# Jin's own body in the view: a view-only cull, with his head back

Written 2026-12-05 after bout 183 ("being able to see inside the body"). Nothing here was run in
the game. Tags as in RE-NOTES: **[static]** read in code or the exe, **[trace]** from
`draw_trace_1.log` (2026-12-03, `build/housekeeping/build/launcher/build/clips/`), **[live]**
measured before (cited), **[guess]** not checked.

**Status 2026-12-09 (0.2):** the head part is done another way: `head_view.txt` skips his head's
draws in the main view only, and his shadow keeps them (docs/HEAD-SHADOW-PLAN.md section 6,
confirmed in the headset). The body cone below is not built.

## What the owner wants

1. His head, helmet and mask back, not hidden whole.
2. Anything of his own body inside a cone or volume in front of the eyes is not drawn in the
   player's view: the shoulder pads that swing into view, the bow on his back.
3. His shadows keep everything: head, helmet, mask, pads and bow. Today the head is missing
   from his shadow.
4. "If this is a matter of a camera rework then let's do it."

## What the mod can do today

| Tool | View only? | What it can hide | Where |
|---|---|---|---|
| Joint collapse (scale a joint to 1e-4) | **No**: one pose buffer per frame feeds the main view and every shadow pass [static, HEAD-SHADOW-PLAN.md 2] | anything skinned to the chosen joints | `CollapseHead`, `eyeanchor::SphereHide`, `NearCull.h`, `HideBody` |
| The view's near plane (`View::SetNear`, `view_near.txt`, 16.5 cm) | **Yes**: per view, the shadow views have their own [static, ViewNear.h] | everything nearer than a plane at that distance along the view's forward | `ViewNear.h` |
| The mod's own meshes over the image (gadget meshes, the collar cap) | **Yes**: drawn after the game's frame, in the headset only | can only add, not take away; no game depth yet (GAME-DEPTH-PLAN.md) | `render/GadgetMesh.*` |
| Skipping or changing the game's draws | would be | Jin's draws, once they are known | `DrawTrace.cpp` (read-only trace) |

From the one trace [trace]: the main view's depth is 2560x1440 `D32_FLOAT_S8X24_UINT` with about
369 draws a frame, of which only ~27 are plain indexed draws and ~32 `ExecuteIndirect`
(`DrawIndexed`, max count 1); most of the rest are instanced. The shadow cascades are 3072x3072
`D32_FLOAT` with ~8 draws a frame. **No draw matched the head's index counts** from the GLB
(`head1536=0 head2310=0`): either his head goes through `ExecuteIndirect` (its counts are in GPU
memory) or the game's meshes are split differently. So "skip the head's draws by index count"
(HEAD-SHADOW-PLAN.md A) does not work as written.

## The architecture

**The goal (stage b2): a palette of his own for the main view.** Keep the game's pose whole,
so every shadow pass sees all of him. Give the main view's draws of Jin a second copy of his
skinning matrices, in which the cull below has shrunk what is in front of the eyes. Then the
cull can be as clever as wanted (a cone, a sphere, per set of joints) and nothing is ever
missing from a shadow. This is HEAD-SHADOW-PLAN.md C, chosen over A (skipping draws) because:

- it needs no per-draw identity of the head, helmet, mask, pads or bow (A cannot tell a shoulder
  pad from the chest if they are one draw, and the trace could not even find the head);
- it works whether the draws are direct or `ExecuteIndirect`, as long as the matrices are bound
  on the CPU (a root SRV or CBV address, or a descriptor);
- the same joint culls that exist today (CollapseHead, SphereHide, NearCull, the cone) carry
  over unchanged; only their target buffer changes.

Its risk: if the game skins in a compute pass whose output vertices every pass shares, a
second palette does nothing; then the fallback is to run that skinning dispatch a second time
into a copy for the main view (heavier), or the engine's per-view object flags
(HEAD-SHADOW-PLAN.md B).

**Now (stage b1, implemented, `body_cull.txt`): the cone on the joints.** Until b2, the same
cull runs on the one pose buffer, so only what is in the cone at that moment is missing from
the shadow, instead of the whole head all the time:

- The head (17-493), the collar (494-497) and the shoulder pads and cloth (538-544, 586-590:
  the joints the saddle's NearCull hid most in the logs, after the neck) are in the sets. The
  hands and the arm bones that carry them never go. The sets are listed in the file.
- A joint goes when its part (6 cm round it) may reach into a cone of 40 degrees round the
  view's forward, out to 70 cm, **past the view's near plane** (16.5 cm, never more than
  `view_near.txt`'s). What cannot reach past the near plane is left: the view never draws it
  anyway, and so his face and the inside of his head stay whole, in the shadow too.
- It shows again 3 cm further out (no flicker at the edge).
- The collar cap (`collar.txt`, LEAN-AND-BODY.md) stays on: looking down, the cone takes what
  is under the eye.

The bow on his back is its own object with its own skeleton (BowGrips.h "the bow's own
skeleton"; joint 639 of Jin's only once it is out, vr_bow.txt), so b1 cannot shrink it from
Jin's pose. Next for it: recognise the bow's pose job in `OnModelPoseDone` (it already sees
every skeleton job; `count != kHeroJoints` goes to `PublishForeignHead`) by its palette, and run
the same cone on it. Its shadow then has the same limit as b1.

## Steps for b2

1. **Find his matrices on the GPU** [static first]. The job sets the dirty byte
   `[[job+0x80]+0x70] = 1` right after the hook (`+0xB2E1E1`, HEAD-SHADOW-PLAN.md 2). Follow its
   reader (`+0x579F40` and its callers) to the copy of the pose into an upload or default-heap
   buffer: the destination's GPU address is the key for his draws.
2. **Trace the bindings** (extend `DrawTrace.cpp`, read-only): record
   `SetGraphicsRootShaderResourceView`, `SetGraphicsRootConstantBufferView`,
   `SetGraphicsRootDescriptorTable` and `SetComputeRoot*` with their GPU addresses, and the
   `Dispatch`/`ExecuteIndirect` (`Dispatch` signature) calls. In one trace with `show_head.txt`,
   look for the matrix buffer's address: bound to draws in the main pass and in the shadow
   passes (graphics skinning, b2 works), or only to a dispatch before them (compute skinning,
   the fallback).
3. **The copy**: each frame, after the hook, write the culled matrices into a buffer of ours
   (the same layout), and in command lists whose depth target is the main view's (the
   2560x1440 `D32_FLOAT_S8X24_UINT`, or the per-eye targets in stereo), rebind his matrix
   address to ours. Lock-free per-list state (Probe.cpp's `hookList` cost is why it is off).
4. **Switch**: `body_cull.txt` `view_only 1` (the copy) against `view_only 0` (b1's joints).
   The old way, the whole head hidden, stays the file's absence.

## What a headset test must check (b1 now, b2 later)

1. Standing, looking straight ahead, up, down, left and right: no face, hair or mask inside the
   view; the helmet's brim or crest may show at the edge (that is real), but not its inside.
   Log: `bodycull: N joints in the view cone hidden (...): <joints>`.
2. Walking and running: the shoulder pads swinging into view vanish; they come back without
   flicker when they leave.
3. Sun behind Jin: his shadow has a head, with the hat or helmet and the mask on. In b1 the
   pads' shadow may blink while they are in view; in b2 nothing may.
4. Looking down: the collar cap still covers the neck opening, and nothing of the face or neck
   stretches into the view (shrinking some head joints and not others can stretch the mesh
   between them: RE-NOTES, the face without joint 17).
5. Riding, finishers, the bow drawn: the hands, the sword and the bow string stay.
6. Cutscenes and photo mode: as today (the same gate as `g_hideHead`).

## Switches

| File | Without it | With it |
|---|---|---|
| `body_cull.txt` | his whole head hidden (as before) | his head shown, only the cone hidden (`off 1`: as without it); `angle`, `length`, `near`, `part`, `show_more`, `joints <ranges>` |
| `collar.txt` | the cap on | `off 1`: no cap; `radius`, `height`, `up`, `forward` |
| `show_head.txt` | | the whole head shown, nothing culled (the old debug switch) |
| `eye_sphere_hide.txt` | | the head's joints in the eye's sphere only (body_cull.txt wins when both are there) |

Code: `src/game/BodyCull.h` (pure, `tests/body_cull_selftest.cpp`), wired in
`CameraProbe.cpp` `ConeCull` (in place of `CollapseHead`/`HideInSphere` when on), the view's
forward in `HandFrame::viewForward`.
