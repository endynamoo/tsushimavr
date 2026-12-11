# IK / body design — Jin skeleton

> **Status (2026-12-10):** Historical design (2026-11, game build v1053.9.0623.1807; its offsets are for that build, see [SIGNATURES.md](SIGNATURES.md)). The body IK is built: Jin's arms and body follow yours (✅ in the README).

Status: **design only**. No game source was changed and the game was not restarted.
Target build: `v1053.9.0623.1807` (Steam). All module offsets below are build-pinned.

Companion reference implementation: [`tools/ik_prototype/two_bone_ik.py`](../tools/ik_prototype/two_bone_ik.py)
(standalone math + self-tests; not loaded by the game).

Contents: §1 inputs and evidence · §2 spaces and conventions · §3 provisional
bone map · §4 per-frame pipeline · §5 controller → world → skeleton · §6 arm IK
· §7 torso/head · §8 writers · §9 clamps · §10 metrics · §11 test plan · §12
bone-index proof · §13 risks.

---

## 0. Goal

Replace the synthetic cyan two-bone overlay with **Jin's own skeleton**:

1. Both arms driven by OpenXR grip poses, with a proper shoulder → elbow → wrist
   solve and a stable elbow pole.
2. Head and neck driven by the HMD pose, torso yaw following the HMD with hard
   limits.
3. Controller poses mapped from the XR stage into game world space and then into
   skeleton-local TRS.
4. The pose applied **after animation evaluation and before skinning**, without
   corrupting the game's animation state, locomotion, or cutscenes.
5. A render-only/skinned-proxy fallback if the skeleton write point cannot be
   proven safe.

Out of scope here: legs/foot planting, finger tracking, weapon physics, and
holsters. Those are separate documents (`ROADMAP.md` P2.3–P2.5,
`COMBAT-DESIGN.md`).

"Wired" means: the head/arm indices are proven, the two arm chains measure
29.18/24.08 cm, a 10 cm controller move produces a 10 cm hand move, and weight 0
is bit-identical to the game's animation.

---

## 1. What is already established

### 1.1 Camera / first-person anchor

The first-person view is produced by moving the third-person camera onto Jin's
head with a fixed offset, in game centimetres:

```
forward 300, lateral 70, up 60
```

That is a boom from the third-person camera to the eye, not a body-space offset.
The IK must **not** re-apply it. It consumes the resulting eye/camera pose as the
view anchor and the skeleton's head/chest bones as the body anchor.

The current code applies those three offsets in `OnPoseCopy` on the pose matrix
(`values[12..14]`, a row-vector translation), while the palette camera is the
separate column-vector matrix described below. Keep the two representations
separate: the IK reads the final eye pose from the pose path and never edits
either camera matrix.

The palette camera entry is at `base + 0x240` (`base = rcx + 0x80` at the builder
entry `module+0xEF1D90`). The palette is a column-vector camera-to-world matrix:
columns are right / up / forward, translation is column 3 (`m[3], m[7], m[11]`).
See `skills/vr-development/SKILL.md` §"Camera matrix layout gotcha". The legacy
row-based writes (`m[12..14]`) in `CameraProbe.cpp` are a different pose matrix and
must not be copied into this design.

**Validation signature:** with the first-person offset applied, the palette
camera position and the head bone world position should be 6–14 cm apart (eye
offset), and their forward axes should agree within ~5°. If the distance is
> 20 cm, the lateral sign, up axis, or offset units are wrong.

### 1.2 Game skeleton

The transform job exposes a 656-record TRS array:

```
source   = [job + 0x168]
count    = [job + 0xF8]          // 656 for the hero
stride   = 0x30
record   = quat  at +0x00 (x,y,z,w)
           pos   at +0x10 (x,y,z,pad)
           scale at +0x20 (x,y,z,pad)
```

The records are **almost certainly parent-local TRS**, not world positions: the
GLB node translations have the same shape and the same per-bone lengths. Verify
by composing the hierarchy before relying on it. The existing probe in
`CameraProbe.cpp` compares the raw `pos` to the camera position; that is only
valid if the record is world-space. For identification, compose the hierarchy
first (or use the builder's world-matrix array) — see §12.

Latest probe note (commit `e9b3ed9`): the raw TRS scan finds no records near the
head, and the camera component's rig pointer is null (`View+0x730` → `Cam+0x38`
is null). Both are consistent with parent-local records and a camera that is not
bone-attached. Do not conclude the skeleton is absent; compose the hierarchy or
use the world-matrix batch.

### 1.3 Extracted rig

`C:\Apps\_tools\hero_runtime_firstperson.glb` contains:

- 14 skins; skin 13 has **656 joints** — the same count as the game palette.
- Joint names are stripped to `Bone_0 … Bone_654` plus `neutral_bone` at 655.
- Skinning weights and inverse bind matrices are present; `jin_body.obj` does
  not have them (it is the static/A-pose OBJ used by `MeshRenderer`).
- Rest geometry is in centimetres, `+X` forward, `+Y` lateral, `+Z` up, with
  the head at `z ≈ 166`, hips at `z ≈ 101`, shoulders at `z ≈ 147`.

The GLB order is the best hypothesis for the game palette order. It is **not
proven**. §12 defines the proof and the fallback matcher.

### 1.4 Builder / palette

```
builder entry      module+0xEF1D90
builder return     module+0xB2E6AC
destination base   rcx + 0x80
camera entry       base + 0x240
source matrices    rdx, count r8, stride 0x40
```

The builder consumes a **world-matrix array** (`rdx`, 0x40 stride), not the
0x30 TRS array. The 0x30 array is the animation source reachable through the
transform job (`rbx + 0x168`). This distinction matters for the write path:
patching `rdx` is render-only; patching the TRS array is gameplay-visible.

### 1.5 Existing VRIK overlay

`AddArmSegments()` in `src/xr/HeadTracking.cpp` estimates a shoulder from the
HMD, uses fixed bones (28 cm / 26 cm), draws cyan segments, and projects them to
NDC. It is a debug visual, not Jin's skin. It is the correct **fallback** if
skeleton writes are unavailable, and its reach/pole math is superseded by §6.

---

## 2. Spaces, units, conventions

| Space | Origin / axes | Units | Owner |
|---|---|---|---|
| XR stage | runtime-defined; `+X` right, `+Y` up, `-Z` forward | metres | OpenXR |
| Game world | `+X` forward, `+Y` lateral, `+Z` up (provisional from GLB) | cm | game |
| Eye/camera | proper right-handed frame: right / up / **backward**; view forward = `-Z` | cm | camera probe |
| Skeleton local | parent-relative TRS, bone lengths fixed | cm | animation |
| Bone world | `T_world = T_parent * T_local` | cm | builder |
| Palette | world matrices, 0x40 stride | cm | renderer |

Rules used throughout:

- Quaternions are `(x, y, z, w)`, active, right-handed: `q * v * q^-1` rotates
  `v`; `q1 * q2` applies `q2` first, then `q1`.
- Matrices are column-major 4×4; `c0, c1, c2` are the basis, `c3` is translation.
- A **proper** camera frame uses columns `right, up, backward`, so
  `backward = cross(right, up)`. The palette's third column may be "forward"
  (left-handed presentation); reconstruct the proper frame from `right` and
  `up` and log the sign of `dot(backward, col2)`. Never mix a reflection into a
  quaternion.
- XR metres → game cm: multiply positions by 100. Orientations are unitless.
- Game TRS composition:

```cpp
p_world = p_parent + q_parent * (s_parent * p_local);
q_world = normalize(q_parent * q_local);
s_world = s_parent * s_local;
```

- World → local rotation:

```cpp
q_local = normalize(inverse(q_parent_world) * q_world_desired);
```

- Camera loader (handles both palette layouts, then builds a proper frame):

```cpp
struct CameraFrame {
    Vec3 right, up, backward, p;   // world, cm
};

CameraFrame LoadCamera(const float m[16]) {
    // A column-vector matrix has an affine bottom row; a row-vector matrix has
    // an affine last column. Check both and use the matching translation.
    bool bottomRowAffine = fabsf(m[12]) < 0.01f && fabsf(m[13]) < 0.01f &&
                           fabsf(m[14]) < 0.01f && fabsf(m[15] - 1.0f) < 0.01f;
    bool lastColAffine   = fabsf(m[3]) < 0.01f && fabsf(m[7]) < 0.01f &&
                           fabsf(m[11]) < 0.01f && fabsf(m[15] - 1.0f) < 0.01f;

    // Basis triples are the same whether the matrix is stored row- or
    // column-major; only the translation location differs.
    Vec3 r = Vec3(m[0], m[1],  m[2]);
    Vec3 u = Vec3(m[4], m[5],  m[6]);
    Vec3 f = Vec3(m[8], m[9],  m[10]);
    Vec3 p;
    if (bottomRowAffine) {
        p = Vec3(m[3], m[7], m[11]);       // column-vector, translation column
    } else if (lastColAffine) {
        p = Vec3(m[12], m[13], m[14]);     // row-vector, translation row
    } else {
        LogOnce("camera: non-affine palette matrix");
        p = Vec3(0, 0, 0);
    }
    r = normalize(r); u = normalize(u);
    Vec3 back = normalize(cross(r, u));      // proper right-handed
    // Log once: dot(back, f) = +1 means palette column 2 is backward,
    // -1 means it is view-forward.
    return {r, u, back, p};
}
```

---

## 3. Provisional bone map

**Do not hardcode this table until §12 passes.** It is the GLB hypothesis, with
the exact rest signatures needed to confirm or reject it.

Side labeling is provisional: `+Y` is called **left** and `-Y` **right**. A
right-handed `+X forward, +Z up` frame makes `+Y` left, but the game may present
the opposite. The controller-to-ear test in §11.3 swaps the table if wrong.

| Role | GLB index | Parent | Bind world pos (cm) | Local translation (cm) | Child length (cm) |
|---|---:|---:|---|---|---:|
| root | 0 | — | (0, 0, 0) | — | — |
| hips / pelvis | 3 | 0 | (4.12, 0.01, 100.65) | (4.12, 0.01, 100.65) | — |
| spine 1 | 4 | 3 | (4.12, 0.01, 101.93) | (0, 0, −1.28) | — |
| spine 2 | 5 | 4 | (4.02, 0.01, 107.47) | (−0.10, 0, −5.54) | — |
| spine 3 | 7 | 5 | (2.73, 0.01, 118.62) | (−1.29, 0, −11.15) | — |
| chest | 10 | 7 | (−0.25, 0.01, 131.08) | (−2.99, 0, −12.47) | — |
| neck base | 12 | 10 | (0.25, 0.01, 152.85) | (0.51, 0, −21.76) | 2.58 |
| neck 2 | 13 | 12 | (0.81, 0.01, 155.37) | (0.56, 0, −2.52) | 2.41 |
| neck 3 | 14 | 13 | (1.78, 0.01, 157.57) | (0.98, 0, −2.20) | 2.49 |
| neck 4 | 15 | 14 | (2.55, 0.01, 159.94) | (0.77, 0, −2.37) | 2.52 |
| neck 5 | 16 | 15 | (3.08, 0.01, 162.40) | (0.53, 0, −2.46) | 2.44 |
| neck top | 17 | 16 | (3.34, 0.01, 164.83) | (0.26, 0, −2.43) | 4.00 |
| head | 18 | 17 | (7.20, −0.03, 165.87) | (3.86, 0.04, −1.04) | — (465 face children) |
| L clavicle | 498 | 10 | (2.30, 5.39, 148.19) | (2.56, −5.38, −17.11) | 13.43 |
| L upper arm | 499 | 498 | (−1.57, 18.20, 147.02) | (−3.87, 0, 12.86) | 29.18 |
| L forearm | 505 | 499 | (−4.12, 47.26, 147.02) | (−2.55, 0, 29.07) | 24.08 |
| L hand / wrist | 513 | 505 | (−1.92, 71.24, 147.09) | (2.20, −0.07, 23.98) | — |
| R clavicle | 545 | 10 | (2.30, −5.39, 148.19) | (2.56, 5.40, −17.11) | 13.43 |
| R upper arm | 546 | 545 | (−1.57, −18.19, 147.02) | (−5.85, 0, 12.09) | 29.18 |
| R forearm | 553 | 546 | (−4.12, −47.26, 147.02) | (2.55, 0, −29.07) | 24.08 |
| R hand / wrist | 561 | 553 | (−1.92, −71.24, 147.09) | (−2.20, 0.07, −23.98) | — |
| L thigh | 595 | 3 | (2.50, 9.94, 89.58) | (−1.62, −9.93, 11.07) | 40.12 |
| L shin | 596 | 595 | (2.94, 12.43, 49.54) | (−0.64, 0, −40.12) | 40.42 |
| L foot | 597 | 596 | (−2.95, 15.12, 9.03) | (−6.97, 0, −40.42) | — |
| R thigh | 616 | 3 | (2.50, −9.93, 89.58) | (−1.62, 9.94, 11.07) | 40.10 |
| R shin | 617 | 616 | (2.94, −12.42, 49.54) | (1.39, 0, −40.10) | 40.72 |
| R foot | 618 | 617 | (−2.94, −15.11, 9.03) | (−4.92, 0, −40.72) | — |
| L hand socket | 645→647 | 0 | (0.09, 80.68, 147.30) | — | weapon attach candidate |
| R hand socket | 652→654 | 0 | (0.09, −80.68, 147.30) | — | weapon attach candidate |
| neutral | 655 | — | (0, 0, 0) | — | palette terminator |

Chain shape (provisional indices):

```
0 root
└─ 3 hips
   ├─ 4 -> 5 -> 7 -> 10 chest
   │  ├─ 498 -> 499 -> 505 -> 513       left clavicle -> upper -> forearm -> hand
   │  ├─ 545 -> 546 -> 553 -> 561       right clavicle -> upper -> forearm -> hand
   │  └─ 12 -> 13 -> 14 -> 15 -> 16 -> 17 -> 18   neck chain -> head
   ├─ 595 -> 596 -> 597                 left leg (untouched)
   └─ 616 -> 617 -> 618                 right leg (untouched)
```

Carry this as one `BoneMap` and never scatter indices through the code:

```cpp
struct BoneMap {
    uint16_t root, hips;
    uint16_t spine[3];        // 5, 7, 10
    uint16_t chest;
    uint16_t neck[7];         // 12..18
    struct Arm { uint16_t clavicle, upper, forearm, hand; } arm[2];
    uint16_t legs[2][3];      // thigh, shin, foot (read-only)
    uint16_t matrixIndex[656]; // TRS index -> matrix-batch index
};
```

`matrixIndex[]` maps a TRS index to its index in the builder's 0x40 matrix
batch; the named fields above are the TRS indices. The two may be identical,
but keep the mapping explicit until §12 proves it.

Important numbers:

```
L1 (upper arm) = 29.18 cm    L2 (forearm) = 24.08 cm
max wrist reach from shoulder = 53.26 cm
clavicle length = 13.43 cm
chest -> neck base = 21.77 cm
neck base 12 -> head 18 = 14.76 cm straight, 16.44 cm along the chain
hip height (hips z) = 100.65 cm; head z = 165.87 cm
```

The existing synthetic overlay used 28/26 cm. Use the measured 29.18/24.08 from
the live pose every frame; the constants are only for validation.

---

## 4. Per-frame pipeline

```
XR thread (OpenXR):
  xrLocateSpace(view, STAGE, predictedTime)  -> T_stage_hmd
  xrLocateSpace(grip[left/right], STAGE, ...) -> T_stage_grip[2]
  publish a double-buffered PoseSnapshot { frameId, q/p, valid, timestamp }
  (seqlock: write seq odd, write data, write seq even)

Game render thread:
  builder entry (module+0xEF1D90)
    -> identify the hero transform job (count 656 / source pointer / head matrix)
    -> snapshot the 656 TRS records and/or the 0x40 world-matrix batch
    -> compose the chains we touch (hips..chest, neck..head, clavicle..hand)
    -> apply spine yaw
    -> solve each arm (IK)
    -> apply neck/head
    -> produce BoneTarget[] (world position + rotation per controlled bone)
    -> writer A (shadow world-matrix batch) or writer B (local TRS quats)
    -> builder consumes the result -> palette -> skinning
```

Frame rules:

- Latch the XR snapshot once per game frame, at the same predicted display time
  used for the XR view. Do not read controller atomics directly in the middle of
  a solve.
- Apply IK once per skeleton per frame. The camera palette alternates between
  two bases; the skeleton builder may also be called more than once. Use a
  `frameId` (from `Present` or a monotonically increasing tick) and the source
  pointer to deduplicate.
- If the XR snapshot is stale (> 50 ms) or a grip pose is invalid, hold the last
  valid target for 250 ms, then fade the arm weight to 0.
- If the game is in a cutscene, menu, photo mode, finisher, climb, death, or
  horse/swim state, fade the whole body IK to 0 (`weight` 0 = no writes).

Main entry point (the details are in §6–§8):

```cpp
bool UpdateBodyIK(Frame& f) {
    if (!f.gates || f.weight <= 0.0f) return false;
    ComposeWorld(f, map.root, map.chest);
    ApplySpine(f);                        // §7.1
    for (int side = 0; side < 2; ++side) {
        ArmResult a;
        if (SolveArm(f, side, a)) {       // §6.7
            f.targets.push_back({map.arm[side].upper, a.S, a.qUpper, 1.0f});
            f.targets.push_back({map.arm[side].forearm, a.E, a.qFore, 1.0f});
            f.targets.push_back({map.arm[side].hand, a.T, a.qHand, 1.0f});
        }
    }
    ApplyHead(f);                         // §7.2
    return !f.targets.empty();
}
```

---

## 5. Controller pose → game world → skeleton

### 5.1 Stage anchor from the character root (preferred)

Do **not** anchor the hands to the HMD. If the player turns their head, the hands
must not swing around the head. Anchor the XR stage to the character's ground
root, then map controller poses absolutely.

At calibration (neutral stance, arms down, HMD on):

```cpp
// Convert XR metre translations to cm before composing; all matrices below
// are centimetres. Rotations are unit quaternions and need no conversion.
Mat4 T_stage_hmd0 = Cm(StagePose(hmd0));        // metres -> cm
Mat4 T_world_root0 = RootFrame(hipsWorld0);     // yaw + ground position only
Mat4 T_world_eye0  = Mat4::FromFrame(CameraFrame(eyeMatrix0)); // proper frame, cm

// Constant for the session/profile:
Mat4 T_root_stage = inverse(T_world_root0) * T_world_eye0 * inverse(T_stage_hmd0);
```

`eyeMatrix0` comes from the pose-copy path (the matrix the first-person
offsets are applied to), not the palette camera. The palette is the render
matrix and may be recomputed upstream; the pose path is the eye anchor. The
final eye pose is the pose-path position plus the palette/HMD orientation: if
they disagree at calibration, log both and prefer the pose position with the
palette orientation.

Use `XR_REFERENCE_SPACE_TYPE_STAGE` when the runtime supports it; `LOCAL` also
works because `T_root_stage` absorbs the origin. Never mix the two spaces
between calibration and runtime.

Every frame:

```cpp
Mat4 T_world_root = RootFrame(hipsWorld);       // follows locomotion/turn, no bob
Mat4 T_world_stage = T_world_root * T_root_stage;
Mat4 T_world_grip  = T_world_stage * Cm(T_stage_grip);  // metres -> cm
```

`RootFrame()`:

```cpp
Mat4 RootFrame(const Mat4& hipsWorld) {
    Vec3 p = hipsWorld.p;
    p.z = g_groundZ;                  // fixed floor height, calibrated once
    float yaw = YawOf(hipsWorld.q);   // project forward onto XY plane
    return Mat4::RotZ(yaw).WithTranslation(p);
}
```

`hipsWorld` must be the **world-space** hips transform. If the 656 TRS array is
character-local, compose the character/root transform first. The camera
component's null rig (latest probe) means the camera is not a source for this;
use the skeleton root or the game's player object.

Prefer the character root / player transform for `RootFrame`; the animated hips
are a fallback. Low-pass the yaw and reject > 30°/frame changes, otherwise a
pelvis twist during an attack drags the stage and the hands with it.

Why the root and not the camera: the game camera yaw follows the HMD. If the
stage were anchored to the camera, a physical head turn would rotate the hands
around the player — a classic VR bug. The hips/root yaw is animation-driven and
does not follow the HMD, so hands stay in room space while the view turns.

Fallback if the world-space hips transform is unavailable:

```cpp
// Head-anchored debug fallback; accepted head-turn artifact.
T_world_stage = T_world_eye * inverse(Cm(T_stage_hmd));
```

Mark this mode in the log (`ik: anchor=head`) and do not ship it as default.

Room-scale policy:

- Physical translation moves the hands in stage space, so the hands move in the
  game world while the character root stays put. Clamp the horizontal offset to
  a 1.5 m radius to avoid detaching the arms; log `ik: roomscale clamp`.
- Snap turn / stick turn changes `T_world_root` yaw, so the whole stage rotates
  with the character. The hands follow the body. Do not also rotate the
  controllers by the HMD yaw.
- Physical body turn: if the player turns 90° in the room, the HMD and
  controllers rotate in stage space but the character root does not. Either map
  the HMD yaw delta into the character root (if the game supports it) or use
  snap turn and keep the body aligned. Never rotate the stage from the HMD yaw;
  that swings the hands around the head.
- Do not apply room-scale translation to the game camera a second time; the XR
  projection already owns the view pose. One owner of pose.

### 5.2 Grip → wrist → hand

The OpenXR grip pose is at the controller grip, not at the anatomical wrist.
Calibrate a constant offset at the same neutral pose used for the stage:

```cpp
// p_hand0 / q_hand0 are the hand bone (wrist) world transform at calibration.
Vec3 wrist_offset_local = inverse(q_grip0) * (p_hand0 - p_grip0);  // cm
Quat grip_to_hand       = inverse(q_grip0) * q_hand0;
```

Every frame:

```cpp
Vec3 p_wrist_target = T_world_grip.p + T_world_grip.q * wrist_offset_local;
Quat q_hand_target  = normalize(T_world_grip.q * grip_to_hand);
```

Defaults if calibration is not available: `wrist_offset_local ≈ (0, −2, −7) cm`
in grip space and `grip_to_hand = identity`; treat these as placeholders and
calibrate before judging 1:1 feel. The exact Touch grip axes are runtime-defined;
do not guess them in production.

### 5.3 Left/right

OpenXR hand index 0 is left, 1 is right. The GLB `+Y` chain is provisionally left
(index 498/499/505/513), `−Y` right (545/546/553/561).

Validation: put the left controller against the left ear and the right against
the right ear. If the rendered arms cross, swap the two `Arm` entries in the
`BoneMap` and log `ik: sides swapped`. This is a configuration swap, not a code
change.

### 5.4 Converting to skeleton local

The solver works entirely in **game world space (cm)**. Do not convert the
controller pose to skeleton local before solving. Convert only at the final
write, per bone, using the parent's **already updated** world rotation:

```cpp
q_local = normalize(inverse(q_parent_world_new) * q_world_desired);
```

For writer B, only the quaternion is written; the local translation is left as
the game's bone length. For writer A, positions are written as world matrices
(see §8).

### 5.5 Calibration order

Do these once per profile, in order; each one validates the previous:

1. **Units:** arm lengths 29.18/24.08 cm; hips-to-head ≈ 65 cm. If not, the
   game is not in cm or the bone map is wrong.
2. **Indices:** §12 proof; head near the camera, arm chains match.
3. **Sides:** left controller to left ear; swap the `Arm` table if crossed.
4. **Stage:** neutral stance, arms down; compute `T_root_stage`.
5. **Grip:** neutral grip; compute `wrist_offset_local` and `grip_to_hand`.
6. **Eye/head:** log `p_eye - p_head` and the forward error; expect 6–14 cm and
   < 5°.

---

## 6. Two-bone arm IK

### 6.1 Inputs

For each side:

```
S    shoulder / upper-arm head (world cm) — from the updated chest + clavicle
T    wrist target (world cm) — from §5.2, after body/room-scale clamps
L1   |elbow - S| from the current pose (29.18 rest)
L2   |wrist - elbow| from the current pose (24.08 rest)
pole elbow hint (unit, world)
```

Read `L1`/`L2` from the live pose, not constants. If a length differs from the
rest length by more than 2 %, the bone map or scale is wrong; log and disable
that arm rather than stretching.

Target roles, explicitly:

- **Shoulder**: the upper-arm head `S` from the chest/clavicle socket. It is not
  an independent tracked point. The optional clavicle assist (≤12°) rotates
  498/545 toward the hand when the target is near the reach limit, moving `S`.
- **Elbow**: the solved point `E` in §6.3; the pole chooses the plane.
- **Hand/wrist**: the grip pose mapped to `T` in §5.2. The hand bone's head is
  the wrist; the hand orientation is the grip orientation.

### 6.2 Reach and elbow-angle clamps

```cpp
const float kMaxReachFrac = 0.995f;   // never fully lock the elbow
const float kMinReachFrac = 0.12f;
const float kBetaMin = 8.0f  * DEG;   // interior angle at the elbow
const float kBetaMax = 172.0f * DEG;

float d0   = length(T - S);
float dMax = kMaxReachFrac * (L1 + L2);
float dMin = max(kMinReachFrac * (L1 + L2), fabsf(L1 - L2) + 0.5f);

// Convert the angle clamps into distance clamps:
// beta = acos((L1^2 + L2^2 - d^2) / (2 L1 L2))
// beta small (nearly folded) => d small; beta large (nearly straight) => d large.
float dAtBetaMin = sqrt(max(0, L1*L1 + L2*L2 - 2*L1*L2*cosf(kBetaMin)));
float dAtBetaMax = sqrt(max(0, L1*L1 + L2*L2 - 2*L1*L2*cosf(kBetaMax)));
dMin = max(dMin, dAtBetaMin);
dMax = min(dMax, dAtBetaMax);

float d = clamp(d0, dMin, dMax);
Vec3  Tc = S + normalize(T - S) * d;   // clamped target
```

- If `d0 > dMax`, the hand cannot reach. Pull the target in; never scale the
  upper arm by default. Optional: allow up to 5 % upper-arm stretch only if
  `d0 < 1.10 * dMax`, gated by `ik_stretch.txt`, and log it.
- If `d0 < dMin`, push the target out to `dMin` (hand cannot fold through the
  shoulder).
- `beta` is the **interior** angle at the elbow: straight arm = 180°, fully
  folded = 0°. The bend angle reported to validation is `180° − beta`.

### 6.3 Elbow position

```cpp
Vec3 D = normalize(Tc - S);                  // shoulder -> wrist
float along = (L1*L1 - L2*L2 + d*d) / (2*d);
float h     = sqrt(max(0, L1*L1 - along*along));

Vec3 P = pole - D * dot(pole, D);            // project pole onto plane ⊥ D
if (length(P) < 1e-3f) P = FallbackPerp(D);
P = normalize(P);

Vec3 E = S + D * along + P * h;              // elbow
```

`FallbackPerp(D)` chooses world up projected onto the plane; if that is
degenerate, it picks the world axis least aligned with `D`.

Pole hint:

```cpp
// Natural relaxed elbow: down, slightly back, slightly outward.
Vec3 up      = characterUpWorld;      // +Z provisional
Vec3 forward = characterForwardWorld; // +X provisional
Vec3 outward = (side == LEFT) ? +characterLeft : -characterLeft;
Vec3 pole    = normalize(-0.70f*up + 0.20f*(-forward) + 0.10f*outward);
```

Optional controller pole: the controller's local axis that points toward the
elbow at calibration can be stored as `pole_axis_grip`; blend it in only when
the arm is bent and the grip is valid (`pole_blend <= 0.35`). The body pole is
more stable and should be the default.

At low IK weight, blend the pole toward the current elbow direction (project
`E0 - S0` onto the plane perpendicular to `S0 -> W0`) so the rest pose is
preserved while the IK fades in. At weight 1, use the body pole. This avoids a
visible elbow shift on the fade-in frame.

Degenerate cases:

- Arm nearly straight (`h < 0.5 cm`): the elbow plane is undefined. Keep the
  current bone roll; do not apply a twist correction.
- Pole parallel to `D`: use `FallbackPerp` and log `ik: pole degenerate` once
  per second.
- Target exactly at `S`: reject the frame; hold the previous pose.

### 6.4 Desired world rotations (frame matching)

A minimal "rotate current direction to target direction" leaves the twist free
and makes the elbow/mesh flip when the arm crosses the shoulder plane. Instead,
match the **arm plane** as well as the bone direction.

For each arm, build two orthonormal frames from the current and desired poses:

```
Current:  y0 = normalize(E0 - S0)          (upper arm)
          y1 = normalize(W0 - E0)          (forearm)
          n0 = normalize(cross(E0 - S0, W0 - S0))   (current arm plane normal)

Desired:  y0' = normalize(E - S)
          y1' = normalize(Tc - E)
          n1  = normalize(cross(E - S, Tc - S))     (desired arm plane normal)
```

If `dot(n0, n1) < 0`, negate `n1` so the twist takes the short path.

```cpp
Quat MatchArmBone(Quat qCurrentWorld, Vec3 yCur, Vec3 yDes,
                  Vec3 nCur, Vec3 nDes) {
    yCur = normalize(yCur); yDes = normalize(yDes);
    if (dot(nCur, nDes) < 0) nDes = -nDes;

    Vec3 zCur = nCur - yCur * dot(nCur, yCur);
    Vec3 zDes = nDes - yDes * dot(nDes, yDes);
    if (length(zCur) < 1e-3f || length(zDes) < 1e-3f) {
        // Straight arm: preserve twist, only swing.
        return normalize(QuatFromTwoVectors(yCur, yDes) * qCurrentWorld);
    }
    zCur = normalize(zCur); zDes = normalize(zDes);

    Vec3 xCur = cross(yCur, zCur);
    Vec3 xDes = cross(yDes, zDes);

    Mat3 Rcur = Columns(xCur, yCur, zCur);
    Mat3 Rdes = Columns(xDes, yDes, zDes);
    Quat qDelta = QuatFromMat3(Rdes * Transpose(Rcur));

    return normalize(qDelta * qCurrentWorld);
}
```

Apply it to both bones:

```cpp
Quat qUpperDes = MatchArmBone(world[upper].q,
                              E0 - S, E - S, n0, n1);
Quat qForeDes  = MatchArmBone(world[forearm].q,
                              W0 - E0, Tc - E, n0, n1);
```

`QuatFromMat3` must return a unit quaternion with `det(R) = +1`; use the
standard trace method with a branch for the largest diagonal. A single delta
maps the current bone frame (length axis + bend plane) to the desired frame; it
is applied on the left of the current world rotation. Do not Euler-decompose the
arm.

Why this works without knowing the bone's local axis: `yCur` is derived from the
actual child position, so it is the bone's real length direction regardless of
how Blender/GLTF oriented the bone frame. `nCur` is the actual elbow plane. The
delta maps the actual frame to the desired frame, so the mesh's twist follows
the elbow plane.

### 6.5 Hand

```cpp
Quat qHandDes = q_hand_target;                 // §5.2
Quat qHandLocalDes = normalize(inverse(qForeDes) * qHandDes);

// Wrist limit relative to the animated hand pose:
Quat qWristDelta = normalize(inverse(qHandLocalAnim) * qHandLocalDes);
float wristAngle = AngleOf(qWristDelta);
if (wristAngle > kWristLimit) {
    qHandLocalDes = slerp(qHandLocalAnim, qHandLocalDes, kWristLimit / wristAngle);
}
```

`kWristLimit = 60°` default. The hand bone's head is the wrist target `Tc`; do
not move it. Fingers (516–537 / 564–585) are left at the animation pose unless
a later finger-tracking pass overrides them.

### 6.6 Local conversion and write order

For each arm, top-down:

1. `qUpperLocal = inverse(qChestWorld) * qUpperDes` (or clavicle, if rotated).
2. `qForeLocal = inverse(qUpperDes) * qForeDes`.
3. `qHandLocal = inverse(qForeDes) * qHandDes`.
4. Blend each with its animated local quaternion by `weight` (world-space blend
   is preferred; see §8.5).
5. Write quaternions; leave positions and scales untouched.

If writer A (world matrices) is used, write `S, E, Tc` as translations for the
upper arm, forearm, and hand, and the three rotations above.

### 6.7 Full solver pseudocode

```cpp
struct ArmResult {
    Vec3 S, E, T;
    Quat qUpper, qFore, qHand;
    float d0, d, beta, handError, clampDistance;
    bool valid, clamped;
};

bool SolveArm(const Frame& f, int side, ArmResult& out) {
    const Arm& a = map.arm[side];
    out.S = f.world[a.upper].p;
    Vec3 E0 = f.world[a.forearm].p;
    Vec3 W0 = f.world[a.hand].p;
    float L1 = length(E0 - out.S);
    float L2 = length(W0 - E0);
    if (L1 < 10 || L2 < 10) return false;

    Vec3 T = f.wristTarget[side];
    float d0 = length(T - out.S);
    Vec3 D = normalize(T - out.S);
    float dMax = 0.995f * (L1 + L2);
    float dMin = max(0.12f * (L1 + L2), fabsf(L1 - L2) + 0.5f);
    // beta distance clamps (§6.2)
    dMin = max(dMin, dAtBetaMin(L1, L2));
    dMax = min(dMax, dAtBetaMax(L1, L2));
    float d = clamp(d0, dMin, dMax);
    Vec3 Tc = out.S + D * d;

    Vec3 pole = f.pole[side];
    Vec3 P = pole - D * dot(pole, D);
    if (length(P) < 1e-3f) P = FallbackPerp(D);
    P = normalize(P);
    float along = (L1*L1 - L2*L2 + d*d) / (2*d);
    float h = sqrt(max(0, L1*L1 - along*along));
    out.E = out.S + D * along + P * h;
    out.T = Tc;

    Vec3 n0 = normalize(cross(E0 - out.S, W0 - out.S));
    Vec3 n1 = normalize(cross(out.E - out.S, Tc - out.S));
    out.qUpper = MatchArmBone(f.world[a.upper].q, E0 - out.S, out.E - out.S, n0, n1);
    out.qFore  = MatchArmBone(f.world[a.forearm].q, W0 - E0, Tc - out.E, n0, n1);
    out.qHand  = f.handTarget[side];

    out.d = d; out.d0 = d0;
    out.beta = acos(clamp((L1*L1 + L2*L2 - d*d) / (2*L1*L2), -1.0f, 1.0f));
    out.clampDistance = fabsf(d0 - d);
    out.handError = length(out.T - T);   // error against the unclamped target
    out.clamped = out.clampDistance > 0.01f;
    out.valid = isfinite(out.E) && isfinite(out.qUpper) && isfinite(out.qFore);
    return out.valid;
}
```

---

## 7. Torso and head from the HMD

### 7.1 Spine: yaw only, hard-clamped

The HMD can rotate 360°; the chest must not. Drive only yaw, distribute it over
three spine bones, and leave pelvis/legs untouched.

```cpp
// HMD world orientation from the stage anchor (§5.1).
Quat qHmdWorld = (T_world_stage * Cm(T_stage_hmd)).q;
Quat qHipsWorld = f.world[hips].q;

Vec3 fHips = normalize(qHipsWorld * Vec3(1,0,0)); // +X forward provisional
Vec3 fHmd  = normalize(qHmdWorld  * Vec3(0,0,-1)); // OpenXR view forward
Vec3 up    = Vec3(0,0,1);

float yaw = SignedAngleOnPlane(fHips, fHmd, up);   // radians
yaw = clamp(yaw, -30*DEG, +30*DEG);
yaw = LowPass(yaw, dt, 0.15f);                     // 150 ms time constant

Quat qDelta = QuatAxisAngle(up, yaw);
Quat qChestTarget = normalize(qDelta * f.world[chest].q); // world-space
```

Distribute over bones `5, 7, 10` with fractions `0.35, 0.70, 1.00`. For each:

```cpp
Quat qTargetWorld = slerp(f.world[bone].q /*animation*/, qChestTarget, frac);
Quat qLocal = inverse(qParentWorldUpdated) * qTargetWorld;
WriteOrBlend(bone, qLocal, weight);
UpdateWorldRotation(bone, qTargetWorld);
```

Do not drive chest pitch/roll. The neck/head takes the full pitch/roll; this
keeps the spine from folding into the stomach when the player looks down.

### 7.2 Head / neck: full HMD orientation, cone-clamped

Calibrate the HMD-to-head-bone offset at the neutral pose:

```cpp
Quat hmd_to_head = inverse(q_hmd_world0) * q_head_world0;
```

Every frame:

```cpp
Quat qHeadTarget = normalize(qHmdWorld * hmd_to_head);

// Clamp the head's rotation relative to the chest to a comfortable cone.
Quat qDelta = normalize(inverse(qChestWorld) * qHeadTarget);

// qDelta is chest-local; yaw is around the character up expressed in that frame.
Vec3 upChest = normalize(qrot(inverse(qChestWorld), up));
auto [swing, twist] = SwingTwist(qDelta, upChest);   // qDelta = swing * twist

float yaw   = clamp(TwistAngle(twist), -70*DEG, +70*DEG);
Vec3  sAxis; float sAngle;
SwingAxisAngle(swing, sAxis, sAngle);
if (sAngle < 1e-4f) sAxis = upChest;
sAngle = clamp(sAngle, 0.0f, 50*DEG);

Quat qClamped = QuatAxisAngle(sAxis, sAngle) * QuatAxisAngle(upChest, yaw);
Quat qHeadClamped = normalize(qChestWorld * qClamped);
```

Distribute over the neck chain `12, 13, 14, 15, 16, 17, 18` with fractions:

```
0.15, 0.28, 0.42, 0.56, 0.70, 0.85, 1.00
```

For each bone:

```cpp
Quat qTargetWorld = slerp(qChestWorld, qHeadClamped, frac);
Quat qLocal = inverse(qParentWorldUpdated) * qTargetWorld;
WriteOrBlend(bone, qLocal, weight);
UpdateWorldRotation(bone, qTargetWorld);
```

This overrides the neck animation. That is acceptable in first person because the
head is hidden/clipped and the HMD is the authority. If the head must remain
visible (photo mode, mirror), use a lower weight and let the animation supply
the neck; the validation metrics will show the trade-off.

`SwingTwist(q, axis)`:

```cpp
Quat twist = normalize(Quat(axis * dot(q.v, axis), q.w));
Quat swing = normalize(q * inverse(twist));   // q = swing * twist
```

### 7.3 Head position

Do not translate the head bone to the camera. Rotating the neck/head moves it on
its natural arc; the game camera stays at the eye. The head is clipped/hidden in
first person. The validation metric is the distance between the head bone and
the camera (6–14 cm at neutral, < 20 cm at the extremes).

If the head bone drifts too far (> 20 cm) at extreme yaw, reduce the neck
fractions and let the chest take more yaw (up to 45°), or lower the head weight.

---

## 8. Writing the skeleton without breaking animation

The solver produces world-space bone targets. There are three writers. Pick one
per phase; they are not mixed in the same frame.

### 8.1 Writer A — shadow the world-matrix batch (render-only, preferred Phase 1)

If the builder's `rdx` array is the hero's 656 world matrices:

```cpp
void OnBuilderEntry(SafetyHookContext& ctx) {
    if (ctx.r8 != 656) return;
    const Mat4* src = (const Mat4*)ctx.rdx;
    if (!LooksLikeHeroBatch(src, 656)) return;   // head near camera, arm lengths

    Mat4* shadow = GetThreadShadow(656 * sizeof(Mat4));
    memcpy(shadow, src, 656 * sizeof(Mat4));

    Frame f = BuildFrameFromWorldMatrices(shadow, 656);
    if (ApplyBodyIK(f)) {
        WriteWorldMatrices(shadow, f.targets);   // patches only controlled bones
        ctx.rdx = (uintptr_t)shadow;             // builder copies the shadow
    }
}
```

- `LooksLikeHeroBatch`: the matrix at the candidate head index is within 20 cm
  of the camera, both arm chains have the measured 29.18/24.08 cm lengths, and
  the count is 656. Log once with the source pointer and index map.
- Write the shadow in the batch's native memory layout (row- or column-major).
  The pass-through test (no IK) must be byte-identical; never mix a column-major
  `Mat4` with a row-major batch.
- The shadow is per-thread, reused, and never freed during the session. The
  builder only reads it for the duration of the call; no restore is needed.
- For the spine and neck chain, also update the matrix translation to the new
  head position (parent's new rotation × the bone's local offset). Rotating a
  bone without moving its child's head would detach the neck.
- This path changes **rendering only**. Gameplay animation, collision, weapon
  sockets, and the game's own hand logic still see the unmodified animation.
  That is exactly what you want for a first-person body that is mostly cosmetic.
- Optional first-person head hide: set the head bone's scale in the shadow batch
  to ~0.001 (Writer A only). The game's real head, face, and shadows remain
  intact; verify the neck seam and hair. Never do this in Writer B.
- It does not help if gameplay must know where the VR hand is (weapon contact,
  draw/sheathe). Use Writer B for that.

### 8.2 Writer B — local TRS quaternions (gameplay-visible, preferred Phase 2)

If the 0x30 TRS array is the authoritative animation pose and gameplay reads it:

```cpp
void OnAnimationTail(Job* job) {
    if (job->count != 656) return;
    Frame f = BuildFrameFromTRS(job->source, 656);
    if (!ApplyBodyIK(f)) return;

    for (const BoneTarget& t : f.targets) {
        Quat qLocal = normalize(inverse(f.world[parent(t.index)].q) * t.rot);
        if (dot(qLocal, f.original[t.index].q) < 0) qLocal = -qLocal;
        f.original[t.index].q = slerp(f.original[t.index].q, qLocal, t.weight);
        // position and scale are NOT written
    }
}
```

- Write only quaternions. The local translations are the bone lengths and must
  not change. The solver's `E`/`T` positions are validation targets; if the
  written local rotations reproduce them within 0.5 cm, the write is correct.
- `f.original` is a shadow copy of the job's TRS records. Redirect the job's
  source pointer to the shadow for this build, or copy the final quaternions
  back at the builder boundary. Never mutate the live animation array in place
  unless using Writer C.
- Top-down order: hips → spine 5/7/10 → clavicle → upper → forearm → hand;
  chest → neck 12..18. A parent's local write changes the child's world frame,
  so update `f.world[child]` before processing the child.
- If the array is double-buffered or re-evaluated after the write, use the frame
  id to ensure the IK pose is applied once, after the last animation write and
  before the builder/skinning.

### 8.3 Writer C — in-place TRS with restore (last resort)

If neither shadow path is possible, save the original quaternions for the
controlled bones, write the IK quats in place just before the builder, and
restore them at the builder return (`module+0xB2E6AC`). This is the least safe:

- Another thread may read the pose during the window.
- If the builder is called multiple times, the restore must be keyed by call.
- If the game reads the pose back for animation blending, it will see the IK
  pose and may feed it into the next frame (drift).

Use a per-thread reentrancy guard and a strict "one write per frame" rule. If
restore fails or a non-finite value appears, disable IK for the rest of the
session and log.

### 8.4 Skinned proxy (no game writes)

If the skeleton write point cannot be proven safe, render a proxy:

- Preprocess `hero_runtime_firstperson.glb` offline into a compact runtime
  binary: positions, normals, `JOINTS_0` (u16×4), `WEIGHTS_0` (f32×4), indices,
  inverse bind matrices, bone parent table. `jin_body.obj` cannot be used for
  skinning because it has no weights.
- Each frame, read the game's 656 world matrices (palette or builder source),
  build `M_skin[j] = world[j] * inverseBind[j]`, and apply the same arm/head
  overrides to the proxy's copy. Upload 656 matrices to a StructuredBuffer.
- Add a new `SkinnedBodyRenderer` (or extend `MeshRenderer` behind a flag) with
  a skinned VS (`SV_VertexID` + vertex buffer, `StructuredBuffer<float4x4>
  bones`) and draw in world space. The existing renderer is NDC/debug-only and
  flat-shaded; it is not a world-space skinned renderer yet.
- Limitation: the proxy has no access to the game's depth buffer, so it will
  draw through world geometry unless a depth copy is added. Use it for photo
  mode/mirror validation first, not as the shipping first-person body.

### 8.5 Blend weights and gating

```cpp
float targetWeight =
    trackingValid ? 1.0f : 0.0f;
if (cutscene || menu || photoMode || finisher || climb || death || horse)
    targetWeight = 0.0f;

weight = MoveTowards(weight, targetWeight, dt / fadeTime);
```

- Fade in 0.20 s, fade out 0.15 s.
- Per-arm weight: if one controller loses tracking, only that arm fades; the
  other stays.
- World-space blend (preferred):

```cpp
qFinalWorld = slerp(qAnimWorld, qIKWorld, weight);
qLocalFinal = inverse(qParentWorld) * qFinalWorld;
```

- At `weight == 0`, **do not write**. The frame must be bit-identical to the
  game's animation. This is an acceptance test.
- Clamp per-frame angular velocity before writing:
  upper arm 720°/s, forearm 900°/s, hand 540°/s, neck/head 360°/s. If the
  target exceeds it, slerp toward the target by `maxStep/angle`.

### 8.6 Write order and "never write" list

Write order (top-down):

```
hips (read only) -> spine 5 -> 7 -> 10 -> clavicle -> upper -> forearm -> hand
                 -> neck 12 -> 13 -> 14 -> 15 -> 16 -> 17 -> 18
```

Never write:

- `Bone_0` root, `Bone_1/2` (ground/orientation helpers), hips 3, legs 595/596/
  597 and 616/617/618, feet, toes.
- Face bones 19–483 (465 children of the head). They follow head 18.
- Finger bones 516–537 / 564–585 (unless a later finger pass).
- Any record whose index is not in the validated `BoneMap`.
- Position/scale in Writer B; only quaternions.
- The camera palette while the skeleton is being solved.

### 8.7 Threading and double buffering

- The XR thread publishes a `PoseSnapshot` with a seqlock; the game thread reads
  it once per frame. No locks in the render path.
- The shadow buffers are per-thread and sized for 656 records; allocate once.
- The camera palette has two alternating bases; the skeleton chain may also be
  double-buffered. Key the "already applied this frame" flag by
  `(frameId, sourcePointer)` and apply to both buffers if necessary.
- Log the first 10 frames of each new source pointer with count, head index,
  and arm lengths. If the source changes, re-validate; do not blindly write.

---

## 9. Clamp rules (one table)

| Quantity | Rule | Why |
|---|---|---|
| Wrist reach | `d ∈ [max(0.12(L1+L2), |L1−L2|+0.5), 0.995(L1+L2)]` | no locked elbows, no folding through the shoulder |
| Elbow interior angle | `[8°, 172°]` | avoid the straight-arm and folded singularities |
| Elbow pole | project onto plane ⊥ `D`; fallback to world up; log if degenerate | stable elbow plane |
| Upper-arm twist | frame matching to arm plane; no Euler decomposition | mesh roll follows the elbow |
| Hand wrist | ≤ 60° from the animated local wrist | prevent broken wrists |
| Clavicle assist | ≤ 12°, optional, default off | extra reach without shoulder pop |
| Spine yaw | ≤ 30° relative to hips, low-pass 150 ms | keep locomotion/legs intact |
| Head yaw / swing | ≤ 70° yaw, ≤ 50° swing relative to chest | neck comfort; camera can still look further |
| Upper-arm angular speed | ≤ 720°/s | no snapping |
| Forearm angular speed | ≤ 900°/s | no snapping |
| Hand angular speed | ≤ 540°/s | no snapping |
| Neck/head angular speed | ≤ 360°/s | no snapping |
| Room-scale horizontal | ≤ 1.5 m from the root | avoid arm detachment |
| IK weight | 0..1, fade 0.20 s in / 0.15 s out | no popping on tracking loss/cutscene |
| Bone length drift | < 0.1 % per frame | detect wrong bone map/scale |
| Target staleness | hold 250 ms, then fade | tracking dropouts |

---

## 10. Validation metrics

Log at 1 Hz (and optionally CSV at 60 Hz for the test plan):

```
ik: side=L hd=0.6cm clamp=0.0 elbow=67deg head=9.2cm headyaw=3.1deg
    wrist=2.4deg shoulder=0.0mm w=1.00 solve=41us
ik: side=R hd=0.8cm clamp=0.0 elbow=71deg ...
ik: anim untouched=1.000000 weight=0.00
```

Definitions:

| Metric | Formula | Expected |
|---|---|---|
| `hand_error` | `|T_solved − T_target_unclamped|` | < 1.0 cm when reachable, p95 < 2.0 cm |
| `clamp_distance` | `|d0 − d|` | 0 when reachable; log when > 0 |
| `elbow_bend` | `180° − acos(dot(normalize(S−E), normalize(T−E)))` | 0–170° normal; 0–15° at full reach; >150° folded |
| `head_offset` | `|p_head_bone − p_camera|` | 6–14 cm neutral; < 20 cm extremes |
| `head_yaw_error` | angle between camera forward and head-bone forward | < 5° with weight 1 |
| `shoulder_error` | `|S_ik − S_anim|` | 0 mm (unless clavicle assist) |
| `wrist_error` | angle between solved hand and target hand | < 5° |
| `bone_length_drift` | `||E−S| − L1_rest| / L1_rest` per frame | < 0.1 % |
| `untouched_delta` | max quat angle over legs/root/face/fingers | exactly 0 |
| `angular_speed` | quat angle / dt | below §9 limits |
| `solve_time` | CPU timer around the solve | < 0.1 ms per arm, < 0.3 ms total |
| `nan_count` | non-finite targets | 0 |

Screenshot/visual checks:

- At weight 1 with the controllers at the neutral rest position, the rendered
  arms should match the game's A-pose within a few centimetres.
- At weight 0, the frame should be indistinguishable from the game's normal
  third-person animation (screenshot diff 0 in a static frame).
- Both eyes must show the same body pose (no per-eye IK).

---

## 11. Test plan

### 11.1 Unit / prototype tests (`tools/ik_prototype/`)

Run with plain Python 3, no game:

1. **Two-bone known answers.** `L1=29.18`, `L2=24.08`; target on the reach
   sphere; assert `|E−S|=L1`, `|T−E|=L2`, elbow angle matches the analytic value.
2. **Reach clamp.** Target 80 cm away; assert `d=0.995*53.26`, `hand_error>0`,
   `clamp_distance≈27.0 cm`, no stretch.
3. **Minimum reach.** Target at the shoulder; assert the hand is pushed out to
   `dMin` and the elbow does not flip.
4. **Pole degeneracy.** Pole parallel to `S→T`; assert finite elbow, fallback
   used, no NaN.
5. **Frame matching.** Random rotations; assert the bone's length axis maps to
   the target direction and the twist is the short path.
6. **Quat round-trip.** world→local→world for random parent/child; error
   < 1e-5.
7. **Synthetic skeleton.** Build the exact arm chain from the GLB rest positions
   above; verify the rest solve reproduces the rest arm within 0.5 cm (the
   0.995 reach margin pulls in at most ~0.3 cm).
8. **Left/right mirror.** Mirror the arm across `Y`; lengths, angles, and errors
   must be identical.
9. **Weight 0.** Assert the writer emits no changes (bit-identical TRS).

### 11.2 Offline replay

- Record 10 s at 60 Hz of the 656 TRS records (or the world-matrix batch) plus
  the XR poses. Write a CSV with `frame, index, qx,qy,qz,qw, px,py,pz`.
- Replay through the solver; assert no NaN, no bone-length drift, no clamp
  exceeding the rules, and deterministic output.
- Replay with a synthetic HMD yaw sweep ±120° and controller reach sweep; plot
  elbow angle, hand error, and head offset.

### 11.3 In-game staged tests

| ID | Test | Pass condition |
|---|---|---|
| BI-1 | Bone index proof (§12) | head index within 20 cm of camera; arm chain lengths 29.18/24.08 ±0.5 cm; side map confirmed |
| BI-2 | Weight 0 | no writes; screenshot diff 0; legs/face bit-identical |
| BI-3 | Neutral weight 1 | hands within 2 cm of the A-pose wrist; no visible pop |
| BI-4 | Full reach | hand error < 2 cm; elbow bend < 15°; no stretch |
| BI-5 | Fold / behind back | elbow bend > 150°; no flip; target clamped, no NaN |
| BI-6 | Head yaw/pitch sweep | head yaw error < 5°; head offset < 15 cm; neck does not fold |
| BI-7 | Walk / sprint / crouch | legs and feet unchanged; no T-pose; no foot sliding change |
| BI-8 | Attack / climb / finisher | IK fades out; body returns to animation; no snap |
| BI-9 | Cutscene / menu / photo | IK weight 0; no body write; camera unaffected |
| BI-10 | Left/right ear test | correct arm touches the correct ear; swap table if not |
| BI-11 | Stereo | both eyes identical body pose; no eye diff from IK |
| BI-12 | Long session (30 min) | no drift, no accumulation, memory flat, solve < 0.3 ms |

### 11.4 Performance / stability

- Measure `solve_time` with `QueryPerformanceCounter` around the solver; log the
  p50/p95/max once per second.
- Instrument the writer with a hash of the 656 TRS before/after; at weight 0 the
  hash must be identical.
- Keep a ring buffer of the last 300 frames of targets/weights; dump on a
  non-finite value or a crash (`ik_dump.bin`).
- Run with the game's own animation debug/photo mode where possible; the mirror
  or photo mode is the visual oracle.

### 11.5 Acceptance gates

- **G1 (math):** unit tests + offline replay pass; no NaN; clamp rules respected.
- **G2 (render):** Writer A shadow produces a visibly correct body in both eyes,
  with zero animation-state change.
- **G3 (gameplay):** Writer B local quats pass BI-2..BI-10, with legs/face
  bit-identical at weight 0.
- **G4 (ship):** 30-minute free roam; walk/sprint/crouch/attack/climb; no drift,
  no body detachment, no cutscene bleed.

### 11.6 Implementation order (smallest safe slices)

1. **Pass-through shadow.** Copy the hero matrix/TRS batch, redirect, write
   nothing. Screenshot diff must be 0. This proves the hook and index map.
2. **One arm, static.** Solve the left arm only, target at the rest wrist,
   weight 1. Verify hand/elbow and no body movement.
3. **Both arms, reach/fold.** Run BI-3..BI-5 with the controller.
4. **Head/neck.** Add the HMD head target with weight 0.5, then 1.0. Verify
   BI-6 and cutscene gating.
5. **Spine yaw.** Add the clamped yaw after the head is stable. Verify BI-7.
6. **Writer B.** Only after Writer A is visually correct; compare the two
   frame-by-frame and prove weight-0 bit identity.
7. **Proxy.** Only if Writer A/B cannot be made safe.

---

## 12. Bone index identification procedure

This is the gate that unlocks implementation. The current counts strongly
suggest the GLB order, but do not write a single bone until this passes.

### 12.1 Use world positions, not raw TRS positions

The 0x30 records are parent-local. The existing `bone: index=… pos=…` probe in
`CameraProbe.cpp` compares the raw position to the camera and can therefore
produce false positives. Fix the procedure:

- Preferred: use the builder's `rdx` world-matrix array (0x40 stride). Find the
  matrix whose translation is nearest the camera and whose forward matches the
  camera.
- If only the TRS array is available: compose the hierarchy using the GLB parent
  table (the hypothesis) and compute world positions. If the hypothesis is wrong,
  the composed head will not be near the camera; that itself is a signal.
- The current probe's raw TRS scan finds no bones near the head. That is expected
  for parent-local records and is not evidence that the skeleton is absent.
  Compose first; only then judge proximity.

### 12.2 Expected signatures

| Edge | Expected length (cm) | Tolerance |
|---|---:|---:|
| chest 10 → neck base 12 | 21.77 | ±0.5 |
| neck base 12 → neck 13 | 2.58 | ±0.3 |
| neck top 17 → head 18 | 4.00 | ±0.3 |
| chest 10 → clavicle 498/545 | 18.11/18.12 | ±0.5 |
| clavicle → upper arm 499/546 | 13.43 | ±0.5 |
| upper arm → elbow 505/553 | 29.18 | ±0.5 |
| elbow → wrist 513/561 | 24.08 | ±0.5 |
| hips 3 → thigh 595/616 | 40.1 | ±0.5 |
| head z above hips | 65.2 | ±2 |

The two arm chains are the strongest fingerprint: a 13.43 cm clavicle, a
29.18 cm upper arm, and a 24.08 cm forearm, mirrored on both sides.

### 12.3 Matching algorithm

```python
# p[i] = world position of game record i (composed or from the matrix batch)
# T = GLB template: parent[i], rest_length[edge], bind_pos[i]

candidates = [i for i in range(656) if distance(p[i], camera) < 25.0]
best = None
for head in candidates:
    # Walk up: head -> neck top -> ... -> chest, matching lengths.
    for chain in enumerate_neck_chains(head, p, T):
        chest = chain.chest
        for side in (0, 1):
            arm = match_arm(chest, p, T, side)  # 13.43, 29.18, 24.08
            if arm is None: continue
            score = chain.length_error + arm.length_error
            score += 10.0 * hierarchy_mismatches(chain, arm, T)
            if best is None or score < best.score:
                best = Candidate(head, chest, arm, score)
assert best is not None
assert best.score < 0.10   # < 10 % aggregate length error
```

`match_arm` searches the records connected to the chest (or within a 25 cm
radius of the shoulder region) for a chain with the three lengths and the
correct branching (clavicle has 6 children in the GLB; upper arm has 2; forearm
has 5). This is robust even if the indices differ.

### 12.4 Confirmation tests

1. **Static pose no-op.** Put the hand target at the current wrist; the solver
   should reproduce the current arm within 0.5 cm. If not, the map is wrong.
2. **Single-bone poke.** Add 10° to the candidate upper arm, render one frame,
   and check in photo mode/mirror that only that arm moves. Restore.
3. **Head poke.** Add 10° yaw to candidate 18; the head/face should move, the
   body should not.
4. **Leg isolation.** Confirm the leg candidates are not in the arm chain; a
   leg poke must not move the arms.
5. **Left/right ear.** The definitive side test.

Only after 1–5 pass should the `BoneMap` constants be committed.

### 12.5 If the GLB order does not match

Build a graph matching between the game's 656 nodes and the GLB template:

- Node features: world position, local translation length, parent/child count,
  child-length signature.
- Seed with the head (nearest camera) and the two arm chains (unique lengths).
- Grow outward with a greedy assignment; reject any assignment that violates
  bone-length tolerance.
- Store the resulting `gameIndex → role` map in a generated header or a JSON
  file next to the DLL, not hand-edited constants.

---

## 13. Risks and open questions

1. **The 656 TRS array may be a scene transform batch, not only bones.** The
   camera is at palette entry 9 (`0x240 / 0x40`), which is not a bone-like index.
   Verify that the 656 records correspond 1:1 to the GLB joints before writing.
   The count match is strong evidence, not proof. The latest probe also shows the
   camera component is not bone-attached (`View+0x730` → `Cam+0x38` null), so the
   camera rig is not a route to the skeleton; use the body root/hips and the
   world-matrix batch.
2. **The builder's `rdx` is a 0x40 world-matrix array, while the TRS source is
   0x30.** They are different representations. Decide whether the render-only
   matrix shadow or the gameplay-visible TRS write is the product requirement.
3. **No hip tracker.** Torso yaw is inferred from the HMD; legs remain pure
   animation. Crouch/lean are not physically driven yet.
4. **No finger tracking.** The hand is a rigid wrist orientation; fingers stay
   animated. Grip poses for weapons may need the hand bone's local grip axis.
5. **Weapon attachments.** The katana may be attached to a socket bone
   (645/646/647 or 652/653/654) or to a separate prop transform. If the game uses
   a separate prop, posing the hand bone will not move the sword; the prop
   transform must be hooked separately.
6. **Head visibility/shadows.** Hiding the head in Writer B (the gameplay
   skeleton) affects the shadow and the face. Writer A's render-only shadow batch
   can hide it without touching gameplay or shadows. Prefer the camera near
   plane/head clipping first; if scaling is required, test shadows and cutscenes.
7. **Camera/palette layout.** The palette is column-vector per the verified
   note, but the legacy `CameraProbe` writes row 4 on a different matrix. Keep
   `LoadCamera()` layout-detecting and assert once.
8. **Double-buffering.** The camera palette alternates; the skeleton source may
   too. A write that lands on only one buffer will flicker. Key by source pointer
   and frame id.
9. **Animation read-back.** Writer C (in-place + restore) can feed the IK pose
   back into animation blending. Prefer Writer A/B.
10. **Room-scale vs. character root.** Physical walking moves the hands in stage
    space while the character root stays put; clamp or add a body-follow policy.

---

## Appendix A — selected GLB joint data

Skin 13: 656 joints; joints 0..654 are `Bone_0..Bone_654`, joint 655 is
`neutral_bone`. Inverse bind matrices are present. Rest positions are bind-world
(cm), local translations are the GLB node `translation` (parent-local, cm).

```
index  name       parent  bind pos (x,y,z)          local T (x,y,z)
0      Bone_0     —       (0, 0, 0)                 —
3      Bone_3     0       (4.12, 0.01, 100.65)      (4.12, 0.01, 100.65)
4      Bone_4     3       (4.12, 0.01, 101.93)      (0, 0, -1.28)
5      Bone_5     4       (4.02, 0.01, 107.47)      (-0.10, 0, -5.54)
7      Bone_7     5       (2.73, 0.01, 118.62)      (-1.29, 0, -11.15)
10     Bone_10    7       (-0.25, 0.01, 131.08)     (-2.99, 0, -12.47)
12     Bone_12    10      (0.25, 0.01, 152.85)      (0.51, 0, -21.76)
13     Bone_13    12      (0.81, 0.01, 155.37)      (0.56, 0, -2.52)
14     Bone_14    13      (1.78, 0.01, 157.57)      (0.98, 0, -2.20)
15     Bone_15    14      (2.55, 0.01, 159.94)      (0.77, 0, -2.37)
16     Bone_16    15      (3.08, 0.01, 162.40)      (0.53, 0, -2.46)
17     Bone_17    16      (3.34, 0.01, 164.83)      (0.26, 0, -2.43)
18     Bone_18    17      (7.20, -0.03, 165.87)     (3.86, 0.04, -1.04)
498    Bone_498   10      (2.30, 5.39, 148.19)      (2.56, -5.38, -17.11)
499    Bone_499   498     (-1.57, 18.20, 147.02)    (-3.87, 0, 12.86)
505    Bone_505   499     (-4.12, 47.26, 147.02)    (-2.55, 0, 29.07)
513    Bone_513   505     (-1.92, 71.24, 147.09)    (2.20, -0.07, 23.98)
545    Bone_545   10      (2.30, -5.39, 148.19)     (2.56, 5.40, -17.11)
546    Bone_546   545     (-1.57, -18.19, 147.02)   (-5.85, 0, 12.09)
553    Bone_553   546     (-4.12, -47.26, 147.02)   (2.55, 0, -29.07)
561    Bone_561   553     (-1.92, -71.24, 147.09)   (-2.20, 0.07, -23.98)
595    Bone_595   3       (2.50, 9.94, 89.58)       (-1.62, -9.93, 11.07)
596    Bone_596   595     (2.94, 12.43, 49.54)      (-0.64, 0, -40.12)
597    Bone_597   596     (-2.95, 15.12, 9.03)      (-6.97, 0, -40.42)
616    Bone_616   3       (2.50, -9.93, 89.58)      (-1.62, 9.94, 11.07)
617    Bone_617   616     (2.94, -12.42, 49.54)     (1.39, 0, -40.10)
618    Bone_618   617     (-2.94, -15.11, 9.03)     (-4.92, 0, -40.72)
645    Bone_645   0       (0.09, 80.68, 147.30)     —
646    Bone_646   645     (-1.91, 71.24, 147.10)    —
647    Bone_647   646     (-1.91, 71.24, 147.10)    —
652    Bone_652   0       (0.09, -80.68, 147.30)    —
653    Bone_653   652     (-1.91, -71.24, 147.10)   —
654    Bone_654   653     (-1.91, -71.24, 147.10)   —
655    neutral    —       (0, 0, 0)                 —
```

Lengths (world bind):

```
498→499 13.430    499→505 29.180    505→513 24.080
545→546 13.430    546→553 29.180    553→561 24.080
10→12  21.770     12→13  2.580      17→18  3.998
595→596 40.115    596→597 40.423    616→617 40.096    617→618 40.723
```

## Appendix B — config keys (proposed, next to the DLL)

```
ik_body_enable.txt        0/1 master switch
ik_body_weight.txt        optional 0..1 manual weight
ik_body_anchor.txt        root | head (default root)
ik_body_side_swap.txt     0/1 swap provisional left/right map
ik_body_debug.txt         0/1 draw bone segments and targets
ik_body_stretch.txt       0/1 allow <=5% upper-arm stretch (default 0)
ik_body_fade_ms.txt       default 200 in / 150 out
ik_body_clavicle.txt      optional 0..1 clavicle assist
```

All keys are polled, never required; missing files mean defaults. The existing
`first_person.txt`, `camera_target.txt`, and cutscene detection remain the
authority for whether first-person mode is active.

## Appendix C — references

- `src/xr/HeadTracking.cpp` — OpenXR actions, grip poses, synthetic arm overlay.
- `src/game/CameraProbe.cpp` — camera palette hook, skeleton TRS probe, cutscene
  gating.
- `src/game/MeshRenderer.cpp` — static OBJ body proxy (extend for skinning).
- `docs/XR-PIPELINE.md` — camera/palette, mono/stereo.
- `docs/RE-NOTES.md` — camera builder, palette offsets, page-guard evidence.
- `docs/ASSET-PIPELINE.md` — GLB/OBJ extraction, Blender scripts.
- `docs/ROADMAP.md` P2.1–P2.3 — skeleton access and VRIK phases.
- `skills/vr-development/SKILL.md` — camera matrix layout gotcha, VRIK notes.
- `C:\Apps\_tools\hero_runtime_firstperson.glb` — 656-joint rest data.



