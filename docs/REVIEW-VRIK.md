# VRIK arms/hands review — make the pose measurable before making it pretty

> **Status (2026-12-10):** Historical code review of 2026-11-27 (the proxy body era). The mod now poses the game's own Jin; arms and body follow yours (✅ in the README).

Status: **read-only code review and implementation proposal**. No source, asset, configuration, or runtime state was changed. Line references are to the current checkout. Statements marked **Inference** are hypotheses to disprove with the checks below, not observed runtime facts.

Reference note: the requested `src/Hooks/Pose.cpp` is named `src/Hooks/AnimPose.cpp` in the supplied Cyberpunk reference checkout; that file was reviewed instead.

## Executive verdict

Do **not** rewrite the 656-joint skeleton, FK, CPU skinning, or projection. Those layers have useful deterministic tests and are not where the strongest integration faults live. Replace the small arm/head orchestration layer around them.

The fastest useful experiment is a **proxy-only, skin-hidden skeleton overlay**, with raw grip and calibrated wrist targets shown beside the actual shoulder/elbow/wrist. Temporarily disable the two uncalibrated orientation consumers (`handWorld` and the HMD head rotation). Then restore a stable arm solve, followed by calibrated hand mounting and twist deformation.

Ranked short version:

1. **The current view can superimpose the legacy arms, static OBJ body, and skinned proxy; the proxy also has no depth testing.** This alone can make correct IK unreadable (`src/xr/HeadTracking.cpp:2106-2148`, `src/game/ProxyRenderer.cpp:327-332`).
2. **A raw OpenXR grip pose is being used as the anatomical wrist position and hand-bone orientation.** There is no grip-to-wrist translation or rotation calibration, and the 60° clamp can hide the resulting error rather than fix it (`src/game/ProxyRenderer.cpp:423-435`, `src/game/ProxyPose.cpp:933-945`).
3. **Arm roll and elbow-plane selection are not temporally robust.** `MatchArmBone` uses a sign heuristic and the fixed pole has a 180° projection singularity; the pose resets to rest every frame (`src/game/ProxyPose.cpp:195-220`, `802-849`, `899-948`; `src/game/ProxyRenderer.cpp:410`, `430-435`).
4. **The wrist/forearm twist-helper bones are never solved.** The primary wrist can rotate while deformation helpers stay at rest local rotation, producing candy-wrapper/skin shear and making wrist twist impossible to judge (`src/game/ProxyPose.h:19-21`; `docs/BONE-MAP.md:174-186`).
5. **The HMD axis-conversion quaternion is passed to a function that expects a rotation relative to the calibrated head pose.** A standalone evaluation of the current formulas gives a neutral request of **-90° yaw and 90° swing**, which the code clamps to **-70° and 50°** (`src/game/ProxyInput.cpp:360-366`, `459-467`; `src/game/ProxyRenderer.cpp:412-416`; `src/game/ProxyPose.cpp:991-1049`). This is primarily a neck/head fault, not a direct shoulder-arm fault.
6. **Shoulder pivots are inherited from the rest asset/eye alignment without an explicit user calibration.** A constant shoulder error then appears as reach clamps, crossed arms, or elbows in the torso (`src/game/ProxyInput.cpp:568-584`; `src/game/ProxyPose.cpp:868-888`).
7. Lower-probability contributors remain: unproven semantic left/right labels, incomplete live transform checks, missing loader weight gates, rest head/eye offset, LBS collapse, and possible same-millisecond update deduplication. They should be excluded with numbers, not more visual tuning.

---

## 1. What is sound and should be retained

- `Skeleton::Build`, rest-world composition, `Pose::Compose`, inverse-bind/skin order, and `SkinMesh` form a coherent row-vector pipeline (`src/game/ProxyPose.cpp:562-798`). The asset-backed tests cover rest skin, primary lengths, wrist position, NaNs, and untouched lower-body samples (`1307-1455`).
- The analytic reach/elbow clamps in `SolveTwoBone` are basically sound (`802-849`). Keep the law-of-cosines placement and fixed bone lengths; replace the pole policy around it, not the triangle math.
- The solver derives segment directions from composed joint positions rather than assuming that a bone points down body +X (`868-903`). That is the right idea.
- The input layer has one fixed stage-axis map and converts metres to centimetres at the latch (`src/game/ProxyInput.cpp:306-312`, `747-765`). Keep that boundary.
- `UpdateSkinnedPose` skins once and both eyes reuse the body-space soup (`src/game/ProxyRenderer.cpp:395-479`). `Draw` changes the eye camera/projection, not the solved body (`481-604`). Preserve this mono/stereo-compatible structure.
- The primary bone map has strong independent evidence. `docs/BONE-MAP.md:76-93` gives the clavicle/upper/forearm/wrist classes and exact-member caveats; `161-170` shows stable arm lengths across captures. Do not churn these indices without a failing isolation test.

The existing tests are necessary but insufficient for this complaint: they measure wrist position and segment direction at a handful of targets, but not **bone roll over a continuous sweep**, hand-mount orientation, helper twist, neutral HMD calibration, or render layering.

---

## 2. Ranked root-cause hypotheses and distinguishing checks

### 1) High: the displayed “IK” is visually confounded by other renderers and no self-depth

**Evidence**

- The blit/overlay path emits `AddArmSegments` through `SetOverlayConstants` before the proxy (`src/xr/HeadTracking.cpp:2106-2107`, `1421-1477`).
- With `DebugOverlay()` on, the static OBJ `mesh::Draw` also runs (`2108-2127`).
- The skinned proxy is then drawn in the same render target (`2128-2148`).
- The proxy PSO uses `CullMode = NONE` and `DepthEnable = FALSE` (`src/game/ProxyRenderer.cpp:327-332`). Triangle order, not anatomy, determines which overlapping surface is visible. Multiple clothing layers and the far side of a hand can therefore obscure the near side.

**Distinguishing check**

Add a proxy-only diagnostic mode that suppresses legacy arm segments and `mesh::Draw`, and a skeleton-only mode that suppresses the skinned triangle draw. If the “mess” disappears while all logged joint positions are unchanged, the IK was not the primary problem. Then enable a proxy depth texture/DSV; near hand surfaces must occlude far surfaces without changing any pose number.

### 2) High for hands: raw grip semantics are passed directly to `handWorld`

**Evidence**

- `gripBody` is the **OpenXR grip frame expressed in body axes**, not a Jin hand-bone frame (`src/game/ProxyInput.h:64-70`, `103-116`; conversion at `src/game/ProxyInput.cpp:631-651`).
- `UpdateSkinnedPose` uses its translation directly as `wrist` and its quaternion directly as `handWorld` (`src/game/ProxyRenderer.cpp:423-435`).
- No runtime code computes the required constants from the design: `wrist_offset_local` and `grip_to_hand` (`docs/IK-BODY-DESIGN.md:450-471`).
- `SolveArm` compares the requested local hand rotation to rest and clamps the whole discrepancy to 60° (`src/game/ProxyPose.cpp:933-945`). A coordinate-frame mismatch can therefore produce a permanently clamped, plausible-looking but wrong palm. This is not a calibrated anatomical wrist limit.

**Distinguishing check**

At a neutral, stationary grip, log raw grip axes, desired hand axes, actual hand axes, requested wrist delta, and applied wrist delta. If the request is large and `wristClamp=1` before the user rotates, this hypothesis is confirmed. Rotate the controller about its own origin: raw grip position must remain fixed, the computed wrist target must follow exactly the calibrated offset arc, and the hand target must rotate by the same device delta. No body-yaw change is acceptable.

### 3) High for arm flipping: roll/pole choices are discontinuous and have no sweep coverage

**Evidence**

- `MatchArmBone` negates the desired normal when `dot(nCurrent, nDesired) < 0` (`src/game/ProxyPose.cpp:197-219`). Crossing zero can change the selected roll branch by 180° while the elbow position remains almost unchanged.
- Runtime supplies `Rotate(qCurrent, +Y)` as the current normal (`909-911`), rather than the actual current arm-plane normal described in `docs/IK-BODY-DESIGN.md:622-680`. A +Y hint can be useful as a measured rig hinge, but it is not interchangeable with the current elbow plane and must be validated against the asset’s segment axis.
- The fixed renderer pole is `(-1, 0.4*sideSign, -0.6)` (`src/game/ProxyRenderer.cpp:430-435`). In `SolveTwoBone`, its projection goes through zero when the shoulder-target direction aligns with it; the sign of the projected pole reverses across that direction, and `FallbackPerp` chooses a different reference (`src/game/ProxyPose.cpp:830-841`). That is a classic elbow-circle flip.
- `g_pose.ResetToRest` runs every frame (`src/game/ProxyRenderer.cpp:410`). There is no previous elbow-plane or roll state, no angular-rate bound, and no near-extension roll hold. The current self-test checks one frame-match direction, not a continuous trajectory (`src/game/ProxyPose.cpp:1225-1234`).

**Distinguishing check**

Run the scripted sweep in §6 with live XR bypassed. Log elbow step, upper/forearm roll step, `dot(nCurrent,nDesired)`, projected pole length, and fallback count. A positional elbow jump over 2 cm in one 1/90 s deterministic step, or a roll jump over 15° with a stationary wrist target, identifies this class independent of skinning. Deliberately sweep the target direction through the fixed pole; the old implementation should reproduce the failure there.

### 4) High when evaluating wrist twist: deformation helpers remain at rest

**Evidence**

- Only the primary spine/neck/clavicle/upper/forearm/hand rotations are controlled; every other local rotation stays at rest (`src/game/ProxyPose.h:19-21`). There is no helper pass after `SolveArm` (`src/game/ProxyPose.cpp:918-969`).
- The map identifies upper-arm twist children 500/547, elbow-area twists 506/554, and wrist-area twists 511/512 and 559/560, with exact coincident-member caveats (`docs/BONE-MAP.md:174-186`). The neck-cap discussion also identifies clavicle twist children 500/501 and 547/548 (`docs/PROXY-BODY-PLAN.md:548-553`).
- The reference port explicitly distributes hand twist along forearm helpers (`cyberpunk-vr-port/src/Fbt/Game/Body.cpp:352-380`) and shares a bounded portion with the forearm (`src/Anim/CharacterRig.cpp:2280-2310`). Tsushima has neither step.

**Distinguishing check**

Hold the green wrist target fixed and rotate only the hand target about the forearm axis. Log angular change for every candidate helper and the mesh’s per-joint influence mask. If the primary hand changes but all helpers report zero, twist deformation is uninstrumented and the skin cannot be used as the wrist-twist oracle. Validate the helper table by hierarchy and weighted vertices; do not blindly rotate every child in an index range.

### 5) High for the neck/upper silhouette, indirect for arms: HMD orientation lacks a neutral calibration

**Evidence and arithmetic**

`StageToGameQuat` is the axis conversion (`src/game/ProxyInput.cpp:360-366`). It is conjugated into `hmdBody` at `459-467` and `609-615`, then passed straight to `ApplyHeadRotation` at `src/game/ProxyRenderer.cpp:412-416`. That function treats its argument as an active rotation to distribute over the neck (`src/game/ProxyPose.cpp:1001-1048`).

Evaluating those exact formulas with an identity stage HMD and zero body yaw gives:

```text
qA = (-0.5, 0.5, 0.5, -0.5)       // q and -q are equivalent
requested yaw = -90 degrees after the code's wrapping
requested swing = 90 degrees
applied after current clamps = -70 degree yaw / 50 degree swing
```

No game run is needed to see that a neutral HMD does not produce neutral head motion. The missing operation is `qHmdBody * inverse(qHmdBody_at_calibration)`, analogous to the missing hand mount.

**Distinguishing check**

Log `headRequestedYaw/Swing`, `headAppliedYaw/Swing`, and `headClamped` before moving from the neutral calibration pose. They must be `0/0/0/0` within tolerance. A/B with the head call disabled; if the shoulder cap/neck silhouette cleans up but the arm joints are unchanged, the two issues have been correctly separated.

### 6) Medium-high: shoulder position is an assumption, not a calibrated input

**Evidence**

The body origin is formed by mapping the asset’s rest head joint exactly onto the eye anchor (`src/game/ProxyInput.cpp:568-584`). The arm shoulder is then simply `pose.Position(upper)` (`src/game/ProxyPose.cpp:868`). There is no shoulder calibration or per-user correction in `UpdateSkinnedPose`.

The documented rest offsets are useful initial values:

```text
head = (7.196, -0.030, 165.871) cm
left shoulder  = (-1.572, 18.195, 147.017) cm
right shoulder = (-1.572,-18.195, 147.017) cm
left head->shoulder  = (-8.768, 18.225,-18.854) cm
right head->shoulder = (-8.768,-18.165,-18.854) cm
```

However, the design also says the camera/eye and head joint are normally 6–14 cm apart (`docs/IK-BODY-DESIGN.md:69-72`, `864-872`). Aligning them exactly can shift the whole shoulder girdle by that unknown eye-to-head offset. **Inference:** a fixed offset is more likely than a wrong rest skeleton if reach errors are similar on both sides.

**Distinguishing check**

Use the controller-on-shoulder calibration in §4.2 and log raw/projected shoulder residual and clavicle correction. If both arms need the same constant correction, calibrate the shoulder/eye mount; do not compensate with pole angles, wrist offsets, or arm stretching.

### 7) Medium-low: target registration and side labels are under-tested, despite sound basic conversion

**Evidence**

The position self-test proves that a 30 cm stage-right offset remains 30 cm in body space, but not its body-space direction or orientation (`src/game/ProxyInput.cpp:994-1005`). `docs/BONE-MAP.md:187-189` still calls for the semantic left/right ear test.

**Distinguishing check**

For every latched frame, verify both pose round-trips:

```text
pWorld_roundtrip = pBody * bodyToWorld
error = |pWorld_roundtrip - gripWorld.position| < 0.01 cm
qWorld_roundtrip = qBodyToWorld * qGripBody
orientation error < 0.05 degrees
```

Repeat for HMD. Then do the left/right ear test. If these pass, leave `stageToBody` alone while fixing the arm solver. If the round-trip fails, fix registration before touching IK.

### 8) Lower probability until isolated: weights, indices, scale, LBS, and eye handling

- **Weights:** `ProxyBody::Load` copies joints/weights but does not enforce finite values, nonnegative weights, or unit sums (`src/game/ProxyBody.cpp:181-191`). Rest skin identity cannot prove a semantic weight map because every skin matrix is near identity at rest. Add the loader gates and a one-bone influence test before suspecting the asset.
- **Indices:** primary indices are well supported by `docs/BONE-MAP.md`; exact coincident twist members are less certain. Use hierarchy plus single-bone influence tests for helpers, not another global remap.
- **Scale/rest offset:** live 29.18/24.08 cm segment checks and the debug S/E/W coordinates will expose a scale error quickly. Do not add uniform scale to make a hand reach.
- **LBS:** shoulder/elbow collapse at extreme bends is a known limitation (`docs/PROXY-BODY-PLAN.md:753-755`). It can explain residual skin candy-wrapping **after** joint axes and helper twist pass; it cannot explain a wrong joint trajectory.
- **Per-eye/mono:** the shared body pose is structurally correct, but dedupe uses millisecond `tickMs` (`src/game/ProxyRenderer.cpp:402-406`) even though `InputSnapshot.sequence` exists (`src/game/ProxyInput.h:103-106`). Use `sequence` and log a body-pose hash per eye. A same-millisecond skip is a minor stale-pose possibility, not a leading explanation for persistent messy arms.

---

## 3. Stage 0 — obtain a trustworthy picture in one diagnostic pass

### 3.1 Isolate rendering before changing IK

At `src/xr/HeadTracking.cpp:2106-2148`, add a proxy diagnostic branch with three mutually exclusive modes:

```text
proxy_visual=off       current production path
proxy_visual=mesh      skinned proxy only; no legacy arm segments or OBJ body
proxy_visual=skeleton  solved joints/axes/targets only; no skinned proxy or legacy body
```

Do not overload the existing `DebugOverlay()` switch: it currently enables the very geometry that needs to be excluded. Keep the mono `views[1]` path and the two-eye loop unchanged.

At `src/game/ProxyRenderer.cpp:412-435`, for the initial baseline only:

- skip `ApplyHeadRotation`;
- call `SolveArm(..., nullptr)` so the hand remains rest-local to the forearm;
- retain positions, clamps, and all metrics.

Expected result: one stable upper/forearm/hand chain per side, with no arbitrary palm clamp and no neutral neck clamp. This is a diagnostic baseline, not the desired final hand behavior.

### 3.2 Add a world-space skeleton overlay

Implementation points in `src/game/ProxyRenderer.cpp`:

- Around `28-67`, add independent debug storage and an upload buffer. Do not resize/reuse the mesh soup buffer.
- Around `104-152`, add a small debug VS/PS with `float3 position` and `float4 color`. A separate `DebugVertex` and PSO avoids changing the validated body vertex layout.
- Around `395-479`, publish one immutable-per-sequence `DebugFrame`; around `481-604`, transform it with the same body basis, eye camera, and projection as the body. Only billboarding of text differs per eye.

Draw, in body centimetres:

| Primitive | Meaning | Style |
|---|---|---|
| `SL/SR` | actual upper-arm head/shoulder | yellow solid sphere, 2 cm radius |
| `EL/ER` | actual forearm head/elbow | orange solid sphere |
| `WL/WR` | actual hand-bone head/wrist | magenta solid sphere |
| `GL/GR` | raw OpenXR grip origin | cyan wire octahedron |
| `TL/TR` | calibrated wrist target | green wire octahedron |
| `S-E-W` | composed skeleton segments | white lines/cylinders |
| `G-T` | grip-to-wrist mount offset | green line |
| upper/fore/hand local axes | `q * +X/+Y/+Z` | red/green/blue, 8 cm |
| `H` and head forward | calibrated HMD/head frame | white, optional after Stage 2 |

Use small 3D line glyphs or 3x5/5x7 bitmap quads for labels; no UI dependency is needed. Labels are essential: the user should be able to report “green TL is 8 cm behind magenta WL” rather than “the arm looks wrong.” Depth may remain disabled **only for this deliberately x-ray skeleton mode**. Mesh mode needs a DSV before aesthetic judgment.

### 3.3 Replace the right-arm-only position log with a complete numeric frame

Replace `src/game/ProxyRenderer.cpp:465-477` with a 1 Hz per-side report (or sequence-stamped CSV when the sweep is active):

```text
vrik: seq=12345 side=L S=(...) E=(...) W=(...) G=(...) T=(...)
      reach=0.05cm target=0.31cm clamp=0.00cm beta=106.2deg drift=0.0001%
      axis=0.01/0.01deg elbowStep=0.04cm rollStep=0.31/0.28deg
      poleLen=0.82 poleFallback=0 wristTarget=1.8deg wristClamp=0
      mount=(...) headClamp=0 poseHash=8f31...
```

Use `snapshot.sequence`, not `tickMs`, for update deduplication at `402-406`. Log the same `poseHash` at each eye draw; it must match while view/projection hashes differ.

---

## 4. Stage 1–3 — a minimal, robust three-point solve

All math below is in **body space: cm, right-handed, +X forward, +Y left, +Z up**. Quaternion multiplication is the repository rule `q1*q2 = apply q2, then q1`. `Rotate(q,v)` is active rotation. Matrices remain row-vector; the basis matrices below are ordinary active 3x3 rotation matrices with basis vectors as columns, matching the existing `FromMat3` convention (`src/game/ProxyPose.cpp:151-193`).

Define:

```text
F = (1,0,0), L = (0,1,0), U = (0,0,1)
O(side) = +L for left, -L for right       // anatomical outward
Angle(q) = 2*acos(clamp(abs(q.w),0,1))
```

### 4.1 Stage 1: derive and validate actual arm-rig frames

Extend `Skeleton::Build` after the arm-length calculation (`src/game/ProxyPose.cpp:658-665`) with an `ArmRig` per side. Keep it with the skeleton, not in renderer globals.

For upper arm and forearm respectively:

```text
aUpperLocal = normalize(bones[fore].restT)   // upper -> elbow in upper-local space
aForeLocal  = normalize(bones[hand].restT)   // elbow -> wrist in forearm-local space
```

This uses the actual local child offsets and avoids assuming +X or +Z is the bone axis.

The export’s +Y may be retained as an initial **hinge hint**, but validate it:

```text
hUpperWorld = Rotate(restWorldQ[upper], (0,1,0))
hForeWorld  = Rotate(restWorldQ[fore],  (0,1,0))
for each bone:
    if |cross(hBoneWorld, restWorldChildPosition-restWorldBonePosition)| / |segment| < 0.20:
        reject that +Y hint; require a measured bent-pose hinge
require angleBetween(hUpperWorld,hForeWorld) < 2 degrees
hWorldRest = normalize(hUpperWorld+hForeWorld)
hUpperLocal = Rotate(conj(restWorldQ[upper]),hWorldRest)
hUpperLocal = project hUpperLocal perpendicular to aUpperLocal, normalize
hForeLocal  = Rotate(conj(restWorldQ[fore]),hWorldRest)
hForeLocal  = project hForeLocal perpendicular to aForeLocal, normalize
```

The independent upper/forearm +Y images must agree before a common rest hinge is used. If +Y is invalid, use the reference port’s bent-pose capture pattern: at a known bent pose, `H = normalize(cross(E-S,W-E))`, then store `conj(qBoneWorld)*H` and `conj(qBoneWorld)*segmentDirection` (`CharacterRig.cpp:1760-1805`). Do not silently substitute an arbitrary perpendicular axis; that merely moves the twist error.

Also validate loader inputs at `src/game/ProxyBody.cpp:181-191`: all weights finite and >=0, each sum within 0.001 of 1, at least one positive influence, and every positive-weight joint <656. Log per-part dominant joint sets for 499/505/513 and mirrors.

**Gate:** rest S/E/W overlay matches the measured positions, helper hierarchy is printed, segment lengths are 29.18/24.08 ±0.05 cm, rest skin <0.01 cm, and no hinge hint is degenerate.

### 4.2 Stage 2a: explicit, fixed shoulder calibration

Do not estimate shoulders from instantaneous HMD pitch/roll and do not run a per-frame clavicle aim. Use the rest shoulder offsets by default, with an optional one-second controller-on-shoulder capture.

For each side, while the user holds the corresponding controller against the acromion:

```text
Gshoulder = median(gripBody.position over ~90 fresh samples)
qGripMean = normalize(sum of hemisphere-aligned grip quaternions over the same samples)
Sdesired  = Gshoulder + Rotate(qGripMean, contactOffsetInGripCm)
C         = RestPosition(clavicle)
Srest     = RestPosition(upper)
r         = |Srest-C|                    // about 13.43 cm, not a tunable arm length
radialResidual = |Sdesired-C| - r
Sprojected = C + r * normalize(Sdesired-C)
correctionDeg = angle(Srest-C, Sprojected-C)
```

`contactOffsetInGripCm` is the measured vector from the controller grip origin to the contact point; zero is allowed for a first diagnostic but must be logged, not presented as anatomically exact.

Accept the capture only when `abs(radialResidual) <= 1.0 cm` and `correctionDeg <= 20°`. Otherwise reject it and keep rest shoulders; a larger residual indicates contact/registration/body-scale mismatch, not something to hide by stretching.

If accepted:

```text
qDeltaWorld = FromTwoVectors(Srest-C, Sprojected-C)
qClavCalWorld = qDeltaWorld * restWorldQ[clavicle]
qClavCalLocal = conj(restWorldQ[parent(clavicle)]) * qClavCalWorld
```

Apply `qClavCalLocal` once every frame after reset and before arm solving. It is fixed thereafter. Compose FK and read `S = pose.Position(upper)`. This preserves all segment lengths and gives a deterministic shoulder. When torso motion is added later, transport the fixed calibration with the torso delta rather than recapturing it every frame.

Log `rawResidualCm`, `radialResidualCm`, `correctionDeg`, and the final `S`. With no capture, the calibration is explicitly `identity/rest`, not an unlogged HMD estimate.

### 4.3 Stage 2b: stable elbow pole with no branch flip

Keep `SolveTwoBone`’s triangle and reach clamps (`src/game/ProxyPose.cpp:802-849`), but move pole selection out of the renderer constant at `src/game/ProxyRenderer.cpp:430-435` into solver state.

A simple deterministic initial hint is:

```text
B(side) = normalize(-0.45*F - 0.75*U + 0.30*O(side))
D = normalize(Tclamped-S)
Bperp = B - D*dot(B,D)
```

If this is the first valid frame and `|Bperp| > 1e-3`, use `P = normalize(Bperp)`; otherwise initialize from projected `O(side)`, then projected `-F`. On subsequent frames:

```text
PprevPerp = Pprevious - D*dot(Pprevious,D)
if |Bperp| > 1e-3:
    Pcandidate = normalize(Bperp)
    if dot(Pcandidate, normalize(PprevPerp)) < 0:
        Pcandidate = -Pcandidate       // continuity, not a new anatomical branch
else:
    Pcandidate = normalize(PprevPerp)  // hold through the projection singularity

angle = angleBetween(Pcandidate, normalize(PprevPerp))
alpha = 1-exp(-dt/0.060)
alpha = min(alpha, (540deg/s * dt)/max(angle,epsilon))
P = normalize(PprevPerp + alpha*(Pcandidate-PprevPerp))
P = normalize(P - D*dot(P,D))
```

If both references are degenerate, use projected `O(side)`, then projected `-F`; never call `Normalize` on zero and hope its default is meaningful. Reset history on calibration change or after the 250 ms tracking-hold window. At `h < 0.5 cm` (near straight), freeze pole/roll updates; elbow-circle position is almost irrelevant there and should not drive a twist pop.

This is deliberately close to the useful part of the reference’s anti-teleport policy (`CharacterRig.cpp:2156-2204`) while preserving a pure anatomical hint and using history only for sign continuity/rate limiting. Do not couple wrist roll to elbow position; the reference explicitly disables that feedback at `1921-1927`.

### 4.4 Stage 2c: absolute anatomical bone rotations, replacing `MatchArmBone`

Replace the current-normal sign heuristic at `src/game/ProxyPose.cpp:195-220` and its calls at `918-931` with an absolute two-axis basis. This is the sound, small idea in `CharacterRig.cpp:1335-1345`, adapted to `ProxyPose` conventions.

For any unit primary axis `a` and hinge hint `h`:

```text
X = normalize(a)
Y = normalize(h - X*dot(h,X))
Z = cross(X,Y)
Basis(a,h) = Columns(X,Y,Z)             // determinant +1
```

At runtime:

```text
yUpper = normalize(E-S)
yFore  = normalize(Tclamped-E)
if arm is not near straight:
    H = normalize(cross(yUpper,yFore))
else:
    H = normalize(cross(P,D))            // same branch as cross(yUpper,-P)
```

The near-extension formula follows the reference’s hinge construction (`CharacterRig.cpp:2223-2234`) and the elbow equation `E=S+D*along+P*h`.

Then:

```text
Rupper = Basis(yUpper,H) * transpose(Basis(aUpperLocal,hUpperLocal))
Rfore  = Basis(yFore, H) * transpose(Basis(aForeLocal, hForeLocal))
qUpperWorld = normalize(FromMat3(Rupper))
qForeWorld  = normalize(FromMat3(Rfore))
qUpperLocal = normalize(conj(qClavicleWorldNew) * qUpperWorld)
qForeLocal  = normalize(conj(qUpperWorld) * qForeWorld)
```

There is no `dot(nCurrent,nDesired)` branch and no dependence on last frame’s skin roll. Set the hand target only after these two rotations and a compose. Keep local rest translations/scales untouched.

For the first robust version, do not add clavicle reach assist, arm stretching, weapon grips, or wrist-to-elbow coupling. Those are later features, not prerequisites for clean data.

### 4.5 Stage 2d: make the HMD a calibrated head input

Capture the neutral HMD orientation `qHmd0Body` at the same calibration event. Every frame compute:

```text
qMotion = normalize(qHmdBody * conj(qHmd0Body))
qHeadTarget = qMotion * restWorldQ[head]
```

At calibration `qMotion = identity`, so the existing head-ladder function receives no artificial axis-conversion rotation. For the minimal no-spine solve, the existing `ApplyHeadRotation` can be retained but its argument must be `qMotion`, and it should be renamed `ApplyHeadMotion` to prevent recurrence (`src/game/ProxyPose.h:226-230`, `src/game/ProxyRenderer.cpp:412-416`).

When spine motion is added, change the interface to accept the **absolute `qHeadTarget` and updated chest frame**, and clamp relative to that chest as specified in `docs/IK-BODY-DESIGN.md:807-850`; do not keep accumulating a delta onto an already posed base.

**Three-point solve gate:** with torso/legs still fixed, HMD head motion is neutral at calibration, both grips drive reachable wrists to numeric tolerance, and a full target sweep has no positional or roll flips. Only then restore skin for evaluation.

### 4.6 Stage 3: calibrated controller -> wrist -> hand mapping

At a comfortable calibration pose, after the arm solve is trusted, capture for each side:

```text
pGrip0, qGrip0 = measured grip in body space
pWrist0       = desired/solved hand-bone head in body space
qHand0        = desired hand-bone world rotation in body space

wristInGripCm = Rotate(conj(qGrip0), pWrist0-pGrip0)   // cm, grip-local
gripToHand    = normalize(conj(qGrip0) * qHand0)
```

Every frame:

```text
pWristTarget = pGripBody + Rotate(qGripBody, wristInGripCm)
qHandTarget  = normalize(qGripBody * gripToHand)
```

`qHandTarget`, never raw `qGripBody`, is the new `handWorld` argument. Rename it `handTargetBody` in `src/game/ProxyPose.h:202-209` so its semantics are explicit. The reference likewise applies a constant per-hand correction on the right of the mapped controller quaternion (`CharacterRig.cpp:2504-2559`). For a future anatomical palm frame, measure finger direction, index-to-little direction, and palm normal from the asset rather than guessing; `GraspPose.cpp:525-560` is a useful example.

Initially disable the generic 60° cone at `src/game/ProxyPose.cpp:933-945`. The reference leaves its anatomical wrist range off by default because the solved forearm is inferred, not tracked (`CharacterRig.cpp:1492-1504`). If a limit is required, use swing/twist about the actual forearm axis and report the exact residual:

```text
qRel = normalize(conj(qForeWorld) * qHandTarget)
qStraight = bones[hand].restQ
D = normalize(qRel * conj(qStraight))        // identity at straight wrist
axis = normalize(bones[hand].restT)           // forearm -> wrist in forearm-local
// D = swing * twist; twist is about axis.
// Clamp swing only at first; allow anatomical pronation/supination.
qRelLimited = (swingLimited * twist) * qStraight
qHandActualTarget = qForeWorld * qRelLimited
```

Do not report orientation error as a solver failure when a documented limit intentionally engages; log both `rawOrientationError` and `limitDelta`.

### 4.7 Stage 3b: distribute twist before judging the skin

After primary wrist orientation passes with the skin hidden:

1. Extract the signed wrist twist `tau` about `axis` from `D`.
2. Apply a bounded share to the forearm about its world segment direction, e.g. `clamp(0.25*tau,-45°,+45°)`, as in `CharacterRig.cpp:2280-2310`. Rotation about the segment axis leaves elbow/wrist positions and lengths unchanged.
3. Recompute hand-local rotation against the updated forearm so the calibrated hand target remains correct.
4. Build an explicit helper table from hierarchy and mesh influences. For each validated forearm twist helper, apply the residual hand twist in a measured fraction. The reference uses three forearm helpers at 20/40/60% in one path and rest-length fractions in another (`CharacterRig.cpp:1254-1282`; `Fbt/Game/Body.cpp:352-380`). Tsushima’s zero-length coincident helpers cannot be assigned fractions from position alone; use the exported hierarchy/weights and a single-bone influence test.
5. Leave fingers rest-local relative to the hand for this pass. Finger/grasp solving is separate work.

Expected result: palm and forearm twist become measurable, without rotating the elbow target or moving the wrist head. If the joint overlay is right but the mesh still collapses at extreme bends, then evaluate dual-quaternion skinning or weight smoothing as a separate deformation task.

---

## 5. Module shape and migration (only the orchestration needs a rewrite)

A full engine rewrite is not warranted. Add a small standalone `ProxyVrik.{h,cpp}` and keep `ProxyPose` as the math/pose backend.

```cpp
namespace tsv::vrik {

struct TrackedPose {                 // body cm, OpenXR device frame where noted
    proxypose::Vec3 p;
    proxypose::Quat q;
    bool valid = false;
};

struct Input {
    uint32_t sequence = 0;
    float dt = 0.0f;
    TrackedPose hmd;
    TrackedPose grip[2];              // already mapped by ProxyInput; no atomics here
};

struct Calibration {
    bool valid = false;
    proxypose::Quat hmd0;
    proxypose::Vec3 wristInGripCm[2];
    proxypose::Quat gripToHand[2];
    proxypose::Quat clavicleLocal[2]; // fixed; identity/rest when not recalibrated
};

struct ArmDebug {
    proxypose::Vec3 S, E, W, G, T;
    proxypose::Quat qUpper, qFore, qHand;
    float reachErrorCm, targetErrorCm, clampCm, betaDeg;
    float lengthDriftPct, upperAxisErrorDeg, forearmAxisErrorDeg;
    float elbowStepCm, upperRollStepDeg, foreRollStepDeg;
    float wristTargetErrorDeg, wristLimitDeg;
    uint32_t poleFallbackCount;
};

struct Report {
    uint32_t sequence = 0;
    ArmDebug arm[2];
    float headRequestedYawDeg, headRequestedSwingDeg;
    bool headClamped = false;
    uint32_t nanCount = 0;
};

bool Calibrate(const proxypose::Skeleton&, const Input& neutral,
               Calibration* out, std::string* error);
bool SolveThreePoint(const proxypose::Skeleton&, const Calibration&,
                     const Input&, proxypose::Pose&, Report& out);

} // namespace tsv::vrik
```

**Invariants**

- All positions entering this module are body centimetres; all orientations are active `(x,y,z,w)` quats. No renderer-only metre conversion enters the solver.
- One solve per `sequence`; no per-eye solve and no XR/camera atomics read inside it.
- Raw grip orientation is never used as hand-bone orientation without `gripToHand`.
- Root/hips/legs and all local rest translations/scales stay fixed in Stages 0–3. No stretch.
- Clavicle calibration is fixed within a session; there is no per-frame shoulder feedback loop.
- A failed solve leaves the previous good report/pose for at most 250 ms, then fades/hides that arm; it never exposes a one-frame T-pose.
- Every target and composed result is finite. A non-finite result disables the offending side and logs the input sequence.

**Migration order**

1. Add `DebugFrame`, overlay, numeric metrics, proxy-only modes, and sequence dedupe without changing the default mono math path.
2. Add `ArmRig` extraction/validation and deterministic sweep tests. Run the old and new solvers side by side offline; compare positions and roll steps.
3. Route `UpdateSkinnedPose` through `SolveThreePoint` behind a `proxy_vrik2` flag. Keep the old mono path as an immediate rollback and compare `poseHash`/metrics on identical recorded inputs.
4. Enable fixed shoulder calibration, then stable pole/basis, then calibrated hand mount, then helper twist. Each has an independent gate.
5. Restore calibrated head motion. Add torso yaw only after arms and hands pass. Legs come last.
6. Remove the old renderer pole and direct-grip `handWorld` call after parity evidence exists. Retain `SolveTwoBone`, `Skeleton`, `Pose`, `BuildSkin`, and `SkinMesh`.

**Discard or quarantine**

- `MatchArmBone`’s current-normal sign heuristic for the runtime arm path.
- The renderer-owned fixed pole.
- Raw `gripBody.orientation -> handWorld` semantics and the default scalar 60° wrist cone.
- Uncalibrated `hmdBody -> ApplyHeadRotation` wiring.
- Simultaneous legacy/static/proxy arm rendering as a diagnostic view.
- The reference port’s weapon-specific stretching, hand pins, grip physics, and large policy surface. They are not needed for the three-point proxy and would obscure the measurements.

### Torso and legs after the arm gates

- **Torso:** preserve the now-working world anchor. Use HMD heading relative to its calibrated neutral for at most ±30° distributed spine yaw, low-passed; do not feed HMD pitch/roll into the pelvis. Recompute FK after torso changes and before arms, matching the reference’s body-then-arm ordering (`Fbt/Game/Body.cpp:179-241`, `279-280`).
- **Head:** use absolute calibrated head target relative to the updated chest. Neutral `headClamped` must remain zero.
- **Legs:** keep rest legs during upper-body validation. With only three points, the first defensible leg feature is a bounded vertical hip/crouch estimate with planted feet and two-bone knees; side/step locomotion needs a game root/animation feed or additional trackers. Do not infer expressive walking from HMD + grips and call it measured data.
- **Rendering:** add a swapchain-sized depth texture/DSV and bind it for the proxy pass before judging clothing, palms, or self-occlusion. The current `OMSetRenderTargets(..., nullptr)` call site is `src/xr/HeadTracking.cpp:2094`; proxy PSO depth is disabled at `src/game/ProxyRenderer.cpp:330`. Keep x-ray skeleton mode as a separate intentional exception.

---

## 6. Acceptance checks that produce evidence

### 6.1 Continuous numeric gates

| Check | Formula / evidence | Gate |
|---|---|---|
| Rest asset | max rest-skin displacement | <0.01 cm; NaN=0 |
| Weights | finite, nonnegative, sum per vertex | sum within 0.001 of 1; no bad joint |
| Segment lengths | composed upper/forearm vs rest | drift <0.1%; no runtime stretch |
| Transform round-trip | body->world vs published world position | <0.01 cm; orientation <0.05° |
| Shoulder calibration | radial residual and clavicle correction | accepted only if radial <=1 cm, correction <=20° |
| Reach residual | `|W-Tclamped|` | <0.01 cm on valid deterministic cases |
| Target residual | `|W-T|`, reachable | <0.05 cm offline; p95 <1 cm live |
| Axis residuals | solved segment vs analytic segment | each <0.5° |
| Elbow bounds | interior beta | 8° <= beta <=172°, NaN=0 |
| Elbow continuity | `|E[n]-E[n-1]|`, fixed 1/90 s sweep | <2 cm/step outside an explicitly logged tracking reset |
| Roll continuity | world quat angular step with fixed wrist target | <15°/step; no 180° branch changes |
| Hand orientation | angle between actual and calibrated hand target | <2° offline; <5° live when no limit engages |
| Mount delta | measured vs predicted wrist offset arc | <0.05 cm offline; <1 cm live |
| Head neutral | request/applied yaw/swing/clamped | 0/0/0/false within 0.1° |
| Helper twist | actual vs requested per-helper angle | <2°; wrist head movement <0.01 cm |
| Eye consistency | solved body/pose hash for same sequence | identical both eyes; viewProj may differ |
| Timing/freshness | one solve per sequence, no same-ms ambiguity | sequence increments once; no per-eye re-solve |

A tracking clamp is not silently counted as success: report `clampCm` and `limitDelta` next to the raw errors.

### 6.2 Deterministic scripted arm sweep

Add a self-test/sweep mode that bypasses live grips and calls the same solver at `dt=1/90`. For each side use its composed `S`, outward `O`, and interpolate between these targets with `smoothstep(u)=u*u*(3-2*u)` over two seconds per segment:

```text
P0 = S + (30,0,2) - 12*O       // comfortable neutral, mirroring current tests
P1 = S + (40,0,35)             // raised forward reach
P2 = S + (40,0,-35)            // lowered forward reach
P3 = S + (0,0,-10) + 40*O      // outward
P4 = S + (25,0,-5) - 35*O      // cross-body
P5 = S + (15,0,0)              // folded but above minimum reach
P6 = S + (58,0,0)              // unreachable: must clamp, never stretch
P7 = P0
```

Then add an adversarial pole crossing. With `B` from §4.3 and unit `A` perpendicular to it:

```text
D(u) = normalize(B + 0.20*sin(pi*u)*A),  u=0..1 over four seconds
T(u) = S + 40*D(u)
```

Finally hold `T=P0` for four seconds and sweep only calibrated hand roll at 90°/s. Run both sides, forward and backward, and once with the old solver as a control. Emit sequence-stamped values every step and a final p50/p95/max report. The acceptance thresholds are in §6.1; no screenshot judgment is needed to reject a flip.

### 6.3 User-run live script after the deterministic pass

1. **Neutral:** capture calibration, remain still for 2 s. Report `headClamp=0`, no unexpected wrist clamp, S/E/W/G/T values, and left/right labels.
2. **Ten-centimetre translation:** move one controller exactly 10 cm in each stage axis while keeping the other still. The green target and magenta wrist must move 10 ±1 cm in the corresponding direction; the other shoulder/root must not move.
3. **Left/right ear:** touch each ear with the corresponding controller. No crossing is allowed; if crossed, change only the side configuration.
4. **Reach/fold:** reproduce the P1–P6 shapes slowly. Report maximum elbow step and clamp values; a reachable hand must not detach, an unreachable hand must not stretch.
5. **Wrist axis:** keep the green target fixed and pronate/supinate about the forearm. Palm target error <5°, helper angles follow their calibrated fractions, elbow position changes <1 mm.
6. **Head-only turn:** keep controllers fixed in the room. Body root and solved arm targets must not acquire a second yaw; only the calibrated head/neck report changes.
7. **Mono/stereo:** run the same recorded input through mono and both eyes. Body pose hashes match per sequence, and no extra legacy/static arm is visible.

---

## 7. Top five immediate changes for one implementation pass

1. **Add `mesh` / `skeleton` proxy-only modes and suppress legacy arm/OBJ draws whenever proxy diagnostics are active.**  
   Files: `src/xr/HeadTracking.cpp:2106-2148`, `src/game/ProxyRenderer.cpp:594-604`.  
   **Expected visible result:** exactly one arm representation; the skeleton view is readable instead of a pile of surfaces.

2. **Publish the S/E/W/G/T skeleton overlay and full both-arm metrics; switch dedupe to `sequence`. Temporarily disable the uncalibrated head and `handWorld` consumers in this baseline.**  
   Files: `src/game/ProxyRenderer.cpp:395-479`, `481-604`; `src/game/ProxyPose.cpp:933-945`.  
   **Expected visible result:** labelled shoulder/elbow/wrist and raw/target points, rigid hands following forearms, no neutral neck clamp, and numbers that locate every remaining error.

3. **Replace `MatchArmBone` with validated local segment/hinge bases and add the continuous, rate-limited pole.**  
   Files: `src/game/ProxyPose.cpp:195-220`, `658-665`, `802-969`; remove the fixed pole at `src/game/ProxyRenderer.cpp:430-435`.  
   **Expected visible result:** elbows remain on one branch through vertical, cross-body, and pole-crossing sweeps; upper/forearm skin no longer snaps 180° while wrist positions stay fixed.

4. **Add fixed shoulder and grip-mount calibration, then consume `pWristTarget/qHandTarget` instead of raw grip pose.**  
   Files: new `src/game/ProxyVrik.*`; integration at `src/game/ProxyRenderer.cpp:410-439`; API clarification at `src/game/ProxyPose.h:202-209`.  
   **Expected visible result:** green target sits at the anatomical wrist, palms follow controller rotation in the correct frame, and neutral no longer spends the 60° clamp compensating for axis conversion.

5. **Add the validated twist-helper pass and the continuous acceptance sweep before re-enabling full-skin aesthetic review.**  
   Files: `src/game/ProxyPose.cpp:918-969`, `src/game/ProxyBody.cpp:181-191`; helper evidence from `docs/BONE-MAP.md:174-186`; tests alongside `RunSelfTest` at `1063-1477`.  
   **Expected visible result:** wrist roll propagates smoothly through the forearm instead of shearing only at the hand, and every remaining visual defect has a numeric owner (solver, mount, helper deformation, or rendering/depth).

After these five, add self-depth and only then tune clothing weights, hand shapes, fingers, torso, and legs. The key decision rule is: **if S/E/W/T and their axes are correct, do not change IK to fix a skin or rendering defect; if they are wrong, do not hide the error with mesh tuning.**

---

## Reference patterns worth reusing (not wholesale porting)

- Absolute primary+hinge basis: `CharacterRig.cpp:1335-1345`.
- Rig-axis capture from a genuinely bent pose: `1760-1805`.
- Avoid current-pose feedback and wrist-to-elbow coupling: `1921-1927`.
- Temporal pole rate limiting: `2156-2204`.
- Near-straight hinge branch: `2223-2234`.
- Bounded upper-arm roll and forearm pronation share: `2237-2272`, `2280-2310`.
- Per-hand constant correction on the mapped controller quaternion: `2504-2559`.
- Body FK updated before arm solving: `Fbt/Game/Body.cpp:179-241`, `279-280`.
- Explicit twist-helper deformation and numeric elbow/wrist diagnostics: `Fbt/Game/Body.cpp:352-397`.
- Palm frame measured from finger geometry rather than assumed axes: `GraspPose.cpp:525-560`.
- Hand aim kept separate from solved pin, with dedicated shoulder/elbow debug outputs: `CharacterRig.cpp:577-584`, `2370-2381`; final solve call sites in `Hooks/AnimPose.cpp:1673-1708`, `2101-2129`.

These are useful precisely because they make coordinate frames and diagnostics explicit. The port’s accumulated combat/weapon heuristics are not a substitute for validating Tsushima’s much smaller proxy solve.
