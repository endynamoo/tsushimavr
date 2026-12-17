# RE notes

Everything here is tied to the build in [BUILDS.md](BUILDS.md). Signatures are
findings, not yet production hooks.

## Current findings (2026-11-29)

Start here. Where older sections below disagree, this one is right. Everything is
for build `v1053.9.0623.1807`; offsets are module-relative. Every offset the mod uses
has a signature in [SIGNATURES.md](SIGNATURES.md), and the ways to its data are in
[POINTER-CHAINS.md](POINTER-CHAINS.md).

Each finding says how it is known:

- **[screen]** seen in captures or in the headset
- **[live]** read or measured in the running game
- **[static]** read from the code only

A successful memory write is not evidence of a visual change. Check on screen.

### Main view and camera

The main view is the pointer at `+0x1EF09D0` [live], a `View` object with vtable
`+0x1155820`.

| Offset | Meaning | Known from |
|---|---|---|
| `+0x100`, `+0x890` | pose from SetPose: rows forward, left, up, position (cm, Z up) | [live] |
| `+0x140`, `+0x850` | final pose, derived at `+0x808660` (written `+0x8081F0` before 2026-12-06: the June build's place); `+0x850` is the copy that culling, shadows and streaming read | [static], values [live] |
| `+0x200` | projection, built at `+0x8083A0` from tanH and tanV; reverse-Z: rows 2 and 3 are `(0, 0, -n/(f-n), 1)` and `(0, 0, nf/(f-n), 0)` with n, f from `+0x664`, `+0x668`, so depth = n(f-z)/((f-n)z), 1 at near, 0 at far (GAME-DEPTH-PLAN.md) | [static] |
| `+0x664`, `+0x668` | near and far, 10 and 1e7 cm | [live] |
| `+0x670` | vertical FOV in radians, capped at 2.967 [static] | [live] |
| `+0x67C`, `+0x680`, `+0x684` | aspect, tanH, tanV | [live] |
| `+0x694` | window `(-1,-1,1,1)`, turned into a matrix at `+0x804E50` (written `+0x8049E0` before 2026-12-06: the June build's place) that multiplies the projection: its offset lands in P20/P21, where the TAA jitter is. Off-axis frusta look possible but are **untested**. The rest of the camera, for native stereo: [NATIVE-STEREO.md](NATIVE-STEREO.md) part B. | [static], value [live] |
| `+0x808` | Jin's pawn | [live] |

- `View::SetPose(view, matrix)` is `+0x8072C0`. It only copies from `rdx` [static],
  so a hook can pass its own matrix. This drives the VR view [screen].
- `View::SetFov(view, radians)` is `+0x8073C0`. It returns early when the value is
  unchanged, then rebuilds the projection [static]. Changing its argument, and tanH
  at `+0x8083A0`, changes the rendered FOV [screen].
- The return address of SetPose on the main view shows which camera is in control:
  `+0x6740C1` gameplay, `+0xA38D31` the main menu and a menu-like screen in game,
  and `+0x9170CC` a one-off spawn or warp [live]. `+0xA33664` shares a function
  with the cutscene FOV code [static]; it has not been seen live. Unknown owners
  are treated as scripted.
- Only 11 places call SetPose and 7 call SetFov [static]; see
  [POINTER-CHAINS.md](POINTER-CHAINS.md#the-camera). The cutscene camera is probably one
  of the six `+0xA3xxxx` callers, near GoTFix's cutscene FOV place `+0xA33211`, which
  passes the cutscene's FOV to SetFov [static]. All seven GoTFix patterns match exactly
  once on this build [static].
- The game moves Jin relative to this view. Also rotating the stick toward the gaze
  applied the turn twice [live].
- In a 20-second trace at about 140 fps, all 2352 camera updates paired one to one
  with Presents. Image motion matched the newest update with a median error of
  0.005 degrees [live]. Repeat this after anything that changes render-ahead.

### Jin's skeleton

Pawn vtable `+0x1214EF0` (type 15), health `+0x1974` / `+0x1970`, root matrix
`+0x150` (position `+0x180`), world matrices through `+0x278`. Joint *i* is palette
entry *i* + 1. Upper arms and forearms match the GLB within 0.1 cm [live].

The skeleton job has `rbx` = job:

1. Local joint data is at `[rbx+0x168]`, and `+0xEF1D90` turns it into
   **model-space** matrices in a temporary buffer (`rsi`), complete at `+0xB2E6AC`
   [static]. Model space is Jin's root frame.
2. The loop at `+0xB2E240` multiplies them by the job's world matrix
   (`[rbx]`..`[rbx+0x30]`) and writes `[rbx+0x98]` (count `[rbx+0xF8]`), complete
   at `+0xB2E7F9` [static]. For Jin that is `palette + 0x40`, 655 joints [live].

**Edit the model-space buffer at `+0xB2E6AC`.** Raising every joint by 1 m there
lifts Jin on screen (466 edits). The same edit at `+0xB2E7F9` changes nothing on
screen (427 edits) [screen]. Repeat the first check with `pose_test.txt` = `1`.

The job runs just before the camera update of the same frame [live]. With stereo on,
raising only the poses assigned to the right eye moves Jin in the right image only
(305 edits) [screen].

**The skull is joint 17, not joint 18.** Raising joints by 1 m in third person
[screen]:

| Joints | Result |
|---|---|
| 17 | lifts the hair and the back of the head |
| 18 | nothing visible |
| 19-483 | stretches the face |
| 484-493 | nothing visible |
| 12 | pulls up the neck and collar |
| 13, 15, 16 | nothing visible |
| 14 | barely moves anything |

Collapsing joint 17 and everything below it (477 joints) onto joint 12 hides the
head cleanly, along with the helmet and mask [screen]. Leaving joint 17 out
stretched the face and hair [screen]. Joint 18 is still used as the camera's head
position, read before the edit.

Arm joints [live]: left 499, 505, 513 (last joint 537) and right 546, 553, 561
(last joint 585) for upper arm, forearm and hand; each subtree is contiguous. Bones
run along local +X on the left and -X on the right. The elbow hinge is local +Y in
the measured pose. Left hand: fingers +X, palm +Y, thumb -Z. The right hand is the
opposite on all three. These axes put Jin's hands on the controllers [screen].

Spine joints [live]: 4 -> 5 -> 7 -> 10 -> 12 (neck base). The blocks below them are
contiguous: 4-594, 5-594, 7-590 and 10-590. Hips are 3, whose children are 4, 595
and 616; legs are outside these blocks. **Chest joint 10: +X up the spine, +Y to
Jin's right, +Z forward.** The line between the shoulder joints 498 and 545 matches
-Y. In one idle pose the animation had turned the chest about 32 degrees from the
root, so do not use the root's heading as the chest's.

Bending and twisting these four joints at `+0xB2E6AC` moves the drawn upper body:
fixed 35 cm left and right leans and a 60 degree twist (`body_test.txt`) were
visible in captures and went away at rest [screen]. A 35 cm side lean moved the neck
27-28 cm, because the total bend is limited to 45 degrees.

Looking up or down does not move the game's own chest. With body follow off, Jin's
neck moved 0.3 cm between looking 30-50 degrees down and 10-40 degrees up [live].
With follow on, the same comparison gave 9.6 cm for a neck offset of 8/18 cm and
2.8 cm for 10.5/14.7, in separate runs [live]. Looking down moved the neck backward
in both, although the player described the first one as bowing forward. That
difference is unexplained. `pose_trace.bin` positions also contain Jin's idle sway,
so neck offsets fitted from them are approximate.

Arm reach is open. In one session, 39 of 140 logged arm poses ended 3 cm or more
from the target and 14 ended more than 8 cm away (21.3 cm at most) [live]. The five
largest gaps came with a 17-22 cm backward lean. The log does not show whether Jin
was running. Arm length and the lean are both possible causes.

### Steam overlay

On swapchain creation the overlay inline-hooks the function in vtable slot 8 and
keeps one "original" pointer. Its already-hooked check uses the function's address
and accepts a first byte of `E9` or `FF 25` [static]. A vtable detour is therefore
hooked on the second swapchain and recurses; 14 of 19 crash dumps show that loop
[live]. Hook DXGI Present inline instead. Recreating the swapchain in game has not
been retested since the change.

### Horse

Jin's mount is at pawn `+0xAE8`, and null on foot. The horse's vtable is `+0x1270860`.
Its root and matrices are at the same offsets as Jin's, and it has 122 joints [live].
`src/game/NativeHorse.h` has the joint map, from 560 samples of one horse.

Jin turns and moves with the **drawn** horse: in a backup, with the drawn horse more
than 30 cm away from the game's, he was 12 cm from the drawn saddle on average and
117 cm from the game's [live]. So his speed is not the game horse's speed.

### Sun shadows and grass

| What | Where | Value |
|---|---|---|
| `CSM1_SHADOW_DISTANCE` | `+0x339E278` | 3000 cm [live] |
| `CSM2_SHADOW_DISTANCE` | `+0x14AD844` | 25000 in the exe [static], 20000 in play [live] |
| `CSM3_SHADOW_DISTANCE` | `+0x14AD848` | 10000 cm [live] |
| `CSM1_RAIN_SHADOW_DISTANCE` | `+0x339E2B0` | 40 [live] |

The game changes CSM2 itself [live]. It is used as the end of a range from 0, and two
of the readers work out 90% of it [static]. Doubling it makes far shadows reach
further, and near ones blurrier at shadow quality 2 [screen]. CSM3 is used to build a
box for some shadow passes [static], so it was not changed. The quality setting is at
settings `+0x58`, the value checked by "Changed shadow resolution" [static].

Grass blades have 15 or 7 points, with 124 or 136 blades in a batch (tables at
`+0x113A930` and `+0x113A938`). `+0x7988CE` picks the detail level of each tile, and
changes to 7 points past 1250 cm times a scale that was not traced. `+0x79A02B` gives
the shader a range of 1000 to 1250 as well, and one of 500 to 2500 [static]. The
point counts are not among the values it was seen to give the shader, so they are
probably built into it. Moving the first two together (hooks at `+0x798903` and
`+0x79A162`) keeps detailed grass further away [screen].

### The clock, and putting the sword away

The game's clock is a whole number at `+0x149EDF4`, at 1440 a second (measured 1438). It
stops when the game is paused, and **restarts when an area loads**: after fast travel, a
death and loading a save [live]. -14400 (-10 s) is used as "not set" [static].

`+0x8320A0` gives the names of some restart flags [static]: 0x1 IgnoreTaskRules, 0x2
MissionAbandoned, 0x4 LegendsMissionAbandoned, 0x8 UseHostPosForRequest, **0x10
FastTravel**, 0x20 PostPolycut, 0x40 ForceLegendsTrainer, 0x80 NewGamePlus, 0x100
SkipCutscene, 0x200 ReplayLegendsMission, 0x400 DisableSkipMovie, 0x800
TriggerDevLoadout, 0x1000 ForceFullHp, 0x2000 ConsiderOnlyBreadcrumbs, 0x4000
AllowReplayRespawn and 0x8000 BlockSessionInvite. Where the game keeps them was not found.
`TRY_FAST_TRAVEL` (`+0xCEAC60`, then `+0x8E7970`) only answers yes or no. For now, the mod
tells fast travel by START in play, Y, and then a new clock. That was right for
four fast travels (one is where it came from), one death and one load [live].

The game starts to put a drawn sword away by itself 15.33 s after a draw, and it is stored
1.75 s later (one recording). A write watch on a real one gave the calls [live]:

- `+0x8FC57C` is the only direct call to `+0x9009A0` [static]. The object it is given is not Jin's
  pawn, so its `+0xBA8`, `+0xBB0` and `+0xBD8` are not the pawn's.
- `+0x900F47` loads 15.0 from `+0x11340F0`, and `+0x900F51` calls `+0x8E7AA0`. That
  checks whether the clock is inside a pair of times, with the limit on either side,
  and keeps the sums within 32 bits. If it is, the sword is not put away [static].
- After three more checks (5 s, 1 s and 5 s), `+0x900FCA` starts it. The check at
  `+0x900F31` can skip all of them. What it is for is not known [static].

The mod changes only `xmm2` at `+0x9013BF`, from 15 to a day, while the player holds
the sword or slides it out or in. Bytes: `8B D3 E8 DA 66 FE FF`. The constant is not
written, because other code may use it. It stayed in his hand for over 60 s [screen].
To find it again after an update, watch writes to `+0x198` of Jin's block (below):
it is 1 while the sword is being put away.

`+0x2A0` of the block changes when the sword is drawn or put away, but it is a **count**: it
went from 7 to 0 in one go when a save loaded [live]. What it counts is not known. No
code was found that uses the list of names with `KatanaNoStow` and `KatanaNoRelax`.

### Carried objects

Jin's carried objects are separate from his skeleton, with vtable `+0x1208CB0`. Each
has its root matrix at `+0x150` and **the joint it is attached to at `+0xF0`** (32-bit).
That number matched the recorded place in every stored and drawn sample. The objects
follow the pose after the mod's edits [live].

- **Sword:** joint 592 when stored, 637 when drawn [live]. Putting 637 back in his
  edited right hand puts the sword there, at the game's own angle [screen].
- **Scabbard (probably):** 592, and 639 for about two seconds in one recording [live].
  A second pair on joint 594 may be the tanto and its sheath.
- While stored, +Z of joint 592 points back and about 28 degrees down, along the
  scabbard. The sword's box runs from -23.7 cm (handle) to +85.6 cm (tip) on Z [live].
- Jin's `+0x9C8` leads to a block with the list of objects (from `+0x1E8`, 16 bytes
  each). Its `+0x2B8` is the drawn sword, or 0 [live].
- LB draws without a swing. X and Y draw and swing. The joint changes within about
  1/60 s of the press. Holding D-pad right for 0.8 to 1.1 s puts the sword away, and
  the joint changes back 2.5 to 3 s after the press starts [live]. The player also pushes
  the right stick right. D-pad right alone, sent by the mod, never worked. With the
  stick as well, it did [live].
- **The scabbard moves on his hips:** against joint 3, joint 592 was typically 11 cm and 21
  degrees from its stored place while the sword was drawn, and up to 96 degrees. Many of
  those samples may be one paused pose [live].
- **The bow:** while it is out, the game stores the sword and refuses to draw it, so it is
  on joint 592 with the scabbard, and cannot be hidden alone [live].
- **The blades are curved**, toward +Y, and hardly along X. In three other katanas of the
  game, the middle of the blade is on a circle of 4.5 to 5.2 blade lengths, level about a
  fifth of the way along (measured from their extracted meshes, which are not in this
  repository). Jin's own is flatter. The boxes of his katana and scabbard (object `+0x28`,
  then `+0x290`) are Y -5.5 to +5.6 and Z -23.7 to +85.6, and Y -4.0 to +5.3 and Z -15.4
  to +88.5 [live]. A radius of 600 cm, level 16 cm from the guard, fits in them and
  looks right. At 400, the blade came through the side from half way out [screen].
- **The stored sword is rolled half way** from how it is held. Turning joint 592 by 180
  degrees round its Z fixes that for both the sword and the scabbard [screen].
- **A real pull is not along the scabbard:** one-handed, the player's hand moved 96 cm, but
  only 63 cm of it along +Z [live].

**Not settled:** the enemy notes below say that actor `+0x9C8` leads to a 12-slot
target ring. Both may be right for different kinds of actor, but that was not checked.

### Settings

`+0x462060` applies the quality presets; case 5 sets the highest values. The
anti-aliasing names near `+0x1485588` are Off, SMAA, SMAAT2x, TAA, DLAA, FSR and
XeAA, in that order [static]. `AA=5` removed the jagged edges, and
`DynamicResolutionTargetFPS=0` is dynamic resolution off [screen].

**Environment volumes** (cutscene quality and shading; [STEADY-RENDER.md](STEADY-RENDER.md)):
353 values, names at `+0x181E2D0`, notes at `+0x181EE00`, types at `+0x1261B30`, defaults at
`+0x181F9F0` [static]. `+0x61B5A0(owner)` blends the owner's volumes and copies the result to
`owner + 0x110 + number * 0x20` (value at `+0`, number at `+0x10`, type at `+0x14`) [static].
Cutscenes ("polycuts") raise `DOF_HIGH_QUALITY`, `TERRAIN_POM_QUALITY`, `TERRAIN_CLOSEUP_MODE`,
`FUR_SHELL_COUNT_MAX` and the `LOD_ADJUST_*` multipliers through their volumes (the notes
say so; which ones a cutscene sets is not seen live yet).

### Audio

`AK::SoundEngine::SetPosition` is `+0xF25A90` (body `+0xF25AB0`). Objects 0
(Listener), 1 (Pad Listener) and 2 (Haptics) are the default listeners and get the
same transform [static]. Positions are in metres with Y negated. The listener turns
with the head; early samples showed no jumps, and a longer session had 3 turns over
10 degrees [live], whose cause was not investigated. A reported left/right problem
was not reproduced and may have been user error, so nothing was changed.

### Open or unsuccessful

- **Built-in side-by-side stereo:** settings exist at `+0xBC`..`+0xC8`, but they are
  not saved, and no drawing code that uses them was found [static]. Probably unused.
  The search could miss values that are copied elsewhere first.
- **Second view in the same frame:** not found. `View` objects are constructed in
  several places, and the loop at `+0x642BEB` poses extra views, but how a view is
  submitted for rendering is unknown.
- **FSR 4:** AMD's per-process record listed only FSR 3 (`1.0.1.41314`) in the seven
  sessions checked, although the driver's `amdxcffx64.dll` was loaded [live]. The
  driver-side switch, native AA versus upscaling, and the ASI loader are unchecked.
- **Weapon sockets:** the sword's joints are known (see "Carried objects"). The bow (type
  10 in Jin's things, holder `pawn+0x9C8`) hangs on joint 5 (his back) when put away and
  on joint 639 when out, its object (`+0x150`) exactly on that joint; the arrow in the right
  hand is probably type 25, on 637 [live, bouts 17 and 19]. The bow's object has its own
  skeleton (`+0x38` -> `+0x278`) [live].
- **The arrow's launch** is `+0x8734E0(launcher, arrow, aim)` [static]. It sets the
  arrow's owner, its speed (`+0xBAC150`, arrow `+0x650`) and launch place (arrow `+0x640`).
  For the player (a flag its helper `+0x8733E0` sets) it turns the arrow toward the main
  view's middle line: the point 10 cm past the arrow along the view's final forward
  (`+0x140`) from its final place (`+0x170`), read at `+0x8731EC`; others aim at their target
  through `+0x8F3720`. Then the aim (`+0x872B60`, a switch on the aim's kind at `+0x30`:
  a direction times the speed, or a point reached in a time) writes the velocity to
  `[rsp+0x70]`, with a target id at `+0x10` and a point at `+0x20`; the arrow takes the
  velocity through its vtable `+0x178`, and the target through `+0xBAC620` (arrow `+0x720`,
  `+0x730`). The arrow's class: constructor `+0xBA8780`, vtable `+0x1274618`; its flight
  traces with the filter `+0xBA94A0` [static]. The mod's hooks are at `+0x873679` (the turn)
  and `+0x8737A5` (the velocity) [static; not yet seen live].

## The vendored safetyhook is modified (2026-12-09)

`externals/safetyhook` (BSL-1.0, cursey; THIRD_PARTY_NOTICES.md) carries one fix of ours (commit
fe84d8b7). Upstream, `MidHook::setup` wrote the jump to its stub first and stored the stub's
return address (the trampoline) only after; a game thread that ran the hooked code in between
ran our destination and then returned to address 0. Bout 264 died that way about 3 s after start,
while `MoreEnemies.cpp` made its mid hooks (Windows: BEX64, execute at 0, no CRASH line of ours).
Now `InlineHook` hands `MidHook` the finished trampoline before it patches the target, so the stub
is complete before any thread can reach it. It covers every mid hook of the mod. Test:
`mid_hook_race_selftest` (four threads run each target while it is hooked; the old code fails 5
of 5 runs). The license does not ask for a modification note; this is it, for whoever updates
safetyhook: carry the fix over or check upstream has its own.

## Probe (tsushimavr.asi) — what it observes

- `D3D12CreateDevice` export hook (safetyhook inline), then vtable hooks per
  interface table.
- Device: `CreateCommandQueue` (slot 8), `CreateCommandList` (12),
  `CreateDescriptorHeap` (14), `CreateConstantBufferView` (17),
  `CreateCommittedResource` (27), `CreatePlacedResource` (29).
- Queue: `ExecuteCommandLists` (10).
- Command list (per vtable): `SetGraphicsRoot32BitConstants` (36),
  `SetGraphicsRootConstantBufferView` (38),
  `SetGraphicsRootDescriptorTable` (32), `OMSetRenderTargets` (46).
- Factory: `CreateSwapChain` (10), `CreateSwapChainForHwnd` (15),
  `CreateSwapChainForComposition` (24). Swapchain: `Present` (8), `Present1` (22).

### Measured at the main menu (1600×900, 160 fps)

```
devices=2 queues=7 swapchains=1 listVtables=3
root CBVs: 12 distinct VAs, all inside tracked UPLOAD buffers (cbvUnknown=0)
root32:    two key groups only (root 0 offset 0, root 1 offset 0)
tables:    ~66k calls, every GPU handle matched a tracked heap
descriptor scan: ~1.05M descriptors read, 0 CBV-like (VA in upload map)
```

Reading descriptor memory directly (`{u64 BufferLocation; u32 SizeInBytes}`)
found no camera-like descriptor either, so the camera is most likely in a
DEFAULT-heap buffer (structured buffer / constant buffer copied per frame),
not in an upload heap.

### Root CBV contents

The 12 root CBVs hold small flag blocks (`1,1,0,0`, `0,0,0,1`, …), not matrices.
They are per-frame/utility constants.

## GoTFix signatures (commit 55ebc6a, 2024-05-21)

These are for the 2024 build; validate against `v1053.9.0623.1807` before use.

| Feature | Pattern |
|---|---|
| Resolution | `89 ?? ?? ?? ?? ?? C1 ?? 03 89 ?? ?? ?? ?? ?? 41 ?? ?? C1 ?? 03` |
| Letterbox flags | `83 ?? ?? ?? ?? ?? 00 7C ?? 48 ?? ?? 48 ?? ?? FF 90 ?? ?? ?? ?? 84 ??` (+0x9; `rdi+0x75A/0x75B`) |
| Cutscene FOV | `0F 28 ?? E8 ?? ?? ?? ?? F6 ?? ?? ?? ?? ?? 01` (`xmm6`, radians) |
| Aspect limit | `89 ?? ?? 84 ?? 74 ?? 84 ?? 74 ?? 48 ?? ?? ?? 48 ?? ?? ?? E8 ?? ?? ?? ??` |
| FOV slider limit | `74 ?? F3 0F ?? ?? ?? ?? ?? ?? 0F ?? ?? ?? 88 ?? ?? ?? ?? ?? 0F ?? ?? ??` (+0x2; `xmm0`) |
| Movie name | `F7 ?? ?? ?? ?? ?? 48 ?? ?? ?? 48 ?? ?? ?? 01 00 00 00` (`rsi+0x48` → char* +4) |
| Movie player | `0F ?? ?? 0F ?? ?? ?? 0F ?? ?? 73 ?? 0F ?? ?? 89 ?? ?? F3 0F ?? ?? F3 0F ?? ??` |

Next step is to scan for these in the current executable and, if the FOV
pattern still hits, log the registers at that instruction (camera `this` pointer
is likely in `rcx`/`rdx`).

## Memory scan (camera hunt)

The probe watches `scan.trigger` in the game folder. Creating the file makes a
background thread scan all writable committed memory for 4×4 matrices with an
orthonormal 3×3 basis and an affine last row/column; results go to
`scan_<tick>.txt` as `address|module|m0..m15`.

Protocol:

1. Stand still in gameplay → create `scan.trigger` → `scan_A.txt`.
2. Turn ~90° with the camera, stand still → `scan.trigger` → `scan_B.txt`.
3. `python tools/diff_scans.py scan_A.txt scan_B.txt` — the camera view matrix
   is the address whose basis rotates ~90° while its translation barely moves.

## Open targets

- Camera view/projection storage (DEFAULT heap or game object).
- Camera write function (post-update hook point).
- Player transform and skeleton pose buffer.
- Input path and the game's block/parry entry point.
- Cutscene/menu state flags (GoTFix's letterbox fields are a start).
- Pass census: which command lists contain the view-dependent scene passes.

## Camera transform — CONFIRMED (2026-11-21)

> **Superseded on 2026-11-29.** VR no longer uses this address. See "Current
> findings" at the top.

Found with the memory scan + an external write test (`tools/poke_matrix.py`).

- Candidate address in the first gameplay session: `0x203C90E81A0` (heap; changes
  every launch, so a stable pointer chain is required).
- Writing a +25° yaw into its 3×3 basis (translation row `m12..m14`, orthonormal
  basis) rotated the **whole view** into Jin's shoulder and up at the sky; a +10°
  poke on the neighbouring paired matrix (`0x203C90E7EA0`) changed it further.
  This is live camera state, not a prop.
- Restoring the original 64 bytes did **not** reset the camera: the rig integrated
  the written orientation. Recovery requires a save reload/restart — do not poke
  without expecting to reload.
- The object sits in a cluster of 4×4 transforms with translations ~
  `(6360, -675210, 780)` (cm-scale world). Neighbouring matrices are likely the
  camera rig / paired view matrices; the exact live one still has to be separated
  from its siblings.
- Working theory: write an HMD delta onto the game's camera transform **after** its
  update, and subtract the same delta from the state the game reads back, so the rig
  does not integrate the VR pose.

### Next probes

1. Pointer scan for the matrix address → stable pointer chain (module + offsets).
2. Identify the update function that writes the matrix (hardware breakpoint or
   static xrefs once a stable object base exists).
3. Test a per-frame write from the probe (held offset, not a one-shot poke) and
   verify no rig drift.
4. Repeat with the FOV mid hook (`module+0xA33211`) forced by a cutscene or photo
   mode to tie the FOV scalar to the same camera object.

### Held-offset result (same session)

`tools/hold_matrix.py 0x203C90E81A0 --yaw 10 --seconds 1.5` (read-modify-write
every 4 ms) produced **no visible change** in during/after screenshots, while the
earlier one-shot **absolute** 25° write moved the whole view and persisted. The
rig had been recovered to a normal third-person view with mouse look before the
hold test.

Interpretation: this address is **rig/target state**, not the final render view
matrix. A small per-frame offset is corrected by the rig before rendering; a
large absolute write corrupts the target and moves the camera. The renderer's
view matrix is derived elsewhere (likely the DEFAULT-heap constants the probe
could not read).

The pointer scan for the exact address found zero pointers; scanning the
containing allocation produced only arena self-references, so the object is
addressed as `base + offset` or through a custom allocator.

### Next: page guard

Build a page-guard/VEH probe that arms `PAGE_GUARD` on the 4 KB page containing a
chosen camera address and logs the first faulting RIP plus access type
(read/write). That identifies the code that consumes or writes the rig state;
then follow it to the derived view matrix and the camera update.

## Page-guard hit — camera matrix writer (2026-11-21, session 2)

> **Superseded on 2026-11-29.** The "camera palette" here is skeleton data, not
> the camera. Kept as history; see "Current findings" at the top.

Second launch, found the camera pair with the external matrix scan
(`tools/matrix_scan.py`): candidate `0x4E6C62A32C0` (small translation
~`(25, -1.7, 157)`) rotates with the mouse. Armed the page guard on it.

```
guard: write rip=00007FF7103AF068 (module+0xEDF068) fault=... thread=17992
guard: rax=000004E6C62A3080 rbx=00000021360FF560 rcx=000004E68E06C9D0
       rdx=000004E68E067570 rsi=000004E6C629C000 rdi=0x290 rbp=0x290
       r8=0x34 r9=0x7710 r13=0x160
stack: +0xEDF068 <- +0xB2E6AC <- +0xB2D9C9 <- +0xB2DD74
       <- +0x576FCA <- +0x5771A3 <- +0xEED5D6 <- +0xEEDB8F
```

Disassembly at the return address `module+0xB2E6AC` shows the call immediately
before it:

```
+0xB2E1AA  mov rdx, [rbx+0x168]
+0xB2E1B1  mov r8d, ebp
+0xB2E1B4  mov rcx, rsi
+0xB2E1B7  call 0x7FF7103AEEF0      ; module+0xEF1D90
+0xB2E6AC  ...
```

`module+0xEF1D90` is a **matrix/transform batch builder**: it writes 4×4 matrices
to `[rax-0x80]`, `[rax]`, `[rax-0x40]`, `[rax+0x40]`, … and the guarded camera
matrix is one palette entry (`rax=0x4E6C62A3080`, camera matrix at `rax+0x240`).
`rbx` is the source object: matrices at `[rbx+0]..[rbx+0x30]`, a count at
`[rbx+0xF8]`, and a buffer pointer at `[rbx+0xA8]`.

Next: disassemble the deeper frames (`+0x576FCA`, `+0x5771A3`, `+0xEED5D6`,
`+0xEEDB8F`) to identify the camera update that feeds this batch, then hook the
call site or the builder and intercept the camera palette entry.

## Builder return hook — result (session 3)

> **Superseded on 2026-11-29.** The "camera palette" here is skeleton data, not
> the camera. Kept as history; see "Current findings" at the top.

Hooked `module+0xB2E6AC` (the return site after the builder call). It fires
~2400 times per second; `ctx.rax` stays constant at a zero-filled object
(`0x37B4452E480`), and `[rax+0x240]` is all zeros. **`rax` at the return site is
not the palette base**, so this return hook cannot address the camera entry.

The builder prologue explains the destination:

```
+0xEF1D90  mov rax, rsp
+0xEDEEF3  sub rsp, 0xD8
...
+0xEF1D90+0x43  lea rax, [rcx + 0x80]
```

Destination base = `rcx + 0x80`. At the VEH hit, `rax = 0x4E6C62A3080`, so the
builder entry had `rcx = 0x4E6C62A3000`. The camera matrix is at
`rcx + 0x80 + 0x240`.

### Next experiment

Hook the builder **entry** at `module+0xEF1D90`:

1. Save `base = rcx + 0x80` in a thread-local.
2. Test `[base+0x240]` for a camera-like matrix (orthonormal basis, non-zero).
3. At the call-site return (`+0xB2E6AC`), if the thread-local base is camera-like,
   apply the HMD delta to `[base+0x240]` and log `base`.
4. Filter out the other ~2400 calls per second: only the camera palette candidate
   gets the write.

If the entry matrix is uninitialized before the builder, mark the base by its
`rcx` range/shape instead (the palette buffer is a large committed block) and
verify with a one-shot guard.

## Camera control VERIFIED (2026-11-21, session 3)

> **Superseded on 2026-11-29.** The "camera palette" here is skeleton data, not
> the camera. Kept as history; see "Current findings" at the top.

The entry/return hook works. Live status in gameplay:

```
camera: status calls=98960 base=000002CDBC220080 readable=1 like=1
camera: status calls=99096 base=000002CDBC28C080 readable=1 like=1
```

Two camera-like bases alternate (double-buffered). Writing `camera_yaw.txt=10`
and targeting `0x2CDBC28C080` produced:

```
camera: applied yaw=10.00 to base=000002CDBC28C080 camera=000002CDBC28C2C0
```

Screenshots during/after show the whole view rotated (Jin moved left in frame)
and restored at yaw 0. This is usable camera injection for head tracking.

Live controls (next to the DLL):

- `camera_target.txt` — hex base address to modify.
- `camera_yaw.txt` — degrees; 0 disables.
- `camera_reset.txt` — clears the candidate list.

Open issue: the target base alternates between two buffers; the next hook
revision must apply the pose to both (or select dynamically) so every frame is
consistent.

## Next: hardware watch on the look-at target (2026-11-21, session 4)

> **No longer needed.** `View::SetPose` solved this; see "Current findings" at
> the top.

Yaw/pitch written onto the palette camera at `module+0xB2E7F9` are ignored, and
writing `[rbx+0x98]+0xC0` crashed the game, so the view direction is produced
upstream from a look-at target. The page guard cannot see reads, so the probe
now has a hardware watch: `hw.trigger` arms DR0-DR3 on up to four data
addresses, resolves `rbx`/pointer expressions with `VirtualQuery`, and logs the
first unique RIPs with registers. Format, limits and the live procedure are in
[HW-WATCH.md](HW-WATCH.md); `tools/hw_watch_example.trigger` is ready to copy.

Candidate watch set for the next run:

```
rbx=caller            # object logged as "camera: caller rbx=..." every 2 s
[rbx+0x98]:8          # head of the camera-like matrix buffer
[rbx+0x98]+0xC0:8     # the entry that crashed when written
[rbx+0x20]:8          # candidate look-at target pointer A
[rbx+0x26]:8          # candidate look-at target pointer B
```

The hits for the last three slots name the code that consumes the target; hook
that code (or the field's writer) instead of the palette.

## Enemy targeting — health model CONFIRMED statically (2026-11-23)

String census + targeted xrefs (no full analysis; `tools/ghidra/XrefStrings.java`
scans RIP-relative LEA/MOV/CMP and data pointers, resolves functions via
`.pdata`). The exe carries ~1750 gameplay keyword strings: component names
(`CDamageArbiter`, `CCombatManager`, `CHealthMeter`), blackboard keys
(`TargetList`, `CurrentTarget`, `MeleeTarget`, `ENEMY_ROSTER`) and debug keys.

### The debug dump that gave the layout

`module+0x4E6740` (0x36A bytes) writes a damage-target debug record. Field
names and sources:

| key | source |
|---|---|
| `dmgadjhp` / `dmgadjblkp` | ints at record-B `+0x94` / `+0x98` (XOR-encoded) |
| `dmgtarget` / `dmgowner` | actor names via handle resolver `module+0x43BAC0` (`return [handle+8]`) |
| `dmgstepcurhp` | **float at actor `+0x1974`** (type gate below) |
| `dmgstepcurblkp` | actor `+0x1980` |
| `fKill` | `module+0x850460` lethal test |
| `dmgab` | actor `+0x9C8` -> 12-slot target ring (see below; not settled, see "Carried objects") |

### Health fields (build v1053.9.0623.1807)

- **actor `+0x1970` = max health (float), `+0x1974` = current health (float).**
- `module+0x69F4D0` = SetCurrentHealth: stores the new value, fires event `0x66`
  with (old, new), and pushes the value into the health-meter component reached
  via actor `+0xB8` (lookup `module+0x92D820`, meter setter `module+0xB36050`).
- `module+0x69F700` = SetMaxHealth: stores `+0x1970`, event `0x67`, clamps
  current health, meter setter `module+0xB36070`.
- `module+0x850460` = lethal test: damage record `+0x30` -> target actor;
  damage amount at record `+0x94` is XOR-decoded with the dword at
  `module+0x139D590`; kill when `0 < hp <= damage`.
- Actor type comes from **vtable `+0x20`**; combatants return **14..17**.
  A raw disp scan found 33 accesses to `+0x1974`; the only float store is
  `+0x69F4D0`, plus one imm32 init in the pawn constructor `+0x689940`.
- Pawn vtables (type getter `mov eax,14..17; ret` at vtable `+0x20`):
  `+0x113FB70` (type 14, ctors `+0x689940` / `+0x68B3E0`), `+0x11849C0`
  (type 17, ctor `+0x823C80`), `+0x1214EF0` (type 15, ctors `+0x8DEA80` /
  `+0x8E0B50`). Unverified cluster: `+0x1295C98` / `+0x1295D58` / `+0x1295E18`.

### Targeting ring

From the debug dump: actor `+0x9C8` -> component with a 12-entry ring —
index at `+0x1668` (mod 12), count at `+0x166C`, entries stride `0x30` with a
qword at `+0x1688` (`-1` = empty) and an int at `+0x169C` (`0x7FFFFFFF` =
empty). This is the lock-on/target list the `dmgab` key formats.

### Name tokens (for later blackboard work)

The giant registrar `+0xE7060..+0x32ADE1` writes `{namePtr, 0, hash, -1}`
descriptors: `HEALTH_METER` -> `+0x18282D0`, `MELEE_TARGET` -> `+0x1851150`,
`ENEMY_ROSTER` -> `+0x18A3C20` and `+0x18A4060`. No direct code xrefs to the
descriptors were found (consumed via hash lookup, not by address). Component
pool registrar is `module+0x4D3950` (`CDamageResult` stride `0x210`,
`CDamageRec` `0x120`, `CCombatThreat` `0x40`).

### Opt-in probe: enemy_scan.txt

`src/game/EnemyScan.cpp` (namespace `tsv::enemy`, started from `probe::Start`).
Create `enemy_scan.txt` next to the DLL during gameplay; the file is consumed
and one bounded pass runs (1536 MB / 4 s / 300 k regions / 4 M object tests,
16 KB SEH-guarded chunks, `VirtualQuery` before every region, never writes):

1. Anchor = last eye pose (game cm). Sweep the private heap from the 1 TB arena.
2. Every qword pointing into the main image is an object start; keep it when
   `+0x1970/+0x1974` hold a plausible (max, current) float pair, or the vtable
   is a known pawn vtable (fallback: adjacent float-pair guess in the first
   0x2000 bytes).
3. Position = bone palette root (`+0x278`, or `+0x38` -> rig `+0x278`), same
   validation as the rig scan; keep actors within 30 m; `self=1` when a bone is
   within 60 cm of the head (Jin's own rig).
4. Log + write `enemy_scan_<tick>.txt`, then re-read every candidate after
   750 ms and mark `stable` / `changed` / `gone`.

Expected log lines:

```
enemy: watching enemy_scan.txt in <game dir>
enemy: scan anchor=(x,y,z) image=...
enemy: candidate obj=... vt=+0x113FB70 known pos=(...) d=...cm hp=.../... blk=... hpoff=+0x1974 route=1 self=0 palette=...
enemy: pass regions=... bytes=...MB objects=... hpHits=... actors=... faults=... limited=... wrapped=... ...ms
enemy: recheck obj=... hp=...->... max=...->... d=...cm stable|changed|gone
enemy: wrote <game dir>\enemy_scan_<tick>.txt
```

Status: static confirmation only — the probe has not been run in-game yet.
Strongest lead for VR melee aiming: enemy world position from the palette root
(same structure the rig scan already validates for Jin) plus the `+0x1974`
health float for hit confirmation. A damage hook is not required: the game
applies its own damage when the virtual X attack connects.

## Rays (2026-11-30)

[static] is from reading the code, [live] is from the running game, and [screen] was seen
in the headset.

```
bool Ray(world, start, end, filter, hit, normal, object, part, fraction)   +0x5950E0
```

- `world` is the fixed object at `+0x1EF29D0`. `start` and `end` are four floats in world
  cm (Z is up; the mod sets the fourth to 1). Any output can be null [static].
- `hit = start + fraction * (end - start)`, for the nearest hit. A miss has a fraction of
  2, and the function returns `fraction < 1.5` [static]. In a test, the game cast 32,039
  rays. Of the 12 logged in full, all 9 hits had an object and a normal 1.000 long that
  faced the start. The 3 misses had neither [live]. It is not known what `part` is (one was
  -1016957386).
- **Filter:** a pointer to `{function, data}`. The nearby-object search (`+0x596350`) calls
  `function(data, entry)`, and leaves the object out if it returns 0. If the function is
  null, it keeps every object. The pointer to the pair cannot be null [static].
- **Jin's own ground check** (`+0x9C1F10`) uses the filter `+0x594F20`. Its data is
  `[[Jin + 0x328] + 0x40]` (`+0x58D960`). `+0x595B90` leaves out objects that match it,
  so it probably leaves Jin out [static].
- **Threads:** the function uses its thread's own temporary memory [static]. Jin was posed
  on 11 threads, and only one of them cast rays after it first posed him. In another
  test, every camera update that tried the mod's ray was on one thread, where the game
  also cast rays [live]. So the mod only casts in the camera update (`SetPose`), on a thread where
  the game has cast a ray. A hook at `+0x595505`, inside the function, notes those threads
  (bytes `48 8B 44 24 70`).
- **The mod's own rays:** a ray down at Jin's feet took about 3 microseconds, and 14 at
  most. While he moved on foot, 17 hits on slopes of 0 to 11 degrees were within 0.3 cm
  of his feet [live]. Dropped things then lay along the ground in the headset [screen],
  with slopes of 0 to 50 degrees (the mod's limit) in 30 landings [live].
- **Water:** one test hit a flat surface 35 cm above his feet [live]. The player was
  probably in shallow water then, and the katana landed on the surface of water
  [screen]. People, horses and moving objects have not been checked.
- **Surface type:** `int SurfaceOf(object, part, hit)` at `+0x9E4A00`, with a ray's
  outputs. It returns the object's own number at `+0xA0` of `[object]`, unless that is -1.
  Then it returns 0 if `part` is -1. Otherwise, the terrain goes on to `+0x62FDF0`, where
  `part` is a place on the map and not an index, and other objects use a list at `part`
  [static]. `+0xC695F1` is a ray whose hit goes straight into it [static].
- **Surface numbers:** the order of the table of names at `+0x17B6AC0`: 0 Unspecified,
  1 Leaves, 2 Stone, 3 SolidMetal, 4 Ice, 5 Bamboo, 6 Water, 7 Wood, 8 Body, 9 Dirt,
  10 Grass, 11 Gravel, 12 Tile, 13 Fabric, 14 Sand, 15 Snow, 16 Leather, 17 Ash, 18 Mud,
  19 PackedDirt, 20 Straw, 21 Puddle, 22 Moss, 23 RiverRock, 24 RedGoo and 25 Ink. That
  the numbers follow that order is an inference. In 14 landings the game gave 2, 6, 7, 11
  and 17 [live]. The player saw the katana lie down on water and rock, and stick in other
  surfaces, as expected [screen]. No other number has been seen.
- **Object flags:** an entry's first value points to its data, with flags at `+0x68`. Most
  of the game's 26 possible filters test them. For example, `+0x594F20` (the mod's
  ground filter) needs 1 or 4, and `+0xBA94A0`, probably for arrows, masks them with
  `0x207` [static]. The mod can use its own filter function [live].
- **Flags that were hit from the head to a hand** (2026-11-30) [live]:

  | Thing | Flags |
  |---|---|
  | House wall, fence or post | `0x3B` |
  | Rock | `0x83B` |
  | Tree trunk | `0x103B` |
  | Person | parts with `0x1` and `0x2` |
  | Horse | parts with `0x1`, `0x2` and `0x28` |
  | Grass or a bush | `0x200` |
  | Water | `0x4` |
  | One invisible wall, and open air | nothing for `0x1` to `0x400` |

  The hands use flag `0x2`. The test does not show that the hand reached the invisible
  wall, so others may differ. With this flag, hands stopped before the visible surface
  of big rocks and carriages, and not at metal railing ornaments [screen]. The causes are not
  known. A ray for the hands usually costs 1 to 2 microseconds [live].
- **Likely relatives, all with the same `world`, and none tested [static]:** `+0x594770`
  (a ray that only returns yes or no), `+0x593CF0` (several rays, with a list of hits),
  `+0x595B30` (probably the ground under a point, through `+0x5954A0`), and `+0x596D20`
  (queues rays for a background job, and returns a number for the answer).
- **How it was found:** a write watch on the height at `+0x188` only found the code that copies
  his matrix (`+0x93F8D0`). His own data had points above and below his feet at `+0xEB0`
  and `+0xEC0`. A write watch on those found `+0x9C1F10`, which led to the rays [live]. The
  `file.cpp:line` labels in the exe did not help.

## Moving Jin (2026-11-30)

- `+0x93FA80` checks the next position at `+0x220`. If it is valid, it copies it over the
  current one at `+0x120`, and `+0x200` and `+0x210` over `+0x1E0` and `+0x1F0` [static].
  `+0x93F8D0` then updates the matrix at `+0x150` [live].
- The mod hooks `+0x93FBE5`, after the checks and before the copy (`rbx` is the object,
  bytes `0F 10 83 20 02 00 00`). It adds to X and Y of the next position, for Jin only.
- In the first four of six 50 cm moves, he moved 49.9 to 50.1 cm and stayed there for at
  least 2 s. The game's own movement along them was 0.0 cm. The mod never changes his
  height, but it changed by 1 to 10 cm, so the game adjusts it [live]. In the sixth, the game
  moved him 48 cm back. The player saw a wall stop him [screen], probably in that one.
- With room scale, the camera update and this copy were on the same thread in all 36 log
  lines. In the 60 readings while he rode, it did not move him [live].

## How the game holds the sword (2026-12-01)

From 2,666 samples of the game's own pose, before any edit by the mod [live]. Places
are in the space of the object's joint, in cm. The directions are the hand joint's own
X, Y and Z there.

- **Right hand on the sword (joint 637):** wrist at (-3.13, 6.89, -2.98), X (-.01, .64,
  -.77), Y (-1, -.01, 0), Z (-.01, .77, .64). In 867 of 1,360 samples with the sword
  drawn, 95% were within 0.44 cm and 3.8 degrees. Its four fingers are round the hilt
  from Z -1.8 to +5.3. A second grip, in 265 samples, had the wrist at (-3.19, 8.64, 1.32).
- **Left hand on the sword, for two hands:** wrist at (5.97, -3.13, -15.91), X (-.73, .07,
  .68), Y (.21, .97, .12), Z (-.65, .24, -.72), in 208 samples. Its fingers are at Z -15.1 to
  -9.2.
- **Left hand on the scabbard (joint 592, the sword put away):** wrist at (7.66, -6.43,
  20.86), X (-.42, .67, -.61), Y (-.90, -.39, .19), Z (-.11, .63, .77), in 113 samples, 95%
  within 0.9 cm and 1.8 degrees. Its fingers are at Z 15.5 to 20.9. The mod uses this one.
  - Near joint 639 with the sword drawn, the wrist was 2.6 cm from there, and the hand
    was turned by 21 degrees (39 samples).
  - Another place near 592, (4.24, -4.57, 9.35), was probably while riding (227 samples).
    What the hand holds there is not known.
- **The fingers in each grip,** as the bends of the knuckle, the middle and the tip joint (in
  degrees, around each joint's own Y, for the index, middle, ring, little finger and thumb):
  - Right hand on the sword: 41/46/86, 63/81/40, 70/71/35, 80/57/33, 18/34/37.
  - Left hand on the sword: 61/61/50, 74/51/51, 82/40/51, 79/17/59, 16/52/60.
  - Left hand on the scabbard: 23/50/55, 31/69/33, 34/59/33, 42/31/24, 3/-20/-11.
  - 95% of the right hand's samples are within 1.8 degrees of these, and the left's
    within 16. The straightest hands in the recording are the skeleton's default pose, where
    almost every bend is 0.
- **Z 0 of the sword is not the guard.** The fingers reach +5.3. With a ring that followed
  the left hand, the player marked the guard at 8.2 and 8.0 [screen]. The marks of the hilt's
  bottom and the blade's tip were 3.7 and 2.2 cm from the edges of the object's box, which
  can be bigger than what is seen. The guard is probably at 6 to 8.
- The scabbard's mouth was marked at 8.0 and 7.4 [screen]. But the marks of its far end were
  5.9 cm apart, and 18 cm from the edge of its box. So its place is not proven, and the
  mod still uses 0.

## Touch sensors of the left controller (2026-12-01)

Through Virtual Desktop's OpenXR runtime, with the `oculus/touch_controller` profile:
- `thumbrest/touch` changes when the player's thumb is on the thumb rest [live].
- The left `thumbstick/touch` is active, and the runtime says that the action is bound to it.
  But it stayed 0 with a thumb on the stick, also when the stick was clicked or moved by
  up to 0.84 [live]. A second action for both sticks gave the same.
- The right stick's touch, the left X and Y touches and both thumb rests do change [live].
  No other sensor changed instead of the left stick's. A thumb at rest did not move the
  stick: its position was exactly (0, 0).
- SteamVR's controller test, without the mod, also shows only the right stick's touch. So
  it is lost before the mod: in Virtual Desktop, or in this left controller. Which one is
  not known. It has not been tested on the headset alone.
- The runtime's public code reads both from the same `Touches` bits (`mappings.cpp` in
  mbucchia/VirtualDesktop-OpenXR).

## What hands do not stop at (2026-12-01)

A temporary test sent a ray from the shoulder through the player's fingertips, and 25 cm
past them, once for each of the 32 object flags. It left out Jin and what he carries.
- At four marks with a still hand, no flag gave anything. The last three of these, before
  a wall, are probably the metal ornaments that the player reported [live]. So either they
  have no collision shape, or they are so thin that the ray missed them. Which one is not
  known.
- At a wall where the hand stopped as it should, the flags 0x1, 0x2, 0x8, 0x20 and 0x400
  all gave the same place [live].
- The rocks and carriages with the empty air round them were not found again, so they are
  not measured.

## The sword at a tree, and what the rays leave out (2026-12-02, bout 21)

- **A tree that the drawn sword met** gave surface types Wood (7) and Unspecified (0) with
  flag 0x2: Wood 1,899 and Unspecified 397 hits in 9 s [live]. The ground near it gave Grass
  (10) and Dirt (9) [live]. So Unspecified is not only invisible things: some parts of a
  tree have it. Which parts is not known.
- **Why the sword went in** [live]: in those 9 s it let go 4 times because a point was more
  than 60 cm from the player's sword (the swing went on past the trunk), then went through
  until the player's sword was out ("still in it"). And in 3 s a ray along the blade found
  the trunk 267 times where the sweep of the point at that place did not ("between the points
  not found": 52, 35 and 180), while it met Unspecified 86, 50 and 260 times. A ray that
  starts inside a shape, or meets the back of a shape with one side, finds nothing, so the
  blade's line was probably already in the tree there. The video shows the blade across the
  trunk [screen].
- **Ornaments that hands go through:** the test of 2026-12-01 cast once for each of the 32
  flags, so it could only find things that have at least one flag. Something with flags 0
  is let through by none of those filters [static]. The mod's second ray now lets through
  everything without 0x2, 0x200 or 0x4 that is not a person, a horse or carried, and logs
  the flags and surface type of what it meets. Whether the game's ray asks the filter about
  things with flags 0 at all, and whether the ornaments have a collision shape, is not
  known.
- **The ray's `object` is probably the filter's entry**: both have their collision part at
  `+0x10`, whose `+0x10` is the owner (`OwnerOf` in GroundRay.cpp, `CharacterIn` in
  RealHit.cpp), and both start with the pointer to the data that has the flags at `+0x68`
  and, for `SurfaceOf`, the surface type at `+0xA0` [static]. The mod still only reads the
  flags of an entry that its own filter was given, so this is not relied on.
- **People's armour:** the surface types of the parts of a person that a swing meets are
  not known. Bodies (8) are expected for flesh. The `sparks:` line counts them.

## Real hits (2026-12-01)

[static], [live] and [screen] are as in "Rays". Two recordings of button fights only read
memory. The mod then made hits of its own.

### How the game makes a hit

| Step | Function | What it does |
|---|---|---|
| 1 | `+0x85AA40(request, mode)` | Copies a request into a damage record (the request is the record from `+0x30` on). Skips it if its id has already hit the target. 19 places call it. |
| 2 | `+0x84CEA0`, `+0x850940` | Makes the hit, and lets the weapon fill in who attacked (`+0x86F280`) |
| 3 | `+0x850CF0` | Very probably works out the damage (26 KB, not read in full) |
| 4 | `+0x85A4F0`, `+0x85A770` | Applies each hit, and the ones after it at `+0x1F8` |
| 5 | `+0x694180(target, hit)` | The damage function of people and Jin: slot `+0x1D8` of their vtables |

These are [static]. Steps 1 and 4 were also seen [live], all on one thread. In another
recording, that was also the thread of the camera update. So the mod makes its hits in the
camera update.

- **Hit:** `+0x28` state, `+0x2C` id, `+0x30` target, `+0x48` attacker, `+0x90` flags, `+0x94`
  health and `+0x98` block. Health goes from 70 to 28 with -42, for example. A killing blow
  is -3.4e38 [live].
- **Jin** is the pointer at `+0x34DBC30` (vtable `+0x1214EF0`) [live]. The enemies had vtable
  `+0x113FB70` [live].
- **A weapon** (vtable `+0x1208CB0`): `[[weapon + 0x5A8] + 0x28]` is its owner, for Jin and
  for enemies [live]. `+0x778` is 1 during an attack's hit window, about 0.1 to 0.16 s. `+0x87C470(weapon,
  open)` changes it [live].
- **A sword's hit:** `+0x875510(weapon, target, kind)`. With kind 0 and a closed window, it
  only keeps the target in `weapon + 0x780`. When the window opens, it is called again and
  makes the hit [live]. Other kinds use the id -1. Most of them did no damage, so they are
  probably blocked [live, inferred].
- **Collision parts:** the parts of an object (stride `0x28`) are in a list at its `+0x318`,
  and each has its attack's id at `+0x24`, or -1 [static]. A ray's `object` output is such a
  part. Its `+0x10` is the address `0x300` into the object it belongs to, for people [live].

- **Jin's things:** `[Jin + 0x9C8]` is their holder, the same as `weapon + 0x5A8`. Its `+0x28`
  is Jin, `+0x40` is a list of pointers to them, and `+0x48` is how many there are (19). The
  number at `+0x330` of `[thing + 0x28]` is its type: 7 is the katana (amount 25), and 6 is
  probably the tanto (amount 20) [live, in one session]. The mod found the katana like this
  at a start and after a death [screen].
- **A weapon's place** is the matrix at its `+0x150` (its position is at `+0x180`). `+0x875510`
  puts (0, 0, 0) and (0, 0, 100) through it, so a blade is along its Z. Jin's katana follows
  the drawn one: a point on it was 0.1 cm away in the middle, and 6.5 cm at most [live].
- **Kind 1 is not a block:** 7 of 9 of the game's own calls on Jin with it did no damage, and 2
  did 42.5. The mod then changed 11 calls from kind 0 to 1. 9 did 10 damage and 2 did 5,
  while the 7 that it left alone did 5 [live]. Its id is -1, which skips the check for a hit
  that was already made [static]. That is probably why it can count twice. The earlier ones
  without damage were probably because the player held LG.
- **There are two ways to hit:** the mod then skipped `+0x875510` for 6 attacks on Jin. After 5
  of them, he still lost health once. In the recordings, the physics contacts (`+0xAB5600`)
  ask for the same weapon's hit with the same id, many times. Both go through `+0x85AA40`,
  and the check for the id normally lets only one through. The mod now leaves them out
  there: 6 attacks that it met cost no health, and up to 153 more requests for one attack
  were left out [live]. Arrows are probably a third way, from `+0xBAD500`, with no id. The mod
  does not block those.

### A sword's request, as `+0x875510` builds it

The order of the calls is the game's [static], and the mod uses the same one [live]:

1. `+0x84BA70(request, id)` sets it up. `+0x84DEC0()` gives a new id.
2. `+0x85A0D0(request, target, part)`, then `+0x859F10(request, weapon, part, -1)`.
3. `+0x859BA0(request, position, speed, direction)`, four floats each: the world, cm and cm/s.
   The direction has to be 1 long, or all three are left out [static]. In 4 of the 5 checked,
   it was against the motion, so the mod uses the normal of its ray. That these are a speed
   and a normal is inferred.
4. `+0x859420(request, amount)`, with the 12 low bits of the number at `+0xA6` of the
   weapon part's data, then `+0x8599B0(request, tags)` with the list at `+0x90` and its count
   at `+0x98`.
5. `+0x859C30(request, 1)`, then `+0x85AA40(request, 0)`.
6. **Always clean up:** `+0x4BE270` with the pointer at `+0xC0`. Then, for `+0x48`, `+0x30`,
   `+0x28` and `+0x18`, `+0x842890(object + 0x10, address of the reference)`. The objects keep
   the addresses of these references, so the mod's request is never on the stack.

The weapon's part is the one at `+0x4` of `+0x58D4E0(weapon, [[weapon + 0x28] + 0x348])`. The
number at `+0x6` has to be one more. `+0x846E00(+0x847DF0(weapon), +0x847D80(target))` says
whether it may hit.

In the headset, the mod's 11 hits all worked, with an amount of 25. The 9 with a health
reading before and after did 25 or 35 damage [live] (there was no button attack then, and the
mod does not hit while one has its hit window open). Enemies took damage and one died
[screen]. It is not known why some did 35, whether enemies block these hits, and what the
game does with the speed and the direction.

## Broken guards (2026-12-02)

[rec] is from `record_states.txt` and `hit_log.txt` recordings (state and hit snapshots of
the first 0x2000 bytes of Jin and the enemy). Used by `src/game/Broken.h`.

- **Block points:** a person's most at `+0x197C` (25, 37.5, 50, 75 or 100 by type) and what
  is left at `+0x1980` (the debug dump's `dmgstepcurblkp`). `+0x1978` read 25 in every
  enemy. The dead read 0, and people who do not fight 0 of 0 [rec].
- A hit's second amount (hit `+0x98`) is block damage. Real swings carry none. The game's
  heavy attacks do (`19C00841` -31.25, `03C00041` -18.75 and -28.75), and a blocked attack
  is `03800041` with no health lost [rec].
- One guard break was recorded: a heavy attack `03C00141` (bit 0x100, seen only there) with
  -62.5 took a swordsman from 50 to 0. He stayed at 0 for the 1.4 s until the game's
  finisher; its next heavy attack, which did not kill, was a plain hit [rec]. Nothing
  refilled block points in the seconds recorded; how long a break lasts is not known.
- Not found: what makes the game's X on an enemy it would kill a finisher (`03C00001`, 250
  to 262 ms after X) or nothing at all (11 of 20 presses hit nobody). Nothing in the first
  0x2000 bytes of the enemy or Jin, nor distance or facing, separates them [rec].
- **Block damage on a request:** `+0x8593E0(request, amount)` stores it at request `+0xB8`
  with flag bit 10, unless bit 11 is set; `+0x858F90` is its opposite (a restore, `+0xBC`,
  bit 11). The health amount is `+0x859420` (`+0xB0`, bit 6) and a heal `+0x859710`
  (`+0xB4`). The game's callers (`+0x6A7A0D..+0x6A7A4A`) set each only when it is more
  than 0. The damage step reads them at record `+0xE0` and `+0xE8` (the request is the
  record from `+0x30`) [static].
- **The damage function applies it** (`+0x694180`, at `+0x694822`): block points = their
  old value + the hit's `+0x98` + any change of the most, kept in 0..most, set through
  `+0x69E000` [static].
- **The game's own guard break:** in the damage step at `+0x854E37`, for a person (type
  14 to 17) with block points left, when the hit's block damage is at least what is left
  and he is not dead (`+0x690B40`), it clears hit flag 0x20000000 and adds a tag that goes
  out with event 0x7B (`+0x85AF70`) [static]. The mod's hits with block damage go through
  the same step.
- **The front of a person** is the first row of his matrix (`+0x150`; his place is
  `+0x180`): it pointed within 30 degrees of Jin in 76% of 4,762 recorded moments of a
  fight, within 90 degrees in 90% [rec].
- **Not found: "he guards".** 20 X presses that the game blocked or that hit nobody,
  against 248 moments he did not guard (231 of his hits on Jin, 0.03 to 0.15 s before, and
  17 finishers that landed): no byte, u16, u32 or float in his first 0x2000 bytes tells
  them apart, besides health. `+0x3DFC` (compared with 1, 2 and 3 by the damage code, set
  by `+0x69ED10` with the death time) looks like a life state, not a guard [static]. The
  records now go to 0x4000 bytes.
- **An enemy's block makes no hit** [rec]: in bouts 14 to 19 no game X or Y that an
  enemy blocked with sparks reached the damage function (`+0x694180`, which every applied
  hit reaches: `+0x85A770` sends events 0x16/0x17 and calls it for every record with flags
  in 0x9FFFFFFF). Jin's own blocks do (`03800041`, health 0 and block damage only). So an
  enemy's block is played by his side (his AI and weapon), not by a hit, and the mod's
  0-health hit with block damage plays his hit reaction (bout 19).
- **Hit flag 0x02000000** comes from request bit 14 (`+0x859CA0(request, move)`, the move's
  id to request `+0x10`, then record `+0x1A0`) [static]. The game's melee hit (`+0x871150`,
  on the attacking weapon) sets it for a pair move: when the target's holder (`+0x9C8`) has
  `+0x10B0` set, `+0x10B8` = the attacker and `+0x1644` = the attacker's weapon `+0x650`.
  A holder's `+0x570` is its active weapon, and that weapon's `+0x678` is its move (type at
  `+0x28`; the code checks for 7 and 12). Jin's blocked hits carry it (`03800041`); so do finishers.
- **Hit flags 1 and 0x40** say the record has a health amount (`+0x94`) and a block amount
  (`+0x98`); the damage step sets them (`+0x85103B`, `+0x851088`) [static].
- **`+0x69E000(person, left)`** sets his block points (`+0x1980`): it starts their refill
  (`+0x1984`) when they are whole again, and sends event 0xB with the old and new value
  [static]. The damage function uses it.
- **`+0x3E84`** is his archetype (the script property "archetype", `+0xBF65E0`), set by
  `+0x69DE50` [static]. Not a guard state. (The damage step's 0x13 at `+0x850EDD` is a value
  on its stack, `[rsp+0x3E84]`, not this; see "Animals" for what the archetypes are.)

### Downed and suffering (2026-12-02, bout 21)

- **A person's life state** is the int at `+0x3DFC` [rec]: 0 alive, 2 downed (no health,
  not dead), 3 dead. Over the 0x4000-byte records of bouts 19 to 21, 12 enemies went from
  0 to 3, and two lay in 2 first: 2397A9FA000 (bout 19) and 25D7832F000 (bout 21, 27 s,
  until the game's end suffering). Both were brought to 0 by a hit that was not the
  game's finisher. The damage step skips a target in state 3 (`+0x850C4B`) [static].
- **The game's end suffering** is X near him: hit flags `03400001` (a pair move, and
  0x400000), the kill amount, 547 ms after X; his state was 3 by then [rec]. Other fields
  that are set only while downed: the array of 0x18-byte entries from `+0x1160` reads
  0x11 (6 to 0xB alive, 0x17 to 0x18 dead), `+0x1698` reads 0 (4 or 5 alive) [rec].

- **How the game chooses downed or dead** (2026-12-17) [static]: hit flag `0x00400000`, or bit 4 of person
  `+0x1084` clear, is dead; else downed. The whole of it: RAGDOLL.md "Downed is not dead".

### Guard breaks (2026-12-02, bout 20)

- **What a break gives** [static]: the guard-break branch (`+0x854E37`) adds the tag
  `0x7024FE720265` to the hit's tag list (and `0x103EB2580AC6116E` too when the request
  has `0x7D220899E6B0BF89`). The reaction picker `+0x84EB30` walks tables of rows (hash,
  type, three floats) and, for each row whose hash is in the list, `+0x84E650` adds a
  status entry to the hit (`+0x84BED0`: type, end time, two values, at hit `+0x1C8`, count
  `+0x1D0`, and hit flag 0x100). The default table (40 rows at `+0x11F3450`) starts with
  the guard break: type 0 for 3 s, then type 1 for 4.5 s. The archetype (`+0x3E84`) scales
  them.
- **The mod's breaking hit** had flag 0x100 (`11C01141`), as the game's own guard-breaking
  heavy had (`03C00141`), and it took his block points to 0; but he played a plain hit
  reaction [rec]. The game's own break also had flag 0x02000000, a pair move with Jin's
  heavy attack, which the mod cannot give: Jin's swing is not one of the game's moves.
- **His weapon's move types** (holder `+0x570`, then `+0x678`, type `+0x28`) are not his
  guard [rec]: over bout 20, 3 of 6 stops by a weapon came in type 9 and 4 of 16 landed
  hits did too, and stops by a shield came with no move at all.

### Looking for "he guards" by name (2026-12-02, after bout 26)

All [static]. Leads for making enemies go into the game's own guard state.

- The exe's enum names are one array of 3,919 string pointers at `+0x17A7C78`. Parsers
  compare a string against a slice of it (`lea r14, start; lea rbp, end`, then a `strcmp`
  loop). The slice from name 2183 to 2540 (358 names, parsed at `+0x8182F7`) holds the
  animation actions (`ActionMelee`, `ActionReaction`, ...), behaviour tags (`Vulnerable`,
  `Aggressive`, `Defensive`, `Iai`, `Primed`), then **`BlockNone`, `BlockLight`,
  `BlockHeavy`, `BlockBoth`** (values 181 to 184 in that slice), then the
  `<Weapon>Available` / `<Weapon>Equipped` flags, archetypes and hero states. So whether
  he blocks light, heavy or both attacks looks like one of his behaviour tags.
- Not it: `+0x8EADB0(person, id)` returns the float at `person + 0x43A8 + id*4` (a stats
  array; the damage step reads ids 0xB5 to 0xB9 there, at `+0x8572EA`); those ids are
  not the tag values above.
- Also in the names: `AnyBlock` (with `AnyAttack`, `Damage`, `Break`, `Kill`, `Stun`), the
  pad inputs `PressBlock` / `HoldBlock` / `ReleaseBlock` / `DownBlock` (the hero's), and
  `InfiniteBlock` and `NoBlockOrParry`, which are loaded by code at `+0x830957` and
  `+0x82D0EF`.
- **An NPC's behaviour flags** are a dword at `[person + 0xB8] + 0x218` (the AI object at
  person `+0xB8`), named by `+0x830871` (value to name): `PreferAsSquadLeader` 0x8000,
  `DieInOneHit` 0x10000, `AllowStandOff` 0x20000, `AllowDropLoot` 0x40000, `AllowHeroMount`
  0x80000, `SuppressDamageDismount` 0x100000, `ForceWeaponEquipped` 0x200000,
  `ForcePlayerMarker` 0x400000, **`InfiniteBlock` 0x800000**, `IgnoreAttractNoise`
  0x1000000, `Distracted` 0x2000000, `BattleAwareness` 0x4000000, `DuelAwareness`
  0x8000000, `DisableGroundSmoothing` 0x20000000, `OnlySensesHeroes` 0x40000000.
- `InfiniteBlock` is tested in two places only: `+0x9156BE` (set: a value from the
  difficulty, through the hero's vtable `+0x248` and `+0x819EF0`, instead of 3; likely his
  block budget) and `+0x917B74` (for AI state `[ai + 0x208]` 1 to 12, set skips the
  rest). Untried: setting it on an enemy, to see whether he then blocks the game's own
  attacks every time. The player's swings are not the game's attacks, so his AI is still
  not told one is coming; that notice is the missing piece.
- **Wrong: `[person + 0xB8]` is not that AI object** [rec, bout 27]. Read on four enemies
  it gave `0F0F0F0F` at `+0x218` (a fill pattern), and setting 0x800000 there changed
  nothing. What `+0x917B30` and `+0x9156BE` get in `rcx` / `rsi` is still to be found.
- **The game's melee hit `+0x871150` decides no block** [static]: it fills the request
  (the pair-move bit through `+0x859CA0`; a tag hash through `+0x8594A0`, chosen from the
  attacker's move table at `[rbp+0x28]+0x350` (0xE0-byte rows, the hash at `+0x68`) or,
  for the hero's hits on a person of type 14 to 17, one of two fixed hashes by
  `+0x8E87A0(…, 0x103)`) and tail-calls the submit `+0x846670`. So an enemy's block is
  decided after the submit, on the way to the damage step, which the mod's own hits also
  take. Next: in the damage step, the branch that turns a hit on a guarding enemy into his
  block (no record reaches `+0x694180` then).
- The behaviour-tree nodes in the exe include `CMeleeBehaviorNode`, `CDodgeBehaviorNode`
  and `CReactToDangerBehaviorNode`; their data names include
  `DisableAttacksWhileBlockingAttack`, `SuppressRestoreBlock` and
  `WaitForNonBlockableAbility` (next to `InfiniteBlock`).
- **Tag `0x0027FF8070A4ED1C`** is asked of the hit (`+0x84E060(hit, tag)`, "has this tag")
  just before the guard-break branch (`+0x85498F`; the answer goes to r13), and also at
  `+0x84E522`, `+0x8520A1`, `+0x853B07` (in a tag list walk), `+0x851F36` and
  `+0xB5E08E` [static]. None of them adds it, so it most likely comes in with the
  attacker's move (the tag the melee hit copies from his move table). Its meaning is not
  known: a "blockable" or "light/heavy" kind of attack is the guess. A hit of the mod's
  with and without it would tell.
- **Tried, bout 29 (`hit_tag.txt`)** [rec]: with `0x0027FF8070A4ED1C` added through
  `+0x8594A0(request, hash)`, all 26 VR hits arrived with flags `11C01000` instead of
  `11C01041`: the health and block amounts (flags 1 and 0x40) were dropped and no health
  was lost (one slow hit lost 1.88). The enemies played no block or recoil; they went on
  attacking. So the tag makes the damage step drop a hit's damage, but does not make the
  enemy guard: it belongs to the outcome (a "no damage" mark, perhaps what a real block
  leaves), not to what starts his guard. The switch is kept for trying other hashes.
  It also took the enemies' aggression: 2 attacks on Jin in 37 s of fighting, against 16
  in 110 s in bout 28 (same waves). Each tagged hit seems to count as a block of his, and
  `DisableAttacksWhileBlockingAttack` would then keep him from attacking while he is hit
  often. Leave `hit_tag.txt` off outside experiments.
- The only code that reads a move (`+0x678`) near the hero global is the melee hit itself
  (`+0x870D63`, `+0x870E11`); the AI's "Jin is attacking me" check reads something else.
- **Not the AI: `+0x919F20(object, state)`** [rec, bout 30 `state_log.txt`]: the switch
  next to the `InfiniteBlock` tests steps its objects (vtable `+0x1205508`) through states
  0 to 43 in order while the game loads, twice, and never during the fight; the objects
  point at no person. So `+0x9156BE` / `+0x917B74` test those flags on a loading or setup
  object, not on an enemy's fighting brain.
- **The hit-reaction flags** (names by `+0x82B3A0`): 0x1 Flinch, 0x2 Stumble, 0x4 Trip,
  0x8 ForceDismount, 0x10 FallDownDead, 0x20 ExpireDead, 0x40 Drown, 0x80 Poison,
  0x100 FleeInFear, 0x200 Bump, 0x400 Corrode, 0x800 BreakSource, 0x1000 BreakTarget,
  0x2000 Blocked, 0x4000 MeleeReact, 0x8000 StunBasedOnDHp, 0x10000 HitByDart,
  0x20000 ThrowingDagger, 0x40000 AwareOfAttacker, 0x80000 IgnoreAp, 0x100000 Ignite,
  0x200000 HeadShot, 0x400000 CaltropSlow, 0x800000 DebuffStagger, 0x1000000
  DebuffKnockDown, 0x2000000 DebuffCripple, 0x4000000 DebuffBleed. Code in the damage
  step tests them at `[reg+0x90]` of a request (`+0x84C3D3`, `+0x84D85E`, `+0x851236`).
  The hit record's flags at `+0x90` that the hit log prints do not fit these names, so it
  is likely another field. `Blocked` and `AwareOfAttacker` on the mod's request are the
  next thing to try.
- **Setters on the hit** [static]: `+0x85A460(hit, at, dir)` sets `Blocked` (0x2000 at
  `+0x90`) and keeps the point and direction at `+0xE0` / `+0xF0`; `+0x84D830(hit, …)`
  sets `AwareOfAttacker` (0x40000) when the attacker has `+0x478`. The only caller that
  makes blocked hits is `+0x6A37A0` (takes a pooled hit, marks it, submits it), from
  `+0x8E3DB1`, `+0x8FBCE6`, `+0xB5766F` and a script thunk `+0xCF1390`.
- **The reaction tags of the game's melee hits** [rec, bout 31 `melee_tags.txt`, hook at
  `+0x871438`]: Jin's own (game-played) hits on enemies carried `5DB6B12AB2F714B7`,
  `C7FDC45E012CDBF6`, `AD48C77554ED3D0A`, `1EA08C9B5E44C7E2` (and the close
  `1EA08C9B5E54807F`), `C8D6EB1AA168D518`, `71813EC705B6FFA7` (at the end of a
  finisher); each with its own row key (a hashed move). Enemies' hits on Jin carried
  none (-1); enemy-on-animal hits had theirs. Next: one of Jin's on the mod's hits, by
  `hit_tag.txt`.
- **Tried, bout 32**: `hit_tag.txt` = `1EA08C9B5E44C7E2` (one of Jin's): the hits were
  unchanged (flags `11C01041`, damage taken); no guard pose, no new reaction. The block
  points the owner saw go down are the mod's own guard wear (`SetBlock`). So a move's
  reaction tag alone does not make the enemy guard either. More of Jin's tags seen:
  `A31F02AE690C90BD`, `093811C4E4F84788`, `10B26DFD165E9647`.
- **Next lead: the animation side.** The owner wants the guard *state* shown. The names
  `BlockNone` / `BlockLight` / `BlockHeavy` / `BlockBoth` (181-184 in the slice parsed at
  `+0x8182F7`) look like the values of an animation-graph variable; setting it on the
  enemy may show his guard pose whatever his AI thinks. To find: where a person's graph
  keeps that variable, and what writes it.
- **Not that either** [rec, bout 33]: `+0x8E87A0(enemy, 0..0x116)` returned no tag at all
  for the enemies fought (it walks `[person+0xB8]` and component 13), so their guard is not
  read there.
- **Spearmen raise the game's own guard** [owner, bout 33], but a swing it stopped was no
  hit, so they did not react. A hit with no damage and the blocked tag `0x0027FF8070A4ED1C`
  on such a swing plays his **staggering hit** [owner, bout 34], not a guard, and makes
  enemies more passive. Kept for strong two-hand swings (2500 cm/s). Still wanted: the
  hook that plays his block (the guard reaction) on an ordinary stopped swing.
- **Where the game's block is decided** [rec, bouts 35-36, gamepad attacks on a big
  swordsman and spearmen, blocked and deflected]: a blocked or deflected attack makes no
  record at the damage step `+0x694180`, and `+0x6A37A0` (the blocked-hit maker) is never
  called. Landed gamepad hits came as flags `03C00041` or `19C00841` (heavy armour), -63.
  The melee hit `+0x871150` ends in `+0x846670`, which only posts event 0x13 to the
  attacker's component (`+0x7E05F0(component, 0x13, 1, 2, &hit)`); so the guard check is in
  a listener of that event, between the melee hit and the damage step. Next: find the
  listeners of event 0x13 (the dispatcher `+0x7E05F0`, and `+0x7E0240(component, id)` that
  asks whether one exists), and in them the test of the target's guard.
- **The hit event goes to script** [static]: `+0x7E05F0(component, id, …)` looks the event
  up in a table of 0x18-byte rows at `+0x17EDB60` (event 0x13: hash `AEC0D3FA174063B5`;
  0x14 `AEC0D3FA183CDA4D`) and finds its handler by hash in the component's script context
  (`[component+0x20]`, `+0x843D40`). So what a hit becomes (block, deflect, reaction) is
  chosen by game script, through natives such as `COMBAT_REACT_KIND`, `IMPACT_ANIMATION`,
  `REVERSEK_FROM_BLOCK`, `TRY_ADD_STANDARD_REACTION_FLAVORS`, `FORCE_UNBLOCKABLE_ATTACKS`.
- **But Jin's gamepad attacks do not pass `+0x871150`** [rec, bout 38]: 28 X presses, the
  hook at `+0x871438` saw none of Jin's (only an enemy's hit on Jin); in bouts 31 and 35 it
  saw some of Jin's, so that door serves only some of his hits. His ordinary attacks reach
  the target another way, still to be found.
- **The route of every melee hit** [rec, bouts 39-40, the stack at the damage step, the
  same for the game's gamepad hits and the mod's]: the frame update `+0x59E000` →
  `+0x85AE40` takes the queued requests → `+0x850940(request, seen)` makes a hit record
  (`+0x84B1A0`), calls the weapon's callbacks, and `+0x85A4F0(record)` → `+0x846B70` fires
  event 0x15 into the script (`+0x7E05F0`, the VM `+0x7118DB` … `+0x7126C0`) → script natives
  (`+0xAC0230`, `+0x9AAE00`, `+0xAC0440`) → `+0x85A4F0` again → `+0x85A770` → the damage
  step. The mod's submit `+0x85AA40` copies its request into a pooled one (vtable
  `+0x11F3B40`) and queues it on `+0x1F3E010`: the same route. So the script sees the
  mod's hits too and chooses "hit"; what makes it choose "block" is in the request.
  `contact:` lines (melee_tags.txt) dump Jin's requests at `+0x850940` to compare.
- **The game's attacks against the mod's hits at `+0x850940`** [rec, bout 41, 24 dumps of
  the queued request, vtable `+0x11F3B40`, the mod's request from `+0x30`]: the game's carry
  id -1 (`+0x34`), byte `+0x3C` 1, **`+0x40` = 9** (the "pair move 9" the hit log prints on
  attacks Jin blocked), amount 0 at `+0xE0` (the script works it out) and 2 at `+0xF8`; the
  mod's carry an id, `+0x3C` 0, `+0x40` 0, its amount (25) and 3. `+0x70`/`+0x80` hold a
  move key in both. First try: `hit_kind.txt` writes 9 at request `+0x10`.
  Bout 42 with 9: no change the owner could see (guard sparks, enemies did not sense the
  attack); not verified that the 9 arrived (the contact probe logged none of the mod's).
- **Exact routes** [rec, bout 43, unwound with the unwind tables]: the game's gamepad hits
  and the mod's hits take the SAME route: `+0x59E670` (frame update) → `+0x85AE40` (queue,
  ret `+0x85B024`) → `+0x850940` (ret `+0x850677`) → `+0x85A4F0` (ret `+0x85A524`) →
  `+0x85A770` (ret `+0x85A9A9`) → `+0x694180`; and both fire event 0x15 (`+0x846B70`) into
  the script. (The bout 39-42 routes through the script VM were stale stack.) `+0x85A4F0`
  delivers only when the record has flags (`& 0x9FFFFFFF`), and the game's blocked attacks
  never reach `+0x694180`: so the block is decided in `+0x850CF0(global, request, record)`,
  which `+0x850940` calls to fill the record, or in the weapon callbacks after it.
- Next: who calls the parser at `+0x8182F7` and where the result is kept on a person
  (likely a bit set of these tags, so bits 181 to 184), and the code at `+0x830957`
  (`InfiniteBlock`).

## Enemies who attack (2026-12-02)

All [static], from the pinned exe; nothing here has been seen in the game yet. Used by
`more_attackers.txt` (`src/game/MoreAttackers.h`).

The encounter director (`CEncounterDirector`, `wave.cpp`) runs one wave at a time
(`[director+0x448]`, vtable `+0x30` = its kind: 0 melee, 1 melee tag team, 2 arrows, 3
grenades, ...). The script picks the waves (`SET_MELEE_ATTACK_WAVE`, ...); the native code
chooses the attackers and keeps the limits.

- **Melee budget.** `+0xAE8FB0` scores every group of 1 to 4 candidates (`mov ebx,4` at
  `+0xAECA2D`: the group holds 4 pointers, so 4 is the most). A group of 2 or more is refused
  when its cost is more than `budget[min(members,10)]` (`+0xAE8E01`, `comiss xmm6,xmm11; ja`).
  The budget table is `+0x12348B0` (11 floats, 5 5 5 5 6 6 7 7 8 8 9) when the target's
  pawn type is 15 (Jin, inferred), else `+0x12227F0` (5 x 11). Read at `+0xAE9212` and by the
  cost function `+0xAEBD80` (`+0xAEC06A`), which reads only the rows after it (`+0x2C`:
  2 4 6 8 by kinds, then 1 2 3 4 for swordsmen, spears and shields).
- **Archers.** `+0xAE97D0` (CHOOSE_RANGED_ATTACKERS) takes members whose kind has flag
  0x40 and that pass `+0xAE9F50` (CHECK_RANGED_ATTACK). Their count is
  `min(T[difficulty], sum of distance weights)`, rounded at random; `T` is `+0x1234A10`
  {1.5, 1.75, 2.5, 4} or `+0x12228D0` {2.5, 2.75, 3.5, 5} when `+0x51F120` is true, read at
  `+0xAE9E22` and `+0xAE9E3C` only. At `+0xAE9EB6` (`84 C0 74 13`), when settings byte
  `+0xA0` is on and the target is the local hero (`[+0x34DBC30]`), only one archer shoots.
  Which menu option that byte is, is not known.
- **Archers with melee.** `SetMeleeWave(director, list)` `+0xAF2FF0` ends the current wave
  and starts a melee wave: the list gets role 0, everyone else role 2 (wait).
  `SetArrowWave(director, archers, melee)` `+0xAF1FC0` starts an arrow wave in which the
  archers get role `[wave+0x6D4]` (3, shooting) and the melee list role 0, then copies the
  melee list to `director+0x4E0` (`+0xCD14E0`). It refuses the lists if they share an actor
  (`+0xAEB440`). The game makes that mixed wave itself after a retreat (`+0xAF5210`).
  The lists passed in are only read: the waves copy them with references. A list is
  `{data, count}`; the growable one is 0x30 bytes (`+0x14` capacity, `+0x18` 0x7FFFFFFF,
  `+0x20` allocator). The chooser and `+0xAE78A0` grow the out list only past its capacity
  (`+0xAE9826`, `+0xAE7DD8`, `+0xAE8124`), so the mod passes one with room for 64 and
  never lets the game reallocate it.
- The script's `SET_MELEE_ATTACK_WAVE` thunk `+0xCF56F0` calls `+0xAF2FF0` from
  `+0xCF5C01` and `+0xCF5C19` (returns `+0xCF5C06`, `+0xCF5C1E`). The game's own callers are
  `+0xAF4311` (an attack request) and `+0xAF603B`; the mod leaves those alone.
- Director: `+0x38` target, `+0x430`/`+0x438` members (stride 0x90, `[m+0x10]` role),
  `+0xAB0` pending request kind, `+0xD08` trainer (-1 for none).

What `more_attackers.txt` does: adds to the budget and archer tables, makes the `je` at
`+0xAE9EB8` a `jmp` (`EB`), and turns a script melee wave against Jin (no request, no
trainer, 1 to 4 melee, at most 64 members) into `SetArrowWave` with the archers that
`+0xAE97D0` chooses, less any melee attacker. The same director's next melee wave within
2 s is left a melee wave, in case the script asks again when it finds an arrow wave.

Not known: whether the script then keeps an arrow wave as long as a melee wave, and
whether it asks for melee again at once. The log has a line for each mixed wave.

### Archers in the melee slots (2026-12-02, after bouts 11 to 13)

[static], with the logs as evidence. Bout 13 (`more_attackers.txt` "20 4 1") had every
mixed wave with **one** melee attacker of 4 or 5 members ("2 archer(s) shoot while 1
attack (of 5)"), and bout 11 ("3 2 1") two or three. Why:

- The melee chooser `+0xAE8FB0` takes the kind of the wave now running (the newest in
  the director's ring of 16: `+0x450` index, `+0x454` count, `+0x458` waves; pushed at
  `+0xCCFB3E`) and picks a rule with the byte table `+0xAE9568` (read at `+0xAE904C`,
  jump table `+0xAE955C`): rule 1 for a melee wave (kind 0) and a dog attack (17), 0 for
  arrows (2) and most others, -1 for the rest. Bytes: `00 02 01 02 01 01 02 01 01 01 02 01
  02 01 02 02 02 00`, 0 = rule 1, 1 = rule 0, 2 = rule -1.
- A group's score `+0xAEBA90`, lower is better, is: how far its cost is from the budget
  (curve `.data +0x181E138`: 0 within 2, 3 at 5 or more), how near its nearest member is
  (`+0x18090B8`, 0 to 1 from 4 to 10 m), and, by rule (`+0xAEBCB7`), its size (rule 0
  `+0x1234860` 0, 0.5, 1, 1.5 by 0..3+ members; rule 1 `+0x1234890` 0, -0.5, -1, -2), the
  members who attacked in the last wave (`dir+0x4E0`; rule 0 `+0x1222700` 0 to -1.5, kept;
  rule 1 `+0x1222730` 0 to 2, new faces), and a third count (`+0x1222720`/`+0x1222750`).
  A group better by 1 or more always wins (`.data +0x18090F8`), closer ones by chance.
- Under rule 0 the chooser may also simply give the last wave's attackers again
  (`+0xAE9396..+0xAE8F61`).
- So while an arrow wave runs, the next melee wave is chosen by rule 0: small groups, the
  same attacker again. The mod's mixed waves are arrow waves, so every wave after the first
  was. With the budget raised by 20, every group is far from it (3 for all), and the size
  term alone makes one attacker the best: "20" gave the fewest attackers. With +3 the
  budget is near the cost of 3 or 4 swordsmen (6), so bigger groups still won.
- The script's own arrow waves (`SET_ARROW_ATTACK_WAVE`, thunk `+0xCE7B50`, calls
  `+0xAF1FC0` from `+0xCE8099` and `+0xCE80B4`, returns `+0xCE809E`, `+0xCE80B9`) may pass
  no melee list: then every melee enemy gets role 2 (wait) while the archers shoot.
- Archers are never melee candidates: the chooser takes members whose kind has flag 0x20
  (or 0x100 with its bool) (`+0xAEC300`, flags `.data +0x1821E80`); archers are 0x4000249.

What the fourth number of `more_attackers.txt` (on by default) does: the arrow wave's byte
`+0xAE907A` becomes 0 (rule 1, as a melee wave), written with `VirtualProtect` and given
back when it is off; and a script arrow wave with no melee list gets the attackers that
`ChooseMelee(dir, true, -1, -1, out)` picks (as `CHOOSE_ATTACKERS_FROM_WAVEK(0)` does,
`+0xAEEF49`), less any archer. The out list has room for 64, and the chooser grows it only
below 4 (`+0xAE8FEF`) or past its capacity (`+0xA3FFCF`).

### The melee wave, and why surrounded enemies wait (2026-12-02, after bouts 17 to 19)

[static], with the logs as evidence. Bouts 17 and 18 had every mixed wave with one melee
attacker of 2 or 3 members, about every 3.1 s; in bout 19 (no archers) the parry lines
show one enemy attacking for 14 s, then another, never two at once.

- A melee wave (vtable `+0x1294FA0`, made by `+0xCC36F0`, set up by `+0xCC8780` from
  `SetMeleeWave`) gives role 0 to its list and role 2 (wait) to every other member
  (`+0xCD0DA0`, slot `+0x80`: the list is copied to `wave+0x718`, a list that grows, and to
  `director+0x4E0` by `+0xAF2C90`, which grows too). Only the list attacks. So a list of
  one is one attacker, however many stand round Jin.
- It is done (slot `+0x50`, `+0xCC6ED0`) when: 4 s pass with no attack, 10 s after the
  first attack, 5 s after the last (`wave+0x6D8/+0x6DC/+0x6E0` from `.rdata +0x1234358`
  {0, 1, 4, 10, 5}; `+0x1222230` {0, 1, 3, 3, 3} while a request is pending; the times of
  the first and last attack `+0x738`/`+0x73C` are set by slot `+0x88`, `+0xCC9100`, which
  also counts attacks in `+0x730`); or when `+0x730` reaches `+0x6F8` (`+0xCC75C6`); or
  when the target's health share `[target+0x1974]/[+0x1970]` is under `+0x6FC[min(+0x734,
  2)]` (a mercy rule on the easier tables).
- `+0x6F8..+0x717` comes every update (`+0xCD04B9` calls `+0xCD3610`) from a table by
  difficulty: pointers `+0x181DCD0` (or its second half, `+0x1808CA0`, by a flag tested
  before `+0xAF2BB6`), read only at `+0xAF30B4`, each to 3 records of 0x24 bytes (`+0x181D1B0`, 0x70
  apart) keyed 2, 3 and 5 by a number from `+0xAE7720`, interpolated by `+0xCC2660`. The
  most attacks (the int at +4): 3 4 6, 3 6 9, 4 6 9, 5 7 9, 3 4 6, 3 6 9, 6 8 10, 7 9 12.
  With one attacker that is 3 to 6 of his attacks, then everyone waits for the script's
  next wave. `+0xCD3204` uses another table (`+0x197B670`) in a case not understood.
- The chooser's candidates: `+0xAEA2A0(dir, most, others, trainer, out)` (called with 8
  at `+0xAE9105`) takes up to `most` members of melee kinds through `+0xAEC300`, sorted by
  distance (`+0xAEC32B`), then cuts the list where a member is farther than the curves
  `.data +0x181E148` of the nearest two allow (5 m nearest: 10 m; 30 m: 50 m). Its out list
  grows only past its capacity (`+0xAEC361`, `+0xAEC856`, `+0xAEA3E4`).
- Each systemic group seems to have its own director (2 or 3 members in the bouts), so
  being surrounded by several groups is several directors with a wave each. Whether
  anything limits attackers across directors is not known.

What the fifth and sixth numbers of `more_attackers.txt` do: a melee wave against Jin (no
request, no trainer) from the script or the game that has 1 to N-1 attackers gets the
nearest others from `+0xAEA2A0(dir, 16, true, -1, out)` up to N (default 6, at most 16;
0 or 1: only logged). A script arrow wave's melee attackers are topped up the same way. An
empty melee wave is left empty and logged. The most attacks in the 24 records are
multiplied by the sixth number (default 2, 1 to 5), written with `VirtualProtect` after
checking every record, its pointer and both users, and given back when the file goes.

### Attackers at once (2026-12-03, after bouts 79 to 82)

[static] on build v1053.9.1110.1020 (Steam 26564530); the old build v1053.9.0623.1807 in
brackets (same code, moved). Evidence: the wave traces of bouts 79 to 82 (`wave_trace.txt`):
every swordsman held role 0, but never two members were in a move at once, and during the
mod's mixed waves (vtable old `+0x12952B0`, an arrow wave) no melee member moved at all.

- **Who attacks is told by the wave, every update.** The melee wave's update (slot `+0x48`,
  `+0xCD09A0` [`+0xCD04B0`]; the tag-team wave, kind 1, shares it) walks the director's
  members. A member's `[m+8]` is his instruction holder (the melee brain's, `person+0xA58`
  via `+0x699BD0` [`+0x699AD0`]); its `+0x50` is the instruction. For role 0 it asks
  `+0xA7B1F0(holder, kind)` [`+0xA7AD00`] (picks an attack for the wave's kind) and
  `+0xA85B60` -> `+0xA85BC0` [`+0xA85670`/`+0xA856D0`] (when he is ready: INT_MIN while
  attacking, else his next attack's plan, his own wait by kind and difficulty, +0.25 s when
  closing in, +0.5 s when held back), and a nav check. It sorts them (`+0xCC9C10`
  [`+0xCC9720`]: attacking first, then by ready time) and tells each with
  `+0xA84280 SetInstruction(holder, n)` [`+0xA83D90`], which also sets the brain's state
  (`+0xA842D0`, brain `+0x20C`): 0 not an attacker (role 2), 1 hold back, 2 close in,
  3 attack now; the brain itself sets 4 when the attack starts (`+0xA87410` [`+0xA86F20`],
  after `+0xA79A30` [`+0xA79540`] allows it and `+0xA7B830` starts it).
- **The cap.** `cmp r12d,[r15+0x708]; jge` at `+0xCCD40D` [`+0xCCCF1D`]: r12 counts members
  with 4 plus those just told 3; a role-0 member gets 3 only below `[wave+0x708]`, when
  `+0xAF4050(dir, actor)` [`+0xAF3B60`] (his brain's own cooldown `holder+0x88`, and the
  wave's slot `+0x60`) has passed, and `[wave+0x710]` seconds after the wave's last attack
  `[wave+0x73C]` (`+0xCCD441`). The others get 2 while attackers and closers are below
  `[wave+0x70C]` (`+0xCCD4AF` [`+0xCCCFBF`]), then 1.
- **The values.** `+0xCD3610` [`+0xCD3120`] copies `+0x6F8..+0x717` every update
  (`+0xCD3695` [`+0xCD31A5`]) from the records of "The melee wave" (`+0x181D1B0`
  [`+0x1808140`], 8 blocks of 3, 0x70 apart; `+0xCC2B50` [`+0xCC2660`] interpolates them and
  rounds the ints): record `+4` the most attacks, `+8..+0x10` the mercy shares, **`+0x14` the
  most attacking at once (1 in all 24)**, `+0x18` the most attacking or closing in (3),
  `+0x1C` the wave's gap in seconds (1.75 to 0 by difficulty), `+0x20` a delay (-1, none).
  Blocks 0-3 are the first half (pointers `+0x181DCD0` [`+0x1808C60`]), 4-7 the second
  (`+0x181DD10` [`+0x1808CA0`], when `+0x51F120` [`+0x51F320`] is true). The tag-team wave
  (`+0xAF33A0` [`+0xAF2EB0`]) has its own 24 at `+0x181D530`/`+0x181D6F0` (also 1 and 3).
  One special table (`.data +0x19906E0`) is used when the director's single attacker is one
  particular actor (`[+0x34D8DB0]+0xAE8`); also 1.
- **Each enemy's own waits**: `.rdata +0x122D2A0` [`+0x121AFF0`], 7 kinds of attack x 4
  difficulties (difficulty 1: 0.5, 0.75, 1, 1.5, 1, 1.5, 2 s), read only at `+0xA79B0C`,
  `+0xA79C16`, `+0xA85EA0`, `+0xA85F6C`. Before it, `+0x122D290` [`+0x121AFE0`] (1, -1, -1,
  -1 s by difficulty) is the brain's cooldown after an attack (`+0xA7F3F4`, `+0xA7DB87`).
- **Arrow waves hold the melee back.** The ranged waves' update (`+0xCD0BF0` ->
  `+0xCCE540` [`+0xCD0700` -> `+0xCCE050`]) only readies members of the shooting role
  `[wave+0x6D4]` and gives every other member instruction 0 (`cmp [rsi],eax; jne` at
  `+0xCCE884` [`+0xCCE394`] -> `xor edx,edx` `+0xCCE8F9`). So the melee list of a mixed wave
  (the mod's `together`, or the game's after a retreat) gets role 0 and never attacks.
- Another wave kind (15, vtable `+0x12A8368`, update `+0xCCCBD0` [`+0xCCC6E0`]) has the same
  scheduler with the cap written in the code (`cmp r14d,1` at `+0xCCCE90` [`+0xCCC9A0`]).
- Nothing else found that limits attackers per target: the brain's start check
  (`+0xB0B600` [`+0xB0B110`]) only looks at attacks coming at the enemy himself.

What the seventh and eighth numbers of `more_attackers.txt` do (MoreAttackers.h "At once"):
the 24 melee records get `+0x14` = N (default 3, 1 to 8; 1 is the game's) and `+0x18` =
N + 2, and `+0x1C` and the 28 waits at `+0x122D2A0` are divided by the eighth number
(default 1, the game's; up to 4), after checking every field and every reader; all given
back when the file goes. `together` (third number) is now off unless the file says 1.
`wave_trace.txt` also shows each member's instruction (`i3` attack, `i4` attacking) and a
melee wave's `at once` and `closing`.

### Archers one after another (2026-12-03, after bout 90)

[static] on build v1053.9.1110.1020; the old build v1053.9.0623.1807 in brackets (same
code). Bout 90: "with the archers it's the opposite, they attack at the same time". A wave
trace of the same day (`tsushimavr.3.log`, 12:38) shows an archer of an arrow wave `r3 i4`
for about 2.5 s (drawing), then `i5` until the wave ends.

- **The arrow wave.** `SetArrowWave` `+0xAF1FC0` [`+0xAF1AD0`] makes it with `+0xCC3800`
  [`+0xCC3310`] (vtable `+0x12A78D0` [`+0x12952B0`]; also made by the game's own wave after
  a retreat, `+0xAF630E`) and sets it up with `+0xCC8DF0` [`+0xCC8900`]: `+0x6D0..+0x6FF`
  from `.data +0x181DDD0` [`+0x1808D60`] (kind 2, the shooting role 3 at `+0x6D4`, the
  attack kind 5 at `+0x6D8`, then 5.0 the longest time `+0x6E8`, 0.5 the time after the last
  shot `+0x6EC`, 2, 5, 0.2, 0.4), `+0x700..+0x71F` a curve by distance from `.rdata
  +0x12343D0` [`+0x1222280`] by difficulty (750 cm 2.25 ... 6000 cm 4 on the easiest; no
  reader found), and the lists: archers `+0x738`/`+0x740`, melee `+0x720`/`+0x728`.
- **Who shoots when.** Its update (slot `+0x48`, `+0xCD0BF0` -> `+0xCCE540` [`+0xCD0700`
  -> `+0xCCE050`], shared by the three other ranged waves) sorts the members as the melee
  wave does (`+0xCC9C10`) and, for each one of the shooting role whose instruction is not
  4, 5 or 6 and who is not in the wave's shot list `+0x750` (`{actor, clock}` 0x10 apart,
  `+0x758` count), asks `+0xAF4050(dir, out, actor)` [`+0xAF3B60`] and gives instruction 3
  when the clock (`[+0x149EDF4]`, 1440 a second) is not less (`+0xCCE8D2..+0xCCE8FE`
  [`+0xCCE3E2..+0xCCE40E`]), else 0. There is **no cap and no gap**: every ready archer is
  told in the same update. `+0xAF4050` is the later of the brain's cooldown (`+0xA85A90`,
  brain `+0x88`: 1 s after an attack on the easiest, none on the others, set by
  `+0xA7F380`) and the wave's slot `+0x60` for him (`call [rax+0x60]` `+0xAF40C8`
  [`+0xAF3BD8`]). The arrow wave's slot `+0x60` (and `+0x58`) is `+0x999890` [`+0x9993B0`],
  `*out = -14400`: no limit. The melee wave's `+0x60` is `+0xCCFE30` (its record's delay).
- **Drawing and the shot.** Instruction 3 sets the brain's state (`+0xA842D0`, brain
  `+0x20C`); the brain's attack update (`+0xA86FA0` [`+0xA86AB0`]) runs only in states
  3, 4 and 5, asks `+0xA79A30` [`+0xA79540`] (which calls `+0xAF4050` again, `+0xA79A89`,
  and checks his own wait by kind, `+0x122D2A0`) and then sets 4 itself with the clock at
  holder `+0x54` (`+0xA873E8` [`+0xA86EF8`]). The brain reports an attack through
  `+0xA7E5B0` to the director's `+0xAED040` [`+0xAECB50`] (a ring of 16 at `+0x548`, then
  wave slot `+0x88`, for the arrow wave `+0xCC96C0` [`+0xCC91D0`], which adds him to
  `+0x750`); its callers include `+0xA7FA70` [`+0xA7F580`] (his combat state becomes 4) and
  `+0xA8AB20` (kind 5, ranged). Which one an archer's shot takes is not known. At the
  attack's end the brain sets 5 (`+0xA7F754` [`+0xA7F264`]). So each archer shoots once a
  wave.
- **The end.** Slot `+0x50` `+0xCC78C0` [`+0xCC73D0`]: done when there are no archers, or
  5 s (`+0x6E8`) after the start (`+0x30`), or when every archer is in `+0x750` and 0.5 s
  (`+0x6EC`) passed after the last and the moves `+0x790` are over. Ending a wave
  (`+0xCD0490` -> `+0xAE9FF0` [`+0xAE9B00`], mask 0x38) sets members with instruction 3, 4
  or 5 to 0, so no order carries over to the next wave.
- `SetInstruction(holder, n)` `+0xA84280` [`+0xA83D90`] writes holder `+0x50` and the clock
  at `+0x54` only when `n` changes; the brain's own 4 and 5 do the same.

What the ninth number of `more_attackers.txt` does (MoreAttackers.h "Archers one after
another"; default 0.75 s, 0 is the game's, up to 5): after checking the vtable (update,
end, slot, shot report), `+0x999890`, the call at `+0xAF40C5`, the order at `+0xCCE8D2`,
the reads at `+0xCCE868` and `+0xCCE645`, the end's reads at `+0xCC78C0`, `+0xA84280`,
`+0xA873E8` and the constructor's `lea` at `+0xCC380E`, the slot `+0x12A7930` gets the
mod's function (an interlocked swap of the pointer over the game's, and back when it is 0
or the file goes). For an archer not yet told it gives "not now" while another archer of
the wave (same director, the shooting role `[m+0x10]`) has instruction 3 from less than
3 s ago, else the last `+0x54` of the others with 3, 4 or 6 plus the gap; and while others
draw, the wave's end when fewer than 2 s are left before it (`+0x30` + `+0x6E8`): ending a
wave sets 4 to 0, and `+0xA842D0` case 0 clears the brain's attack (`+0xA84A90(brain, 0,
-1, ...)`), so a late draw would be lost. The first archer of a wave, and one who was told,
draws or has shot, get the game's -14400, so an order is never taken back and his own draw
is not held. Untested. With many archers an arrow wave now runs its full 5 s (it ends early
only when every archer has shot), so the melee, held back by every arrow wave, wait up to
about 2 s longer; the last archers shoot in the next arrow wave. Several directors' arrow
waves are not staggered against each other.

## Arrows in flight (2026-12-02)

All [static], from the pinned exe; nothing here has been seen in the game yet. Used by
`arrow_deflect.txt` (`src/game/ArrowDeflect.cpp`), which only reads them.

- **The classes.** A table of class names at `.data +0x17A82E0` (from `CBasic`) gives
  `CAmmo`, `CBomb`, `CMissile`, `CGrenade` and `CBullet` the ids 0x1D to 0x21 that their
  vtables' `+0x20` return (`mov eax, id; ret`). The class registration (`+0x3F040`)
  pairs each id with its allocator: `CAmmo` vtable `+0x1274618` (constructor `+0xBA8780`),
  `CBullet` `+0x12748C0` (`+0xBA8A20`, 0x810 bytes, from `CAmmo`), `CBomb` `+0x1274F98`
  (`+0xBAE570`, 0xBA0, from `CAmmo`), `CGrenade` `+0x1275250` (`+0xBAE7D0`, 0xC30, from
  `CBomb`) and `CMissile` `+0x129E6A8` (`+0xC49FF0`, 0xC80, from `CBomb`). Any of them can
  be an arrow; which one the archers' arrows are is not known (the log names it).
- **Spawned and launched.** A spawn (`+0xBACB80`, a debug spawner, shows the order) makes
  the object, sets `+0x640`, its launch parameters (vtable `+0x178`) and then launches it
  (vtable `+0x228`: `+0xBA9C70` for all of them, called at the end of each class's own).
  Launching sets the byte `+0x678` and stores the place at `+0x630`.
- **Aimed at a target.** `+0xBA9B30(ammo, target)`, which the script's thunk `+0xCF30B0`
  calls, solves the flight to the target with `+0x872B60` and stores the target at `+0x670`
  (vtable `+0x220`, `+0xBAC160`, ref-counted), the arrival at `+0x730` and the aim point at
  `+0x720`, then launches. `CBullet` and `CBomb` launches do the same with their own target.
- **In flight.** The tick (vtable `+0x1B8`, `+0xBAC9B0`): while `+0x678` is set, an ammo
  with a target, before its arrival (`+0x730` > the clock), is steered each frame to where
  the target will be then (`+0x884FD0`), at most `+0x738` cm from the aim point (unless
  `+0x73C`), so it lands on time. Otherwise it flies by its velocity `+0x1E0` (cm/s, set
  through vtable `+0x178`), pulled by `+0x370` (its gravity, (0, 0, -980) on the bombs; first
  read here as the velocity, corrected 2026-12-03) and slowed by `+0x740` and `+0x744`. `CMissile`'s tick `+0xC4AB20` has three more ways (`+0xBB8`).
- **The clock.** `[+0x149EDF4]` is an int of 1/1440 s (the tick multiplies by
  `+0x1114000` = 1/1440); `[+0x1489DF8]` is the frame's time, `[+0x149EE00]` the time
  scale (`SlowMotion.h`).
- **Where.** `GetPosition` `+0x93C070`: `+0x120` when `[+0x38]` is 0 or the byte `+0xF4`
  is 0 (not attached); otherwise through the parent's joints.
- **What it hit.** The hit `+0xBAD500` (from vtable `+0x210`: `+0xBACAB0`, `+0xBB2060`)
  stores what it stuck in at `+0x5A0` (`+0xBAB230`). Arrows on Jin are its third way to
  hit, with no id (see "There are two ways to hit").
- **After a hit** (2026-12-16, [static], for `StuckFollow.h`). Unless it glances off (`+0x6F8`),
  the hit copies the hit record's place (`+0xA0`) to `+0x5F0`, its normal (`+0xB0`) to `+0x600`,
  a 12-bit index from the struck collider's `+0xA4` to `+0x610` and the entity it struck to
  `+0x5E0` (cleared again after the script's hit event, vtable `+0x0`, event `0xED`). With the
  record's byte `+0xE1` it then retires the ammo (`+0x848240`: `+0xE2` bit 1, vtable `+0x48`)
  and hands it to a list that deletes it later (`+0x70F380`, event `0x95`). So a kunai leaves
  the world at its hit [live: "it left the game's update list (it hit something)", 2026-12-16]:
  the kunai seen in a body is the mod's own model, fastened to his bone since 2026-12-16.
- **Finding them.** The game's update lists at `+0x1EF27C8`, `{entries, count}` every
  0x18 bytes. Every ammo adds its entry `+0x590` to list `[+0x59C]` (0, set by the
  constructor) at slot `[+0x598]` when it spawns (vtable `+0x120`, `+0xBAB170`), and clears
  the slot and sets it to -1 when it goes (vtable `+0x128`, `+0xBAB0A0` and the others).
  The entry's vtable is the class's (`+0x12748A8`, `+0x1274B70`, `+0x1275238`,
  `+0x12754F0`, `+0x129E948`), and its first function the per-frame call (`+0xBAB900`,
  `+0xBB0D60`, `+0xBB10D0`). The mod walks list 0: the new entries at its end each frame,
  and 2048 more round and round, and keeps up to 32 ammo whose entry and vtable match.
- The shooter: `+0x5A0` (corrected 2026-12-06 night). The owner setter `+0xBAC540(ammo, who)`
  keeps a counted handle to the thrower there; the bow's launch `+0x8734E0` calls it first with
  the launcher's character, and the hit `+0xBAD500` hands it to the hit record as the
  instigator (`+0x859E00` at `+0xBAD97C`). It is not what the ammo hit.
- **Jin's own launch** (`+0x8734E0`, after bout 21). The new arrow starts at `+0x640`,
  which in bout 21 was the bow object's place (joint 639) to the centimetre, 7 cm from the
  left controller. The mod's two hooks there (`ArrowTurn`, `ArrowLaunch`) give it the
  direction; `vr_bow.txt`'s 7th number at 2 then moves it, on the next image, onto the line
  through the left index knuckle (`+0x120`, and `+0x630`/`+0x640` by as much), and the log
  reads `+0x120`, `+0x630`, `+0x640`, the velocity `+0x1E0` and the gravity `+0x370` then
  and 120 ms later.

## The HUD maps (2026-12-02, after bout 21)

All [static], from the pinned exe. Used by `vr_bow.txt`'s 8th number
(`src/game/CameraProbe.cpp`, `HideReticle`) to hide the bow's aiming reticle, which sits in
the middle of the flat view and has nothing to do with where the arrow goes in VR.

- **The names.** `+0x832530` names a HUD map from a table at `.data +0x17BB800` that
  starts with "OverlayTitleE3". 2 is "ArrowHudSelect", 3 "BowHudSelect", 11 "HitMarker",
  16 "Reticle", 17 "ReticleBow" and 20 "ThrowAimArc".
- **The maps.** `+0x99A600` returns map `edx` (0 to 0x57) from an array of 0x58 pointers
  at `+0x348F7F8` (`cmp edx, 57h; ja; movsxd; lea rcx, [maps]; mov rax, [rcx+rax*8]`);
  `+0x659550` sets one. The maps' classes have the ids 0x2E to 0x30 (vtable `+0x20`).
- **Shown and hidden.** `+0x6F7D80(map)` shows a map if its byte `+0x75E` is 0: it sets
  it, calls vtable `+0x220` and starts the fade-in `+0x76C`. `+0x6F7FD0` and `+0x8C1DC0`
  also set it. `+0x6F9220(map)` hides one whose `+0x75E` is 1: it clears it, calls vtable
  `+0x228` and starts the fade-out `+0x770`. 57 places call the first and 75 the second.
  The byte `+0x75F` is read by the options menu (`+0x538E26`); not known what it is.
- The mod calls `+0x6F9220` from the camera's thread, as it does the game's rays. Not
  known yet: whether the game opens the reticle again each image while the bow is up (the
  log counts the hides), and whether the hide's fade shows.
- Not useful: the script names "SwitchReticle", "EnableReticleContext" and the script
  variable "VEC_AIM_RETICLE" (registered at `+0x25CB3C`).

## Arrows, darts and bombs in the inventory (2026-12-02)

All [static], from the pinned exe; not seen in the game yet. Used by `infinite_arrows.txt`
(`src/game/InfiniteArrows.h`, hooks in `CameraProbe.cpp`).

- **Jin's ammo is craft items.** The craft item kinds (CIK) are an enum of 48 names at
  `.data +0x17C0540` (the parser `+0x8176E0` walks `+0x17C0540..+0x17AB500`): 0
  `ArrowNormal`, 1 `ArrowFire`, 2 `ArrowHeavy`, 3 `ArrowPiercing`, 4 `ArrowExplosive`, 5
  `ArrowSpirit`, 6 to 9 the darts, 10 to 18 the bombs, kunai (`AmmoThrowingDagger`, 15) and
  `AmmoFireBlade`, then the ingredients. The code treats the first 0x13 (19) as ammo: only
  they spill over to the horse (`kind < 0x13` in `+0x8E26C0` and `+0x8E37B0`), which is
  Iki's "arrows over the most go to the horse".
- **The counts.** In the inventory at `+0x1CF52B0`: one of three banks (`+0xC50`, or
  `+0x4AE0` / `+0x2F40` when `+0x59A810` / `+0x59A960` of `+0x1EBD2C0` say so;
  `+0x523D00(+0x1CE05C8)` returns the bank), Jin's count at bank `+8 + kind*4`, the horse's at bank
  `+0x114 + kind*4`. **Corrected 2026-12-05** (the setter's own code, `+0x52C99A` to
  `+0x52C9C9`, on build v1053.9.1110.1020): the bank is picked by the byte `+0x1D865F8` (the
  quick-fire choice's "save slot" byte): 1 (`+0x59A960`) is `+0x2F40`, 2 (`+0x59A970`) is
  `+0x4AE0`, anything else `+0xC50`. Every caller of both setters passes the static inventory
  (`lea rcx, [rip+..]` = `+0x1CF52B0` at `+0x8E27E0`, `+0x8E9655`, `+0x8F6F75`, `+0x8F6F95`), so
  Jin's count is `[+0x1CF52B0 + bank + 8 + kind*4]` with no pointer to follow: the kunai 15, the
  smoke bomb 16, the sticky bomb 17. `torso_gadgets.txt` reads it every frame
  (`InfiniteArrows.h` `CountAt`, `CameraProbe.cpp` `JinCraftCount`) and hides a gadget he has
  none of; the count hook logs each change of the three beside the mod's own read ("the mod
  reads N there (the same dword)"), which confirms the bank in the game. The most he carries is the hero's `+0x40D8 + kind*4`; the horse's
  share is that times the float `+0x45B8`, when the byte `+0x4258` is set.
- **The setters.** `+0x52C970(inventory, kind, count, reason, flag)` writes Jin's count and
  `+0x52CB00` the horse's, the same way: read the old count (`+0x52CB4D`, `+0x52CCDD`), keep
  it at `[rsp+0x80]`, and if the new one (esi) differs, write it and post a change
  (`+0x511210`, id 0x7B for Jin's). The reason is a 64-bit hash. Only three places call each: the adjust
  `+0x8E26C0`, the refill `+0x8E9590` and a script setter (`+0x8F6B00`, `+0x8F6B20`). The
  bank offsets appear nowhere else in code that writes (searched for `0xC50`, `0x2F40`,
  `0x4AE0` and their `+8` forms; the others are loads, save copies and a fill to the most).
- **The adjust** `+0x8E26C0(hero, kind, delta, reason, flag, spill)`: a negative delta with
  `spill` set and the horse unlocked takes from the horse first, then from Jin (never below
  0); a positive one fills Jin up to his most and spills the rest. Its calls: rewards
  (`+0x6CC97D`, `+0x6D565B`), purchases (`+0x8DA358`, `+0x8DA45A`), loot (`+0xAA788B`) and
  the script's `ADJUST_CRAFT_ITEM_COUNT` (`+0xCF803D`).
- **The refill** `+0x8E9590` moves the horse's ammo back to Jin, up to his most, for all 48
  kinds, with the reason `0x5A68BD323ED7BB27`.
- **The script's craft item functions** (`CRAFT_ITEM_COUNT_CUR`, `_MAX`, `ADJUST_`, `SET_`,
  registered in `+0xE7060`): the function stored with each name belongs to the next name,
  the same shift by one as the systemic properties: `_MAX` is `+0xCEA7A0` (`+0x8E37B0`, the
  hero's `+0x40D8`), `ADJUST_` `+0xCF8000` (`+0x8E26C0`), `SET_` `+0xCEAC70` (`+0x8F6B00`
  -> `+0x52C970`), `SET_CRAFT_ITEM_OVERFLOW_COUNT` `+0xCF86B0` (-> `+0x52CB00`).
- **The shot.** No native code spends an arrow: the bow's launch (`+0x8734E0`) is only
  reached from the script function at `+0xCE9400`, stored with `AIM_AT_TARGET`, so by the
  shift `FIRE_AMMO(launcher, ammo, target)`, and nothing near it touches the counts. So the shot's spend is most likely the game's scripts calling `ADJUST_` or `SET_`,
  which end in the two setters. Not confirmed: the reason hash a shot passes, and whether
  the perk stat `RangedNotConsumeChance` (stat 148 of the enum at `.data +0x17B05E0`) is
  rolled there too.
- `INFINITE_ARROWS` (`+0x126DF48`) is not Jin's: it is a byte property of the hwacha class
  (with `ARROW_AMMO_FACTORY`, `PRELOAD_ARROWS`, `OPERATOR`, `AMMO_CAPACITY`): `+0x5E1` by the
  shift (`+0x5E2` is stored with it; `+0xBB7755` reads that one).
- **The mod's hooks** (`infinite_arrows.txt`): `+0x52C9D1` and `+0x52CB64`, the store of the
  old count, where rbp is the kind, ecx the old count, esi the new one and the reason at
  `[rsp+0x98]` (the 4th argument's home). While on, a lower count of an arrow (or of any
  ammo, with "all") is made the old one, so `cmp esi, ecx` finds them equal and nothing is
  written. The refill's reason is let through on the horse's side. Each hook checks the
  bytes from the `lea` before it through the `cmp`.

## Jin's gadget counts: the game's own getter (2026-12-06, after bout 202)

All [static], from build v1053.9.1110.1020 (capstone on a copy of the exe). Used by
`torso_gadgets.txt` and `gadget_probe.txt` (`src/game/GadgetCounts.h`, `CameraProbe.cpp`
`CountPath`). The address above was right; only the mod's check of it was wrong.

- **Bout 202's "NOT found".** The old check compared the setter's bytes from `+0x52C9C9`
  through `+0x52C9D9`. The mod's arrow count hook (`+0x52C9D1`, `infinite_arrows.txt`) is
  installed at the start whether the file is there or not, and its jump sits inside those
  bytes, so the check could never pass. The bank pick and both save-slot tests matched.
- **The getter**, `CRAFT_ITEM_COUNT_CUR`'s native `+0x8E3B80(hero, kind, mode)`: mode 0 is
  Jin's own count: `lea rcx, [+0x1CF52D8]` (the inventory + 0x28), `call +0x523B70` (the bank),
  `mov ebx, [rax + kind*4 + 8]`. Modes 1 and 2 add the horse's share (bank `+0x114`, when the
  hero's float `+0x45B8` is not 0). The hero is `[+0x34DBC30]` (Jin); his most is
  `+0x8E3C20`, the hero's `+0x40D8 + kind*4`.
- **The bank getter** `+0x523B70(inventory + 0x28)`: `+0x59A960` (the byte `+0x1D865F8` is 1):
  `+0x2F18`; `+0x59A970` (2): `+0x4AB8`; else `+0xC28`. From the inventory: `+0x2F40`,
  `+0x4AE0`, `+0xC50`, the setter's own. Its 16 callers include the adjust (`+0x8E26EF`), the
  refill (`+0x8E95DA`) and the getter. (The older note's `+0x523D00(+0x1CE05C8)` is a list's
  insert, not the bank.)
- **The HUD's gadget counter** reads it through the getter: `+0x8AEE70` is called with the
  count-changed event (id 0x7B, the one the setter posts); when the event's kind (`[r8+8]`) is
  the widget's (`+0x18`), it reads `+0x8E3B80([+0x34DBC30], kind, 0)` and shows it
  (`+0x8BC430`). `+0x8A8980` does the same when the widget starts.
- **The spend and the refill.** Every change still goes through the setter `+0x52C970`:
  the adjust `+0x8E26C0` (called by the script's `ADJUST_CRAFT_ITEM_COUNT` at `+0xCF852D`, by
  loot at `+0xAA7D7B`, purchases at `+0x8DA7C8` / `+0x8DA8CA` and rewards at `+0x6CCA7D` /
  `+0x6D575B`), the refill from the horse `+0x8E9646`, and the script's `SET_` (`+0x8F6F80`).
  The throw's own spend is in the scripts (no native code lowers a count otherwise). A load
  copies the banks from the save without the setter, so the mod polls.
- **Choosing a tool does not look at the count.** `+0x8FD1D0` (each frame) keeps the saved
  choice only if `+0x8E8360(hero, ammo)` says Jin can use it: a table of which tools are
  quick-fire (`+0x180B710`) and the tool's ability (`+0x180B690[ammo]` through `+0x8E87A0`).
  So in bout 202, "the game did NOT take the tool" for the kunai with all three banks 0 fits a
  Jin who has not learned the kunai yet; `gadget_probe.txt`'s table (his most) tells.
- **Signatures**: `CraftCountGet` and `CraftBankGet` in `docs/SIGNATURES.md`; the mod finds the
  getter at its place, else by `GadgetCounts.h` `kCountGetPattern` (unique in .text), and
  follows the call and the displacements from there.

## The quiver on Jin (2026-12-06)

From build v1053.9.1110.1020 (capstone on a copy of the exe) and the logs of bouts 152 to 156
and 200 to 203. Used by `quiver_mesh.txt` (`src/game/QuiverMesh.h`, `CameraProbe.cpp`
`MoveQuiver`, `EquipPath`). Nothing here was seen moving in the game yet.

- **The quiver is a carried thing**, type 13 (the weapon type enum's `Quiver`), on joint 5 (the
  lower spine) with the bow (type 10) when it is put away [live]. Its place, about 27 cm from
  joint 5, was the same in every tanto-probe sample (box at data `+0x290` empty, as for every
  thing but the blades and the bow) [live]. The gear slots behind it: the HideGearMod mask
  `0x9000` (`+0x8BD8FC`) hides the bow and the quiver together [static].
- **A carried thing's local place**: `+0x100` scale, `+0x110` rotation (a quaternion), `+0x120`
  position. Vtable `+0x148` (`+0x93AF00`) makes its local matrix from them; `+0x93B370` and
  GetPosition `+0x93C070` multiply by the parent's joint, `[[thing + 0x38] + 0x278] + (joint +
  1) * 0x40`, when `[thing + 0x38]` is set and the byte `+0xF4` is not 0 [static]. The kept world
  matrix is `+0x150` [live]. The mod writes `+0x120` only (the turn stays the game's) [not seen
  in the game yet].
- **The grab spot against the quiver**: in 269 pairs of the tanto probe's quiver (origin and Z)
  and the reach log's spot (bouts 152-156), the spot lies a median 17 cm up the quiver's own Z
  from its origin (2 to 32 cm), 6.7 cm off that line (median) [live, paired up to 0.6 s apart].
  The real grabs of bouts 200-203 closed 7 to 16 cm from the spot and 21 to 28 cm from the
  quiver's origin. So the hand goes to the quiver's mouth, about 17 cm above its origin.
- **No arrow count on the quiver's mesh** [static, medium]: the count getter `+0x8E3B80` has 14
  callers: the HUD's counters (`+0x8A89B4`, `+0x8AEE91`, both into `+0x8BC430`, a counter's
  "set count" that clamps to `+0xF4` and posts event 0x1F), the crafting costs (`+0x8D91D8`,
  `+0x971411`), shops and rewards (`+0x6CCA56`, `+0x6D571B`, `+0xAA9104`, `+0xAA963A`), quest
  checks (`+0x755803`, `+0x75AE7E`), a menu list (`+0x5535D8`), a float for the UI (`+0xB613C2`)
  and the script's natives (`+0xCF85A9`, `+0xCF85BD`). None reaches a gear piece or a mesh.
  The quiver's only strings are `hide_bow_quiver`, `GearHideBowAndQuiverChanged`,
  `QUIVER_GROUP`, `GEAR_REQUESTS_HIDDEN_BOW_AND_QUIVER`, `SHOW_ENEMY_BOW_AND_QUIVER` and
  `DOES_TIER_HIDE_HERO_BOW_AND_QUIVER`; its materials (`hero_quiver_rank_2/3_mtl`) follow the
  quiver's upgrade, not the count. So the mod draws the count itself.
- **The half bow's arrow kind** [static]: `EQUIPPED_AMMO` (script property names at
  `+0x300872`; by the shift by one its functions are the block before: the setter `+0x8DE400`,
  the getter `+0xBF6DC0`, a gear piece's `+0x140`). The setter saves it through
  `+0x52C780(inventory +0x1CF52B0, gear kind [def + 0x60], ammo)`: `[inventory + bank + 0x80 +
  gear kind * 4]`, the bank `+0x3160` when `+0x59A960` is true (the byte `+0x1D865F8` is 1),
  else `+0xE70`, then posts event 0x48. The network's `EquippedArrowKind` message (`+0x8DD260`,
  handler `+0x8DBAB0`, event 0x2E) carries the same type (0xE4) as the setter's event. Gear
  kinds (names at `+0x17C07F0`): 307 `Mediumbow`, 309 `Longbow`, 328 `Quiver`. The ammo is
  taken as a craft item kind (0 ArrowNormal ... 5 ArrowSpirit) [guess from the names; the
  value is checked to be 0 to 5, else not known].
- **CHero `+0x6D4` is the quick-fire tool after all** [static]: `+0x8FD1D0` (each frame) gives it
  the saved choice or the first tool Jin can use through `+0x8F6B20`, which writes `+0x6D4` and
  `+0x6D8` and posts event 0x5E. It read `Arrow` and `FireArrow` in bout 103 because 0 and 1
  were the first usable entries. It is not the bow's arrow kind.
- **The "Hide bow and quiver" option** is the byte `+0x1CF5301` (`hide_bow_quiver`, saved at
  `+0x5548C6`) [static]; the mod only logs it.

## The quiver across the lower back (2026-12-16)

The owner (headset, 09:40): "When riding the horse the quiver on the back clips through ... attach
it to the lower back instead so it can be seen". Used by `src/game/QuiverPlace.h` (back_slot.txt's
`quiver_*` words) and `CameraProbe.cpp` `MoveQuiver`.

- **Why it clipped** [live, the 08:37 to 08:39 ride in that morning's log]: the mod moved the game's
  quiver every image so its mouth sat on the hip quiver's grab spot, a child of the *belt* anchor
  (joint 3's place, turned by the *chest's* heading made level). In the saddle that heading swings
  with the chest: `quiver: the game's quiver MOVED: its mouth ... on the grab spot (-14, 30, 98 in
  Jin)` and `(-10, -27, 98)`, 30 cm to his left and 27 to his right, with `NOT moved: ... more than
  40 cm from the game's own` between. The quiver kept the game's own turn (hanging down from the
  mouth, its body past the hip joint toward the thigh), so it went through the saddle and the
  horse. The game's own place hangs the same way (its origin about 24 cm behind the hip joint and
  4 below it, `bow: reach` lines). Each put-back also logged the "own local place" line again every
  image (09:27:27); now it is said once per quiver and place.
- **The fix**: a frame rigid on one of Jin's joints (joint 3 by default, the hips: the mod's spine
  follow never turns it, and it sits in the saddle). Its own axes are matched once to the chest's
  forward, left and up (joint 10: +X up the spine, +Y his right, +Z forward) as the nearest signed
  axes within 37 deg, a turn and not a mirror; then the place is given in his body's terms. The
  quiver's mouth goes 21 cm behind, 24 to the right of and 14 above joint 3 (about the belt line),
  its length level and out to his right, its face (X, Y about its length) the game's own turned the
  short way. Written as the game hangs it: `+0x120` (place) and `+0x110` (turn) in the game's own
  joint 5, each image, nothing called.
- **`+0x110`'s way** [live for weapons, not yet for the quiver]: foreign weapons' `+0x110` read as
  `nativedraw::ToQuaternion` of their rows in 10 takes of 10 ("local turn as read"). For the quiver
  it is checked against its drawn rows (`+0x150` in joint 5's axes) when first seen, and then
  watched: drawn within 12 deg of what was written for 10 images says so; 30 deg or more off for 60
  images while its place followed writes the conjugate once, and after that keeps the game's own
  turn (only the place written). That `+0x120` writes are drawn each image is known from the
  12-16 log (the quiver's origin 17 to 18.5 cm from the moved spot after each move).
- **Not known**: the quiver mesh's length and girth (no box at data `+0x290`). The log's "lowest
  point" and the selftest's saddle take 28 cm below the origin and 5.5 cm round; the saddle in the
  selftest is a model (a 14 cm rear arch over the seat, 11 cm under the hip joint), not measured.
- **What follows the mouth**: the bow grips' reach (`MeasureBowReach`, the drawn mouth rather than
  the origin), the grab system's quiver handle (`g_grabPlaces.quiverAt` / `quiverAxis`,
  `QuiverHandle`), the back slot's neighbours, the drawn arrows (`quiver_mesh.txt`) and the arrow
  that waits in the quiver (joint 637, now laid down the quiver, its nock 4 cm out of the mouth).
- **The first headset session (12:09 to 12:22, bout 358)** [live]: the game drew every turn written
  ("the game draws the turn written at +0x110 (as read): its length 1 deg from the one written"),
  joint 3 matched the chest as joint 10's axes (+Z forward, -Y left, +X up, within 13 deg), and in
  the saddle its lowest point stayed 8 cm over the hip joint. What failed: no arrow was taken. With
  the bow held (12:19:37 to 12:19:56), RG closed 17, 36 and 43 cm from the mouth; the first while
  the hand still swept in at 109 cm/s, so the grab system hovered nothing, and its hover came to
  the quiver 200 ms later at 8 cm. The press had been refused as "in front" (the grab system's
  not-hovered was written into `quiverInFront`), which never takes later. Now it is its own refusal
  (`BowGrips.h` `NotHovered`), and with the bow held the grip takes the arrow once the hover comes,
  while it stays closed. The grab system's quiver handle now takes either palm facing (the reaches
  faced away, -0.71 to -0.98). The waiting arrow's front went through the closed end by the left
  hip (its joint 4 cm out of the mouth, its front 72 cm ahead): now its joint stands 27 cm out, its
  front at the closed end. The reach line's "the bow on his back (joint 639, at 0 0 0)" was the bow
  in the hand, not a failed read; it now says so. The mouth's numbers in Jin's model space follow
  his root, not his body (the body turns from the root by up to 180 deg), so the logs now also give
  it from his hips along his chest.
- **Two ways since 12:35 (the owner: "The bow needs to be a TOP-LEFT grab anchor, and the quiver
  needs to be BOTTOM-RIGHT — right now it feels like bottom-left/centre")**. The laid quiver's
  mouth was on the pelvis's right-back, as written (joint 5's local +Y 23 cm, where the game's own
  right-hip quiver sits at +17). But the game turns Jin's pelvis away from where the player faces
  (the bow's stance, the walk: "turn: body=179 deg from root" in the morning's log), and the
  quiver's body ran from that point across the back to 21 cm left of the middle. At 12:19:38 the
  right grip pressed 17 cm from the mouth stood 6.6 cm LEFT of the middle along the chest ("gadget
  spot: RG pressed at ... belt line {-32.0, 6.6, -1.3}"): the pelvis was turned about 60 deg from
  the chest. So: on foot the quiver hangs at the right hip in the belt's gadgets' frame (his hips
  along his chest's level heading, which feels right to the owner for the gourd and the bombs), its
  mouth 20 cm behind, 30 right of and 28 over the hip joint, up and leaning 15 deg back, all of it
  right of the middle; in the saddle it is laid across the lower back on the pelvis as before
  (`quiver_saddle_offset`, `quiver_saddle_turn`), clear of the saddle. The bow is taken only at its
  spot over the left shoulder (`kBowSpot`, 12 behind, 16 left of and 22 over the chest joint; the
  back slot's mirrored, 6 cm lower): its object on his back is the middle of his back, where the
  12:19:36 take happened.
- **The bow over the shoulder (13:05 session, bout 360)**: the quiver at the right hip, arrows and
  multi-nocks were verified; the owner: "Bow still bottom-left, needs to be top-left". The spot was
  in the chest's frame (joint 10's axes), not the pelvis's, and no other handle took the bow: the
  three takes were the bow's own spot, but at 4 to 7 cm over the chest joint (the "gadget spot: LG
  pressed at chest" lines: {-29.4, -8.3, 7.0}, {-22.0, 30.4, 6.2}, {6.8, 20.3, 4.3}), 17 to 21 cm
  from a spot 22 cm over it, within the grips' 45. The owner's own presses over the shoulder were
  54 to 60 over the chest joint ({-2.6, 9.8, 59.1}, {-4.1, 7.6, 57.4}, {-2.2, 25.2, 54.1},
  {5.6, 16.0, 59.9}), 35 to 40 cm from the spot: out of the grab system's 35, refused. Now the spot
  is 5 behind, 15 left of and 48 over the chest joint (12 to 16 cm from those presses), and a left
  grip lower than 30 cm over it never takes the bow (`BowGrips.h` `kBowAbove`, `Refusal::Below`). In
  the recording (bout 360 at 455.5 s) the game's own bow on his back already shows its upper limb's
  tip by the raised left arm; it is a 164 cm bow (box Z -79.5..84.5) with its grip in the middle of
  the back, so it is not moved yet: the log now says where the game hangs it, in the chest's frame
  ("bow: on his back as the game hangs it ..."), for a sitting place that does not reach the saddle.
- **The bow sits where it is taken (fix/bow-visible-spot, after the 14:00 take worked)**: the owner
  saw the game's bow low in the middle of the back and reached top-left blind. The 13:54 log
  [live]: `bow: on his back as the game hangs it (joint 5), in his chest's frame ...: its grip at
  -17 -12 -4, its length +Z (-0.03, 0.47, 0.88), its string side -X (-0.34, 0.82, -0.45), its ends
  about -27 44 56 and -22 -31 -85`. So the game already slings it diagonally (the upper limb to the
  upper left, 28 deg from upright; flat on the back, the string toward the lower left, 20 deg out
  from it): in `BowPlace.h`'s terms tilt 28, lean -2, roll 20 (bow_place_selftest reproduces the
  log's axes and tips). The mod keeps that diagonal and moves it up: its grip 16 behind, 15 left of
  and 47 over the chest joint (behind the left shoulder, beside and behind the head), tilt 31, lean 6
  (the upper limb forward, so the lower limb stands off the upper back), roll 20, in the CHEST's
  frame (it follows the torso). Its upper tip rises over the left shoulder (about 105 over the chest
  joint, 74 left, 15 behind); its lower limb crosses behind the neck to the right of the spine at
  the hips. The take's spot (5 behind) would put the lower limb through the head, so the grip is
  11 cm further back and `kBowSpot` moved onto it; live the grab spot is the grip as the game draws
  it (`MoveBow`), the back slot's bow neighbour too. In the saddle it is raised to 58 and tilted 38
  (the foot's place reaches the modeled rear arch with the rider leaning back), eased over 0.4 s.
  Written as the quiver is: `+0x120` and `+0x110` in joint 5 each image while the bow is on joint
  5, `+0x110`'s way told from the game's own (two images first) and watched; put back when
  `bow_place 0`; in the hand only if `+0x120`/`+0x110` still hold the mod's values. The joint is 70
  to 90 cm from the grip, past the quiver's 70 cm check, so the bow has its own (130). Clearance
  against a modeled body (not measured: a head sphere 12 cm round at 1 0 40 from the logs' eye and
  neck base, the topknot, the neck, a back plane at -13 that the game's own bow just clears, the
  shoulders and arms): 6.8 cm or more (the back; the head 7.7); from the player's eyes turned up to 120 deg and leaning 15 cm
  to the side, 5 back or 10 up: 9 cm or more; the quiver's saddle model in the riding pose (leaning
  -10 to 25, the chest turned 45 deg either way from the pelvis): 9 cm. [not seen in the game yet]
  Not known: whether the game re-sets `+0x120` when the bow goes into the hand (the put-back covers
  both), and whether the bow's own skeleton (its string) follows `+0x150` (WatchBowJob found it on
  the bow's world matrix, so it should).
- **Nothing else fights it**: the view-only head hide skips only the head, hair, mask and helmet
  draws by key (`Headwear.h`); the quiver is a carried thing of its own. The gadget meshes' body
  occluder is a tube hips to chest of 11 cm; the quiver and its arrows stay outside it
  (quiver_place_selftest).
## Jin's Resolve (2026-12-06, static)

All [static], from build v1053.9.1110.1020 (capstone on a copy of the exe); not seen in the game
yet. Used by `infinite_resolve.txt` (`src/game/InfiniteResolve.h`, `InfiniteResolveGame.cpp`)
and Mushin's cost (`mushin.txt`, `Mushin.h` `kResolveAtDefault`). Signatures `ResolveSet`,
`ResolveSetStore`, `ResolveAdjust`, `ResolveCurrent`, `ResolveMax`, `ReviveCost` in
[SIGNATURES.md](SIGNATURES.md).

- **The game calls Resolve the "ultimate".** The hero's script natives (registrar
  `+0xE7070`, descriptors from `+0x1862068`): `FILL_ULTIMATE_BAR`, `CLEAR_ULTIMATE_BAR`,
  `ADJUST_ULTIMATE_CHARGES`, `ULTIMATE_CHARGES_CUR`, `ULTIMATE_CHARGES_MAX`, `ULTIMATE_COST`,
  then `REVIVE_SELF_COST` further on. The "shift by one" holds here too (the function or
  property getter stored with a name is the previous name's): `FILL_` is `+0xCEAEE0` (jumps to
  the fill `+0x8EAB40`), `CLEAR_` `+0xCF8560` (the clear `+0x8E5B20`), `ADJUST_` `+0xCEABC0`
  (the adjust `+0x8E28E0`, the float delta from the script), `_CUR` the getter `+0x8EB250`,
  `_MAX` the getter `+0x8EB310`, `ULTIMATE_COST` `+0xCF91C0` (`+0x8E6E10`: a cost times the
  hero's stat 98 when that is above 0). The hero ability 0x8F (the ability names at
  `.data +0x17CB3F0`) is `InfiniteUltimate`, and 0x8C `WoundedHeal`.
- **Where it lives.** A float on the hero (Jin, `[+0x34DBC30]`) at **`+0x43A4`**, in Resolve
  units (one per segment; the gains are 0.5 to 3). His most is **3 + the float `+0x4644`**:
  the hero's stats are floats at `+0x43A8 + 4 * stat` (the names' pointers at
  `.data +0x17C57A0`, where `RangedNotConsumeChance` is 148 as above), and `+0x4644` is stat 167,
  `SamuraiMeterAmount`. `+0x8EB310`: `call +0x846CE0; movss xmm0, [rbx+0x4644]; addss xmm0,
  [+0x13B12B0]` (3.0). `+0x8EB250` returns `+0x43A4`, or the most when the hero has
  `InfiniteUltimate`. A copy is kept in the save's inventory: the float at `+0x1CF52B0 + bank`
  (the bank of "Arrows, darts and bombs": `+0xC50`, `+0x2F40` or `+0x4AE0`, before the craft
  counts at `+8`), written by `+0x52FDB0`; a reset (`+0x527A70`) sets the third bank's to 3.0
  (`+0x527AEF`) and Jin's through the set below. **Confidence:
  high** (one setter, the getters and the max agree; the stat index agrees with the safe fall,
  below); not read in the game yet.
- **The one setter**, `+0x8FB680(hero, new, reason, flag, delta)`: reads the old value
  (`+0x8FB6A2`), stores the new one (`+0x8FB6AD`, `movss [rcx+0x43A4], xmm1`), and for the
  local hero copies it to the save (`+0x52FDB0`) and tells the HUD (event 0xF0, `+0x8FB85A`).
  Every write of `+0x43A4` in the code is this store, a constructor's (`+0x8DF038`) or another
  class's -1 (`+0x4DC120`). Its eight callers: the adjust (`+0x8E2A97`), the clear
  (`+0x8E5B48`), the fill (`+0x8EAB96`), the set `+0x8FB650` (`+0x8FB66E`; called by the new
  game `+0x527AF9` and a network copy `+0xB33BFE`), the load from the save `+0x8E20F0`
  (`+0x8E2330`, clamped to 0..most), a copy from an old hero to a new one (`+0x8F6881`), the most
  changing (`+0x8F77B5`: stat 167 set, the same share kept) and the safe fall (`+0x90672C`).
- **The spends** (the heal, the revive, the Ghost weapons and techniques) are the game's
  scripts: no native code lowers Resolve but the adjust, the clear and the set. The adjust
  `+0x8E28E0(hero, delta, reason, flag)`: a negative delta is made 0 when the hero has
  `InfiniteUltimate`; a positive one is times (1 + stat 217 `UltimateGainScaleAll`, `+0x470C`)
  and, when `+0x59A960` says so, a factor from `+0x5616A0`; the result is clamped to 0..max(old, most) and set. Its native
  callers: `+0xBE07C3` (a gain of stat 55, `FearSnappedMeterAmount`), `+0xCC5CF1` (gains of
  0.5, 1, 2 or 3), and the script native `+0xCEABC0` (the spends and the other gains: kills,
  parries, by `STAT_VALUE` of `ParryMeterAmount`, `MeleeMeterAmount` and the rest).
- **The revive.** `+0x8FBA1C` and `+0x8FBB0B` offer the wounded revive when Jin has
  `WoundedHeal` (not ability 0x103) and `ULTIMATE_CHARGES_CUR` is at least `+0x8E6E60`: 1, 2,
  3 or 3 by the difficulty (the table `+0x1214E10`, the index from `+0x51F3A0`), times stat 98
  when set. So "PRESS (+) TO SPEND 3 RESOLVE TO REVIVE" is the hard difficulties' 3. The spend
  itself is the script's.
- **The grants.** Natively only the safe fall (`+0x906576` to `+0x90672C`, an inlined adjust of
  stat 166 `SafeFallResolveAmount`, reason `0x2C2C4CA3AABF02`) and the two adjust callers above;
  the rest through the script's `ADJUST_ULTIMATE_CHARGES`.
- **The mod's hook** (`infinite_resolve.txt`): `+0x8FB6AD`, the store, where rcx = rbx = the
  hero, xmm1 = the new value, xmm6 = the old, r8 = the reason. While on, Jin's new value is
  raised to his most, so every spend leaves it full. The bytes from `+0x8FB69F` (`mov r14, r8`)
  through the store, the whole of `+0x8EB310` and the 3.0 at `+0x13B12B0` are checked; the hook
  is made at the start, file or not, and logs Jin's changes (200 lines a session). The control
  thread writes the most to `+0x43A4` when it is lower (a load, the switch just on); the HUD may
  show the old count until the game's next change. Granting `InfiniteUltimate` would be the
  game's own way, but the abilities may be rebuilt each frame (not looked into).

## A thrown ammo's velocity and gravity (2026-12-03, bout 68)

- **`+0x370` is not the velocity.** In the tick (`+0xBAC9B0`) it is the pull added each
  frame (`+0xBACCE1`: it, less `+0x740` times the velocity, goes to `+0x93CE60` with the
  turn), and the bomb's launch (`+0xBB0240`, `CBomb` and `CGrenade`) hands its Z
  (`+0x378`) to the flight solver `+0x872B60` as gravity. Bout 68 and 69 read it as
  (0, 0, -980) at the launch of every sticky bomb. The section above, which read it as the
  velocity, is corrected.
- **The velocity** is set through vtable `+0x178` (`+0x591F50`, all five classes), which
  stores it at `+0x1E0` (`+0x93F840`, which also wakes the body). The bomb's launch calls it
  with the solved velocity (with a target: speed `+0x780`, then `+0xBAC620` stores the
  arrival) or with `+0x770` (none).
- In bout 68 the mod wrote the hand's line into `+0x370` at 980 cm/s: the bomb's gravity
  pointed along the hand and it floated. `torso_gadgets.txt` now calls the setter and leaves
  the gravity.
- **The VR bow never wrote `+0x370`.** Its hooks (`+0x873679`, `+0x8737A5`) change the
  solver's output, which the launch then gives to the setter (`+0xBB02F6`, `+0xBA9E90`), so
  its arrows already fly with their gravity. Only its log read `+0x370` as the speed.
  `arrow_deflect.txt` uses the arrow's own movement between frames, and `+0x370` only for
  the first frame: it now reads `+0x1E0` there. It writes nothing to the arrow (a deflect
  is the game's own LB).

## The ghost tools: the quick-fire tool and its throw (2026-12-03)

All [static], from the pinned exe; not seen in the game yet. Used by `torso_gadgets.txt`
(`src/game/TorsoGadgets.h`, `CameraProbe.cpp` `QuickFireTool` and `OnAmmoLaunch`) and
`gadget_probe.txt` (logs only).

- **The tools are "quick-fire ammo".** An enum of 31 kinds, names at `.data +0x17BC980`:
  0 `Arrow` ... 10 `FlashBomb`, 11 `FireBomb`, 17 `FireBombHero`, 18 `ThrowingDagger` (the
  kunai), 19 `SmokeBomb`, 20 `StickyBomb`, 21 `FireBlade` (the Way of the Flame), 23
  `Caltrop`, 24 `HealingGourd`, ... 28 to 30 the kunai's variants. Not the craft item kinds
  (those count them: kunai 15, smoke 16, sticky 17).
- **The wheel** holds 18 to 21 (`+0x1140B98`, after the four stances at `+0x112EBD8`), and
  the PC's own keys (`u_action_selectkunai`, `selectstickybomb`, `selectwayoftheflame`,
  `selectsmokebomb`, input actions 0x82 to 0x85) select 18, 20, 21 and 19 (`+0x901610`).
  Whether a tool can be selected: `+0x8E7EF0(hero, ammo)`, the ability `+0x180B690[ammo]`
  (18: 82, 19: 83, 20: 84, 21: 87) through `+0x8E87A0`. `FireBombHero` (17) has none (-1),
  so the black powder bomb is never a quick-fire tool: it is thrown some other way, not
  known yet (the "Throw" ranged weapon, aimed with LT and thrown with RT, is the guess:
  `RangedThrow` and `ThrowAimArc` exist). `gadget_probe.txt` logs what one of the game's own
  black powder throws spends and launches.
- **Jin's tool** is CHero `+0x6D4` (`CURRENT_QUICK_FIRE_AMMO`'s getter `+0xBF6A30`; by the
  script names' shift by one), and `+0x6D8` the clock when it changed. `+0x8F66B0(hero, ammo)`
  sets both and posts `HeroQuickFireAmmoChanged` (event 0x5E) for the HUD.
- **His saved choice** (`PREFERRED_QUICK_FIRE_AMMO`, getter `+0x8E2C10`, setter `+0x8F67E0`)
  is a dword of the inventory `+0x1CF52B0`: `+0xE70 + 0x1934` = `+0x1CF7A54`, or
  `+0x3160 + 0x1934` = `+0x1CF9D44` when `+0x59A960` is true (the byte `+0x1D865F8` is 1).
  `+0x52B7D0(inventory, ammo)` writes it (and marks the save changed).
- **Each frame** the hero's update (CHero vtable `+0x330`, `+0x8FBBF0`) calls `+0x8FD1D0` at
  `+0x8FC955`: the saved choice, if Jin can use it, else the first tool he can, becomes his
  tool through `+0x8F66B0`. The game's keys only write the choice and call the same. So the
  mod writes the choice and waits (at most 150 ms) until `+0x6D4` reads the same before it
  presses RB.
- **Every ammo's launch** ends in `+0xBA9C70` (vtable `+0x228`, from `+0xBA9750`, the class
  launches `+0xBA9EC0` and `+0xBB0321`, and the script's `FIRE_AMMO` `+0x8734E0`): rcx the
  ammo, its velocity `+0x1E0` (cm/s), gravity `+0x370`, target `+0x670` and arrival
  `+0x730` already set; the launch reads the gravity (`+0xBA9C4D`), it does not set it. The mod's hook there turns a
  thrown tool's velocity along the hand (at the game's speed) and sets the arrival to 0, as
  for the bow's arrows. Whether the quick fire's throw reaches it (and from where) is what
  `gadgets: the ... launch found (..., launched from +0x...)` and the probe will show.

## Where a bomb sets off: the smoke bomb's smoke (2026-12-03, after bout 103)

All [static], from the current exe (steam-26564530), with capstone and a headless Ghidra
decompile. Used by `torso_gadgets.txt` (`CameraProbe.cpp` `ReadBombTriggers`, `FollowBomb`),
which only reads them. The owner after bout 103: "smoke bomb should act like black bomb where
it can be thrown".

- **Both bombs are `CGrenade`** (vtable `+0x1275250`, from `CBomb` `+0x1274F98`): the sticky
  bomb and the smoke bomb differ only in the settings the game's scripts give them. Both are
  launched by `CBomb`'s launch (vtable `+0x228`, `+0xBB0730`, the `+0xBB0816` in the log): with
  a target, `+0x872B60` solves the flight (speed `+0x780`, gravity `+0x378`) and `+0xBAC620`
  stores the arrival; without one, the velocity is `+0x770`. Bout 103: the sticky bomb solved
  to its target (arrival 23712), the smoke bomb had none (arrival -14400) and went straight
  down at 2500 cm/s: `+0x770` is the drop at Jin's feet.
- **Set off by its trigger time.** `CBomb`'s per-frame call (the list entry's `+0xBB0D60`;
  `CGrenade`'s `+0xBB10D0` calls it first) sets the bomb off once the game's clock passes its
  trigger time, the int at `+0x7B0` (0x7FFFFFFF none; `+0xBA96F0` makes it so): it calls
  vtable `+0x210` (`+0xBB2550`), which calls the ammo's hit `+0xBAD500(bomb, bomb + 0x7B0)`.
  A pending trigger at `+0x8A0` (set from the physics) is copied to `+0x7B0` when sooner.
- **Where the effect appears.** `+0xBAD500` spawns the trigger effect from a prefab
  (`+0x5A3760(prefab, 0x102, 0)`) and places it with `+0x93BA70(entity, GetPosition(bomb),
  rotation)`: at the bomb itself, where it is when it sets off. The prefab is `+0x6C0`
  (`TRIGGER_EFFECT_PROXY_SITE`), `+0x6C8` when what it hit is a character
  (`TRIGGER_EFFECT_STEP_PROXY_SITE`), `+0x6D0` in water (`FIZZLE_EFFECT_PROXY_SITE`); the
  descriptor shift by one applies (the offsets 0x6C0, 0x6C8, 0x6D0 sit in the blocks of the
  names before). The impact effect goes to the trigger's touch point (`+0xA0` of the trigger).
  Neither the ammo's target (`+0x670`) nor Jin's place is used. So the smoke follows the bomb:
  turned along the hand, it appears where the bomb sets off, not where the game meant it.
- **What sets the trigger time** (the bomb's script properties, names at `.data
  +0x128A6A8..`, registrar near `+0x22C1C6`, with the shift by one):
  - `SET_TRIGGER_ON_IMPACT(on, delay)` -> `+0xBB2500`: `+0x7AC` on, `+0x79C` delay. The
    contact callback (vtable `+0x1E0`, `CBomb` `+0xBAF380`; `CGrenade`'s `+0xBAF6C0` calls it,
    then works out the bounce) sets the pending trigger at the touch (`+0xBB0540`, which also
    keeps the touch point).
  - `SET_TRIGGER_ON_DAMAGE` -> `+0xBB24F0`: `+0x7AD`, `+0x798`; used by vtable `+0x1D8`
    (`+0xBB09A0`, `+0xBB22F0`).
  - `PRIME(delay)` -> `+0xCE6880` -> `+0xBB0460`: the trigger time itself, now + delay (a fuse).
  - `SET_TRIGGER_ON_STUCK` -> `+0xBB2540`: `+0x7AE`, `+0x7A0`; `+0x7AF` makes it stick at a
    touch (`+0xBAF870`), then `+0xBB2450` sets the trigger at that touch.
  - `SET_TRIGGER_ON_STOPPED` (`CGrenade` only) -> `+0xBB2510`: `+0xBB4` on, `+0xBB8` delay,
    `+0xBAC` the seconds at rest, `+0xBB0` a speed; `+0xBB10D0` sets the trigger at its touch
    once it has rested that long.
  Which of these the smoke bomb has is the scripts' choice and is not in the exe; the log now
  reads them at the launch and when it sets off.
- **The smoke at Jin in bout 103 was the game's own.** After the mod's smoke bomb (17:12:39.553,
  turned along the hand, still flying 2.4 m out 156 ms later), nine more smoke bombs were
  launched straight down at Jin's feet between 17:12:43 and 17:13:11, none by the mod. Each
  came 620 to 890 ms after the right grip reached the game: eight after a press that took
  nothing (`draw: right grip took nothing`, `gadgets: RG pressed ... took nothing`), one after
  a draw the game refused let the held grip through (17:12:45.362), each with the game's slow
  motion of its own throw (time scale 0.10) in between. A grip that takes nothing is plain RB
  for the game, and the mod had left the smoke bomb as the game's saved quick-fire choice
  (`+0x1CF7A54`), so each one threw it the game's way. `infinite_arrows.txt` kept the count
  at 1.
- **The `+0x6D4` read** (`QuickFireTool`, "Jin's quick-fire tool") showed Arrow and FireArrow
  all bout, never the tool, so each throw waited the full 150 ms for it ("did NOT take the tool
  in time") and was thrown anyway: the saved choice is what the game used. `+0x6D4` is
  probably not the quick-fire tool.

## The smoke bomb made at a point (2026-12-06)

All [static], from the pinned exe (capstone); not seen in the game yet. Used by
`src/game/SmokeAtPoint.h` and `SmokeAtPointGame.cpp` for Kage-Kubi's smoke (docs/KAGE-KUBI.md),
after its quick-fire throw logged `the game did NOT take the smoke bomb in 400 ms (its tool 0)`.
A reviewer's notes on another mod named the spawn and its kinds; everything below was read again
from our exe.

- **The spawn** `+0xBABA70(ammo, const float matrix[16])` -> the ammo object or 0. `cmp ecx, 0x1E`
  (kinds 0 to 30), the template looked up by `+0x659010` with the kind's id from a table of 31
  at `+0x1274C00` (19, the smoke bomb: id 0x2A), the matrix copied with rows 0 to 2's w cleared
  (`+0x1274570`) and row 3's w set to 1 (`+0x110D0D0`), the template placed there
  (`+0x93B990`), an instance made (`+0x5A3AB0(template, 0)`), its object (`+0x9D4CA0`) kept only
  when vtable `+0x20` returns 0x1D to 0x21 (else the instance is freed, `+0x9D6100`), detached
  (`+0x849830(object, 0, 0xF)`: vtable `+0x30`, SetParent), and `+0x640` (the launch place) set
  to its place. **Nothing launches it**: the byte `+0x678` stays 0, so the flight never runs and
  it stays where it was made. Its only caller is `+0x986D90(?, ammo, entity)`, which spawns at an
  entity's matrix (`+0x150..+0x180`, or `+0x93B370`) for the script native `+0xD0A740` (args:
  `+8` the kind, `+0x10` the entity; it keeps a counted handle to the result).
- **The classes' ids** (vtable `+0x20`, `mov eax, id; ret`): CAmmo 0x1D (`+0x813C10`), CBomb 0x1E
  (`+0x813F70`), CMissile 0x1F (`+0x4E9120`), CGrenade 0x20 (`+0x791920`), CBullet 0x21
  (`+0x813FC0`).
- **The fuse.** PRIME's native `+0xCE6880` is `mov rax, rdx; xor r8d, r8d; lea rdx, [rcx+0x7B0];
  movss xmm3, [rax]; jmp +0xBB0460`. `+0xBB0460(bomb, trigger, who, seconds)`: if `+0x846CE0(bomb)`
  (`+0xDC` is -1, or `[+0xB8]+4` is the local byte: the bomb is this machine's), the trigger time
  is `(clock / 1440 + seconds) * 1440 + 0.5` (the clock `[+0x149EDF4]`, clamped to an int), and
  only if sooner than the old one it is written with `+4` = 0, `+0x80` = who (a counted handle)
  and `+0x88` = 0. A trigger struct is reset by `+0xBA96F0` (time 0x7FFFFFFF, `+0xA0..+0xD0`
  zero, `+0xE0` 0x100).
- **Set off, launched or not.** CBomb's per-frame call `+0xBB0D60` (on the list entry, the bomb
  at `-0x590`) copies a sooner pending trigger (`+0x8A0`) to `+0x7B0`, then, once the clock is past
  `+0x7B0`, checks the water (`+0x634CD0`: the fizzle) and calls vtable `+0x210`: CGrenade's
  `+0xBB2550` needs the started bit (`+0xE2 & 4`) and the bomb this machine's (or `+0xA30`), and
  calls `+0xBB22F0` and the hit `+0xBAD500(bomb, bomb + 0x7B0)` (which needs the started bit too).
  Nothing there looks at `+0x678`.
- **Started.** The world's start `+0x592300(entity)` sets `+0xE2 |= 4` and calls vtable `+0x120`
  (CGrenade's `+0xBB09E0`: `+0xBAB170`, then the entry `+0x590` is put on the update list), then
  starts the children (`+0x2C8`). Whether a made instance is started on its own, and when, is what
  the log's `started yes|not yet` and `NOT STARTED` will show.
- **The owner** (Proj_SetOwner in some notes), `+0xBAC540`, writes `+0x5A0`, the thrower (see
  "A gadget thrown from the hand" below); Kage-Kubi's made smoke bomb has none.
  `+0x93B990` (Tpl_SetXform) is called by the spawn itself.
- **Signatures:** `AmmoSpawn`, `BombPrimeNative`, `BombPrime`, `BombSetOff`, `EntityStart` in
  [SIGNATURES.md](SIGNATURES.md); the mod checks the spawn's first 202 bytes and the native and
  the fuse at their places (else finds each by its pattern) and reads the trigger's offset and the
  clock from their code (`smoke_at_point_selftest` checks them against the pinned exe).

## A gadget thrown from the hand (2026-12-06 night)

All [static], build v1053.9.1110.1020 (capstone); not seen in the game yet. Used by
`torso_gadgets.txt` (`src/game/SmokeAtPoint.h` "Thrown from the hand", `SmokeAtPointGame.cpp`
`Throw`, `CameraProbe.cpp` `ThrowReleasedGadgets`). The owner: "All gadgets need to be dejanked
and release/trigger when you let go of the grip button."

- **Why it was late.** The old throw asked the game for the tool (the saved choice), waited up to
  150 ms for `+0x6D4` to read it (it never did: 156 to 157 ms in every logged throw, "the game did
  NOT take the tool in time"), pressed RB for 90 ms, and the game then played its quick-fire
  throw, whose launch came 620 to 890 ms after RB (bout 103's nine smoke bombs). About 0.8 to
  1.05 s from the let-go, the same for the kunai, the sticky and the smoke bomb.
- **The game's own launch** `FIRE_AMMO` `+0x8734E0(launcher, ammo, target)`: the owner
  (`+0xBAC540`), detach (`+0x849830`), `+0x640` = its place, the flight solved (`+0x872B60`, speed
  `+0x650`), the velocity through vtable `+0x178`, the target (vtable `+0x220`), the arrival
  (`+0xBAC620`), then `+0xBA9C40`, which calls vtable `+0x228` for an ammo of this machine
  (`+0x846CE0`).
- **The class launches** (vtable `+0x228`): CBullet's `+0xBAA290` (the kunai) and CBomb's
  `+0xBB0730` (CGrenade's too: the smoke and the sticky bomb). For this machine's ammo neither
  solves anything: CBomb's goes straight to the base launch `+0xBA9C70`, CBullet's through
  `+0xBAA3D0` (its spin, vtable `+0x180`) to it. So a velocity set before stays. Only another
  machine's ammo is solved to `+0x670` at `+0x780`, or given `+0x770`.
- **The hit's damage.** The hit makes a hit record only when the byte `+0x5A8` is set
  (`+0xBAD8CD`): the amount `+0x5C8` (`+0x859420`), `+0x5CC` (`+0x8593E0`), an attack definition
  at `+0x5B0` when `+0x5B8` is not 0, and the instigator `+0x5A0`. The kunai's script sets it
  through `+0xCE5CD0` -> `+0xBAC400`; the damage is Jin's KunaiDamage, hero stat 0x6C (the stat
  names at `.data +0x17C57A0`: 0x69 KunaiClipSize, 0x6A KunaiCooldown, 0x6C KunaiDamage), the
  float at `+0x4558`. `+0xCE5CC0` sets the drag `+0x740`, `+0x744`.
- **The count.** `ADJUST_CRAFT_ITEM_COUNT`'s native `+0xCF84F0` calls the adjust
  `+0x8E26C0(hero, kind, delta, reason, flag, spill)` (spill 1 by default: the horse's share
  first). With spill 0 it is Jin's own count, through the setter `+0x52C970`, which posts the
  count-changed event 0x7B that the HUD's counter reads.
- **The direct throw**: the spawn `+0xBABA70` at the held gadget's place (its X along the hand's
  line), the owner, the kunai's hit, the velocity (the hand's line at the game's own speed,
  `+0x650` or `+0x780`, at least `torso_gadgets.txt`'s 8th number), the arrival 0, a bomb primed
  where it lands (a backstop: a trigger of its own that comes sooner wins), then vtable `+0x228`.
  Signatures: `AmmoSetOwner`, `CraftAdjust`, `BulletLaunch`, `BombLaunch` in SIGNATURES.md.
- Not known: whether the world starts a made ammo by itself (the log's `started` and the
  `gadget throw: the ammo N made ... started` line at 0.25 s), and whether a kunai's hit with no
  attack definition does its damage.

## Open-world spawns (2026-12-02)

All [static]; not seen in the game yet. Used by `more_enemies.txt`
(`src/game/MoreEnemies.h`).

The wandering groups and ambushes are the systemic manager's (`CSystemicManager`, vtable
`+0x12255A8`, made by `+0x9F2C90`). Its instance is `[+0x34EEDA0]`, set at `+0x9F8D61` and
cleared at `+0x9F9383`. Every limit comes from the game's data scripts, through these
script properties (the descriptor shift by one of the token registrar applies; the types
fit):

| Property | Field | Default | Read |
|---|---|---|---|
| SUPPRESS_NEW_SYSTEMICS_NPC_THRESHOLD | `+0x1D0` int | 0x7FFFFFFF | `+0x9FA639`: no new systemic while the pawn count is at least it |
| UNSPAWN_SYSTEMICS_NPC_THRESHOLD | `+0x1D4` int | 0x7FFFFFFF | `+0x9FF3CA`: idle systemics are taken away while the count is at least it |
| SYSTEMIC_MIN_SPACING | `+0x1D8` float | 0 | `+0x9F56AE`, the larger of it and the pool's `+0x2C` |
| SCRAM_MIN_DISTANCE | `+0x1DC` float | 0 | `+0x9FBE80`, `+0x9FED9C` |

- [static, 2026-12-04, re-read on the current exe] The pawn count's only `inc` is at
  `+0x6984C1`, in `+0x6984B0` (slot `0x60` of the CStep, CStepSwap and CHorse vtables: "add to
  the world", rcx the character), and its only `dec` at `+0x69893F`, in `+0x698720` (slot
  `0x130` of CStep and CStepSwap: "take out of the world"). The mod hooks both for its list of
  every character (src/debug/AllFoes.h, debugtools::AllFoesNear). The offsets in the next line
  are an older reading.
- The pawn count is the int at `+0x33C9648`. Only `+0x6983C1` adds to it and only
  `+0x69883F` takes from it; `+0x6983B0` is slot 12 of the person, pawn and horse vtables,
  so it very likely counts every spawned pawn, villagers and horses too (inferred).
- Pools (ADD_POOL): `manager+0x198`, count `+0x1A0`, stride 0x10D0. In a pool: `+0x10` and
  `+0x14` the shortest and longest cooldown in seconds (at least 0.1, `+0x9F3DC8`), `+0x20`
  kind, `+0x28` how many may live at once (do not raise it later: the pool's slots are made
  for that many), `+0x2C` spacing, `+0x1068` how many live, `+0x10C0` the clock time when it
  may spawn again (-14400 at first).
- The pool's constructor `+0x9F2070` (only caller: ADD_POOL, `+0x9F4368`, with r9d = the
  count) keeps r9d in `+0x28` (`+0x9F2104`) and makes that many slots, 0x50 bytes each, at
  `+0x1048` (count `+0x1050`, capacity `+0x105C`; `+0x9F21A0..+0x9F223C`); "no limit"
  (0x7FFFFFFF) makes none. The copy constructor (`+0x9F1950`) copies the count and the
  slots together. The only other read of `+0x28` is the room check `+0x9FEA66`. So the
  count can be raised in the constructor, before the slots are made.
- The manager's own state (`+0x230`, set by `+0x9FC8F0`, run by `+0x9FE4A0`): 2 wait for a
  pool (`+0x234`), 3 the pool's cooldown is set (`+0x9FCFB2`, so the cooldown hook runs on
  every try, spawned or not), then it gives up (back to 1, 2) when the pool is full
  (`+0x9FEA66`) or the place is masked (`pool+0x38` against flags of objects near the
  hero, `+0x9FE598..+0x9FE646`), else 4 or 5 (stream the group, `+0x9FD038`), then 6
  (spawn, `+0x9FA780`).
- The picker `+0x9F82F0` goes round the pools and skips one whose time has not come
  (`+0x9F834D`). When a pool spawns, `+0x9FCFB2..+0x9FD511` sets
  `pool+0x10C0 = clock + random(lo..hi) * 1440 + 0.5` (the clock `+0x149EDF4` counts 1440 a
  second; the random float is `+0x76C240(pool+0x10)`), then calls `+0x9FDA30`.
- The tick `+0x9F9A30` runs `+0x9FE250` (requests at `manager+0x248`), then `+0x9F4410`,
  `+0x9FA780` (try to spawn) and `+0x9F9B30` (pick a place; the pawn threshold check).

What `more_enemies.txt` does, with mid hooks and no writes to memory:
`+0x9FD511` (`mov [rsi+0x10C0],eax`) shortens the wait in eax (from the clock in ebx) by
the first number, but never under half a second; `+0x9FA63F` and `+0x9FF3D1`
(`cmp [pawn count],eax`) multiply both thresholds by the second number, leaving "no
limit" alone; `+0x9F2086` (`mov ebx,r8d` in the pool's constructor) multiplies r9d, how
many groups of the new pool may live at once, by the third (at most 32; 0 and "no limit"
stay).

From bouts 11 to 13 ("4 2"): the thresholds are 30 (new systemics) and 40 (unspawn),
raised to 60 and 80; cooldowns are 4 to 5 s (one pool 0.1 s), shortened to about 1.1 s;
the cooldown hook ran about 14 times a second (every try, see the states above), yet the
pawn count stayed at 42 to 46 for minutes, with pools logged "1 of 1 live" and "2 of 2
live". So neither the cooldowns nor the thresholds held it there. The likely cap is the
pools' own counts (`+0x28`, 1 to 6 per pool), and the masked places; nothing else in the
exe compares the pawn count (only the two threshold checks read `+0x33C9648`). Looked at
and not a cap: the pawn count's add and take (`+0x6983B0`, `+0x698830`, no pool or array),
the request queue (`manager+0x248`, `+0x9FE250`). Not looked at: the streaming of the
groups' characters (states 4 and 5) and `+0x9FA780`'s own place search.

Not known: what `pool+0x30` (150 m by default) is, and which masks `pool+0x38` holds.

### Group members (2026-12-08, static and from the logs)

Used by `more_enemies.txt` `size` / `garrison` (`MoreEnemies.h` `groups`, `GroupTick` in
`MoreEnemies.cpp`).

- **Where a group's member count is decided.** A pool spawns a prefab (a live slot, `pool+0x1048`,
  0x50 each, the live ones listed by index at `pool+0x1060`, count `+0x1068`; the slot's place
  `+0x20`; `systemic_dump_*.log` shows them 120 to 150 m from Jin). Its people are the members of
  its rosters (`CRoster`, docs/INTRO-HORDE.md): the roster's start (`+0xB4A890`) makes one member
  for each entry of its data (`[roster+0x28]`, entries `+0x50`, count `+0x58`, 0x30 each), each
  only if the spawn manager may spawn the entry's kind. No count min/max was found: the entry list
  is the group [static]. Camps and story fights are rosters of their encounters
  (`encounter+0x2A0`, FortressGame.cpp) built the same way.
- **The rosters do hold the open world's enemies** [live, read from the logs]. Every
  `horde: fight` line of 2026-12-04..08 in the open world reads "N allies, N enemies ... the
  world's list N enemies and 0 allies near (N and 0 not in a roster)": the tracked rosters had
  exactly as many people near Jin as the world's list had enemies, and the world's list had no
  allies. So the enemies are roster members, and the horde's team test (`person+0xB8` byte `+4`
  against `[+0x3496774]`) reads them all as allies; that is also why `legends: spawn` always said
  "no roster with an enemy near Jin", and why open-world fights were logged as big battles. The
  side test of `AllFoes.h` (`+0x847D80`) is used for groups instead. [inferred, high]
- **How the mod adds members:** as the horde does: a copy of one of the group's own hostile
  members' entries (`MaySpawn` `+0xB93120`, `MakeMember` `+0xB93BC0`, `AddToList` `+0x5F5970`);
  the person appears where the game spawns that entry. A member with no person after 12 s is taken
  out again; after 2 of those the group gets no more.
- **Systemic or garrison:** a group whose first hostile member is within 60 m of a live slot, or
  whose roster started within 8 s of a pool's live count rising, is systemic (`size`); any other is
  a garrison (`garrison`). Unchecked in the game; each group's line logs which test it passed, and
  the roster's task word (`+0xD8`, CRUNCH-OCCUPATION-RESEARCH.md) for a better test later.
- Log lines: `groups: a systemic group (roster ..., task word ..., near a live systemic slot): 4
  of the game's members, 132 m from Jin; x3.00: 8 to add`, then `groups: systemic group, roster
  ...: +2 (2 of 8 added to the game's 4, x3.00); ours 0 alive and 2 waiting to appear (cap 48);
  ...`, and every 10 s a summary with the waits (frame rate, in view, cap).

## Animals (2026-12-02)

All [static], from the pinned exe; nothing here has been seen in the game yet, and the logs
of bouts 13 to 19 name no animal. Used by `animal_hits.txt` (`src/game/AnimalKind.h`,
`RealHit.cpp`).

- **No class of their own.** The class names at `.data +0x17A82E0` give the ids that the
  vtables' `+0x20` return: `CStep` 0xE (14, vtable `+0x113FB70`, getter `+0x815980`),
  `CHero` 0xF (`+0x1214EF0`), `CHorse` 0x10 (`+0x1270860`, the shared `mov eax,0x10` at
  `+0x465040`), `CStepSwap` 0x11 (`+0x11849C0`), `CBird` 0x12 (`+0x129C5E8`) and `CBoid`
  0x1A (`+0x12879E0`). Only four things call the `CStep` constructors (`+0x689940`,
  `+0x68B3E0`): `CStep`'s own allocator `+0x823AF0`, `CStepSwap`'s `+0x823C80` (0x4070
  bytes), `CHero`'s `+0x8DEA80` and `CHorse`'s `+0xB76BD0`. So deer, boars, bears, wolves,
  dogs and foxes are characters (very likely `CStep`, the people's class), told apart by
  their archetype; horses are `CHorse`, which is a `CStep` too. `CBird` is made from
  `+0xB487B0`, not a character: birds have no health at `+0x1974` and are not handled.
- **The archetype** is the int at `+0x3E84`: getter `+0xBF65E0`, setter `+0x69DE50`
  (which compares it with 0x4A, Shaman). Its 82 names are the table at `+0x17CA5F0`, which
  `+0x817EF0` reads to turn a name into a number; `+0xB60FD0` takes it up to 0x51 and gives
  its data, kept at `+0x3FE8`. Code compares it with 4 (Dog, `+0x87FDED`, `+0x94E286`), 8
  (Snake, `+0xA42435`), 0xB (Horse, `+0xA4B03F`, `+0xA6307F`) and 0xD (Samurai,
  `+0x698407`). The numbers: 0 Skirmisher, 1 Shieldman, 2 Spearman, 3 Archer, **4 Dog,
  5 Deer, 6 Bear**, 7 Khan, **8 Snake, 9 Boar**, 10 Brute, **11 Horse**, 12 Hero, 13 Samurai,
  14 PedMale, 15 PedFemale, **16 Fox, 17 LeopardCat, 18 Monkey, 19 Ox, 20 Pheasant,
  21 Salamander, 22 Serow, 23 Tanuki, 24 Wolf**, 25 DualSword ... **54 OniDog** ... 81
  PirateArcher (the whole list is in `AnimalKind.h`).
- **The game's flags of each archetype** are the u32 table at `+0x1821E80`, read by
  `+0xB3E4B0` (also the melee chooser's "kind flags", see "Archers in the melee slots").
  Bit 0x1 is set for every person and 0x2 for every animal, never both; the high bits sort
  the animals: 0x08000000 Horse and Ox, 0x10000000 Dog, Wolf and OniDog, 0x20000000 Bear,
  0x40000000 the wild ones (Deer, Snake, Boar, Fox, LeopardCat, Monkey, Pheasant,
  Salamander, Serow, Tanuki). The mod reads the table at start and uses animals only if it
  is as expected.
- **Health** is the person's, `+0x1970` and `+0x1974` (the fields are `CStep`'s).
- **The damage function** (vtable `+0x1D8`) is `+0x694180` for `CStep`, `CStepSwap`,
  `CHero` and `CHorse` alike; `CBird`'s is `+0x58A080`, its base's. So the mod's hit request
  reaches an animal the way it reaches an enemy. Whether the game then takes health from a
  horse is not known.
- **May Jin hit it:** `+0x847D80` gives a target's side: 0 with no team component
  (`+0xB8`), else 1 or 2 by whether its team is the hero's, 3 or 4 for a hero (type 15).
  `+0x846E00` reads the 6-by-6 table at `+0x11F3127`: Jin's weapon (side 4) may hit sides 0,
  1 and 2, so any animal.
- **Hit spheres are not needed:** the blade finds what it meets with the game's rays, whose
  `object` is a collision part (stride 0x28, list at `+0x318`, its `+0x10` the object's
  `+0x300`). Horses' parts have flags 0x1, 0x2 and 0x28 [live, 2026-11-30]; that animals'
  have 0x2 like people's is inferred, since they are the same class.
- **Before this,** the real blade's target test was only "vtable `+0x113FB70`", so animals
  that are `CStep` were probably already hit, as people (with guards and finishers). Now
  they are only hit with `animal_hits.txt`, and never as people.
- **Jin's own horse:** the one he rides is at Jin `+0xAE8` [live]. On foot: the byte at
  `+0x41B0` of a `CHorse` is the script property IS_HERO_HORSE. The registrar stores 0x41B0
  at `+0x199993`, in the descriptor just before the name IS_HERO_HORSE (`+0x199A8E`), with
  its setter `+0xB7E490` (`cmp [rcx+0x41B0],dl; mov [rcx+0x41B0],dl`); the descriptors hold
  the field before the name, as SUPPRESS_NEW_SYSTEMICS_NPC_THRESHOLD's 0x1D0 does. `CHorse`'s
  slot `+0x198` (`+0xB80160`) reads it beside comparing `[[horse+0x1670]+0x1D0]` with the
  hero (`[+0x34DBC30]`). The meaning is inferred from the name; the mod also leaves alone the
  last horse Jin rode.
- **Their attacks: not found.** The mod meets an attack on Jin only when its request's
  `+0x30` is a weapon (vtable `+0x1208CB0`) whose holder (`+0x5A8`) has an owner. If an
  animal's bite is such a weapon, it is met as a person's is (the log names the animal). If
  not, the log says "animal attack: ... with no weapon". To meet those, still needed: what
  the request's `+0x30` is for a bite, when it can land (a hit window like a weapon's
  `+0x778`, or the first request), and a place to follow instead of a blade (the head or
  jaw joint of each kind's skeleton, as `NativeHorse.h` maps the horse's 122 joints).

### Enemy guard: the attack target, the script's cancel, incoming attacks (bouts 44-49)
- **Attack target** [rec, bout 45 scan]: X puts the enemy into Jin's melee component
  (`person+0x9C8`) `+0x530` within ~50 ms, cleared 1.5-2 s later; an attacking enemy's holds
  Jin. It is the target of an "impact prediction" object at comp `+0x520` (vtable `+0x12594E0`),
  set by `+0xB21C70` when a move starts (`+0xB1F620` SetMoveState(comp, state, params), state 0:
  params +0 target spec, +8 weapon gadget, +0x10 key pointer, +0x20 clip). Writing it alone
  (bout 46) changes nothing.
- **Game time** `+0x149EDF4` counts 1/1440 s (-14400 = "none").
- **The script blocks by cancelling** [rec, bout 48]: blocked X attacks are cancelled
  (`+0x84D100`, byte pooled `+0x110`) from the script VM (return `+0x712061`) during event
  0x13, which `+0x871150` posts for every request when it is queued, the mod's too.
- **Outcome stamp** [rec, bout 49]: request flag 0x4000 with the outcome at body `+0x10`
  (as `+0x859CA0` stamps; enum at `+0x17A62F0`: 0 Damage, 1 Break, 2 Kill, 3 Stun, 4 NoReaction,
  5 Deflected, 6 Bound, 7 Miss, 8 PerfectMiss, 9 Blocked, 10 Reversed, 11 PerfectReversed,
  12 Punished). Every VR hit stamped 9: all 12 cancelled by the script; the spearman "blocks"
  but plays no guard pose and no guard state. Without 0x4000 (bout 42) nothing.
- **Incoming attacks** [static]: each person keeps a ring of attacks coming at him at comp
  `+0x18B0` (12 entries of 0x30), pushed by `+0xB164A0` when the attacker's move starts and
  closed by `+0xB0C1B0`. `+0xB11FA0` finds the soonest (needs the attacker's comp `+0x510`
  target spec at him and a predicted impact `+0xB20D00` from a real animation). The melee
  behaviour node (`+0xA808B0`) schedules its reaction (`+0xA87710`) 0.17-0.33 s before impact,
  by matching the attacker's ability key (`[weapon+0x5E8][0]`) against its reaction table.
  VR swings push nothing, so enemies never react. The dodge test `+0xB211A0`
  (TABDK_TEST_DODGE) returned -1 for idle enemies (bout 47) and is not what X uses.
- **Reactions are planned by the attacker's move** [rec bout 50, static]: when an enemy
  blocks or parries X, Jin's SetMoveState going to state 2 commits his move's plan
  (`+0xB212F0`), which calls `+0xB1EE70` SetPairState(enemy's comp, 0, info) with Jin, his
  katana (comp `+0x570`), the ability row (comp `+0x578`), Jin's comp `+0xA10` (the enemy's
  half of the paired animation), comp `+0xF00` sync and tag pairs. The plan is built when
  Jin's ability request is evaluated (`+0xB12630` -> `+0xB0EDD0`, script events 0x61/0x62,
  planner `+0xB0F630`). Replaying a captured info later crashed in the enemy AI
  (`+0xA43E5D`, a stale handle; bout 51).
- **How a reason picks the move** [static, build v1053.9.1110.1020; bout 219]: the evaluator
  `+0xB0EDD0(comp, thing, reason, {keys, n}*, u8, spec, int64, plan*)` bails if the thing is not
  in comp `+0x40` (count `+0x48`), if thing `+0xE2` has bit 0x10, or if comp `+0x1CB8` or
  `+0x1CC0` is set. Reason 123 (0x7B, `+0xB0F01D`): the keys straight from the thing's own moves
  (`+0x872E00` on `[thing+0x28]`). Reason 122: the definition's `+0x3C0`, only with no current move.
  Otherwise the moves that lead on from the thing's current one (`[thing+0x5E8]+0x30`): with keys
  through `+0xB114C0` (groups: moves `+0x10`/`+0x18`, reasons `+0x20`/`+0x28`, script conditions
  `+0x38`/`+0x40` checked by `+0xC879B0`); without keys reason 117 is refused (`+0xB0F07B`).
  The button dispatcher `+0xB22530` (comp's carried things in turn, sorted by type at
  `+0xB15280`) calls it for each button reason and, on a no, `+0xB15480` ("request failed") and
  goes on with the press unused (`+0x5356B0` uses it only on a yes). The game's stealth kills
  (`0F2E52D4...`) are on the thing of type 5 (no joint), which also has the end-suffering:
  `docs/TANTO.md` "The game's assassinations".
- **How LB becomes the guard, and what makes a parry** [static, 2026-12-09; `src/game/DirectBlock.h`]:
  the dispatcher `+0xB22530` takes each reason of the thing's current move (`[thing+0x5E8]+0x40`,
  count `+0x48`); below 116 a reason is a button state: `+0x870320` (table `+0x1208F40`) gives the
  btnk in four bands of 29: 0-28 pressed (an unused press at most 0.25 s old: `+0x536970`, float
  `+0x110A540`; press bits `+0x79E0`, press time `+0x7A18` in 1/1440 s), 29-57 up, 58-86 pressed
  and still down (`+0x5367B0`), 87-115 down (`+0x536580`, down bits `+0x79C0`). LB (btnk 0x12):
  2, 31, 60, 89. A passing reason is evaluated with no keys (`+0xB2287E`), and a yes is committed
  at once (`+0xB228EF`, the press used first by `+0x5356B0`): never the ability ask `+0xB12630`,
  so no `ability:` line follows LB. The grade is the attacker's (`+0x86F0F0`): Jin's animation
  with the guard tag `0x25BD552CE3D14B` and the attack blockable gives Blocked (9); if Jin may
  parry (`+0x8E87A0(person, 0x29)`), the time under `0x1B556B413945E72F` in his animation state
  (`+0x8626E0` on person `+0x1670`, the guard's start) inside the attack's window (`+0xB119E0`:
  from, to, middle) gives Reversed (10), and at or past the middle (or before it with the tag
  `0xCE3075532C30CC0D`) PerfectReversed (11) first. The guard's key is learned live
  (`block probe:` and `direct: the guard LEARNED` lines).
- **Solo reactions** [rec bout 52-53]: `+0x873320(gadget, {keys, n}*, 1, 0x75, 0, -1)` makes
  an enemy play an ability of his own weapon (rows `[gadget+0x28]+0x350`, 0xE0 each, count
  `+0x358`); only class 25 fired solo reactions (`+0xA7B0D0`) against X.
- **Without the mod's own guard** [rec bout 54, `enemy_guards.txt` and `guard_break.txt`
  off]: every VR hit lands; the game never blocks a hit by itself, since the block is planned
  from Jin's game move, which VR swings do not run.
- **The outcome decides the block** [static, 2026-12-03]: the attacker's plan describes its move
  (`+0xB18610`), which makes one pooled outcome object per target with `+0x87AF60(weapon, desc,
  partner, row*, spec, x, out**)` (its only caller is `+0xB18979`). By the weapon's mode `+0x6E8`:
  -1 the script (event 100), 0 native `+0x8709E0`, 1 a special. Native: `+0x86F0F0` lists the
  candidates; a defender gets Blocked (9, then 1 Break) when his animation has the tag (type 0x10)
  `0x25BD552CE3D14B` now (`+0x5892D0`) and `+0x87AA70(weapon, key, defender)` is 0 (checks the
  ability's unblockable tags); `+0x872590(weapon, key, outcome)` keeps the first candidate the
  ability has an animation for, else 0 Damage. Outcome object: `+0x28` outcome, `+0x60` "soft"
  (3, 4, 7, 8), `+0x258` build state, `+8` ref count (`+0x7E0560` frees). Describe then looks up
  the TARGET's half for that outcome (`target+0x1720`, `+0xB4ED70`) into the move's params
  (`+0x4B0` set, `+0x4C0` sequence, `+0x958` sync) and puts the outcome at params `+0x980`.
  SetMoveState state 0 copies `+0x980` to the weapon (`+0x87CA80`, weapon `+0x678`) and the
  ring entries copy it (entry `+0x20`); state 2 stops the target's move and commits the plan
  (`+0x988`) to the target's comp (`+0xB212F0`), whose type-1 rows start SetPairState. So the
  block is decided by the attacker's describe, from the defender's current animation, not by
  the defender's AI later. Bout 64: every fake-attack evaluation got 0 Damage, so no partner
  half, no foe row, no pair. `fake_guard.txt` turns a Damage/Stun/Miss of the fake attack's own
  evaluation into Blocked when the ability has a Blocked animation, and puts the outcome on the
  katana, as SetMoveState does.

### The guard after X (static, 2026-12-03, new build v1110; old build in brackets)
- **Nothing writes the guard window tag** `0x25BD552CE3D14B`: only three places read it
  (`+0x86F19D` in the Blocked candidates `+0x86F0F0` [`+0x86EC80`], `+0xA82D80`
  [`+0xA82890`], `+0xB26CAC` [`+0xB267BC`]). It comes from the animation the enemy plays, his own guard: an ability his
  melee node plays on his weapon with `+0xA7B0D0(node, gadget, key, spec)` [`+0xA7ABE0`] ->
  `+0x873320(gadget, {key}, 1, 117, spec, -1)` [`+0x872EB0`].
- **The reactions to an incoming attack** (`+0xA87C00` [`+0xA87710`], node list `+0x328`, 0x40
  each, count `+0x330`): kind 1 = the always-on set `+0xA88A80` [`+0xA88590`] picks by his stance
  (`node+0x2A0`), tilt (`node+0x45C/+0x460`) and a roll (`node+0x318`); kind 0 = a react mode
  (`+0xA85000` [`+0xA84B10`], from a response); kind 2 = a stance gadget (type 0x3A). For a
  new attack id (`+0x873810` [`+0x8733A0`]) it matches the attacker's current ability
  (`+0x872220` [`+0x871DB0`]: list +0 must match, list +0x10 must not), then schedules at
  impact (`+0xB20EB0` [`+0xB209C0`]) minus 1/6..1/3 s and plays it within 1/6 s (`+0xA7AF40`
  [`+0xA7AA50`] -> `+0xA7B0D0`). Refused when the head entry of his ring is in group
  `0x2665BE5CC`, or the attack's outcome is already 9/10.
- **Announce** `+0xB14F90(comp, kind)` [`+0xB14AA0`] is an **animation event** of Jin's clip:
  the person's event handler `+0x693F30` [`+0x693E30`] maps `0x852483FACF43B2BD` to kind 0 and
  `0xDE152D7E7785D189` to kind 3. It needs comp `+0x510` and `(unsigned) +0x500 <= 1`, computes
  the impact from his animation (`+0xA22750`), and `+0xB14DA0` [`+0xB148B0`] stores it in his
  4-slot ring `+0x3F0` (0x40 each from `+0x400`; id from `++[+0x1821BF8]` [`+0x180CB88`]) and asks
  only the enemies **attacking Jin** (open entries of Jin's ring `+0x18B0`) through `+0xB20F30`
  [`+0xB20A40`] (their own move state 0-2 aimed at Jin: trading, evades 4/5). The ring's only
  reader `+0xB16E90` [`+0xB169A0`] has no caller. So the announce is not what raises an idle
  enemy's guard.
- **The defender's pair row** is built by the attacker's move update `+0xB26230` [`+0xB25D40`]
  at state 1 -> 2, only when his comp `+0xA10` (the partner half) is set: type 1, flags 0xB,
  `+0x20 = [[defComp+0x30]+0x18]`, **id `++[+0x1821BFC]`** [`+0x180CB8C`] (a global pair counter:
  bout 72's 35, 53, 67, 68), `+0x70` attacker, `+0x78` lead (s), tags `+0x80` = which of
  `DFD5770A05E7C817, DFD57709ECD8A454, 25BD552CE50AE2, 25BD552CE3D14B, ABD6867E14759CE0`
  (type 0x10) his animation has now, count `+0xC0`. Then `+0xB0FB20` [`+0xB0F630`] plans for him
  (rows that stop his own abilities; a running pair is named by `comp+0x1660`), SetMoveState(2)
  commits it on his comp (`+0xB212F0` [`+0xB20E00`]), whose type-1 row writes `+0x1660` and calls SetPairState.
- **SetMoveState** `+0xB1F620` [`+0xB1F130`] ends with two synchronous events on the global
  dispatcher `+0x4E5580(+0x1CF2A30, id, data)` [`+0x4E5780`, `+0x1CDDD30`]: 0x98 with the mover,
  0x99 with the move's target. The melee node (vtable `+0x122D0F0` [`+0x121AE40`], handler
  `+0xA7F7C0` [`+0xA7F2D0`], registered for 0x98/0x99/0xD2 when its state leaves -1) on 0x99: when its pair
  partner's (`comp+0x10B8`) move state became 4, it hashes the outcome on the partner's weapon
  (`+0x570 -> +0x678 -> +0x28`, names at `+0x12A2E50` [`+0x1290B30`]: Damage `617B78F8081F`,
  Blocked `2668B370F`, Reversed `6F09A449B038`) and runs the response picker `+0xA7DD30` [`+0xA7D840`]
  (data-driven: stance `+0xA85590` [`+0xA850A0`], node state `+0xA842D0` [`+0xA83DE0`]
  mirrored to `[person+0x1670]+0x2A4` for his animation, react mode `+0xA85000`, squad
  `+0xAED3E0` [`+0xAECEF0`]). Event 0x24 (a hit) runs it with
  context 1/2. A fake attack never changes Jin's move state, so this never ran for VR swings.
- `fake_events.txt` (with `fake_attack.txt`) sends that 0x99 at the end of a VR swing to each
  foe it met (Jin's state 4 and the katana's outcome shown only during the call);
  `plan_probe.txt` logs `guard probe:` lines (reactions played, stance changes, responses).

## The script VM's natives and member lookups (2026-12-04)

All [static], from the pinned exe; used by the skip probe (`skip_probe.txt`,
[CUTSCENE-SKIP.md](CUTSCENE-SKIP.md), "The skip probe", which has the details).

- **A native's descriptor** (the registrar `+0xE7070..+0x32ADF1`): `+0` name, `+8` signature
  (`+0x11A6DB0` + 16 x n), `+0x10` id, `+0x18` -1, `+0x20` type, `+0x28` the function (0 for a
  property, whose offset is then at `+0x38`). The function at `+0x28` is the descriptor's own:
  `U_RAND` (two floats in, one out), `TRY_FAST_TRAVEL` `+0xCEAC60`. `FIRE_AMMO` is a property
  (offset 0x788), so the "shift by one" read above for the craft-item and ammo natives should
  be checked again. Ids are not name hashes (two names share `0x2C304B5EE3AA21`).
- **The VM calls a native** through `+0x7120E0` or `+0x711EB0` (from the interpreter
  `+0x712981`); the function pointer is inline in the compiled script (linked at load), at
  `Align8(Align8(ip) + 4)` or `Align8(ip) + 8`, `ip` = `[vm + 0x10]`.
- **A member by id**: `+0x8441B0(context, id, kind)` (kind 0x17), along `[ctx + 0x20]` /
  `[ctx + 0x18]`; the VM's dynamic read returns to `+0x71370A`, the game's event posts to
  `+0x7E0858`, `+0x7E0971` and `+0x7E0AB1` (the events' ids at `+0x1802B60`, 198 rows).
- **Cinematic flags** (`+0x82C240` names them): 0x1 HandsOff, 0x2 NoPause, 0x4 Letterbox, 0x8
  TakeFive, 0x10 HideHud, 0x20 DisableGlints, 0x40 DisableRumble, 0x80 SimplePauseMenu.

## Enemies deciding to defend: responses to being hit (2026-12-05, static)

In full in [ENEMY-DEFEND.md](ENEMY-DEFEND.md). In short [static]: a delivered hit
(`+0x85ABE0`) posts event 0x24 with the record (`+0x58` = the request's tags, `+0x84B610`);
the melee node's handler `+0xA7F7C0` runs the response picker `+0xA7DD30(node, 2, tags, hit)`.
Responses at `[node+0x28]+0x70` (0x30 each, count `+0x78`): keys `+0`/`+8`, context `+0x10`,
state `+0x14` (6 a react mode, `+0xA85000`), stance `+0x18`, needed stance `+0x20`, flags
`+0x24`, threshold `+0x28` (counts at `[node+0x2F0]`, `+0xA7DEF0`), chance `+0x2C`; reset on
firing (`+0xA7DF39`). The game's melee hit adds its ability row's `+0x68` tag (`+0x871442`),
which `+0x8594A0` expands from the hit table (`[+0x34D81C0]+0x930`, also setting the amounts
`+0xB0`/`+0xB8`); real hits had only the blade's tags. `enemy_defend.txt` adds it.

## Jin's perfect dodge: the window (2026-12-10, static)

Details in docs/DODGE-WINDOW.md. `+0xB20F30` grades Jin's dodge for each attacker (4 dodged, 5
perfect, then the attacker's PerfectMiss and the slow motion); perfect when the dodge's time is at
or after win[3] of `+0xB119E0`: the impact minus 0.183 / 0.083 / 0.050 / 0.050 s by difficulty
(tables `+0x126B6D0` / `+0x126B730`, float 3 of each row of 6) minus Jin's stat 0x8D
PerfectDodgeWindowMod. dodge_counter.txt `dodge_window` scales that length (hook `+0xB11C94`).

## Enemy sidesteps: the AI movement controller's dodge (2026-12-06, static)

For enemy_dodge.txt (`src/game/EnemyDodge.cpp`, `src/game/EnemySidestep.h`). The facts came from
a clean-room spec of another mod's findings (facts only, no code); every address below was
checked here against build v1053.9.1110.1020 with pefile and capstone, and the mod checks the
same bytes and calls at startup ("dodge: sidestep: ... found" or "NOT as expected (name)").
Not yet seen live.

- **Why.** The old evades (the melee node's reaction rules, "Enemy evades" in EnemyDodge.h)
  almost never played: in the ten game-folder logs of 2026-12-06 and bout 218, about 300
  swings asked for one and 2 played ("evades (rule 0 ...)", one class-41 enemy). Nearly every
  ask ended "his node had no reactions at all (its list was empty)".
- **The controller.** `+0x88BF90` FindComponent(list, class) walks `list+0x50`, `+0x50`, ...
  and returns the component whose vtable `+0x20` gives the class. The game calls it with
  `[person+0x9C0]` and 0x21D in 25 places (e.g. `+0x691804`): the AI movement controller. Its
  `+0x38` is the person, `+0x160` the movement asked for, `+0x168` when, `+0x170` ten action
  slots (slot 0 the action the movement plays). Its functions are at `+0xB5xxxx`.
- **The game's dodge step** is a step of class 10 and movement kind 7, built by `+0xA8DAD0`
  (vtable `+0x122DF18`; `+0xB0` the movement, `+0xC0` a world direction, `+0xD0` a float and
  `+0xE0` a vector the aim fills). Its start, slot 2, `+0xAA0250`, does:
  1. `+0xB59050` MovementOfKind(ctrl, 7): from `[ctrl+0x38]+0x16C0`; 0 when he has none.
  2. `+0xB5A320` Request(ctrl, movement, 1): stores it at `+0x160`, builds its actions into the
     slots (`+0xB566C0`) and, unless the third argument is 1, starts them.
  3. `+0xB5A790` Prepare(ctrl, 0): readies slot 0's action (`+0x9EF2E0` with a callback).
  4. If the action's class (its vtable `+0x20`) is 0x13E or 0x13F: `+0xA2CCB0` Aim(action,
     &way, &options (12 zero bytes), 0, &float, &vector). `+0xA2F010` takes `way` into his own
     frame (rotation only, `andps` with the 16-byte-aligned vector) and scales its x and y by
     the action definition's reach (`+0xE0` backward/left, `+0xF0` forward/right): a unit
     world direction asks for the action's full reach that way.
  5. `+0xB5A870` Start(ctrl): `+0x9EF590` on every slot's action, skipping those with flag
     0x10 at action `+0x162`.
  Another step (`+0xA9C9FF`, kind 0x16) does the same with `+0xB5A720` between 2 and 3.
- **Never hold a request whose third argument is 1** (2026-12-17, the crash of bout 371). Its caller takes
  slot 0's action right after the call and sets it up as the kind it asked for: `+0xA9A8E2` (state 3 of a
  posted archer's step: movement kind 0xA, the action into a component of class 0x21B), `+0xA9CA18` (kind
  0x16) and the dodge step's own `+0xAA0302`. The other 39 callers start it and go on. Held, the archer's
  step dressed our DODGE's action; 0.8 s later `+0xB5A58B` wrote through a controller whose person was 0x25.
- **Movies** (static): `+0x7A24B0` makes one, `+0x7A2880` Play(player, movie), name at `[movie+0x48]+4`,
  `+0xABCD60` "is over" (`[movie+0xC0] != 0` or state `+0x40` >= 8), `+0xABE710` Stop(movie).
- **The pitfall** (the spec): his AI asks for its next movement (kind 20) about 15 ms later
  through `+0xB5A320` (42 callers), and that replaces the dodge. The mod hooks `+0xB5A320`
  and lets his AI's other requests wait while slot 0 is still the dodge's action, at most
  1.5 s; held longer, the spec says, he can be left in a T-pose.
- **The mod's checks:** the first bytes of the six functions, the dodge step's
  `mov edx, 7` at `+0xAA02DC` and its class test at `+0xAA032B`, its five calls at
  `+0xAA02E5`, `+0xAA0302`, `+0xAA030D`, `+0xAA0370`, `+0xAA0379`, and `+0x691815`'s call of
  FindComponent with 0x21D. In the signature table: FindComponent, MovementOfKind,
  MovementRequest, ActionAim, MovementStart and DodgeStepStart have patterns; MovementPrepare
  has none (its body is not unique), so the call at `+0xAA030D` is its check.
- **Not done:** the step turns him toward his target first (`+0xB514C0`, then `+0x6A00C0` and
  `+0x93F5E0` with the yaw); the mod does not (he faces Jin already in a fight).

## Enemy awareness: the meter's fill (2026-12-05, static)

Found for sneak.txt `notice` (docs/SNEAK.md, `src/game/SneakNotice.cpp`). Static only (pefile
and capstone on build v1053.9.0623.1807); not yet seen live.

**How it was found.** The exe keeps aware.cpp's assert paths (`d:\g1\code\ne\aware.cpp:1947`,
`:5384`, `:5452`): their references (`+0x953476`, `+0x95A8E9`, `+0x94EA1A`) put aware.cpp at
about `+0x948000` to `+0x95B000`. The tuning schema names `STEALTHY_TARGET_AWARENESS_BUILDUP_MULTIPLIER`,
`SWIMMING_TARGET_AWARENESS_MULTIPLIER`, `MOUNTED_TARGET_AWARENESS_MULTIPLIER` and
`KEEN_EYED_AWARENESS_MULTIPLIER` are registered (static init `+0xE7070`, at `+0x223B04` ...)
with the offsets 0x2F4, 0x2F8, 0x2FC, 0x300 of a tuning block whose pointer is the global
`+0x35034A0`. The only function that multiplies by three of them is `+0x9560D0`; its users led to
the meter.

- **`+0x9560D0` (onlooker, awareness, sense, target) -> float: a sight-range scale, not the
  fill.** A base lerped from `[sense + 0x68]` to `[sense + 0x6C]` by `+0x957970`, times SWIMMING
  (+0x2F8, a swimming target), a curve, STEALTHY (+0x2F4, when the hero has status 0x21E) and
  MOUNTED (+0x2FC). Its result is passed as xmm2 to the cone test `+0x950920`, which multiplies
  it by the sense's reach `[sense + 0x60]`: it scales how far an onlooker can perceive the target.
  Callers `+0x9495A5` (the per-sense loop, with `+0x950DB0`) and `+0x94D11A` (a would-see test).
  Confidence it is a range scale: medium-high (read from the code; the names say "buildup").
- **The meter: a record per onlooker and target**: the target at `+0x70`, sight on at `+0x98` /
  `+0x99`, the other sense on at `+0x9A`, and the meter (0 to 1) at **`+0xA8`**. It is set through `+0x94F5E0(awareness, record, value, 0)`, which clamps (`minss` to
  a constant, `maxss` with the old `[record + 0xA8]`: on this path the meter only rises) and stores
  `+0xA8`.
- **The fill, two paths the same** (`+0x95413D` and `+0x9593FF`):
  `rate = max(0, sight +0x94EAE0(awareness, record, sense), other +0x94F0D0(...))`, then
  `mulss xmm6, [+0x149EDF8]` (dt: the float after the game clock `+0x149EDF4`),
  `addss xmm6, [rbx + 0xA8]`, then `+0x94F5E0`. The hooks are at those `mulss` (**`+0x9541DA`**,
  **`+0x959461`**): xmm6 is the rate per second, rbx the record. Confidence: high that this is a
  fill of `+0xA8` by rate times dt; medium that `+0xA8` is the meter the player sees (it is the
  only value the setter writes, and both paths feed it).
- **`+0x94EAE0`: the sight rate.** `1 / (time from a distance curve)` (`divss`), then for the hero
  (type 15) curves on two of his stats (`+0x8EB220` with 0x35 and 0xC3), a cap when he has status
  0x9D, the multiplier at tuning `+0x2F0` when `+0x8E8C80` says so, and the floors at
  `[table + 0]`, `[+4]`, `[+8]`. `+0x94F0D0` has the same shape for the other sense (likely
  hearing).
- Not found: the decay (`AWARENESS_DECAY_RATE` is a script function's name, type 1, at
  `+0x2240D4`, not a tuning field), and which status is "crouched" (0x21E or 0x9D are candidates:
  the game's own stealthy multiplier keys on 0x21E).
- **The mod** (`SneakNotice.cpp`): mid hooks at `+0x9541DA` and `+0x959461`, each made only if the
  69 bytes from the first rate's call (`+0x9541A5`, `+0x95942C`) to the `addss` are as above. When
  the crouch keeper reads Jin crouched (fresh within 0.5 s) and `[rbx + 0x70]` is Jin
  (`[+0x34DBC30]`), xmm6 is times `notice`. A register only; no memory writes.

## The world's wind and the particle spawn (2026-12-06, static, build v1053.9.1110.1020)

Details and the mod's use: [MUSHIN.md](MUSHIN.md) "The wind".

- **The world's wind is in the environment's blended set** (SteadyRender.h: `+0x61B5A0` blends,
  the set at `+0x33A86C0` = owner `+0x33A85B0` + 0x110, 0x20 bytes per value in the name table's
  order `+0x181E2D0`). `WIND_DIRECTION` is 108 (`+0x33A9440`, a Vector, xy the way), `WIND_SPEED`
  109 (`+0x33A9460`, default 1), `GUST_AMPLITUDE` 111 (`+0x33A94A0`, default 1); 110 to 117 the
  gust map, 128 to 130 the time and offset overrides, 136 `WIND_Z_VELOCITY`, 184 to 187 the
  high-frequency gusts. [static, high]: `+0x65A5C0` (called each frame from `+0x4C4B7D` with the
  world's wind and time-of-day state `+0x14AD970`) copies 108 to 116, 136 and 184 to 187 into it
  (+0x200 the speed, +0x210 the way, the previous ones at +0x290 for the motion), and turns 187
  ("degrees") into radians. `+0x56D320` gives the materials the normalised way, the speed and
  `GUST_AMPLITUDE`; `+0x5678B0` builds the vegetation's wind constants from the set directly.
- **The guiding wind** is the "hero destination" state `+0x180F530` (`REGISTER_HERO_DESTINATION_
  PARAMETERS` `+0x659990` → `+0x966B00`; `REGISTER_WIND_HINT_PARAMETERS` `+0xD002C0` →
  `+0x965030` keeps its parameters at `+0x34EA8D0`). Its update `+0x968460` (from `+0x964E35`)
  turns the vector at +0x3B10 toward the tracked place from Jin, sets its leaves' and sounds'
  intensity (`+0x74CA70`, hash `0x8EC6BFF6B61907D0`) and places its sounds along the world's
  `WIND_DIRECTION` (`+0x968FA0` → `+0x9678A0`). No other code reads +0x3B10 [static].
- **Cloth wind per character:** `CLOTH_WIND_FACTOR` (`+0x591FF0`) writes a local wind vector at
  `[entity+0x2F8]+0x690`, turned to the world by `+0x57EFF0`; `CLOTH_WIND_VECTOR_LOCAL`
  (`+0xCEFB50` → `+0x5904B0`) sets each cloth piece's +0xAC/+0xB0. Not used.
- **Particle spawn:** `+0x5B4600` Spawn(out, owner, tag, effect ID, attach entity, joint,
  float4) and its one-shot `+0x5B5C70` TriggerAt(owner, tag, effect, worldPos), `+0x5B5D10`
  TriggerOn(owner, tag, effect, entity), `+0x5B9530` (stop or fade a handle). Effect IDs are
  64-bit, looked up in the library `[+0x20B6818]`. The game's update thread only (unlocked
  pools) [static, high]. No breath, wind-leaves or Ghost-stance ID is known yet.
- **Correction (2026-12-08): that "particle spawn" is the game's AUDIO events.** Its library is
  common_sound.sprig's bank; IDs outside it resolve through the sound registry `[+0x20B6810]`
  (`+0x5BE4D0`). The particle systems are psys resources (kind 0x3C8) found by name hash in an
  object's prefab table and instanced with `+0x747E30(psys, entity)`; stop `+0x74DC30`. See
  `build/housekeeping/captures/EFFECT-CATALOGUE-2026-12-08.md` [static, data, high].

## An enemy plays one of his own reactions (2026-12-06, static, build v1053.9.1110.1020)

The owner, that night: "That's exactly what we're trying to figure out right now, is how to
get that block animation to play." The steps came from a written spec of another mod's
findings; every address was read again in our exe and is checked at start
(`EnemyReactionGame.cpp`, `tools/signature_targets.txt`). Nothing here touches Jin or makes a
pair: the action is the enemy's alone.

- **His half of an outcome**: `+0xB4ED70(set, code, attacker, person)`, the set at
  `person +0x1720`; the entry's `+8` is the resource (Describe, `+0xB18C2E..+0xB18C58`; the
  person is `r9`, read at `+0x3E84` for his class). Codes: 0 Damage, 2 Kill, 9 Blocked,
  10 Reversed [static].
- **An action of a resource**: StartActionByHash `+0x58D1D0(person, kind 0x3E9, hash, db)`
  looks the hash up (`+0x9D4D70`), checks the resource's kind (`res +0x10`) is from 0x3E9 to the
  last kind of 0x3E9's record (a table of 0xA0-byte records at `+0x17CC3CC`, filled at run time:
  all 0 in the file), then tail-jumps to `+0x9EBC40(resource, person, 0)`, which makes the action
  (`+0x8488A0`, `+0x846750`; null when the animator's `+0x660` has no `+0xEA` and the resource's
  `+0x50` has entries). The mod makes the same kind check and calls `+0x9EBC40` [static].
- **A sequence-driven action** (class `vtable +0x20` 0x13E or 0x13F, `+0xB0D767`) gets its
  timing before the launch: `+0xA2E360(action, seq, 0)` copies it to `action +0x840`
  (`+0xA1FE00`) and skips the sync group when `seq +0x458` is -1. Launch `+0x9EF590(action)`
  (the game's pair start: `+0xB0D799`, `+0xB0D949`) [static].
- **The sequence** (0x480): segments of 0xB0, count `+0x420` (1 to 6). `+0xA1FC20` inits it
  (a leaf with no unwind entry: `+0x430`, `+0x438`, `+0x448`, `+0x450`, `+0x458`, `+0x468`,
  `+0x470` to -1, the count 0). `+0xA22CC0(resource, mask, seq)` follows the resource's states
  (`res +0x58` handles, `[i] -> state`, count `res +0x60`) from the last segment, choosing next
  states the mask allows (`mask +0`: one byte per state), until 6 segments or an end state
  (`state +0x120` bit 7). The game's own append (`+0xA23143..+0xA232C3`): `+0` the state,
  weights at `+4` (1 for the first clip, 0 for the rest, count `+0x84`) only when `state +0xA0`
  (its clips) is above 1, `+0x88` the time, `+0x8C` the int at `+0x10` of the resource's timing
  entry (`res +0x150`, 0x20 each, count `+0x158`) or of the default entry `+0x34EF600`, `+0x90`
  a rate of 1. The game's builder starts on the first state with a sync tag:
  `+0xB3DAB0(state, 0x17, -1)` (`+0xA29C13`) [static].
- **The mod's use**: `enemy_block_anim.txt` (on with no file): his guard stops a swing, no
  stagger, break or paired deflect plays for it, Mushin is off, and he is idle (comp `+0x500`
  and `+0x10B0` both -1): he plays his Blocked reaction. `kage_kill_anim.txt` (off with no
  file): Kage-Kubi's cut plays his Kill reaction, and the mod's killing hit follows from the
  Death step. Both untested in the headset: the `reaction:` lines say each step.
- Not used: ActionStop `+0x849E30(action)` (the mod never makes an action it does not launch:
  the sequence is built first).

## Experience and technique points (2026-12-10, static, build v1053.9.1110.1020)

For `progression.txt` (`noxp`, the default with `off`): `src/game/ProgressionXp.h`,
`ProgressionXpGame.cpp`. All [static] (pefile and capstone on the player's own exe, read only);
not seen in the game yet.

- **The names.** The exe's natives include `GET_CURRENT_XP`, `SET_CURRENT_XP`, `ADJUST_XP`,
  `ADJUST_XP_RAW`, then `ADJUST_HUP`, `CURRENT_HUP`, `SPENT_HUP` (HUP: hero upgrade points, the
  technique points), and elsewhere `HERO_XP_CUR`, `RANK_FROM_XP`, `XP_FROM_RANK`, `XP_REWARD`,
  the classes `CExperienceTable` / `SExperienceTableData` and the reward `OneTechniquePoint`.
  Their registrations (`+0x3079E6`, `+0x307B65`, `+0x307CE4`, `+0x307E63`) store the name at a
  descriptor's `+0` and the function at its `+0x28`, but the functions' behaviour reads one name
  off (as the Resolve natives' "shift by one" above): `GET_CURRENT_XP`'s `+0xCF92E0` sets a total,
  `ADJUST_HUP`'s `+0xCEBA10` is a getter. So the sites below are named by what they do.
- **The one writer**, `+0x519030(save, track, delta, flag, context)`: `test r8d, r8d; je ret`;
  the profile (`+0x523BC0(save)`, the save's inventory `+0x1CF52B0`) gets `[profile + 0x20 + 4 *
  track] += delta`, never below 0. Before and after it reads `+0x5227F0(save, track)`: the
  points from that XP (`+0x6CA650`, the experience table) minus the spent (`[profile + 0x58 + 4 *
  track]`). When they differ it sends a telemetry row (event 0x69) and, for tracks 0 and 1 only,
  the game's event 0xFB with the new count ("technique point earned"), marks the save dirty
  (`+0x91318..+0x91324`) and calls `+0x525AB0`. Tracks 0 and 1 are the hero's: `+0x972310`
  picks one (1 when the global `+0x1EF0998` is `0x1082A1`) for every play grant.
- **Its eight callers** (return addresses, as `ProgressionXp.h` `kSources` names them):
  `+0x69F134` track 8 +1 and `+0x69F2F8` track 9 +1 (counters); `+0x6BCB5F` a reward of kind
  0x1B, its amount the XP table row `[item + 0x44]` (`+0xB61580`: 18 rows at `+0x35044F0`);
  `+0x971228` (`+0x971210`, tail-called by the native `+0xCEB9B0`) and `+0x971250` (`+0x971230`,
  from `+0xCF9210`, arguments swapped) the scripts' adjusts; `+0x9712C6` (`+0x971260(row,
  track, scale)`: a table row times a scale; from the native `+0xCEB9C0`, from `+0x8A6DA8` and
  from `+0xBE07FD`, row 10, just after a Resolve gain); `+0x97148F` a loadout's technique points
  (`+0x9712E0`, flag 1, context -1: the delta is the target minus the points now); `+0x973BE1`
  a set to a total (`+0x973B90`, from the native `+0xCF92E0`). No other code calls it, and the
  only other writer of a like array is `+0x6BCB73` (`[obj + 0xCB4 + 4 * track]`, not the save:
  the reward's other branch).
- **The hook** (`XpAdjustHook`): a mid hook at `+0x519039`, past the zero test, where nothing is
  pushed yet: edx = the track, r8d = the delta, r9b = the flag, `[rsp]` the caller, `[rsp +
  0x28]` the context. For a table grant, `+0x971260`'s own caller is at `[rsp + 0x50]` and its
  row in rdi. A blocked grant gets r8d = 0: the writer adds nothing, the points stay, and
  nothing is posted or saved. Blocked: a positive delta on track 0 or 1 that is not the
  loadout's. A spend, the counters and the XP already in the save stay as they are. The mod
  checks `+0x519030`'s first 48 bytes (the je's target free); on another build it looks for the
  signature and checks the bytes again; on neither it logs "NOT hooked".
- **To confirm in the headset:** `progression: xp grant of N blocked (track T, source ...)` on
  a kill, a found item and a finished tale; the Legend bar and the techniques' point count do
  not move; `xpprobe` (log only) shows the same writes passing.
