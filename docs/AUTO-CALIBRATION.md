# Auto calibration

> **Status (2026-12-12):** Built and on by default. The prompt now runs **once**: on the first start, until one calibration succeeds (its record, `calibration.ini`, remembers it). After that, starts use the saved calibration with no prompt, and **Recalibrate** on the VR main menu asks again. The hold is longer but forgiving (see "Once only, and less rigid" below). The T-pose gesture at any time (`auto_calibrate.txt`) stays off. Untested in the headset.

## Once only, and less rigid (2026-12-12)

The owner: "can you set auto calibrate to only work one time and then be an option on the VR main
menu after so people don't think they have to do it each time", and "make it less sensitive and
rigid". A PSVR2 tester's video showed the start prompt coming up and confusing them.

- **Once.** The launcher's step and the mod's prompt both run only while `calibration.ini` has no
  calibration in it (`prompt::CalibratedBefore`: a `time=` line). A successful calibration writes
  it; a skip or a timeout does not, so the next start asks again. Deleting `calibration.ini` asks
  again too. **Help → Calibrate my body** (`calibrate_now.txt`) still asks, before the game and in it.
- **Recalibrate.** A row on the VR main menu's right column (between Settings and Quit). It keeps
  the menu up, says "once you are in the game, a panel asks you to stand in a T", and the prompt
  shows once the game is in play (`autocal::RequestNow`).
- **Forgiving.** All numbers are in one block at the top of `src/game/AutoCalibrate.h`:

  | | before | now |
  |---|---|---|
  | hold (prompt / gesture) | 2 s / 3 s | 3 s / 4 s |
  | drift from where the hold began | 5 cm head and hands | 10 cm head, 15 cm hands |
  | a wobble (out of the pose, too far, a grip, tracking) | the count starts again | the count pauses, up to 1 s; only longer ends the hold |
  | a grip counts as held | over 0.5 (the pad's) | squeezed 0.85 or more (a resting finger is fine) |
  | hands level within | 12 cm | 20 cm |
  | hands from the eyes | 5 cm above to 45 cm below | 12 cm above to 55 cm below |
  | arms' line against the forward (cosine) | 0.4 | 0.5 |
  | looking up or down | 25° | 30° |
  | span | 1.0 to 2.4 m | 0.9 to 2.5 m |
  | gesture cooldown | 10 s | 30 s |
  | prompt: in play before it shows / shown at most | 2 s / 20 s | 5 s / 30 s |

- **Never by accident.** The prompt's hold counts only while the game is in play (never in a menu
  or a load), and the prompt itself only comes on the first start or when asked.
- **The log.** Each change is a `calibrate:` line: the start's decision, the tuning, started,
  paused (and why), resumed, broken (at how many seconds, and why), done, and "done once".
- **The panel.** "Hands open, look ahead, and hold for about 3 seconds. No rush." Done: "Saved: it
  will not ask again. Recalibrate from the VR main menu."

First version 2026-12-03 (`feat/auto-calibration`). The prompt at every start was added
on 2026-12-04 (`feat/calibration-prompt`), from the owner's feedback: "the auto-calibrate
needs to be something that's accessible inside of the game. When you first start, a screen
comes up: hold your arms out, and you follow the screen and do the T. The calibrate happens
every start of the session." **Neither has been tried in the headset yet.** The prompt is
on by default (`no_calibration_prompt.txt` turns it off). The T-pose gesture at any time
(`auto_calibrate.txt`) stays off. A VR settings menu with "recalibrate" comes later.

After bout 131 (the in-game prompt worked), the owner: "we need it to show up BEFORE the
splash and hold until it's completed or skipped, then the splash runs and the game runs."
So the **launcher now does it before the game starts** (below), and the in-game prompt is
only the fallback, for a start where the launcher's step did not run or got no answer.

Players differ in height, arm length and eye distance, and headsets differ. The alpha
ships the owner's own hand-set view values. Auto calibration is a short guided step that
measures the player and writes the values that make Jin's body match them, as the
player's own files.

Code: the math is in `src/game/AutoCalibrate.h` (pure, tested by
`tests/auto_calibrate_selftest.cpp`). The prompt's states, its placement and its corners in
an eye are in `src/game/CalibrationPrompt.h` (pure, tested by
`tests/calibration_prompt_selftest.cpp`). The runtime is in `src/game/AutoCalibration.cpp`
(a small thread). The panel is drawn by `src/render/CalibrationPanel.cpp` with
`shaders/calibration_panel.hlsl`, and its image is `src/render/CalibrationPromptImage.h`,
made by `tools/calibration_prompt_image.py`. The reach scale is applied in `src/xr/HeadTracking.cpp`. The live
measurements of Jin come from `src/game/CameraProbe.cpp` (`CalibrationJin`).

## Before the game: the launcher's step

`src/launcher/PreGameCalibration.cpp`, called from `Play()` in `Launcher.cpp` just before
Steam is asked to start the game (one line, `tsv::pregame::BeforeGame`).

1. **When.** Play is pressed, the VR preset is chosen, safe mode was not taken, and
   `no_calibration_prompt.txt` is not there (`prompt::BeforeGame`). Otherwise Steam is
   asked at once, as before.
2. **Its own OpenXR session.** The launcher opens the runtime that it picked
   (`XR_RUNTIME_JSON` for its own process only, put back afterwards) with
   `XR_KHR_D3D11_enable`, a D3D11 device on the headset's adapter, the LOCAL, VIEW and
   STAGE spaces, and its own actions: both grip poses, both grips, B (right hand) and
   both buzzers, for the Oculus Touch and Index profiles. There is no game image: the
   headset shows the runtime's black (or its home) with the panel.
3. **The panel.** The same panel as in the game (the same states, `prompt::Prompt`, and the
   same image), as one quad layer 1.6 m ahead and fixed in the room. Its pixels are made on
   the CPU (`prompt::ShadePanel`, the shader's twin) and copied into a 512 × 256
   swapchain image. It shows 2 s after the session gets focus (the headset is on and the
   runtime gives the launcher input).
4. **The T.** The same hold (`autocal::Session`, 2 s), the same buzzes, the same
   measurement and the same files (`autocal::Derive`, then `autocal::WriteCalibration` in
   `CalibrationWrite.h`, which the mod uses too), with the same backups. Jin cannot be read
   before the game, so only `reach.txt` and `calibration.ini` are written; the head
   anchor's three camera files are left as they are. Jin's shape is the estimate
   (`DefaultJin`, with `hand_offset.txt`'s length).
5. **Done or skipped.** "Done" for 2 s, or B, or 20 s with no T. The launcher leaves
   `calibrated_this_start.txt` in the game folder, so the mod does not ask again in the
   game, and asks Steam to start the game. **Its session stays, showing only black**,
   until the game has the headset (below).
6. **Never in the way.** No runtime, no headset, no D3D11 extension, the session not ready
   in 15 s, the panel not shown within 40 s (no focus), 120 s in all, any OpenXR error, or
   a crash on its thread: the step ends there and the game starts at once, with no marker,
   so the mod asks in the game instead.

### Black until the game has the headset

The owner after bout 132: "when you finish calibration, show a black screen, and when the
game starts, let go of the black screen and let the game take control, so it looks
seamless."

- **The black.** Behind the panel, for the whole step, the launcher submits a head-locked
  opaque black quad (20 m square at 1 m in the VIEW space: about 170 degrees, more than any
  headset's view), so the runtime's home never shows. After the answer, the panel goes
  (Done fades out; a skip takes it at once) and only the black stays, frame after frame,
  while Steam starts the game, the game loads, and its splash begins.
- **The signals.** Before asking Steam, the launcher makes two named events,
  `Local\TsushimaVR_XrStarting` and `Local\TsushimaVR_XrReady`
  (`prompt::kXrStartingEvent`, `kXrReadyEvent`). The mod (`xr/HeadTracking.cpp`
  `SignalLauncher`) sets the first as it begins to make its OpenXR session
  (`TryCreateSession`), and the second when it gives the headset its first image with the
  game in it (not its own clear before that). Without the launcher the events are not
  there, and the mod does nothing.
- **Letting go** (`prompt::HandOver`, checked every 50 ms by `pregame::HandOver`, which
  `Launcher.cpp` calls right after asking Steam). The launcher's session ends at once when:
  - the game's first image reached the headset (the normal case);
  - the runtime stopped the launcher's session (SteamVR does this when a new scene app
    starts);
  - after the game began its session, the launcher's lost the focus to it;
  - the runtime runs one app at a time and the game is about to make its session: Virtual
    Desktop's VDXR (found in the runtime's file name), or any runtime with
    `handover_early.txt` in the game folder (a switch for testing a runtime that turns
    out to block the game's session while ours runs). That leaves a short gap with the
    runtime's own screen, but never keeps the game from its session;
  - the game began its session 30 s ago and showed nothing (perhaps it waits for ours);
  - 90 s passed and the game did not take the headset (it did not start, or the VR part
    failed);
  - Steam could not be asked (at once).
- The launcher's window says "starting the game" meanwhile, and closes after. The log
  (`tsushimavr_pregame.log`) ends with "the headset is let go after N s:" and the reason.

**Not checked without a headset:** whether each runtime lets the game make its session
while the launcher's still runs. OpenXR runtimes allow several apps, with the focused one
shown: SteamVR asks the old scene app to quit (our session is stopped: let go at once),
and the Oculus runtime should give the game the focus once it submits. If a runtime keeps
the game's `xrCreateSession` waiting, the 30 s rule lets go, and `handover_early.txt`
makes it immediate.

While it runs, the launcher's window is greyed and its title says "in the headset, stand
in a T (B skips)". The step's log is `tsushimavr_pregame.log` in the game folder (the
uninstall script's `tsushimavr*.log` takes it).

The mod, at its start (`prompt::InGameStart`): with `no_calibration_prompt.txt`, no
prompt. With the marker, written in the last 10 minutes, no prompt (the log says "the
launcher took the T-pose before the game"). Otherwise the prompt below. It deletes the
marker either way, so it counts for one start only. The launcher deletes an old one too,
whenever Play is pressed.

## In the game: the fallback prompt

When the launcher's step did not run or got no answer (the game was started from Steam,
there was no headset when Play was pressed, safe mode, an XR error), or when
**Help → Calibrate my body** asks again:

1. **It waits for play.** The prompt waits until the headset
   has shown the game from Jin's eyes for 2 s without a break (`xr::GameInPlay`). That
   means a first-person image, not a menu, a map, a load or a cutscene on the screen. The
   panel's pipeline must also have been tried (made, or left out); it is made first of the
   overlays, 3 s after the game's image first reaches the headset.
2. **The panel.** A dark panel, 1 m by 0.5 m, appears 1.6 m ahead along the head's level
   forward and 10 cm below the eyes. It stays fixed in the room (world-fixed, it does not
   follow the head) and is drawn last over each eye's image, with no depth. It says
   "Stand up straight / Hold your arms out in a T / Let go of the grips, look ahead, and
   hold still for 2 seconds" next to a T-pose figure, with "B: skip" in the corner. Both
   controllers buzz once as it appears. It fades in over 0.3 s.
3. **The T.** While the T is held, a green bar fills over the 2 s hold, with a tick in the
   controllers each second. If the hold breaks, the bar empties and the count starts again.
4. **Done.** At the long buzz, the panel shows a check mark, "Done" and "Your body is
   calibrated" for 2 s, then fades out. The files are written and the view recenters, as
   below.
5. **Skip.** B, or 20 s of play without a T, takes the panel away at once. The last
   calibration (or the defaults) stays. The 20 s count only while the panel is shown in
   play, and not while a T is being held. Note: B is also Jin's dodge, and the game still
   gets it.

A menu or load while the panel is up hides it and pauses its 20 s. It comes back after.
The prompt appears **once per start of the game**. Putting the headset down and back on
does not bring it back. **Help → Calibrate my body** in the launcher (`calibrate_now.txt`)
brings it back: in play at once if the game runs, or at the next start. A skip or a
calibration answers that request and removes the file.

`no_calibration_prompt.txt` (launcher: Body → "Calibrate on first start", ticked by
default) turns the prompt at the start off. If the panel's pipeline cannot be made, or
`no_calibration_panel_pipeline.txt` leaves it out (the mod writes that file itself after a
crash in the driver's shader compiler while making it, like the other overlays), the
prompt still runs with buzzes only.

## The T-pose gesture (any time, off by default)

With **Body → Auto calibration** (`auto_calibrate.txt`), holding a T for **3 s** calibrates
at any time, with the same buzzes and no panel. After a calibration, the gesture counts
again only after the arms come down and 10 s have passed.

## The pose

Moving the head more than 10 cm or a hand more than 15 cm, squeezing a grip, dropping or
tilting the arms, or looking more than 30° up or down pauses the count; back in the pose within
1 s, it goes on from where it was, else the hold ends (2026-12-12; it used to start again at 5 cm). While the
prompt is up, the log says every 5 s what is still missing
(`calibrate: waiting for the T-pose: arms not level`).

What counts as the T-pose (`CheckTPose`): both controllers and the head are tracked, no
grip is squeezed (0.85 or more), the grips are 0.9 to 2.5 m apart, level within 20 cm, between
12 cm above and 55 cm below the eyes, the line between them is across the head's forward (not
along it, and the right hand on the right), and the head is pitched less than 30°.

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

Build and deploy as usual (the alpha's settings: the prompt is on), start a recording, then:

**Before the game (the launcher's step):**

A. **Play with the headset on.** Start TsushimaVR.exe and press Play. The window greys and
   its title says to stand in a T. In the headset: black, then about 2 s later one buzz
   and the panel, fixed in the room. Do the T: the bar, a tick at 1 s, the long buzz,
   "Done" for 2 s, then **black** (the window's title: "starting the game"). The black
   stays while the game starts, with no home environment and no flicker, until the game's
   first image (its splash) replaces it. Check `tsushimavr_pregame.log`: session states,
   the `calibrate:` lines, "answered: black until the game takes the headset", and at the
   end "the headset is let go after N s: the game showed its first image" (or "the runtime
   stopped the launcher's session" on SteamVR). Check `reach.txt` / `calibration.ini`. In
   the game's log: "xr: told the launcher (Local\TsushimaVR_XrStarting)", then
   "(...XrReady)", and "the launcher took the T-pose before the game"; **no panel in the
   game**. Note how it looked at the hand-over: seamless, a flash of the runtime's screen,
   or a stall.
B. **Skip with B.** Play again, press B at the panel: black at once, then the game, as in A.
   No files change, no panel in the game.
C. **Skip by waiting.** Play again, wait 20 s: the same.
D. **Headset off or no runtime.** With the headset off or asleep (no focus): after about
   40 s the game starts anyway (log: "gave up"), and the in-game prompt shows in play.
   With the runtime closed: the game starts at once.
E. **From Steam.** Start the game from Steam, not the launcher: the in-game prompt shows,
   as below.
F. **Prompt off.** With Body → "Calibrate at every start" unticked: Play starts the game at
   once, and there is no panel in the game either.
G. **Each runtime.** Repeat A on each runtime at hand (SteamVR, the Oculus runtime, Virtual
   Desktop). Note the hand-over reason in the log, and whether the game's VR started
   normally. On a runtime where the game's VR started late (the log says "showed nothing in
   30 s") or not at all, try again with `handover_early.txt` in the game folder.
H. **Game not starting.** Press Play with Steam offline or closed so the game does not
   start: the black stays 90 s at most, then the launcher closes ("did not take the
   headset in 90 s").

**In the game (the fallback), and the rest.** For steps 2 to 7, start the game from Steam (not the launcher's Play), so that the in-game prompt is the one that runs:

1. **Baseline.** With `no_calibration_prompt.txt` in the game folder and no `reach.txt`,
   start the game and play: no panel. Stand in a T, then touch your chest, hip and the
   hilt. Note how far Jin's hands are from yours and whether his arms are stretched.
   Quit, and delete `no_calibration_prompt.txt`.
2. **The prompt at the start.** Start the game. In the main menu and while loading: no
   panel. About 2 s into play (once the panel's pipeline was made, 3 s after the first
   image): one buzz, and the panel ahead, slightly below the eyes. Check that it is sharp
   and readable, the same in both eyes (no double image), and fixed in the room: turn
   the head, and it stays where it is.
3. **The T.** Stand in a T, grips let go, look ahead. Check the bar filling over 2 s, a
   tick at 1 s, the long buzz, the check mark and "Done" for 2 s, and the fade. The view
   recenters.
4. **Log and files.** In `tsushimavr.log`: `calibrate: the prompt's panel is ready`,
   `calibrate: prompt shown`, the `calibrate:` lines of the result (eye height or "no
   floor", span, drop, back, eye distance, Jin live or estimate, the reach scale, the chase
   camera, "wrote N of N files"), and `calibrate: prompt done`. In the game folder:
   `calibration.ini`, `reach.txt`, the three camera files, and
   `camera_boom.txt.before_calibration` (it should hold 300).
5. **Body match.** Repeat the touches from step 1. Jin's hands should land on his chest,
   hip and hilt where yours are on your own body. In a T his arms should be straight, not
   stretched.
6. **Skip with B.** Restart the game. When the panel shows, press B: it goes at once (Jin
   dodges too). The log says `prompt skipped (B)`, and the files are unchanged.
7. **Skip by waiting.** Restart. Let the panel stand 20 s without a T: it goes, and the log
   says `prompt skipped (no T-pose in 20 s)`. Open the pause menu during it once: the
   panel hides, and the 20 s pause.
8. **Again from the launcher.** While playing, use Help → Calibrate my body: the panel
   comes back within about 2 s. Calibrate again. No new `.before_calibration` is made,
   because the files were the last calibration's own.
9. **Hand-set value.** Edit `camera_boom.txt` to 250, then calibrate again:
   `camera_boom.txt.before_calibration` must now hold 250.
10. **Fights and fallback.** A few swings, blocks and parries, a bow draw, a gadget from
    the body, a finisher. Thresholds should still feel right with the scale, and the view
    should not jump more than before when Jin is briefly not read.
11. **Gesture.** Turn on Body → Auto calibration. Hold a T for 3 s in play: it calibrates
    with buzzes (no panel). Keep holding: it must not repeat.
12. **Launcher save and undo.** Save in the launcher: the camera files and `reach.txt` keep
    their numbers. Delete `reach.txt` in the game: the log says `reach scale 1.00`.
13. **No panel pipeline.** Put `no_calibration_panel_pipeline.txt` in the game folder and
    restart: the log says the pipeline is left out; the prompt still buzzes when it would
    show, and a T still calibrates.

Report: the log's `calibrate:` lines, the player's real height, a screenshot of the panel
in the headset, and whether step 5 felt right.

## Next

- A VR settings menu with "Recalibrate" (the owner, 2026-12-04: later).
- Keep B from the game while the panel is up (today Jin also dodges).
- Say why the T is not taken yet on the panel (the log has it: arms not level, a grip held).
- Jin's shoulder width from the live pose (logged as `live`); replace the 17 cm estimate
  with the measured one.
- A seated calibration (arms out, sitting): today the T works seated, but the recenter
  would make sitting the standing height.
- Leg length and a world scale (`ACCESSIBILITY-PLAN.md` 2.3 and 3.9).
