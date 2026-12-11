# Review: projection layer, proxy world anchor, and body yaw

> **Status (2026-12-10):** Historical code review of 2026-11-27 (the proxy body era). The mod now poses the game's own Jin.

Date: 2026-11-27  
Scope: read-only static review of the current working tree. The only live evidence supplied was the reported headset behaviour and `xr: layer projection (gameplay anchorDist=686678cm)`; no new headset run was performed. **Confirmed** below means directly established by the code. **Inference** means a likely explanation that still needs the stated experiment.

## Executive ranking

1. **The proxy anchor is definitely wrong.** `BodyOriginMetres()` discards `anchor.eye.position` and `anchor.ground`; `HeadTracking.cpp` then adds the current XR eye position. Algebraically, Jin's absolute game position cancels out. This is the primary cause of symptom 2.
2. **The yaw pipeline lacks a calibrated stage-to-game yaw.** The implementation hard-codes only the axis permutation and assumes that stage forward maps to game camera forward. `bodyYawDeg` consistently applies the camera/asset yaw, but it cannot repair that missing registration. This is the primary code-side suspect for symptom 3.
3. **The rectangle log proves requested layer selection, not successful display.** In first-person mode the mod submits one projection layer and no quad. However, `xrEndFrame` and `xrReleaseSwapchainImage` results are discarded. Prove runtime acceptance with a red-left/blue-right, one-projection-layer test before changing body math or FOV. Virtual Desktop Theater/desktop display and a rejected projection frame are the leading runtime-side explanations; identity-pose behaviour is the next A/B.
4. **Mono mode mixes content-eye and display-eye concepts.** Both eyes use the right eye's pose/FOV for the proxy and submitted FOV. That is not a spec reason for a rectangle, but it is wrong for 3D proxy rendering and asymmetric frusta. Do not merely change the proxy to `views[eye]` while retaining the current eye-relative body origin: that would create a different body origin in each eye.

---

## 1. Symptom: gameplay still appears on a floating rectangle

### What the current code proves

- `PanelMode()` always returns false (`src/xr/HeadTracking.cpp:1022-1025`). The inset viewport at `2032-2043` therefore cannot be the active path.
- The non-panel game blit covers the whole eye viewport (`2007-2012`, `2057-2070`). The submitted image rectangle is also the whole swapchain (`2457-2462`).
- `rendered` is computed first (`2433-2436`), and the projection struct is initialized afterward (`2438-2442`). Its lifetime extends through `xrEndFrame`; this is valid.
- In first-person mode, `endInfo.layerCount` is 1 and `endInfo.layers` points only to the projection (`2515-2525`). The quad objects constructed at `2469-2513` are not submitted on that branch. A repository-wide search found no other `xrEndFrame` call in this mod.
- Mono `sourceEye = 1` for both views (`2445-2462`) is legal OpenXR: both views may reference array slice 1. It intentionally produces a mono game image, not a quad.
- An identity position/orientation is a valid `XrPosef`; a projection layer has no quad width/height or screen-distance field. Identity pose does **not**, by definition, turn a projection into a 1.6 m x 0.9 m quad.

Therefore, if the headset genuinely shows a floating rectangle while this branch is accepted, the visible image is not explained by a second mod quad or by projection construction order.

### Ranked hypotheses and discriminating experiments

#### 1.1 High: the requested projection is failing, while an older/desktop image remains visible (inference)

`xrEndFrame(g_session, &endInfo)` ignores its `XrResult` (`2526`). `xrReleaseSwapchainImage` also ignores failure (`2161-2163`). The existing `xr: layer projection` message is emitted by the mode selector (`1065-1070`), before and independently of runtime acceptance.

**Experiment:** capture the result at `2526` and the release result at `2162`; on every mode change log:

```text
xr: submit result=0 layer=projection count=1 views=2 quad=0
    pose/FOV valid=11 rect=2688x2880,2688x2880 slices=1,1
```

Use `Check()` or equivalent numeric logging, and inspect the actual structs with an OpenXR API layer. The reference API layer already records projection/quad counts, poses, FOVs, rectangles and array indices (`cyberpunk-vr-port/tools/xr_probe/layer.cpp:886-982`).

- Non-success, especially layer/pose/swapchain validation errors: this hypothesis is confirmed; debug the dumped values, not Virtual Desktop settings.
- Sixty consecutive `XR_SUCCESS` frames with one two-view projection and zero quads: rejection is ruled out; proceed to 1.2.

#### 1.2 High: the headset is showing Virtual Desktop's desktop/Theater stream rather than this application's immersive output (inference)

This fits “monitor mirror is correct, log selects projection, headset remains a rectangle.” OpenXR has no Theater-mode flag that transforms a valid projection layer into a virtual monitor; Theater would be a different display path or an overlay in front of it.

**Experiment:** run the isolated red/blue projection below, with Virtual Desktop explicitly in its VR/game view rather than desktop/Theater. Close or dismiss Virtual Desktop's desktop overlay. Repeat once with SteamVR as the active OpenXR runtime if available.

- Red/blue becomes full-field only after switching Virtual Desktop out of Theater: confirmed display-mode issue.
- `XR_SUCCESS`, one projection, correct red/blue readback, but still a rectangle in both runtimes: re-check the API-layer capture and whether another application/session owns the visible view.
- `XR_SUCCESS` in VDXR but full-field in SteamVR: evidence for a VDXR path/compatibility issue, not a mod quad.

#### 1.3 Medium-high: identity-pose mono submission is hitting a VDXR quirk and is inconsistent with the 3D proxy (partly confirmed, runtime effect inference)

For mono non-panel submission, both projection poses are forced to identity (`2447-2452`). In contrast, the proxy is rasterized using a located `overlayView.pose` (`2062`, `2096-2118`). The image and the submitted camera label therefore do not describe one coherent 3D render.

Also, mono `sourceEye` selects both the right FOV and right texture slice (`2445-2462`), so the left projection receives the right eye's FOV. This is generally a framing error, not a spec reason for a rectangle.

**Experiment:** run the same red/blue test twice, changing only projection pose/FOV policy:

1. current identity pose and right-eye FOV policy;
2. `views[eye].pose` and `views[eye].fov` for each eye, with full slice `eye`.

If (2) is immersive while (1) remains a rectangle, the identity/right-FOV path is implicated directly. Use the real view path thereafter and fix image-pose ownership rather than treating identity as a universal “disable reprojection” switch.

#### 1.4 Medium-low: malformed runtime values on an unusual view count or FOV (inference)

The frame loop accepts `viewCount > 0` (`2403-2406`, `2433-2436`), but mono rendering and submission index `views[1]` (`2052`, `2062`, `2446-2456`). A one-view result would therefore read an unlocated second view and can produce zero/invalid FOV data. Primary stereo should return two views, so this is not the leading VDXR explanation, but it is an actual missing guard.

**Experiment:** require and log `viewCount == 2` before rendering. For each view, dump the quaternion norm, all four FOV angles, swapchain dimensions and array size. Check finite values and `angleLeft < angleRight`, `angleDown < angleUp`, with physically plausible magnitudes. Also verify both view configurations' recommended dimensions at `1671-1692`.

#### 1.5 Low: the full-screen game blit itself is inset (effectively eliminated by source)

The only inset viewport is under `panel`, and `PanelMode()` is constant false (`1022-1025`, `2019`, `2026-2055`). The supplied monitor mirror also fills the texture. Do not spend the next iteration changing this blit before the projection acceptance test.

### Minimal, unambiguous full-screen projection test

Use a diagnostic build/flag that bypasses **all** game-copy, panel, debug mesh and proxy draws. Acquire/wait once, clear each array slice through its existing full-size RTV, release once, and submit exactly one layer:

```cpp
// Pseudocode for the diagnostic branch; no viewport inset and no other draws.
for (eye = 0; eye < 2; ++eye) {
    bind RTV(imageIndex, eye);
    ClearRenderTargetView(rtv, eye == 0 ? RGBA(1,0,0,1)
                                        : RGBA(0,0,1,1));
}

projection.space = g_space;
projection.viewCount = 2;
for (eye = 0; eye < 2; ++eye) {
    projectionViews[eye].pose = views[eye].pose;  // conformant baseline
    projectionViews[eye].fov  = views[eye].fov;
    projectionViews[eye].subImage.swapchain = g_swapchain;
    projectionViews[eye].subImage.imageRect = fullSwapchainRect;
    projectionViews[eye].subImage.imageArrayIndex = eye;
}
endInfo.layerCount = 1;
endInfo.layers = onePointerTo(projection);
result = xrEndFrame(g_session, &endInfo);  // log this result
```

The existing fallback already has the right basic shape (`2121-2124`), but it is dimmer and only runs when no game frame exists. For the test, force that path for both eyes, use saturated red/blue, force first-person submission, and use the real per-eye pose/FOV baseline above.

**Decision evidence:**

| GPU readback | `xrEndFrame` / API layer | Headset | Conclusion |
|---|---|---|---|
| Not solid red/blue | any | any | D3D render/readback path is still broken; fix that first |
| Solid red/blue | failure | rectangle/black | Projection or swapchain validation/runtime rejection |
| Solid red/blue | success, one projection, zero quads | small rectangle | Theater/other display path, or runtime compatibility; test actual poses and another runtime |
| Solid red/blue | success | full left-red/right-blue field | Projection transport works; reintroduce game copy, then proxy, separately |

A uniform colour intentionally removes camera/FOV content ambiguity. The readback proves what was drawn; the API layer proves what was submitted; the headset proves what was displayed.

---

## 2. Symptom: cyan proxy follows the camera instead of Jin's world position

### Ranked hypotheses and discriminating experiments

#### 2.1 Confirmed primary defect: the renderer throws away the absolute game anchor

`Latch()` computes a seemingly correct game-space body origin:

- `origin = eyePosition - R_body * rest.head` (`src/game/ProxyInput.cpp:500-513`);
- `bodyToWorld` contains that origin (`513-516`).

But `BodyOriginMetres()` returns only `-R_body * rest.head`, converted to stage axes (`742-765`). Its own header explicitly calls it an offset, not an absolute position (`src/game/ProxyInput.h:129-132`). `HeadTracking.cpp` then adds the current XR eye position (`2102-2111`) and passes that to `ProxyRenderer::Draw` (`2113-2118`). The renderer treats it as the body root (`src/game/ProxyRenderer.cpp:531-568`).

In row-vector notation, let:

- `h` be the current XR eye in stage metres;
- `A` map stage coordinates to game axes;
- `E` be `anchor.eye.position` in game cm;
- `r` be `rest.head` in body cm;
- `Z` be the body yaw rotation;
- `O = E - rZ` be `anchor.ground`.

The current stage-to-game mapping is rebuilt as (`ProxyInput.cpp:518-530`):

```text
G(p) = 100 p A + E - 100 h A
```

The rendered body root is (`ProxyInput.cpp:750-765`, `HeadTracking.cpp:2105-2111`):

```text
a = h + 0.01 (-r Z) A^-1
```

and a body vertex `b` is rendered at:

```text
p_stage(b) = h + 0.01 (b - r) Z A^-1
```

**`E` and `O` are absent.** Moving Jin through game space cannot affect this rendered position except through yaw. With the game camera/root stationary, physical HMD translation moves the proxy by exactly the same `Δh`, which is the reported camera attachment.

**Experiment:** at 1 Hz, log `E`, `O`, `h`, and the final `bodyAnchor`. Keep Jin stationary and translate the headset 0.5 m without using locomotion. Current code must show `bodyAnchor` changing by the HMD delta while `E/O` stay fixed. A one-line diagnostic that temporarily holds `bodyAnchor` at a constant stage point should stop the root following the HMD; this is only a discriminator, not the fix.

#### 2.2 Confirmed design defect: stage registration is re-derived from the live HMD every latch

`stageTranslation = eyePosition - hmdGamePosition` and `stageToWorld` are recomputed every snapshot (`ProxyInput.cpp:518-530`). Consequently `stageToBody` is also head-relative every frame. This directly contradicts the project's design: `stageToBody` is a calibration constant and “do not re-derive it from the HMD each frame” (`docs/PROXY-BODY-PLAN.md:495-512`). The preferred root-anchored design is in `docs/IK-BODY-DESIGN.md:362-448`.

Replacing only `BodyOriginMetres()` with an inverse of the **current** `stageToWorld` would therefore not fix the problem; the mapping itself must stop following the live head.

**Experiment:** log the stage-to-world rotation/translation across a physical head move with Jin's root fixed. Correct registration remains unchanged; current translation changes by `-Δh A`.

#### 2.3 Confirmed contributors: camera-driven fallback, left/right head mismatch, and no per-eye proxy camera

- If no fresh camera pose/matrix exists, `AnchorSource::HmdOnly` explicitly derives the anchor from HMD motion (`ProxyInput.cpp:427-457`). The existing `anchor=hmd` log (`811-822`) identifies this mode. It is a debug fallback, not a world root.
- The published XR “head” is left view 0 (`src/xr/HeadTracking.cpp:2407-2428`), while mono proxy rendering uses right view 1 for both eyes (`2062`, `2096-2101`). This mixes head centres separated by roughly one IPD.
- Both eyes currently receive the same right-eye proxy camera, so there is no physical per-eye parallax. That can make even a stage-fixed object feel like an overlay.
- Depth testing is disabled (`src/game/ProxyRenderer.cpp:328-331`) and the proxy is drawn over the copied game image. This cannot cause root translation, but it does cause an overlay appearance and incorrect occlusion.

**Experiments:**

1. Read `anchor=` in `proxyinput: snapshot`; `hmd` or `held=1` means the fallback is active.
2. Log the proxy camera position per eye and the single body root per eye. A correct implementation has two different eye cameras but **one identical body root**.
3. Keep controllers fixed in the room and turn only the head. If root/shoulders rotate, camera-yaw ownership is confirmed (`ProxyInput.cpp:471-498`); low-pass filtering is not a cure.

Do **not** fix the mono camera by simply replacing `overlayView` with `views[eye]` in the existing `bodyAnchor = proxyPosition + bodyOffset` code. That would add the IPD to the body root differently in each eye. Compute one body-to-stage transform and use it for both eyes; only the view matrices differ.

#### 2.4 Important interpretation check: stick locomotion versus physical walking

For correct first-person body rendering, stick locomotion moves Jin and the registered stage together, so the body normally remains beneath the view. “It stays under the camera during game locomotion” alone is not a failing test. The decisive tests are:

- **Physical HMD translation with Jin's game root fixed:** the proxy root must not follow the HMD.
- **Independent game-root movement:** `anchor.ground` must equal Jin's root/ground position in game cm, not merely a constant eye-relative offset.
- **Independent camera boom/head bob:** use the character root where possible, because a camera-derived root inherits camera motion that is not locomotion.

### Correct world-anchoring design in this repository's conventions

The existing renderer interface of “current eye + eye-relative offset” is the wrong abstraction. Publish one calibrated stage-to-game registration and one absolute body-to-game transform; derive body-to-stage from those.

#### Conventions

All points below are row vectors and compose left-to-right (`src/game/ProxyPose.h:10-17`). All matrices in this section use **centimetres**; XR metre translations are converted once on input. `Z(θ)` is positive right-handed yaw about game `+Z`, so:

```text
[1,0,0] Z(θ) = [cos θ, sin θ, 0]    // +X rotates toward +Y
```

The fixed axis-permutation matrix implemented by `StageDirectionToGame()` (`src/game/ProxyInput.cpp:245-251`) is:

```text
             [ 0 -1  0 ]
A =          [ 0  0  1 ]
             [-1  0  0 ]

[x,y,z] A = [-z,-x,y]
```

Add a calibrated game-up yaw `ψ`:

```text
C = A Z(ψ)                    // row-vector stage -> game orientation
qC = q(ψ) * qA                // active quaternion equivalent
```

`ψ` is not an asset correction. It registers the physical stage to the game world/recenter heading.

#### Calibration and per-frame transforms

At a neutral calibration pose, capture:

- `H0`: centre-XR-eye local -> stage, in cm;
- `E0`: final game-camera-eye local -> game world, from the pose-copy path, in cm;
- `R0`: Jin's root/body frame -> game world, yaw + ground only, in cm.

Use the same centre-head source throughout; do not calibrate with the left eye and render relative to the right. Then, in **row-vector order**:

```text
M0 = inverse(H0) * E0                 // stage cm -> game world cm
K  = M0 * inverse(R0)                 // constant stage -> Jin-root calibration
Mt = K * Rt                           // current stage cm -> game world cm
```

`Rt` comes from Jin's world root/hips each frame, with yaw and ground position but no camera pitch, roll, boom or head bob. This is the row-vector equivalent of the root policy in `docs/IK-BODY-DESIGN.md:368-448`.

Let `Bt` be the absolute proxy asset/body -> game-world transform, including the asset-facing correction `α`:

```text
Bt = Z(α) * Rt                        // when Rt is the desired body/root frame
```

The transforms consumed by IK and rendering are then:

```text
stageToBody = Mt * inverse(Bt)        // stage cm -> proxy body cm
bodyToStage = Bt * inverse(Mt)        // proxy body cm -> stage cm

hmdWorld  = hmdStageCm  * Mt
gripWorld = gripStageCm * Mt
gripBody  = gripStageCm * Mt * inverse(Bt)
```

For orientation, with fixed registration `C`:

```text
qHmdWorld = qC * qHmdStage * inverse(qC)
qHmdBody  = inverse(qBt) * qHmdWorld
```

Apply the same registration to grips, then express them in body space. This preserves one consistent pivot for the root, head and IK targets.

#### Renderer contract

Pass `bodyToStage` (or its basis plus translation) once to the proxy renderer. Its translation is an absolute stage-cm position; scale positions by `0.01` exactly once at the stage-metre boundary. Use that **same body transform for both eyes**. Use `views[eye].pose` and `views[eye].fov` only for the two camera view-projection matrices.

This removes `BodyOriginMetres()`'s eye-relative contract and the addition at `HeadTracking.cpp:2109-2111`; it also avoids per-eye double bodies.

#### Why head motion is applied exactly once

- With Jin's root fixed, `Rt`, `Mt`, and `Bt` do not contain the live HMD position. Physical head translation changes the XR view and HMD/IK goals, not the proxy root.
- With stick locomotion, `Rt` moves Jin and the stage registration together. The body follows Jin in game space, while the player does not receive a second room-scale translation.
- Keep the existing decision not to apply room-scale translation to the game camera (`src/game/CameraProbe.cpp:1846-1849`). Do not add it later through the body anchor.
- Use the game pose-copy **position** for the preferred camera fallback, not the less-trusted palette translation (`docs/PROXY-INPUT.md:57-89`). For shipping, use the actual character root; the camera-position/yaw fallback still inherits head turns and camera animation.
- The rendered image's camera label must match the pose used to render it. The Cyberpunk reference treats image/pose identity as a first-class contract (`src/Runtimes/OpenXRPresent.cpp:536-719`) and records pose metadata through command-list submission (`include/Camera/ImagePoseLedger.hpp:19-54`). Identity projection should not be used to conceal a second, inconsistent head transform.

If no root is available, a debug fallback can build `Rt` from pose-copy camera position and filtered camera yaw. It must be logged as head/camera anchored. It cannot satisfy the no-hand-swing requirement during physical head turns; `docs/IK-BODY-DESIGN.md:420-446` explains why root yaw, not HMD/camera yaw, owns the stage.

---

## 3. Symptom: body/hand frame yaw is wrong by roughly 135 degrees

### Ranked hypotheses and discriminating experiments

#### 3.1 Confirmed primary code gap: no calibrated stage-registration yaw

The code maps stage to game with only `A` (`ProxyInput.cpp:245-251`, `299-305`). `stageToWorld` applies `qA` plus translation (`521-527`), and `BodyBasisStage()` maps camera yaw back through `A^-1` (`776-782`). This assumes that, at neutral calibration, HMD forward mapped by `A` equals Jin/camera forward. Recentering or starting Jin at another world heading invalidates that assumption.

The recent unification makes `bodyYawDeg = filteredCameraYaw + kBodyYawOffsetDeg` (`497`) and consistently uses it for anchor, IK and rendering (`503-530`, `755`, `778`, `ProxyRenderer.cpp:523-529`). That is internally consistent **only after** stage registration is calibrated. It does not supply the missing `ψ`.

**Experiment and direct measurement:** at neutral, let `f_s` be horizontal HMD forward in stage space and `f_g` horizontal final-camera forward in game space. Compute:

```text
f_a = f_s A
β   = atan2(f_a.y, f_a.x)
θ   = atan2(f_g.y, f_g.x)           // should agree with targetYawDeg
ψ   = wrapTo180(θ - β)
```

Log `β, θ, ψ, anchor.source, viewSign`. Apply `C = A Z(ψ)` everywhere stage/game orientation is converted. If body and hand forward snap into alignment without an asset offset, this hypothesis is confirmed. If the required `ψ` changes after recenter, the old hard-coded assumption is also disproved.

#### 3.2 Medium: asset-facing correction was reverted without proving the asset frame

The header still says the mesh is intrinsically 90 degrees clockwise from camera forward, but the constant is now zero (`src/game/ProxyInput.h:58-62`). Conversely, the offline prototype says the head bone's local `+X` is world `+X` forward (`tools/ik_prototype/skinned_proxy.py:1011-1013`). These statements are not enough to prove the whole visible mesh's facing.

The correct asset correction is measured in the rest asset, independently of XR:

```text
δ = atan2(assetForward.y, assetForward.x)
α = wrapTo180(-δ)
Bt yaw = desiredBodyYaw + α
```

Examples:

| Rest asset forward | Required `α` to make it face body `+X` |
|---|---:|
| `+X` | 0 degrees |
| `+Y` | -90 degrees |
| `-Y` | +90 degrees |
| `-X` | 180 degrees |

Thus the old `-90` means “asset faces `+Y`,” not a universal stage correction.

**Experiment:** render the unposed asset from above with labelled `+X` and `+Y` arrows and determine facing from toes/front torso/face geometry, not from the symmetric T-pose arms. Then test only that measured `α`. If the live residual changes with recenter, it is registration (`ψ`), not asset facing (`α`).

#### 3.3 High during head motion: body yaw comes from the HMD-driven camera, not Jin's root

`ProperBasis()` reconstructs forward from camera right/up (`ProxyInput.cpp:272-296`), `YawFromForward()` extracts world yaw (`263-269`), and the low-pass/clamp uses that as body yaw (`471-498`). The game camera is itself HMD-driven, so this is not Jin's animation/root heading.

**Experiment:** keep Jin and both controllers fixed and turn only the HMD by 45 degrees. Log `yaw/target` (`811-822`). If effective body/root yaw follows, the source is wrong even if the static offset was calibrated correctly. Replace it with root yaw for shipping; filtering and the 30-degree step clamp only change the transient.

#### 3.4 Medium-low for a fixed error: camera basis interpretation is wrong

`ProperBasis()` always computes `forward = up x right`; `viewIn` is used only to report `viewSign` (`275-296`). If the pose matrix rows are not actually right/up/view, or are swapped, a fixed yaw error results. A negative `viewSign` alone is not a bug; disagreement between reconstructed forward and the game's actual view direction is.

**Experiment:** at neutral log raw `right`, `up`, `view`, reconstructed `forward`, their lengths/dots, and `viewSign`. Compare against the direction in which a known world marker appears in the game image. Correct the source basis if necessary; do not hide a basis swap with another global 90-degree offset.

#### 3.5 Confirmed separate hand-orientation limitation: computed grip rotation is not consumed

Grip orientations are computed in body space (`ProxyInput.cpp:544-574`), but `UpdateSkinnedPose()` passes only the wrist position to `SolveArm`; it supplies no `handWorld` (`src/game/ProxyRenderer.cpp:418-430`). `SolveArm` therefore leaves the hand at rest-local rotation, following the forearm (`src/game/ProxyPose.h:202-209`). This does not explain a wrong body root, but it does explain palms not matching controller rotation.

**Experiment:** rotate a controller in place while keeping its wrist position fixed. Current palm orientation will not independently follow. Fix this only after root/registration yaw is correct, then apply a calibrated grip-to-wrist offset and `gripBody.orientation` through `handWorld`.

### Where the approximately 90/135 degrees comes from

There is **no universal 135-degree constant in the current code**. Current constants provide the axis permutation `A` and `kBodyYawOffsetDeg = 0`; no 45-degree term exists. Therefore a persistent measured 135-degree residual must include live data—camera world heading/recenter registration and/or actual asset/camera basis—not just the reverted `-90` constant.

A plausible decomposition is **inference**: about 90 degrees of missing stage registration plus about 45 degrees of camera/asset heading error. Another possibility is comparing the long visual rotation with the shortest signed correction. Do not encode `135` or restore `-90` until `ψ` and `α` are measured separately.

### Live calibration mechanism: `body_yaw.txt`

Use a hot-reloaded file with two named values so the two independent corrections cannot be conflated:

```text
# Degrees. Positive is right-handed/CCW about game +Z: +X rotates toward +Y.
# stage: registration yaw psi in C = A * Z(stage).
# asset: rest-mesh correction alpha in Bt = Z(asset) * Rt.
stage 0
asset 0
```

Rules:

1. Poll once per input latch, parse finite values, wrap to `[-180, 180]`, and log old -> new plus `β, θ, ψ, α` and effective body forward.
2. `stage` changes the fixed stage/game registration everywhere: HMD, grips, world anchor and renderer basis. It is not applied only as a visual rotation.
3. `asset` is applied once to `Bt` and through its inverse to `stageToBody`, matching the current “one body frame” intent. It must not also be added separately in `ProxyRenderer`.
4. Apply an asset-offset change after the camera-yaw low-pass, as the current `bodyYawDeg` does, so the 30-degree clamp does not make calibration look unresponsive. Reset/recompute calibration state if the registration source changes.
5. Calibrate `stage` first at a neutral stance using the formula above. Then measure/set `asset`. Persist both per profile; recalibrate `stage` on recenter or tracking-origin change.

**Acceptance:** after calibration, at neutral and after a 90-degree recenter, body forward and expected camera/root forward agree within 5 degrees; controllers held symmetrically forward produce symmetric wrists/elbows without a global hand pivot. A static offset alone is not acceptance if a head-only turn still rotates the root.

---

## 4. Ordered next steps (maximum 8)

1. **Instrument submission acceptance before changing rendering.** Log acquire/wait/release/end results and dump the layer through an API layer.  
   **Acceptance evidence:** 60 consecutive gameplay frames with `XR_SUCCESS`, one projection, two valid views, full rectangles, expected array slices, and zero quads; no hidden release failures.

2. **Run the isolated red-left/blue-right test using real per-eye poses/FOVs in Virtual Desktop VR/game view.** Keep game copy and proxy disabled.  
   **Acceptance evidence:** readback is solid red/blue and each headset lens is fully red/blue with no rectangular border. If accepted projection still appears as a rectangle, record the Theater/VR setting and repeat on SteamVR before touching game FOV.

3. **Restore the game copy alone, then A/B identity versus real projection poses.** Make render pose and submitted pose the same per-frame identity; do not use identity to mask a second camera transform.  
   **Acceptance evidence:** full-field game in both eyes, successful submission, and one head turn produces one apparent rotation with no reprojection swim. Log which pose/FOV policy was used.

4. **Instrument and calibrate the two yaw domains.** Add `body_yaw.txt` (`stage`, `asset`), log `β, θ, ψ, α`, raw/reconstructed camera basis, `anchor.source`, effective body yaw and body/root forward. Verify rest-asset facing independently.  
   **Acceptance evidence:** neutral and post-recenter forward error is <=5 degrees, with no magic total-135 offset; head-only turn does not alter root yaw when a root feed is used.

5. **Replace eye-relative placement with the calibrated transform chain.** Implement persistent `K`, root-driven `Mt/Bt`, and pass one `bodyToStage` to both eye draws. Remove the current-eye addition and do not rebuild registration from live HMD pose.  
   **Acceptance evidence:** with Jin's root fixed, a 0.5 m physical HMD translation changes neither game-space body ground nor the body-to-stage root by more than 1 mm; HMD and grips still move in the logged snapshots.

6. **Separate locomotion/root motion from camera/head motion and fix per-eye rendering.** Prefer Jin's world root; use pose-copy camera position only as a labelled fallback. Use one body root and distinct `views[eye]` cameras/FOVs, with a consistent centre-head calibration.  
   **Acceptance evidence:** stick locomotion moves `anchor.ground` by the measured game-root delta; a 45-degree head-only turn leaves root yaw within 1 degree and does not swing stationary controllers; eye roots are bit-identical while eye cameras retain the runtime IPD.

7. **Complete hand orientation after the frame is correct.** Apply calibrated grip-to-wrist translation/rotation through `handWorld`; retain wrist-error and bone-length gates. Keep depth/occlusion as a separately labelled rendering limitation rather than confusing it with anchoring.  
   **Acceptance evidence:** stationary-position controller rotation changes palm orientation without moving the root; neutral/reach wrist error remains within the existing solver gates and no extra yaw offset is needed.

8. **Run the integration matrix and capture before/after evidence.** Test standing still, physical room-scale step, stick walk, head-only turn, recenter, and gameplay -> cutscene/menu -> gameplay. Re-run the red/blue test whenever the layer changes.  
   **Acceptance evidence:** projection remains full-field in gameplay, quads appear only in intended theater/menu states, the proxy root passes steps 5-6, yaw remains calibrated after recenter, and logs contain no failed frame ends or stale `anchor=hmd` fallback presented as world-anchored mode.

---

## Reference notes

- This repository already specifies the correct root/calibration policy: `docs/PROXY-BODY-PLAN.md:481-526` and `docs/IK-BODY-DESIGN.md:362-448`.
- Cyberpunk's body solve uses absolute/reference targets and explicitly avoids accumulating a second body displacement (`cyberpunk-vr-port/src/Anim/CharacterRig.cpp:3837-3868`), and distinguishes camera axes from skull-bone axes (`3947-3950`).
- Its OpenXR path checks the actual `xrEndFrame` result and invalidates cached submission state on failure (`src/Runtimes/OpenXRFrameLoop.cpp:2972-3004`). That is the missing evidence in the current rectangle diagnosis.
