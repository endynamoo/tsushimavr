# Proxy input and body anchor

> **Status (2026-12-10):** Historical (2026-11). `ProxyInput` still exists, but the skinned proxy it fed is not the body the player sees now.

Status: **implemented, build-only validation**. `src/game/ProxyInput.{h,cpp}`
reads the XR and camera-pose inputs once per game frame and publishes the head,
controller and body anchor for the skinned proxy. It never writes game memory.

Companion design: [`docs/PROXY-BODY-PLAN.md`](PROXY-BODY-PLAN.md) §5.1 and
[`docs/IK-BODY-DESIGN.md`](IK-BODY-DESIGN.md) §5.1.

## Spaces and units

| Space | Axes | Units | Source |
|---|---|---|---|
| XR stage | `+X` right, `+Y` up, `-Z` forward | metres | `xr::HeadPose` / `xr::HandPose` |
| Game / body | `+X` forward, `+Y` left, `+Z` up | cm | pose path, palette camera |
| Proxy rest | same as game, origin at the character's feet | cm | `proxy_body.bin` |

Metres are converted to centimetres exactly once, when `Snapshot()` builds its
internal `RawInput`. Every public field of `InputSnapshot` is already in cm.
Rotations are unit quaternions `(x, y, z, w)`, active, right-handed; `q1 * q2`
applies `q2` first. Matrices are row-vector 4x4 (`v' = v * M`, translation in
row 3), matching `docs/PROXY-BODY-PLAN.md` §4.

The stage-to-game axis map is the fixed rotation

```
game = ( -stage.z, -stage.x, stage.y )
```

so stage forward `-Z` becomes game `+X`, stage right `+X` becomes game `-Y`
(left is `+Y`), and stage up `+Y` becomes game `+Z`.

## API

```cpp
tsv::proxy::InputSnapshot snapshot;
if (tsv::proxy::Snapshot(&snapshot)) { /* anchor + HMD usable */ }
```

- `Snapshot(InputSnapshot*)` — read-only latch; call once per game frame from
  the pose or render path. It reads `xr::HeadPose`/`HandPose` atomics,
  `camera::GetEyePose`/`GetSnapshot` seqlocks, and the immutable proxy rest
  data, then publishes the result for other threads.
- `LatestSnapshot(InputSnapshot*)` — thread-safe copy of the last latch.
- `BodyOriginMetres(float[3])` — the body's ground origin in metres, ready for
  `ProxyRenderer::Draw`'s `worldAnchor`.
- `CaptureFromPosePath()` — called at the end of `CameraProbe`'s pose-copy hook
  (module+0x8072C0), which already holds the final eye pose. This is the
  once-per-game-frame wiring point.
- `SelfTest()` / `LogSnapshot()` — see validation below.

`InputSnapshot` carries `tickMs`, `dt`, `hmdValid`, HMD/grip poses in body and
game space with per-hand valid flags, the `Anchor` (eye pose, yaw, ground,
hips/spine/chest), `stageToBody` and `bodyToWorld`. `valid` means the head
anchor and a fresh HMD pose are both available.

## Anchor policy

The head anchor is the **final eye pose from the pose path**: position from the
pose matrix translation (`m[12..14]`), orientation rebuilt as a proper
right-handed camera frame from the stored basis triples. This is the pose the
game's first-person offsets are applied to, not the palette render camera.
`Anchor.viewSign` records whether the third basis triple was view-forward (+1)
or view-backward (-1) so a bad layout assumption is visible in the log.

Hips, spine and chest are derived from the proxy's rest bone positions
(`ProxyBody::RestPoseSnapshot()`, joints 3 / 7 / 10 / 18) rotated by the
low-passed body yaw and offset from the eye anchor. With no asset loaded the
measured GLB values are used and `Anchor.restFromAsset` is false:

```
hips  (4.120, 0.010, 100.650)
spine (2.733, 0.010, 118.615)
chest (-0.254, 0.010, 131.082)
head  (7.196, -0.030, 165.871)   // = kEyeHeightCm
```

`bodyToWorld` maps the rest body (origin at the feet) onto the game world:
`origin = eyePosition - R_yaw * restHead`, then `point * M`. Yaw only — head
pitch/roll must not tip the pelvis.

Source priority, all logged as `anchor=`:

| Source | Condition | Behaviour |
|---|---|---|
| `camera-pose` | pose-path eye pose fresh (<= 50 ms) and finite | absolute game position |
| `camera-matrix` | palette snapshot valid and fresh (<= 50 ms), pose path absent | absolute; palette position is less trusted |
| `hmd` | HMD pose fresh, no camera | hold the last camera head position and follow the HMD delta since loss (`held=1`); with no camera ever, stand on the stage floor at `kEyeHeightCm` |
| `none` | nothing valid | snapshot invalid; draw nothing |

Stage placement maps the **current HMD pose onto the eye anchor** with a
translation-only placement (the stage's rotation is the fixed axis map). The
controller grips therefore keep their room offset from the head without
inheriting head pitch/roll. `stageToBody` is the resulting stage-to-body rigid
transform for the IK layer.

Tuning constants (header): `kEyeHeightCm` 165.871, `kStalePoseMs` 50,
`kAnchorYawTimeConstantSeconds` 0.30, `kMaxAnchorYawStepDegrees` 30,
`kMaxAnchorCoordinateCm` 1e6.

## Validation

`SelfTest()` runs once (from `Probe::Start` and on the first latch) and logs
one line, with a `FAIL` line per check:

```
proxyinput: self-test PASSED checks=34 failures=0 maxPos=0.000002cm
```

It covers the axis map, the stage-to-game quaternion, proper-basis
reconstruction and the view sign, yaw extraction, the rest hips offset,
`bodyToWorld`, HMD-into-body mapping, 30 cm grip preservation, stale-pose
rejection, the HMD-only fallback and its held delta, the yaw clamp, and a
degenerate zero-quaternion input. A standalone host run of the real file passes
34/34; the asset-backed rest anchors match the GLB to 1e-4 cm.

The 1 Hz status line (also the required format):

```
proxyinput: snapshot head=(100.0,50.0,160.0)cm hand0=(...) hand1=(...) anchor=camera-pose
  hips=(...) yaw=12.5/14.0 hmd=1 grips=11 held=0 clamped=0 rest=asset viewsign=1 dt=16.7ms valid=1
```

## Known limits

- **Head-anchored mode** has no character root: a sustained head turn drags the
  body yaw (the classic hand-swing artifact). The yaw low-pass limits it; do not
  ship this as the default once a root/hips feed exists. Crouch is not tracked —
  the whole body follows the eye, so gate this to standing free roam.
- **Palette fallback position**: `CameraProbe::PublishSnapshot` still reads the
  row-vector translation (`m[12..14]`); the design doc describes the palette
  camera as column-vector. The pose path is preferred for that reason, and
  `GetEyePose` is the anchor source whenever the hook runs.
- **Renderer yaw**: `ProxyRenderer::Draw` consumes the anchor position but
  builds the body basis from the camera, so `bodyToWorld`'s yaw is not applied
  yet. That is a renderer integration item, not an input-layer value.
- The layer assumes `Snapshot()` is called once per game frame; calling it more
  often is safe (dt-based low-pass) but unnecessary.

## Mount calibration

The OpenXR grip pose is not a hand-bone frame: its origin sits inside the
controller and its axes do not match the hand bone (`docs/REVIEW-VRIK.md` §2).
The proxy measures the missing transform once and persists it next to the game
exe.

`hand_mount.txt` holds one line per hand: the grip-frame translation of the
hand-bone head in centimetres and the grip-to-hand-bone rotation `(x, y, z, w)`.

```
left  tx ty tz qx qy qz qw
right tx ty tz qx qy qz qw
```

The renderer applies, per hand:

```
offsetGrip  = Rotate(conj(qGripBody), handBonePos - gripBody.position)
mountQ      = conj(qGripBody) * qHandWorld
wristTarget = gripBody.position + Rotate(qGripBody, offsetGrip)
handWorld   = normalize(qGripBody * mountQ)
```

`handBonePos` / `qHandWorld` come from `Pose::Position` / `Pose::Rotation` of
`kLeftHand` / `kRightHand` immediately after `ResetToRest`. When the file is
absent or a hand fails validation, that hand keeps offset 0 / identity and gets
`handWorld = nullptr` — the pre-mount baseline. The file is polled once a second
and reloaded when its write time changes. Lines may be in either order; a hand
without a line stays at the baseline.

Capture procedure:

1. In game with the proxy visible, hold both controllers where the rest hand
   bones sit (arms relaxed at the sides) and keep still.
2. Create an empty `hand_mount_capture.txt` next to the game exe.
3. The module collects 60 fresh frames with a valid grip per hand (~1 s at
   60-90 Hz; 5 s timeout) and rejects a hand with fewer than 20 samples. Each
   frame's mount estimate is aggregated with a per-axis median translation and a
   hemisphere-aligned mean quaternion (sign-flipped against the first sample).
4. It writes `hand_mount.txt`, deletes the trigger and logs
   `proxyinput: hand mount captured L=... R=...`.
5. Validation: finite values, `|translation| <= 15 cm`, quaternion length
   `> 0.5`; a failing hand is rejected and the reason logged.

Expected lines:

```
proxyinput: hand mount captured L=(t=... q=...) R=(...)
proxy: mount L=(t=... q=...) R=(...)
proxy: mount wrist L raw=(...) target=(...) R raw=(...) target=(...)
```

Risk: the reference is the proxy asset's rest wrist, not the user's arm. A
capture taken while the controllers are away from the rest position bakes that
error into every frame, so re-capture after changing the asset or grip pose.

## Session resume

`xr::SessionEpoch()` increments when the OpenXR session regains focus (desktop
round-trip, recenter). On a change `Latch()` clears `haveHmdOrigin` and
`haveHmdAtLoss` so the next latch re-registers the stage origin, while keeping
body yaw and position (no snap). `ProxyRenderer` resets the pose to rest, clears
the elbow-pole cache and drops the last snapshot sequence for that frame. As a
second guard, a wrist target farther than 150 cm from the head is skipped and
logged as `proxy: grip rejected dist=...cm hand=...`.

