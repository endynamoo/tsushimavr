# Auto calibration

First version, 2026-12-03 (branch `feat/auto-calibration`). **Not tried in the headset
yet.** The gesture switch (`auto_calibrate.txt`) is off by default until it has been.

Players differ in height, arm length and eye distance, and headsets differ. The alpha
ships the owner's own hand-set view values. Auto calibration is a short guided step that
measures the player and writes the values that make Jin's body match them, as the
player's own files.

Code: the math is in `src/game/AutoCalibrate.h` (pure, tested by
`tests/auto_calibrate_selftest.cpp`), and the runtime is in `src/game/AutoCalibration.cpp`
(a small thread). The reach scale is applied in `src/xr/HeadTracking.cpp`. The live
measurements of Jin come from `src/game/CameraProbe.cpp` (`CalibrationJin`).

## The step

1. Ask for it. Use **Help → Calibrate my body** in the launcher, which writes
   `calibrate_now.txt` in the game folder. You can do this before starting the game or
   while it runs. Or turn on **Body → Auto calibration** (`auto_calibrate.txt`); then the
   gesture alone starts it at any time.
2. In the game, with the headset on: stand up straight, hold both arms straight out to
   the sides in a T, let go of the grips, and look straight ahead.
3. Hold still. Both controllers give a short buzz when the hold starts and a tick each
   second. After **2 s** (asked) or **3 s** (gesture alone), both give one long buzz. That
   means it is done.
4. The mod writes the files, removes `calibrate_now.txt`, and recenters the view (you are
   upright and looking ahead, which is the right moment).

Moving a hand or the head more than 5 cm starts the count again. Squeezing a grip,
dropping or tilting the arms, or looking more than 25° up or down stops it. While a
calibration is asked for, the log says every 5 s what is still missing
(`calibrate: waiting for the T-pose: arms not level`). After a calibration, the gesture
counts again only after the arms come down and 10 s have passed, so holding the T longer
does not repeat it.

What counts as the T-pose (`CheckTPose`): both controllers and the head are tracked, no
grip is held, the grips are 1.0 to 2.4 m apart, level within 12 cm, between 5 cm above
and 45 cm below the eyes, the line between them is across the head's forward (not along
it, and the right hand on the right), and the head is pitched less than 25°.

## What is measured

All of it comes from the average of the samples over the hold. The hands are the
controllers' **grip poses as tracked** (`xr::RawHandPose`), before any earlier reach
scale, so a second calibration does not measure the first one.

| Measured | How | Used for |
|---|---|---|
| Arm span (grip to grip) | the distance between the two grips | the reach scale |
| Shoulder drop | eyes above the middle of the two grips (in a T the grips are at shoulder height) | the reach scale |
| Shoulder back | that middle behind the eyes, along the head's level forward | the reach scale |
| Eye height | the head above the floor, from a STAGE reference space if the runtime has one (`xr::FloorHeightMetres`) | recorded only |
| Height | estimated from the span: grip span + 2 × 10 cm (grip to fingertip). An arm span is about one's height | recorded only |
| Eye distance (IPD) | the distance between the two OpenXR views (`xr::HalfIpdMetres`, from `xrLocateViews`) | recorded only (the stereo already uses it, see below) |
| Jin's shoulders | his posed upper-arm joints 499 and 546 in his model space, when fresh (`g_posedArm`); else an estimate | the reach scale |
| The game's chase camera from Jin's head | each image while he is read: his head joint minus the camera's position, in the camera's forward, left and up axes (`ChaseOffset`) | `camera_boom/eye/up.txt` |

The mod's view uses the LOCAL reference space, which has no floor. So the eye height
needs the runtime's STAGE space (SteamVR, Quest and WMR have one once a play area is
set). Without it, the record says `eye_height_cm=unknown` and nothing else changes.

## What it writes

Each file is written as the player's own. **A file that is already there is first copied
to `<file>.before_calibration`**, unless it still holds exactly what the last calibration
wrote in it (the record, below, says what that was). So a value set by hand or by the
launcher is never lost. If the copy fails, that file is left alone. To undo a
calibration, rename the `.before_calibration` file back, or delete `reach.txt`.

| File | What | When |
|---|---|---|
| `reach.txt` | the reach scale, for example `0.92` | always (`1.00` means the controllers as they are) |
| `camera_boom.txt`, `camera_eye.txt`, `camera_up.txt` | the measured chase-camera-to-head offset, in cm | only if Jin was read during the hold and the offset is plausible (50 to 800 cm forward, at most 300 cm sideways or up) |
| `calibration.ini` | the record: what was measured, Jin's numbers (live or estimate), the scale, and `written <file>=<text>` for each file written | always |

`stereo_ipd.txt`, `stereo_toe.txt`, `eye_offset.txt` and `hand_offset.txt` are **not**
written, for the reasons below. When the launcher saves, it keeps the numbers that
calibration put in the three head-anchor files (`Setting::calibrated`, `SaveText`). Before
this change, saving wrote the tested 300, 70 and 60 back over them.

The uninstall script removes `auto_calibrate.txt`, `calibrate_now.txt`, `reach.txt`,
`calibration.ini` and every `*.before_calibration`.

## The reach scale

Jin's arms are short for his height. His eyes are 169 cm above his root, but upper arm
plus forearm is only 29.18 + 24.08 = 53.26 cm (`NativeArms.h`). An adult player's hands
in a T are about 80 cm out from the middle of the shoulders. Jin's reach that far is
17 + 53.26 + 2 = 72 cm (shoulder joint estimate + arm + wrist to grip). That is why
`kReachBuffer` lets his arms stretch by up to 30%, and why a hand was still up to 9 cm
short with it.

Bones cannot change length, so the mod scales the player's hands instead. With
`reach.txt` holding a scale `s`, every controller position is moved toward the head
(`ApplyReach`):

    hand' = head + s × (hand − head)        (LOCAL space, the head as last tracked)

This happens where the hand poses are stored, so everything that uses `xr::HandPose`
follows it: Jin's arms, the sword draw and hold, the bow, the gadgets and the touches.
The orientation of the hands does not change. `s` is the least-squares fit that maps the
player's T-pose grips, seen from the eyes, onto Jin's:

    p = (half span, shoulder drop, shoulder back)                      (player)
    j = (shoulder half width + arm to grip, drop, back)                (Jin)
    s = (p · j) / (p · p), clamped to 0.75 .. 1.30, rounded to 0.01, and 1 within 1%

Jin's default: shoulder half width 17 cm (an estimate: the clavicle is 13.43 cm), arm to
grip 53.26 + 2 cm (`hand_offset.txt`'s length), drop 169 − 147 = 22 cm, back 15 − 3 =
12 cm. His live posed shoulders replace the width, drop and back when they are fresh and
plausible. Examples with the default Jin:

| Player | Half span, drop, back (cm) | s |
|---|---|---|
| Shaped like Jin | 72.3, 22, 12 | 1.00 |
| About 180 cm tall | 80, 20, 8 | 0.92 |
| About 200 cm tall | 90, 24, 9 | 0.82 |
| A child, 130 cm | 55, 15, 6 | 1.30 (clamped) |

Scaling about the head keeps the body proportional. A hand at the hip, 75 cm below a 180 cm
player's eyes, lands 69 cm below Jin's, at his hip and not past it. Hands near the face
hardly move. The cost is that Jin's hand is `(1 − s) × distance` from your real hand:
about 6 cm at full reach for s = 0.92. That is the usual trade-off in VR bodies, and it
is smaller than the 9 cm that the stretched arms still missed.

Speeds scale by the same factor: a swing measured at 400 cm/s reads as 368 at s = 0.92.
The swing and parry thresholds were tuned by the owner (whose own `s` is not known yet),
so the headset test below checks them.

## The owner's five values, and what they mean

### `camera_boom.txt` 300, `camera_eye.txt` 70, `camera_up.txt` 60: the head anchor's fallback

They are not the eye height. In the live path (`OnSetPose`, the hook on the game's
`View::SetPose`), the game camera's pose has rows **forward, LEFT, up** (`CameraMath.h`).
The fallback eye is that camera's position plus 300 cm forward, **70 cm to its left** and
60 cm up: the head-anchor boom (`g_headAnchorBoom`, `g_eyeHeight`, `g_upHeight`). That
lands roughly on Jin's head as seen from the game's over-the-shoulder chase camera, which
sits behind him and to his right.

The fallback is only used **when Jin cannot be read**: his pawn or skeleton is not
readable, a torn read, the head joint is hidden and no fresh drawn head offset was
published, or the moment before his rig is replaced. In every other image, the eye
hangs on his head joint (`HeadAnchor` / `MoveAnchor`, plus `eye_offset.txt`), and these
three numbers do nothing. They decide how far the view jumps in those moments. Good
values are the real offset from the chase camera to his head, which is exactly what
calibration measures (`chase_camera_cm` in the record).

The name "eye height" comes from the old palette hooks (`legacy_camera_hooks.txt`, off).
There the same files moved the camera along the palette matrix's row 1, which is up in
that matrix. The launcher now labels the three "Head anchor fallback: forward, left, up".

### `stereo_ipd.txt` 0.01 and `stereo_toe.txt` 0.05: inert today

The ControlThread hands them to `xr::SetStereoHalfIpd` and `xr::SetStereoToe` (if not 0).
The only reader is the old alternate-frame stereo in the legacy camera path, under
`xr::StereoEnabled()`. `StereoEnabled()` is `g_stereo && active`, and **`g_stereo` is
never set to true anywhere**, so these two values change no image. They look right at
0.01 cm (a 0.2 mm eye spacing) and 0.05° because any value looks the same. Values this
small would also be harmless if the old path ever came back. Its own defaults were
3.2 cm and 0.35°.

### Is the game camera already per eye from OpenXR?

Yes, with `stereo_on.txt` (matched pairs, tested ON). Two consecutive game images are
drawn from one frozen centre view. Each eye is moved sideways by **half the headset's own
eye distance** (`xr::HalfIpdMetres()`, from the two OpenXR view poses, accepted between
4 and 10 cm), parallel and never toed in (`cameramath::EyeSample` / `EyeView`). Each
image goes to the XR layer with the pose and field of view it was drawn with. Without
`stereo_on.txt`, both eyes see one mono image. So the real IPD is already measured, every
frame. Calibration only records it (`ipd_mm`), and nothing needs to be written for it.

### The view's height, and why the player's height does not move it

The view hangs on Jin's head joint plus `eye_offset.txt` (0 forward, 8 up), with the
player's head motion since the last recenter on top, life size. Whatever the player's
height, standing at the recentered height puts the view at Jin's eyes (169 cm). The world
looks the size it looks to Jin. That is why the eye height is only recorded, and why
calibration recenters at the end: standing upright becomes the height that crouching and
leaning are measured from. A world scale for players who want the world at their own eye
height (stereo half-IPD × player eye ÷ Jin's eye) is a later option
(`docs/ACCESSIBILITY-PLAN.md` 3.9).

### Not calibrated

- `eye_offset.txt` is where Jin's eyes are from his head joint: his anatomy, not the
  player's.
- `hand_offset.txt` is where the grip pose is from Jin's wrist. OpenXR defines the grip
  pose the same way for every controller (in the palm), so it is not per player. A
  per-controller table may come later.
- `kUpperCm` / `kForearmCm` are Jin's bones and do not change. The reach scale adapts the
  player instead.

## Headset test

Build and deploy as usual, start a recording, then:

1. **Baseline.** No `reach.txt`. With the default view, stand in a T, then touch your
   chest, hip and the hilt. Note how far Jin's hands are from yours and whether his arms
   are stretched.
2. **Asked calibration.** In the launcher, Help → Calibrate my body. Start the game.
   Once the game is running, the controllers buzz once (asked). Stand in a T, grips let go, look
   ahead. Check the start buzz, one tick at 1 s, and the long buzz at 2 s. The view
   recenters.
3. **Log and files.** In `tsushimavr.log`, look for the `calibrate:` lines: eye height or
   "no floor", span, drop, back, eye distance, Jin live or estimate, the reach scale, the
   chase camera numbers, and "wrote N of N files". In the game folder, check
   `calibration.ini`, `reach.txt`, the three camera files, `camera_boom.txt.before_calibration`
   (it should hold 300), and that `calibrate_now.txt` is gone.
4. **Body match.** Repeat the touches from step 1. Jin's hands should land on his chest,
   hip and hilt where yours are on your own body. In a T his arms should be straight, not
   stretched.
5. **Fights.** A few swings, blocks and parries, a bow draw, and a gadget from the body,
   to check that the thresholds still feel right with the scale.
6. **Fallback.** Run a finisher and a cutscene's edge, where Jin is briefly not read. The
   view should not jump more than before.
7. **Gesture.** Turn on Body → Auto calibration. Hold a T for 3 s: it calibrates again,
   and `camera_boom.txt.before_calibration` still holds 300 (the files were the
   calibration's own, so nothing new was copied aside).
   Keep holding: it must not repeat. Lower the arms, wait 10 s, T again: it does.
8. **Hand-set value.** Edit `camera_boom.txt` to 250, then calibrate again:
   `camera_boom.txt.before_calibration` must now hold 250.
9. **Launcher save.** Open the launcher and Save: the three camera files keep the measured
   numbers, and `reach.txt` keeps its scale.
10. **Undo.** Delete `reach.txt` in the game: the log says `reach scale 1.00`, and the
    hands are as in step 1 again.

Report: the log's `calibrate:` lines, the player's real height, and whether step 4 felt
right.

## Next

- Ship `auto_calibrate.txt` on, once the test passes (the owner's rule: features ship on).
- Show the steps on the HUD panel, not only buzzes and the log.
- Jin's shoulder width from the live pose (logged as `live`); replace the 17 cm estimate
  with the measured one.
- A seated calibration (arms out, sitting): today the T works seated, but the recenter
  would make sitting the standing height.
- Leg length and a world scale (`ACCESSIBILITY-PLAN.md` 2.3 and 3.9).
