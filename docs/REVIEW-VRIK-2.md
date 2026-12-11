# VRIK review 2 — yaw-dependent hand intrusion

> **Status (2026-12-10):** Historical code review of 2026-11-27 (the proxy body era). The mod now poses the game's own Jin.

Date: 2026-11-27  
Scope: read-only review of `2491540` (clean checkout) plus an independent scalar reproduction of the transform algebra. No game source, assets, configuration, or runtime state was changed. No new headset run was performed.

**Evidence labels:** **Confirmed** means established by the cited code or by algebra below. **Inference** means the proposed explanation of the headset symptom still needs the listed live check.

## Executive verdict

The arm solver is not the first place to change. The input and renderer currently use **two different body-to-stage placements**:

- IK uses a stage registration built around the **frozen** HMD origin, with registration yaw `qStage` in the rotation but **not** in the registration translation (`src/game/ProxyInput.cpp:666-687`).
- Rendering uses the **live** HMD origin and maps the feet offset through the unregistered axis permutation, while its basis does undo registration (`src/game/ProxyInput.cpp:899-954`; consumed at `src/xr/HeadTracking.cpp:2140-2149` and `src/game/ProxyRenderer.cpp:923-997`).

That is a confirmed split-frame defect. It produces a yaw-dependent rendered-hand error and a yaw-rotating HMD/body offset. It can explain a band of torso yaw in which the hands enter the torso. **Inference:** it is the leading cause of the reported headset failure; the round-trip logs in §5 will confirm or reject that attribution.

The minimal correction is **not** to rotate `gripBody` by the torso delta. Keep the controllers authoritative, make the current live-HMD body-placement policy explicit in `stageToWorld`, and derive the renderer's body transform as the exact inverse of `stageToBody`. Keep the shoulder reweight and two-bone solver unchanged.

Ranked actions:

1. **Unify the IK and render transforms; fix the registration pivot.** This is the concrete primary fix (§3).
2. **Add nonzero-registration/nonzero-horizontal-HMD round-trip tests and per-sequence diagnostics.** Existing tests miss both defects (§5).
3. **Do not co-rotate physical hand targets with torso yaw.** After the frame fix, distinguish a head-only turn from whole-body co-rotation; only the remaining dead-zone/lag issue should influence yaw policy (§4).
4. **Leave torso collision disabled for this fix.** If later needed, use a chest-centred ellipsoid as a separate, measured penetration feature, not as transform repair (§4.4).
5. **Preserve `RetargetShoulderWeights`, pole continuity, `SolveTwoBone`, and `SolveArm`.** None contains the torso-yaw placement error (`src/game/ProxyRenderer.cpp:680-727,793-876`; `src/game/ProxyPose.cpp:802-970`).

---

## 1. Transform audit — confirmed defects

### 1.1 Conventions

All positions below are **row vectors in centimetres**, composed left-to-right. Body/game axes are `+X` forward, `+Y` left, `+Z` up.

Define:

```text
A       fixed stage-axis -> game-axis map: [x,y,z] A = [-z,-x,y]
Z(θ)    positive body/game yaw about +Z: [1,0,0] Z(θ) = [cosθ,sinθ,0]
ψ       calibrated stage-registration yaw
C       A Z(ψ)                         // row-vector equivalent of qStage
H0      frozen HMD stage position captured for registration
H       live HMD stage position
E       current game eye anchor
h       proxy rest-head position (about [7.196,-0.030,165.871])
θ       current body yaw, including the single asset offset
O       E - h Z(θ)                     // feet-origin body translation
B       body -> game: pW = pB Z(θ) + O
```

These definitions match `StageDirectionToGame`, `QuatFromAxisAngle`, `MatFromQuatTranslation`, and the row-vector transforms (`src/game/ProxyInput.cpp:241-312,589-597,649-686`). The feet-origin/rest-head convention is also explicit at `src/game/ProxyInput.h:13-16,95-100`.

### 1.2 Defect A: registration yaw is omitted from the registration translation

Current code computes:

```text
t  = E - H0 A                       // ProxyInput.cpp:677-681
M0 = [C,t]                          // stage -> game, ProxyInput.cpp:682-687
K  = M0 inverse(B)                  // stageToBody
```

But the comment says the current/registered HMD maps to the eye anchor (`src/game/ProxyInput.cpp:666-670`). With a nonzero horizontal HMD position and nonzero `ψ`, it does not:

```text
H0 M0 = E + H0(C-A)
```

At registration (`H=H0`), the resulting HMD position in body space is:

```text
hmdBody = h + H0(C-A) Z(-θ)         // should be h
```

The error has constant magnitude but its body-space direction rotates with `θ`. The shoulders remain at their rest-body locations, so the whole HMD/controller cluster can swing relative to the torso as the torso yaws.

The existing self-test does not catch this: its HMD stage position has only a vertical component (`src/game/ProxyInput.cpp:1038-1046`), which is invariant under registration yaw. Its grip check then checks only head-to-grip **distance** (`1080-1091`), which cancels a shared translation error.

This omission was introduced when `qStage` replaced `qA` in the matrix rotation without also replacing the `StageDirectionToGame(hmdOrigin)` translation term (commit `a08439f`; current `src/game/ProxyInput.cpp:677-687`).

### 1.3 Defect B: render placement is not the inverse of `stageToBody`

Current renderer placement, before its final centimetre-to-metre conversion, is equivalent to:

```text
a = H + (-h Z(θ)) A^-1              // BodyOriginStage, ProxyInput.cpp:899-921
renderer basis = Z(θ) C^-1          // BodyBasisStage, 924-954
```

The basis is consistent with registration, but the origin uses live `H` and `A^-1`, while IK uses frozen `H0` and `C`. Therefore the renderer is not applying `inverse(stageToBody)`.

For a raw stage grip `G`, assume for this isolation calculation that IK reaches its target exactly. The final rendered point is `G + r`, where:

```text
r = a + (t-O) C^-1
  = H - H0 A C^-1 + h Z(θ)(C^-1-A^-1)
```

This gives two concrete error terms:

1. `H - H0 A C^-1`: registration-pivot error plus, after `a81c6e1`, live/frozen room-translation disagreement.
2. `h Z(θ)(C^-1-A^-1)`: a **yaw-dependent rendered offset** whenever `ψ != 0`.

At `ψ=0`, the second term vanishes and the residual reduces to `H-H0`: physical room translation is applied once by the raw grip and again by the live render root. At nonzero `ψ`, the second term changes direction with torso yaw even when the user does not translate.

### 1.4 Independent numeric reproduction

I evaluated the formulas above directly, without game code or assets. Parameters:

```text
ψ = 75 degrees
H0 = (20,165.871,-30) cm             // nonzero horizontal component
h  = (7.196,-0.030,165.871) cm
G  = (35,130,-5) cm
room case: H-H0 = (10,0,5) cm
θ = 0,40,110 degrees
```

| θ | Current rendered-target error, no room move | Current rendered-target error, room case | Corrected single-transform error |
|---:|---:|---:|---:|
| 0° | 36.906 cm | 31.315 cm | 0.000000 cm |
| 40° | 42.246 cm | 37.185 cm | 0.000000 cm |
| 110° | 51.203 cm | 44.923 cm | 0.000000 cm |

In the room case, current `|hmdBody-h|` was **36.789 cm**; the corrected formula gave zero to printed precision. These are mathematical reproduction results, not measured headset logs, but they prove that the current code is red-capable on the reported class of failure.

---

## 2. What the torso yaw itself does — and what it does not do

`stageToBody` legitimately contains the inverse body yaw. With a coherent transform, a stationary stage grip changes body coordinates when the torso rotates. That is required to keep the rendered hand on the stationary controller.

Using the corrected live-HMD placement from §3:

```text
M(pS)  = pS C + E-H C
B(pB)  = pB Z(θ) + E-h Z(θ)
K      = M inverse(B)

Gbody  = G K
       = h + (G-H) C Z(-θ)
hmdBody= H K = h
bodyToStage = inverse(K)
Gbody bodyToStage = G                 // exact, for every θ and ψ
```

Thus:

- **Head-only turn, grips fixed in the room:** `Gbody` sweeps by `Z(-θ)` while the torso moves. The rendered grip must remain at `G`. If the torso intersects it, the torso moved into a correctly tracked hand; co-rotating the hand would be the wrong repair.
- **Whole-body co-rotation:** if HMD heading and grips rotate together and `θ` follows that same heading instantly, `Gbody` stays fixed. This is the useful test for an extra/missing yaw or wrong sign.

### The dead zone creates a real, separate lag

Let `φ` be physical HMD heading in game space and `λ=wrap(φ-θ)`. If the grips co-rotate with the HMD around the HMD, then:

```text
Gbody(φ,θ) = h + v0 C Z(φ-θ) = h + v0 C Z(λ)
```

So a whole-body turn with the current dead zone/low-pass can rotate body-relative hand targets by the residual `λ`. The 25° dead zone deliberately permits `|λ|` up to 25° after settling; the 0.30 s filter adds transient lag (`src/game/ProxyInput.h:49-57`; `src/game/ProxyInput.cpp:599-647`).

**Inference:** if the user's reproduction is a whole-body turn with hands held fixed relative to the body, this lag can still produce an arm sweep **after** the transform defects are fixed. If the reproduction is a head-only turn with stage-fixed controllers, the dead zone instead makes the torso rotate into stationary hands. The two cases must not be conflated.

The raw HMD and grips are consumed in the same `Latch`, so this is not evidence that `gripBody` accidentally uses a stale body matrix. It is intentional temporal filtering of `θ` against current tracked targets. A further possible coherence issue exists because pose solving and render-anchor/basis queries re-read `LatestSnapshot` separately (`src/game/ProxyRenderer.cpp:549-554,923-930`; `src/xr/HeadTracking.cpp:2143`); log their sequence IDs before attributing visual judder to the dead zone.

---

## 3. Minimal primary fix

### Policy choice

Keep the latest requested behaviour: **the proxy root follows the live HMD/room-scale position**. The alternative world-rooted policy is valid too, but the two must not be mixed.

- **Live-HMD policy (selected):** use live `H` in the stage placement and map `H` exactly to `E`; the body follows physical translation.
- **World-rooted alternative:** use frozen `H0 C` in the stage translation and let `hmdBody` move inside a fixed body. Do not use the live render root in this mode.

The current bug is precisely a hybrid: frozen input placement plus live render placement.

### Patch 1 — make stage placement match the selected policy

At `src/game/ProxyInput.cpp:666-687`:

1. Rotate the **live** `raw.hmdStageCm` by `qStage`, not frozen `state.hmdOrigin` by only `StageDirectionToGame`.
2. Set `stageTranslation = eyePosition - hmdLiveGame`.
3. Continue building `stageToWorld` with `qStage` and `stageToBody = stageToWorld * inverse(bodyToWorld)`.

In the notation above, this changes `M0` to:

```text
M(pS) = pS C + E-H C
```

It simultaneously fixes the omitted registration pivot and the live/frozen disagreement. `hmdOrigin` may still be used for registration lifecycle logic, but it must not drive this live-policy transform.

If the team instead selects the world-rooted alternative, the corresponding translation is `E-H0 C`; everything else in this review, especially `bodyToStage=inverse(stageToBody)`, still applies.

### Patch 2 — make rendering consume the exact inverse

Replace the independent origin/basis reconstruction with one body-to-stage transform:

```text
bodyToStage = inverse(stageToBody)    // rigid inverse is sufficient
originStageCm = translation(bodyToStage)
originStageMetres = originStageCm / 100
forward = row 0 of bodyToStage rotation  // image of body +X
left    = row 1 of bodyToStage rotation  // image of body +Y
up      = row 2 of bodyToStage rotation  // image of body +Z
```

Implementation points are `BodyOriginStage` / `BodyBasisStage` (`src/game/ProxyInput.cpp:899-954`) and their consumers (`src/xr/HeadTracking.cpp:2140-2149`; `src/game/ProxyRenderer.cpp:923-997`). A minimal first patch may leave the existing basis function because its algebra is already `Z(θ)C^-1`, but deriving both outputs from the same inverse is safer and removes the duplicated registration sign logic.

Prefer caching that transform alongside the posed soup for `snapshot.sequence`, so both eyes and the solved pose use one coherent frame. At minimum, log `poseSeq`, `originSeq`, and `basisSeq`; they must match.

### Explicit non-changes

- Do **not** add a yaw rotation to `gripWorld` or `gripBody` (`src/game/ProxyInput.cpp:701-732`).
- Do **not** change `SolveTwoBone`, `SolveArm`, bone lengths, reach clamps, or pole continuity.
- Do **not** re-enable clavicle follow or HMD head rotation in this patch (`src/game/ProxyRenderer.cpp:580-590,673-678`).
- Do **not** alter `RetargetShoulderWeights`; retain the verified 78-vertex path and its `shoulder_retarget` log (`src/game/ProxyRenderer.cpp:400-402,793-876`).
- Keep the disabled push-out disabled (`src/game/ProxyRenderer.cpp:652-671`).

---

## 4. Answers to the policy questions

### 4.1 Should grip targets rotate with the torso-yaw delta? **No for physical torso/head yaw**

`stageToBody` already applies `Z(-θ)`, and rendering already applies the inverse `Z(θ)C^-1`. Adding another body-space yaw to make targets “stay attached” breaks the round-trip.

For example, cancelling `Z(-θ)` in the corrected `Gbody` would render the HMD-relative hand vector as:

```text
(G-H) C Z(θ) C^-1
```

instead of the measured `(G-H)`. The hand orbits with torso yaw and leaves the physical controller. That is the double-application to avoid.

For a **virtual snap/stick turn**, rotating the registered stage with the virtual character root can be correct, but it belongs at the stage/root-registration owner, before both body and grips are derived. It is not a post-`gripBody` correction. The design document makes the same physical-versus-virtual distinction (`docs/IK-BODY-DESIGN.md:434-448`).

The Cyberpunk reference likewise builds hand targets in one coherent head/model frame rather than adding a torso-delta correction (`src/Anim/CharacterRig.cpp:2562-2587,2800-2828`), and calls out coherent same-frame transform pairs (`2620-2630`).

### 4.2 Should body yaw come from hands/hips instead of the head? **Root/hips later, not as this patch**

A real root/waist yaw is the clean long-term source for torso orientation:

```text
fHips = horizontal(hipsForwardWorld)
θtarget = atan2(fHips.y,fHips.x)
```

Do not derive yaw directly from instantaneous hand direction: reaching, crossing arms, or dropping one controller would turn the torso and create a feedback loop.

With only HMD + controllers, head-only motion and whole-body rotation cannot be distinguished perfectly from heading alone. If the post-fix co-rotation test still shows unacceptable dead-zone lag, a separate fallback may detect **coherent HMD + both-grip rotation** and follow only that pattern while holding on independent hand motion. That is a new estimator requiring its own tests, not part of this minimal transform fix.

As a cheap diagnostic only, compare the current 25°/0.30 s settings against a smaller dead zone/filter during the scripted whole-body turn. Do not ship a tuning change unless head-only sway and co-rotation lag both have logged acceptance results.

### 4.3 Is the arm solver pushing the hands inward? **No, it is following its input**

`SolveTwoBone` clamps the requested target only for reach/elbow limits (`src/game/ProxyPose.cpp:802-849`), and `SolveArm` rotates the fixed-length chain toward that target (`852-970`). It has no torso-yaw term. The renderer passes `gripBody` directly when no mount is loaded (`src/game/ProxyRenderer.cpp:592-630,722-727`). Therefore the transform/target path must be proven before changing the triangle solve.

### 4.4 Should collision be restored? **Only after round-trip acceptance**

The disabled push-out used a cylinder about body `x=y=0` and `z=92..146` (`src/game/ProxyRenderer.cpp:652-671`). The body origin is at the feet; that origin is correct for asset placement but is **not** a chest centre. Radial projection about it also chose an arbitrary `+Y` direction at the centre and could move a target farther from anatomical reach, making the arm fold/clamp worse.

If penetration remains after transforms and yaw policy pass, add a separate ellipsoid pass before `SolveArm`, centred from posed torso joints, for example:

```text
C = (posedChest.x, posedChest.y, 119 cm)   // only an initial proxy; measure from mesh
radii r = (rx,ry,rz)                       // measured torso radii + skin margin
u = (T-C)/r                                // component-wise
if |u| < 1:
    Tcollision = C + r * (u/|u|)           // cheap normalized-ellipsoid projection
```

For a first uncalibrated shape corresponding roughly to the old vertical span, `C.z=119` and `rz=27` are reasonable test values; lateral/forward radii must be measured rather than hidden as another universal 20 cm constant. At `u=0`, choose a side-aware direction from the shoulder/chest, not hard-coded `+Y`. Log raw target, correction magnitude, and solver clamp; outside targets must remain bit-identical. This changes 1:1 tracking and therefore is not a repair for a faulty transform.

The reference's useful ordering is body FK first, then updated shoulders, then arms (`src/Fbt/Game/Body.cpp:202-241,279-280,313-350`). If collision is added, evaluate its centre from that updated torso FK.

---

## 5. Diagnostics and acceptance gates

### 5.1 Add the failing tests before the fix

Extend the pure `ProxyInput` tests around `src/game/ProxyInput.cpp:995-1178` with fixtures that use:

- nonzero registration, at least `ψ = 75°` and `ψ = -135°`;
- HMD positions with nonzero horizontal components, e.g. `H0=(20,165.871,-30)`;
- `θ = {-180,-110,-40,0,40,110,180}` degrees;
- both `H=H0` and `H-H0=(10,0,5)`;
- asymmetric left/right grips, not only a 30 cm distance check.

For the selected live-HMD policy, assert per case:

| Check | Gate |
|---|---:|
| `|hmdBody-rest.head|` | <0.01 cm |
| `|gripBody*inverse(stageToBody)-rawGripStageCm|` per hand | <0.01 cm |
| Body origin from `inverse(stageToBody)` vs `BodyOriginStage*100` | <0.01 cm |
| Body basis rows vs `inverse(stageToBody)` rotation | angle <0.05° |
| All matrices/targets finite, determinant rotation +1 | required |

The current code should fail the first three on the nonzero fixtures. The basis check is a regression guard (the current basis algebra is already consistent); the existing vertical-HMD/distance-only tests may remain, but they are not sufficient.

### 5.2 One coherent diagnostic line

At 1 Hz normally and every sequence during a scripted sweep, log per hand:

```text
vrikframe seq=N poseSeq=N originSeq=N basisSeq=N side=R
  psi=75.0 phi=112.0 theta=87.0 lambda=25.0 deg
  Hstage=(...) Gstage=(...) hmdErr=0.003cm
  Gbody=(...) Tbody=(...) TstageRound=(...) roundTrip=0.004cm
  Sstage=(...) Wstage=(...) targetErr=0.21cm clamp=0.00cm
  elbowStep=0.04cm drift=0.0001% mount=0 pushout=0
```

`TstageRound` is the actual wrist target, including a valid mount if present, transformed through the same `bodyToStage` used for drawing. With no mount it should equal the raw grip stage position. `Wstage` is the composed wrist after `SolveArm`, transformed by that same matrix. This separates input mapping, solver error, and render error.

### 5.3 Deterministic motion tests

1. **Yaw/registration grid:** run the fixtures in §5.1. All round-trip and HMD-anchor gates must pass before looking at skin.
2. **Head-only turn:** hold both raw stage grips fixed and sweep `θ`. `TstageRound` must remain fixed even though `Gbody` rotates. Reachable `Wstage` must remain on target; a body-relative target sweep here is expected.
3. **Whole-body co-rotation, filter bypassed:** rotate HMD heading and both grips together around the HMD; set `θ=φ` for this math test. `Gbody` must vary <0.01 cm. A doubling rotation indicates an extra yaw; equal-opposite body motion indicates a sign error.
4. **Whole-body co-rotation, real filter:** repeat with the 25° dead zone and 0.30 s filter. Log `λ=wrap(φ-θ)` and verify the body-target angular change equals `λ` within 0.1°. This distinguishes designed lag from another transform defect.
5. **Room translation:** translate HMD and both grips by the same stage delta. Under the selected live-HMD policy, `Gbody` and `hmdBody` must remain fixed and the body stage origin must move by exactly that delta; rendered targets must not acquire a second delta.
6. **Reach sweep:** rerun the existing reachable/unreachable arm targets. Preserve wrist residual <0.05 cm offline when reachable, bone-length drift <0.1%, NaN=0, and no elbow jump >2 cm per 1/90 s step outside a logged tracking reset.

### 5.4 Headset acceptance after numeric green

- Neutral with nonzero logged registration: `hmdErr` and `roundTrip` p95 <0.05 cm; no visible inward pull over the full torso-yaw range.
- Head-only turn with controllers room-fixed: rendered wrists stay with the controllers; any remaining torso/contact issue is logged separately, not “fixed” by rotating targets.
- Slow whole-body turn with hands held in a comfortable neutral shape: no transform residual beyond the explicitly logged dead-zone `λ`; decide from this trace whether yaw-policy work is still needed.
- Take one 0.5 m physical side step: no doubled hand translation and no body/hand split.
- Shoulder regression check: shoulders still follow the torso, arms still track hands, and the init log still reports `shoulder_retarget=78`.
- Both eyes: identical `poseSeq`, body transform, and posed-body hash for a sequence; only view/projection differ.

---

## 6. Required warnings for implementation

1. **Do not double-apply yaw.** `θ` is already in `bodyToWorld`, inverted into `stageToBody`, and applied to rendering through its inverse. `ψ` is a separate stage registration, not another asset/body yaw. Do not compensate with `body_yaw.txt`.
2. **Do not rotate physical grips with the torso.** That attaches the avatar to itself and detaches it from the controllers. Only virtual root/snap-turn policy may rotate the shared stage registration, and it must do so for body and targets together.
3. **Feet origin is not chest origin.** `O=E-hZ(θ)` is a feet placement computed from the rest head. It is not a collision centre or a licence to rotate corrective targets about `(0,0,0)`. Use explicit pivots in every correction.
4. **Do not mix live and frozen HMD policies.** Live `H` in one function and frozen `H0` in another is the current regression. Choose one policy and derive all consumer transforms from it.
5. **A body-relative sweep is not automatically a tracking bug.** With stationary room grips and a rotating torso, it is mathematically required. Accept/reject it using the stage-space round-trip, not by watching body coordinates alone.
6. **Keep head and mount work separate.** Head rotation remains disabled at `src/game/ProxyRenderer.cpp:580-590`; hand-mount capture/consumption must not be changed while isolating this positional yaw defect.

## Bottom line

Fix the shared transform, not the arm anatomy: **live HMD + registered `qStage` translation → `stageToBody`; exact `inverse(stageToBody)` → renderer**. Once `hmdBody=h` and every target round-trips to its raw stage pose across `θ`, any residual intrusion can be assigned cleanly to dead-zone/body-yaw policy or to a separate chest-collision feature. The verified shoulder reweight and existing IK math should remain untouched.
