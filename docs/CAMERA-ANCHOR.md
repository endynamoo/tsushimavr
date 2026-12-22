# The camera anchor and its bubble

> **Status (2026-12-10):** ✅ confirmed in the headset (README: "A fixed camera anchor on Jin's upper body"). The offline-only note below is older.

Status (2026-12-05): built on `feat/anchor-bubble` (from `test/stereo-jank`), tested offline
(`anchor_bubble_selftest`, 75 checks; all 101 selftests pass). On by default; `anchor_bubble.txt`
with `off 1` gives back today's camera (the eye anchor, the eye's guard and floor).

Update (2026-12-05 night, `feat/strict-roomscale`): bout 192 with the bubble: the eye sank to 3
to 9 cm over his neck base looking down, and the inside of the body still showed. The owner's live
tune (`eye_up 30`, `eye_forward 14`, `near_hide 0`) was "better but needs the next fix still".
Now **strict room scale** (his neck kept under the player's every update, the Cyberpunk port's
model) is the default, the bubble shrinks to the wall lead, the owner's tune is the default, and
the eye has a soft floor. See section 8. Tested offline only (`room_follow_selftest` 168 checks,
`anchor_bubble_selftest` 195); **not tested in the headset**.

The owner, bout 189: "I still see through my body. Research how the CP2077 mod handled it and
compare our technique to theirs. The camera must be a fixed anchor with a bubble it can bounce
around in. Right now it feels like a ball on a chain."

Code: `src/game/AnchorBubble.h` (pure math), wired in `src/game/CameraProbe.cpp`
(`PlaceInBubble`, `PublishBubbleNeck`, `BubbleJointFromRoot`, `NearPitchDegrees`, and changes in
`CentreJin` and `CullNearEye`). Tests: `tests/anchor_bubble_selftest.cpp`.

## 1. The evidence (bouts 183 to 189)

The `JANK MARK` lines with the 4 s before each, and whole bouts in play (296 anchor seconds).
Bout 185's log is a copy of 184's (one game run), and bout 189's log was only in the game folder.
There are 19 marks; two are on the title menu, so 17 are in play.

- **The anchor lags its target.** "up to X cm from its target", per second: median 6.5 cm, p90
  24, max 89. On foot the median is 5.6; in the game's crouch it is 12.5, with a p90 of 29. It
  was over 3 cm in 13 of the 17 marks.
- **The game's crouch flickers.** In bout 183 the anchor's `crouch STARTS` fired 108 times, 59 of
  them while running. His hips sit at 81 to 83 cm, on the threshold, so the vertical time constant
  switched every 0.1 to 0.3 s. The mark gesture (both sticks, L3) also starts a crouch, in 11 of
  the marks, so the second after a mark is partly the mark's own doing.
- **The eye's guard pushes far beyond a lean.** It acted in 49% of the seconds, with a median push
  of 26.9 cm, a p90 of 48.7 and a max of 73.5, against `guard_back` 8. The push grows with speed:
  23.7 cm at 50 to 250 cm/s, 40 cm over 450.
- **The eye sank into the collar looking down.** Bout 189 (the "ball on a chain" bout), standing
  still and looking 53 degrees down, the eye went from 18.5 to -4 cm over his neck base in 2 s,
  and later to -12 cm. The floor pushed it up by up to 28.8 cm. Upright, the eye was 17.5 to 19 cm
  over joint 12. Marks looking down past 40 degrees: at least 4 of 17. Head yaw 120 to 176 degrees
  from his body while crouched: 3.
- **Room scale settles are large:** median 17.7 cm of Jin's move, p90 44.

## 2. How the Cyberpunk 2077 port does it

Local source at `C:\Apps\cyberpunk-vr-port` (MIT, credited in our README). The build ships the
Rust code: `CMakeLists.txt:177` turns `CVR_RUST_VRIK` on, and the C++ camera files are a
reference build only.

| Question | What CP2077 does | Where |
|---|---|---|
| Anchor | The game's own first-person camera (it follows the bone `Torso_fppCamera_Aim_JNT` after animation). The 5 camera bones are frozen against animation every pass: the swing is pinned to the rest pose, and only the twist about vertical is kept. | `rust/crates/cvr-rig/src/vrik/patch_camera.rs:884-951`, `locate_camera.rs:821-900`, `pose_hook.rs:559-650` (`camera_bone_freeze`), `vrik_arming.rs:462-467` |
| Eye offset | Computed once from the neutral rig: the camera sits **12 cm in front of the neutral neck** (10 for a woman) and **10 cm over the neutral eyes**. No animated head and no rendered-camera feedback goes into it. | `rust/crates/cvr-camera/src/anchor.rs:35-47` (`NECK_CAMERA_AHEAD_MALE`, `neck_camera_offset`) |
| Easing of the anchor | None: "BODY ANCHOR: no smoothing, glued to the camera". The old animated-head EMA is zeroed. | `pose_hook.rs:1087`, `body.rs:1662-1667` |
| The headset | Raw, no filter ("a VR view must be raw"). The recentre base is position plus yaw only. The offset is in the room frame, the mount in the body frame. | `cvr-xr/src/head.rs:3, 17-29`, `anchor.rs:58-66` (`compose_anchor_translation`) |
| Room scale | Strict by default: the character controller is moved by the headset's **neck** (the head less a 9 cm forward, 10 cm up lever) every tick, with native collision. No free zone and no easing. | `cvr-rig/src/vrik/roomscale_move.rs:313-509`, `cvr-body/src/roomscale.rs:209-221, 467-473`, `CyberpunkVR_BodyStrictUnderHead = 1` |
| How far the view leaves the body | Only at a wall: about 20 cm (capsule radius less 5 cm), then the view stops. No clamp in open space, no vertical clamp, no fade. | `roomscale_move.rs:271-302` (`head_lead_limit`), `roomscale.rs:487-530` |
| Not seeing inside | The camera placement above, plus the body bend may never get more than 1 cm ahead of or 1.5 cm above the eye target. The near plane is the game's own, never changed. There is no head mesh to hide (the game's first-person body has none). | `body.rs:522-531` |
| Crouch | The body's squat starts about 12 cm after the headset goes down; the view follows the headset 1:1. A deep real crouch triggers the game's. | `body.rs:1448-1481`, `cvr-body/src/crouch.rs` |
| Smoothing | None on the headset, the anchor or the capsule. Their older dead zones and the eased body follow are **off by default** because they "read as the body trailing the head". | `state_globals.rs:25-29`, `dead_zones.rs:39-55`, `roomscale.rs:40-133` |

In short: a rigid anchor on a stable body point, the eye placed well in front of the neck and a
little high, the headset raw on top of it, and the body pulled under the player's neck. It has no
bubble; its only "leash" is at walls. Its own history is the lesson for our chain: the eased
follows made the body trail the head, and were turned off.

## 3. Other mods and the general technique

- **Luke Ross, R.E.A.L. VR** (https://github.com/LukeRoss00/gta5-real-mod): position from the
  game's camera or head, rotation only from the headset, the horizon kept level, and the headset's
  offset added on top unbounded. GTA V's player model "does not even include a head", and the
  near clip was fixed for close body geometry. No clamp is documented.
- **UEVR** (praydog, `src/mods/VR.hpp`): `CameraForwardOffset`/`RightOffset`/`UpOffset`,
  `DecoupledPitch` (the game's pitch flattened, the headset alone pitches the view),
  `RoomscaleMovement` (the pawn absorbs the headset's level offset every frame, with a sweep
  against walls), and "Attach Camera to" a pawn component. It has no clamp of the offset either:
  room scale keeps it near zero instead.
- **Neck model** (Oculus SDK): the eye 8.05 cm in front of and 7.5 cm over the neck pivot. Ours
  (`neck_offset.txt`) is 10.5 back and 14.7 down.
- **Godot XR, character-body-centric room scale**: the body moves toward the head's neck, the
  origin shifts back by what the body managed, and if the head gets a few cm away from the body
  (a wall) the screen fades. Meta's comfort guide asks for a soft stop that slows before it holds,
  not an abrupt halt.
- **VRIK (Skyrim)**: the body is rendered under the headset, the head mesh is hidden within a
  distance tied to body size, and the body is set back so looking down does not put the eyes over
  or behind it. The defaults could not be read (Nexus refused the fetch).

Every full-body system found is head-first: the headset is the truth and the body is placed under
it about a neck pivot. Flat-to-VR mods without a body (Ross, UEVR) put the headset on a game point
and hide the body's inside with a headless model and the near clip.

## 4. Ours before, and why it felt like a ball on a chain

The view was built from these pieces, in this order (`OnSetPose`):

1. **The anchor**: his head joint 18, uprighted and turned, plus `eye_offset.txt` (0 forward,
   8 up). Its offset from his root was eased by the eye anchor's spring, 0.25 s, or 0.12 s
   vertically in the game's crouch (`EyeAnchor.h`, `PublishHeadOffset`, `PlaceEyeAnchor`).
2. **The headset's offset since the recentre** was added on top, unbounded (`ComposeView`).
3. **The eye's guard** (`GuardEye`) and **the eye's floor** (`FloorEye`) pushed the anchor, eased
   over 0.05 s, against his drawn neck base.
4. **The auto-centre** (`CentreJin`, in the pose job) moved his whole drawn body, up to 30 cm, so
   his head is under that eye.
5. **The spine lean** (`LimitLean`, `PoseSpine`) bent him toward the player's neck: up to 12 cm,
   faded out with speed, eased over 0.2 s. **The room scale** (`FollowSteps`) moved him under the
   player, except while the stick moves him.
6. **The near plane** grew to 34 cm looking down past 55 degrees (`view_near.txt` `down_cull`).

Why it was a ball on a chain:

- **The anchor swung behind his body.** It was a bobbing, leaning head, followed by a spring, so
  the view trailed every change of his animation: 6.5 cm at the median and 24 cm at p90, more in
  the game's crouch. The crouch's flicker at the hips' threshold switched the spring's time
  constant several times a second.
- **The guard and the auto-centre chased each other.** The guard moved the anchor. That anchor went
  to the pose job (`frame.eyeFromRoot`), and the auto-centre moved his drawn body under it, his
  drawn neck with it. In the next image the guard measured the same gap again, from the moved
  neck, and pushed by its last push plus the gap. It is a loop that grows, held only by the
  auto-centre's 30 cm limit and the eases. That is the 27 cm median and 73.5 cm max push, against a
  `guard_back` of 8. The floor's forward push fed the same loop.
- **His body hung from the eased view.** The auto-centre put his body under the eased eye, so his
  shoulders and hands trailed his own animation too.
- **Several eases in series** (the anchor 0.25 s, the guard and floor 0.05 s, the lean 0.2 s,
  the body twist 0.15 s), each on a different thing, gave the view and the body their own lags,
  so the view seemed to dangle from him.

Why the inside of his body still showed:

- **The eye sat over the neck opening.** The eye was his head joint plus 8 up, 0 forward: about
  18 cm over joint 12 and right above it, where a real head has its eyes about 10 cm in front.
  The player's neck (the eye less the neck model, 10.5 back and 14.7 down) therefore sat about
  10 cm behind his neck base. Looking down rotates the eye about the player's neck, so at 53 to
  60 degrees the eye came down to his neck base and into the collar: -4 to 3 cm over it in bout
  189, -12 at worst.
- **The opening is open.** His head is hidden (`CollapseHead`, joints 17 to 493 onto joint 12),
  and the armour is a shell with nothing inside at the neck.
- **The patches bounded the wrong things.** The guard bounded the player's NECK against a drawn
  neck that the auto-centre kept moving. The floor bounded the eye's height, but only after the
  view was already over the opening, and it moved the view while the player's head was still.
  The near plane at 34 cm hid the cavity's near rim, but cut whatever else was within 34 cm.
- **Nothing kept the eye in front of him.** Leaning back, a lagging lean, or the guard's own loop
  could still put the eye behind or above the opening.

## 5. The design (`anchor_bubble.txt`, on by default)

**One rigid anchor.** Joint 12, his neck base (or 10, his chest), **as drawn**: after the body
turn, the upright, the squared chest, the player's spine lean and the legs' drop. It is published
from every pose as an offset from his root, and added to his newest root. It has no easing.

**The player's neck on his neck pivot.** At the recentre, the player's neck is put on Jin's neck
pivot: joint 12 plus (`eye_forward` - 10.5, 0, `eye_up` - 14.7) in his level frame (his drawn
heading, world up). With the defaults (10, 22), the pivot is 0.5 cm behind and 7.3 cm over joint
12. The eye is that neck plus the neck model in the view's own axes. Looking level, the eye is
10 cm in front of joint 12 and 22 cm over it. Looking down 60 degrees, it is 17.5 cm in front and
5.6 over; at 80 degrees, 15.8 in front and at its height. It is always in front of the collar, as on a
real head. Today's eye height was about 18 cm over joint 12; CP2077 puts its camera 12 cm in front
of the neck and 10 cm over the eyes.

**The bubble holds the neck, not the eye.** Turning or nodding is a rotation about the neck, so it
is never clamped and the world never swims when the player nods. Only moving the neck (leaning,
stepping, crouching) meets the bubble. The bubble is measured from the drawn neck:

```
offset = (body neck + the player's neck since the recentre) - drawn neck      (his level frame)
shown neck = drawn neck + pivot + Hold(offset)
eye = shown neck + view.forward * 10.5 + view.up * 14.7
```

`body neck` is joint 12 before the player's lean and drop. Inside the bubble the view is exactly
the player's head on his body's own neck, 1:1, whatever the spine and legs did. Past it, the neck
is held against what is drawn, so a lagging or limited lean cannot put the eye into him.

**Its shape:** an ellipsoid with a half axis each way: 15 cm forward, 5 back, 15 to each side,
10 up, 5 down. It is smooth across the axes' planes. The back and the bottom are short: leaning
back past 5 cm, looking down 80 degrees still leaves the eye about 11 cm in front of joint 12.
**The bounce:** the last 3 cm inside the edge are a cushion, an exponential approach with the same
speed at its start. The neck slows onto the edge and never passes it, and the view's speed never
steps.

**Past the edge**, the room scale moves Jin under the player as before (`RoomFollow.h`,
unchanged). (Since section 8, strict room scale keeps him under the player all the time, and the
bubble across the floor is only the wall lead.) As he moves, the view travels with him toward the player's real head. While the stick
moves him (when room scale does not follow), the bubble holds the view on his body.

**What it replaces on foot:** the eye's guard and floor are not run, and the auto-centre
(`CentreJin`) is faded out, because the body is no longer put under the view; that is the loop
above. The eye anchor's spring still runs, but its result cancels: the view is placed from the
drawn neck. The hands hang on the same anchor (`frame.eyeFromRoot`), so they stay with the view.
The spine lean (`LimitLean`) is unchanged; it is now only how his chest looks, because the
bubble does not depend on it.

**The near plane.** `near_cull` (16.5 cm) stays, applied each frame as before. The growth to
34 cm looking down is not used while the bubble owns the view (`NearPitchDegrees`): the eye is now
in front of his chest, and looking down 60 degrees his chest and belly should be roughly 15 to
30 cm away along the view (an estimate: a real chest's front about 12 cm in front of the neck
base), so a 34 cm plane would cut the shell open, which is the thing to avoid.
`down_cull 1` in anchor_bubble.txt keeps it.

**The near hide** (`near_hide`, 14 cm). Looking down or turning the head toward a shoulder brings
the eye near the collar's front rim or a shoulder pad, inside the near plane, which would cut them
open. On foot, as in the saddle (`NearCull.h`), his trunk's joints within 14 cm of the eye are
shrunk instead. The chest (joint 10, which carries the torso), the arms and the hands are never
hidden. Looking level the collar's and shoulders' joints should be well over 14 cm away (an
estimate from the eye's place, not measured: the joints' names are not known), so nothing should
be hidden then; the log line below shows what is. The head stays hidden as before (`CollapseHead`); the neck
cap (`collar.txt`) stays off.

**The handover.** When the bubble starts or stops, the view and the auto-centre blend over
`handover` (0.2 s, smoothstep): mounting and dismounting, the end of a cutscene, a pose that was
not read. In play the share stays 1 and nothing eases the anchor.

### Riding, cutscenes and the rest

- **Riding: not used.** The saddle keeps its own camera. The eye anchor's ride mode, `RideHeight`
  against the horse's gait, the seat centre and lift that put his upper body under the view, and
  the 18 cm near cull. Rigid on his neck, the whole gait's bounce would be in the view, and the
  saddle path is head-first on purpose. None of the 17 marks was riding. Handed over in 0.2 s at
  mounting and dismounting.
- **Cutscenes in his eyes: not touched.** `CutscenePov.h` places them on its own path. His pose
  is not published in a cutscene, so the bubble hands back and comes in again 0.2 s after.
- **Climbing and the game's moves (finishers): used.** The view is rigid on his drawn neck. His
  body is the game's there, and the old `move` mode already followed his head almost rigidly
  (0.02 s).
  Other people in them (2026-12-11, `docs/HEADWEAR.md` "The finisher pass"): the foe the move
  pulls into Jin is pushed out of the view by at most `body_pair_push` (10 cm, the view only) and
  hidden from 22 cm until the move lets go. The view's turn stays the headset's.
  The view's heading in the game's kill moves (2026-12-15, `src/game/MoveFollow.h`): the
  position always followed (the bubble), the heading did not, so a backstab that turned him
  150 to 180 deg (`turn:` view-root -7 -> -179) left the player looking away from the kill and
  the eye (`eye_forward` along HIS heading) behind his own shoulders. Now, in a finisher,
  execution, assassination, backstab, end of suffering, tanto impale or Kage-Kubi cut, a turn of
  45 deg or more (`head_view.txt move_follow_turn`) is followed by ONE snap of the view's heading
  with the snap's quick fade (`move_follow_fade`), never a smooth turn; smaller turns are left to
  the player's head. 0.4 s after the move the view is handed back as it is (no snap back).
  `move_follow off` turns it off. Log: `move follow: START`, `SNAP`, `END` (his turn, the snaps,
  the most not followed, the eye from his head joint).
  Headset test 13:21-13:24: backs better, fronts unchanged. The player's gaze was within 21 deg
  of his heading at every start (the logged 62-175 deg "apart" was the room's heading, which
  never shows where the player looks), and he turned under 45 deg, so nothing snapped. Added:
  the START aligns the GAZE (not the room's heading) by one snap if 45 deg or more apart, and
  the head lead (`move_follow_head`): the eye also takes his head's own motion from his neck
  base since the start (a bend, a lunge; his level frame, at most 40 cm, eased in 0.15 s and
  out 0.35 s), since the eye sat up to 36 cm from his head joint and once went into the victim.
  2026-12-16 ("assassinations point me backwards"): the follow's sums were right, but nothing
  checked where the player LOOKS. Genjutsu's swap set the room's heading to his facing, leaving
  the gaze 91 deg off (the headset's own turn in the room; tsushimavr.2.log 09:43:07), and the
  hand-back left a gaze 151 deg behind him (tsushimavr.9.log 14:46:07), so the body then spun
  round to it. Now the swap and a view reset by a jump turn the GAZE onto him; in the move a gaze
  90 deg or more from his heading (`move_follow_back`) is aligned at once (rebasing the follow, so
  no turn counts twice), and the hand-back aligns it the same way; the 0.4 s tail holds his
  heading at the let-go (it was the body turning to the view). Log: `move follow: HEADINGS` (his
  heading and the gaze at the start, each snap S/T/B/E with its ms, and at the end).
  Owner ~12:20 ("back it up a bit so the tilt is slightly down, so you see the action"): in the
  kill moves the eye goes `move_back_cm` (40) back along his heading and `move_up_cm` (20) up, and
  the room pitches `move_tilt_deg` (12) down about the axis across his heading (the headset's own
  pitch untouched). It eases in and out between 40 and 120 ms of the snap's quick fade (black
  then), and is exactly gone after. Log: `move view: IN` / `OUT`. Owner ~13:00: while the view
  is moved his head, hair, mask, helmet and the creator's pieces are drawn in it (the view-only
  hide lifted as the creator's preview lifts it, `headwear::LeaveFirstPerson`), from inside the
  fade's black until the view is back. Log: `move view: his head SHOWN` / `hidden again`.
  **2026-12-22: the view is never turned by a kill** (`src/game/KillReturn.h`); see "A kill move's
  phases" below, which replaces the snaps described above unless `move_follow_mid on` or
  `move_back_cm 0` is set.
- **The flashback's young Jin: not used** (his rig is not the grown one).
- **The game's crouch:** his neck goes down with him at once (no spring, no crouch mode). A real
  crouch drops his legs as before (`DropGoal`); the neck as drawn includes that drop, so the view
  follows the player 1:1. Where his legs cannot follow, the bubble holds the view 5 cm under his
  neck pivot.

### A kill move's phases, and the rule (2026-12-22)

**The rule: the view's heading in the room is the player's, before, during and after a kill. The
samurai is turned to the view, never the view to the samurai.** Not tested in the headset yet.

What the logs of 2026-12-17 and 12-18 showed (bouts 375 to 409, 85 kills). At the hand-back the body
was 30 degrees or more from the gaze in 27. In 11 of them it was over 90, and the hand-back turned
the **view** onto the body by 102 to 173 degrees. The start's alignment did it twice more (70 and 165
degrees), and there the still eye stood behind the two along the gaze from before it, so the view
then looked away from them. The kills that ended turned furthest: the parry counter's finishers
(`standoff_attack_1` 105 and 146 degrees, `dfg_chain_finisher` 105 and 120) and eight finishers whose
own name was not logged (101 to 180; the new line has each move's key). The tanto's other backstabs
ended turned by 93 at most.

| Phase | The view | The body |
|---|---|---|
| In (the blink, 0 to 220 ms) | goes to the still eye behind the two, along the player's own gaze; no turn | let go to the game in 0.25 s |
| During | stands; turned only by the head and the player's own turns | the game's |
| Out (the same blink) | back on the body's neck, the heading as it was | at 50 ms, in the black: turned onto the gaze at once, upright |
| After | the player's | faces the gaze; held there until the samurai stands or walks (1.3 s at most); the arms come back over 1.3 s as before |

- **Only the player turns the view.** Smooth turn follows the game camera, which swings by itself in
  a kill (bout 405: 91 degrees in one second). In a kill and for 1 s after, only the part that goes
  the stick's way counts, at most 360 degrees a second (`PlayerPart`).
- **The body used to come round with the arms' 1.3 s ease**, in sight, and carried the eye with it:
  the eye hangs on the neck and the body's heading. `BodyReturn` gives the turn and the posture
  back whole in the black. The arms keep their ease.
- **The head lead is not used with the still view**: after the move it slid the eye back over
  0.35 s, longer than the blink.
- **The stick** needs no change: the game moves the samurai relative to the view it is given, and the
  view no longer turns. The game's own root is not written. It may face another way after a kill, as
  it often does in free play, and it turns as the samurai starts to walk.
- **Chained kills:** the next one takes the body from where it is over 0.15 s; the first one's turn
  is dropped if its black had not come. **A hit or a lock break** ends the move, and the hand-back is
  the same. **A load or a menu** in a kill sets the view anew, and the still eye with it. **Death or
  a down:** the body is the game's, as before. **Another of the game's moves** that holds the body
  past the black: it comes round by the old ease, and the log says so.
- **Past half a circle:** `SharedTurn` follows the turn the short way while only a part of it is
  drawn, so it cannot jump from +90 to -90.
- **No new fade.** The two blinks of the still view were there already.

The log, one line a kill, 2 s after it: `kill view: the game's finisher (name key): he turned ...;
the view: 0 by the mod, ... by the player's own turns; given back ...; the body turned onto the view
in the blink, by N deg at N ms, within 15 deg of the gaze at N ms, up to N deg off in sight before;
the stick pushed at N ms, he went N deg off its way`. Right is: 0 by the mod, turned in the blink,
0 deg off in sight.

## 6. Settings and the log

`anchor_bubble.txt` (on with no file; in the launcher's list of switches and the uninstaller's),
one `name value` a line, `#` comments:

| Name | Default | What |
|---|---|---|
| `off` | - | `off 1`: today's camera (the eye anchor, the guard, the floor, the auto-centre) |
| `joint` | 12 | the anchor: 12 (neck base) or 10 (chest; then measure `eye_up` from it) |
| `eye_forward` | 14 (was 10) | cm in front of the anchor, the eye looking level |
| `eye_up` | 30 (was 22) | cm over it |
| `eye_floor` | 12 | cm: the final eye never under this over his drawn neck base (soft); 0 off |
| `eye_ramp` | 6 | cm: the floor eases in from `eye_floor + eye_ramp` down |
| `forward`, `back`, `side`, `up`, `down` | 15, 5, 15, 10, 5 | the bubble's half axes for the player's neck, cm (with strict room scale, forward, back and side are no more than `room_scale.txt`'s `lead`, 10) |
| `soft` | 3 | cm: the cushion inside the edge |
| `handover` | 0.2 | s: the blend in and out (never in play) |
| `near_hide` | 0 (was 14) | cm: his trunk's parts this near the eye hidden on foot; 0 off |
| `down_cull` | 0 | 1: keep view_near.txt's growing near plane looking down |

The log:

- When read: `anchor: bubble ON (the defaults): joint 12, the eye 10 cm in front of it and 22
  over ...`.
- When it starts or stops: `anchor: bubble IN USE (...)` or `anchor: bubble NOT USED: riding:
  the saddle's own camera` (or `no fresh pose of his`, `Jin's body is not his`, `off`).
- Once a second while in use: `anchor: bubble (joint 12): the player's neck F forward L left U up
  cm from his drawn neck on average, M at most; free A, cushion B, held at the edge C of N images,
  pulled in up to P cm; the eye at least H cm over his neck base and D from it; share 1.00`.
- `anchor: bubble near_hide: N joints near the eye hidden (within 14 cm): ...` while it hides any.

## 7. The headset test

Start from the launcher (TsushimaVR.exe), record the bout, then the test form. No
`anchor_bubble.txt` at first. The log must say `anchor: bubble ON (the defaults)` and, in play,
`anchor: bubble IN USE`.

1. **Standing (1 min).** Look around, lean a little each way. The view is steady on his body,
   with no swing or lag after his animation. Log: `free` most images.
2. **Looking down (standing, walking, crouched, in a combat stance).** Look down slowly to as far
   as you can, and turn the head toward each shoulder. You should see his chest and belt from
   outside, never the inside of the armour or the collar's ring. A shoulder pad close to the eye
   may vanish (near_hide) rather than show its inside; note it. Log: "the eye at least H cm over
   his neck base" stays positive.
3. **Leaning (standing).** Lean forward, back, sideways, slowly and quickly. Forward and to the
   sides there should be about a hand's width of free movement, then a soft stop; back and down,
   only a few cm. Then a real step: Jin follows and the view goes with him. Log: `cushion` and
   `held at the edge` only at the end of a lean.
4. **Walking and running (1 min).** No trailing, and no view pushed or dragged. **Watch the bob:**
   the anchor is now rigid, so his trunk's walk and run bob reach the view (the spring took it
   out before). Comfort 1 to 5.
5. **The game's crouch (5 times) and crouch-walking.** The view goes down with him at once and
   comes back up at once, with no flicker at the threshold.
6. **A real crouch.** The view follows you down 1:1 while his legs bend.
7. **Fights, a finisher, a climb.** The view stays on his neck through them.
8. **Riding (1 min), mounting and dismounting.** As before, with no jump at either.
9. **A cutscene in his eyes**, then back to play: no jump.
10. **The toggle.** Save `anchor_bubble.txt` with `off 1`: today's camera (log `bubble OFF`).
    Delete it.

The form: comfort 1 to 5 for steps 1, 3, 4 and 8; the inside of the body seen (where, which pitch);
the bubble's size (too tight, right, too loose) forward, back and down; the bob while running; any
jump at a handover. To tune: `eye_forward 12` or `eye_up 24` if the collar still shows looking
down; `back 3` and `down 3` for a tighter back and bottom; `forward 20` for a looser front;
`near_hide 0` if parts vanish that should not.

## 8. Strict room scale and the camera on it (2026-12-05 night)

The owner after bout 192: "do the camera and rework the room-scale movement to be super
sensitive." The bubble only bounds the view; as long as his body stayed where it was until the
player had stepped 8 cm (35 for a lean), the view had to be held away from where his body was not.
The Cyberpunk port does it the other way round: the body is always under the head.

Code: `src/game/RoomFollow.h` (`Settings`, `Parse`, `Mover::UpdateStrict`, `LeadExcess`,
`LagStats`), `src/game/RoomMove.cpp` (`SetStrict`, `AskStrict`), `src/game/AnchorBubble.h`
(`WithLead`, the eye's floor in `Place`), `src/game/CameraProbe.cpp` (`FollowSteps`,
`StrictLeadExcess`, `RoomStrictActive`, `RoomFollowAllowed`, the recentre step, `PlaceInBubble`).
Tests: `tests/room_follow_selftest.cpp` (168 checks), `tests/anchor_bubble_selftest.cpp` (195).

### 8.1 The model (the port's `roomscale_move.rs:313-509`, `roomscale.rs` with strict on)

- **Every update of the game** (the hook in `+0x93FA80`, `RoomMove.cpp`), Jin is moved by all of
  what the player's neck (the headset less the neck model, `neck_offset.txt`) leads his. The
  camera measures it each image (`NeckLean`, after the room has taken in what was moved) and asks
  for it with the total it had already taken in (`AskStrict`). The hook takes off what it has
  moved since, so an ask is moved once however many updates the game runs per image, and moves
  the rest at once. No dead zone, no STARTED or STOPPED, no easing. Only a catch-up (after a pair,
  a climb or the horse) meets the limit, 400 cm/s.
- **The camera does not move when he does**: the room's centre moves as far (as before,
  `WorldToRoom`), so the view is the headset, raw, and his body comes under it.
- **The stick** is no longer a reason to stop. The game moves him by the stick and the player's
  own moves are added on top. The game's own step is expected to carry on as in the last update
  (at 150 updates a second it changes by well under a mm), so the stick is not taken for a wall.
- **Walls** (the port's `head_lead_limit`, `roomscale_move.rs:271-302`, `roomscale.rs:487-530`):
  our move is added after the game has checked his step, so the game answers it in the next
  update by pushing him out of the wall along its normal. That push back (no bigger than the move)
  is taken off the total and is at once a wall: the part of the moves toward it is left out, so he
  slides along it; a second wall met while sliding is a corner. The player's neck may lead him by
  the **lead** (an ellipse in his level frame: `lead`, 10 cm, forward and to the sides; the
  bubble's 5 behind). Past it the view stops, and what is past it is dropped from the room (the
  port's "consumed") in the recentre step, before the view is composed, so stepping back from the
  wall moves the view at once. The wall lets go when the player's neck comes back within 1 cm of
  his, turns away from it, or when a 0.5 cm try every 0.3 s is not pushed back (a door, a person
  who moved away). A game's move much bigger than ours (a hit, a stagger) is its own, not a wall.
- **While he cannot follow** on foot (climbing, rolling, in the air, a game's move, a pair that
  holds him) the same lead holds the view and the rest is dropped, so nothing big is left to catch
  up when it ends. Riding and cutscenes: no room scale, as before.
- **Stairs and slopes**: only X and Y are moved; the game keeps him on the ground in its next
  update, as before. A riser the game takes for a wall is a wall.
- **His feet**: the steps of `NativeStep.h` are kept (cheap: his feet stay planted and step when
  he is moved out from over them), with `no_room_steps.txt` as before.

### 8.2 The camera on it

With his neck always under the player's, the bubble is only the wall lead: `WithLead` cuts its
forward, back and side half axes to `lead` while strict room scale is on. Up and down stay: room
scale never moves him up or down (the legs' drop does). In open space the player's neck is inside
it all the time, so the view is the headset 1:1 on his neck pivot.

**The eye on the skeleton.** Joint 12 is his neck base (it "pulls up the neck and collar",
RE-NOTES). His head joint 18 is about 10 cm over it and right above it: the old eye (joint 18
plus 8 up) measured 17.5 to 19 cm over joint 12 standing (bout 189). His own eyes would be about
18 cm over joint 12 and 9 in front. No joint dump of the head was read for this; these are from
the logged heights. The owner's tune, now the default, puts the eye 30 over and 14 in front:
about 12 cm over and 5 cm in front of his own eyes. The port does the same kind of thing (its
camera 10 cm over the neutral eyes and 12 cm in front of the neck, `anchor.rs:35-47`), and it is
what keeps his collar and chest outside the 16.5 cm near plane. So the skeleton check keeps 30
and 14. The player's neck pivot (the eye less the neck model, 10.5 back and 14.7 down) lands
3.5 cm in front of and 15.3 cm over joint 12, about 5 cm over joint 18. Nodding turns the eye
about that pivot, so looking down brings it forward over his chest, not down into it:

| Looking down (deg) | Eye in front of joint 12 (cm) | Over it, the neck model alone | With the floor (12, ramp 6) |
|---|---|---|---|
| 0 | 14.0 | 30.0 | 30.0 |
| 30 | 19.9 | 22.8 | 22.8 |
| 45 | 21.3 | 18.3 | 18.3 |
| 60 | 21.5 | 13.6 | 14.4 |
| 75 | 20.4 | 9.0 | 12.4 |
| 90 | 18.2 | 4.8 | 12.0 |

The old defaults (10, 22) gave 5.6 cm over at 60 degrees: the 3 to 9 cm of bout 192. A real
head looking at its own chest also bends the lower neck, so the eye can sink further than the
model; that and the hunched animations are what **the eye's floor** is for: the final eye is never
under `eye_floor` (12 cm) over his drawn neck base, eased in over `eye_ramp` (6 cm) with no step
(`LeanBody.h SoftFloorPush`, the same 12 cm as lean_body.txt's floor). It moves only the eye's
height, and only that low. The torso cannot be in front of the eye: his body is under the neck
pivot, behind and under the eye at every pitch.

`near_hide` is off by default (the owner, bout 192); the near plane stays at near_cull.

### 8.3 Settings

`room_scale.txt` (the launcher's "Room scale" switch, on by default, writes it empty): there turns
room scale on, and what it holds picks the mode. One word or `name value` a line, `#` comments:

| Name | Default | What |
|---|---|---|
| `strict` | on | his neck kept under the player's every update (an empty file too) |
| `legacy` | - | the follow of before: steps from 8 cm (35 for a lean), eased, not with the stick |
| `lead` | 10 | cm (4 to 30): how far the player's neck may lead him at a wall, forward and to the sides |

`anchor_bubble.txt` as in section 6, with the new defaults and `eye_floor`, `eye_ramp`.

### 8.4 The log

- When read: `room: scale ON, STRICT: his neck kept under the player's every update, no dead
  zone; at a wall the player's neck leads him by up to 10 cm, then the view stops ...` (or
  `LEGACY`, or `off`).
- At each wall: `room: strict, BLOCKED by a wall (toward X, Y in the world): he slides along it
  ...`.
- Once a second: `room: strict, the player's neck from his: median M cm, X at most (N images
  followed, W waited); moved A cm, pushed back B cm; at a wall in K images, the lead dropped D cm
  in J; the eye over his neck base: median H cm, L at least (U images without it); the view moved
  by itself V cm at most in an image (I images)`.
- The bubble's line gains `the floor (12 cm) lifted it in N images, up to P cm; strict room
  scale (the lead across the floor)`.

**The expected numbers.** The camera and the hook run on one thread (bout 192: `threads: camera
54644, Jin 54644`) at about 150 game updates a second, and the headset's pose is new 72 times a
second. In open space the lag is what the player's neck moved since the last update. Standing,
looking around and leaning: **median under 0.5 cm, at most about 1 cm**. Walking briskly in the
room (1.4 m/s): median under 1 cm, at most about 2 cm (one headset frame). `pushed back` near 0
and no walls in open space; `the view moved by itself` under 0.5 cm. At a wall: `BLOCKED`, `at a
wall in` most images while the player leans into it, `the lead dropped` what the player walked
past the lead. The eye: median about 25 to 30 cm standing, never under 12.

### 8.5 Risks

- **Sliding.** Every lean now moves his whole body, not his spine first (the port does the
  same): bending forward to look at the ground slides him forward. His feet step when they are
  left behind (NativeStep), but a slow lean may read as a slide. `lead` and `legacy` are the outs.
- **Walls.** The game checks his step before our move, so a move into a wall shows him inside it
  by up to one update's move (under 1 cm at a walk, up to 2.6 cm in a catch-up) for an update or
  two, and by a 0.5 cm try every 0.3 s while the player leans into it. A push back under half of a
  slanted move is taken as a wall one update later. A game's own move against ours and about as
  big (within 1.5 times ours) is taken for a wall for at most 0.3 s.
- **Stairs and slopes**: if the game takes a riser for a wall, he stops at it and the player's
  neck leads by up to 10 cm; going down, the game drops him in its own update.
- **The horse**: no room scale while riding. Mounting and dismounting hand over in 0.2 s as
  before; what the player moved in the saddle is caught up after dismounting at up to 400 cm/s
  (a quick slide of his body, not of the view).
- **The game's moves and pairs**: room scale waits; the lead holds the view and drops the rest.
- **Untested**: the lag, the walls and the eye's floor are tested offline only.

## 9. The headset test for strict room scale

Start from the launcher, record the bout, then the test form. `room_scale.txt` on in the
launcher (empty), no `anchor_bubble.txt` (delete the live tune: it is now the default). The log
must say `room: scale ON, STRICT` and `anchor: bubble ON (the defaults): joint 12, the eye 14 cm
in front of it and 30 over (looking level), never under 12 cm over it`.

1. **Standing (1 min).** Look around, lean a little each way, sway. His body stays under you;
   nothing trails. Log: lag median under 0.5 cm, at most about 1.
2. **Looking down (standing, walking, crouched, combat stance).** Slowly, as far as you can, and
   toward each shoulder. His chest and belt from outside, never the armour's inside or the collar
   ring. Log: the eye at least 12.
3. **Stepping in the room.** Small steps (2 to 5 cm) and big ones, quick and slow, each way. He is
   under you at once: no start or stop, no catch-up after the step. His feet step. Log: lag at
   most about 2 cm.
4. **Leaning far forward** (to look at the ground). Does his body sliding forward feel right, or
   like a slide?
5. **A wall** (and a corner, a fence, a door frame). Walk into it, lean over it, walk along it,
   step back. The view stops about a hand's width past his body and never goes into the wall;
   stepping back moves the view at once; along it he slides. Log: `BLOCKED`, `the lead dropped`.
6. **Stairs and a slope**, up and down, by stepping in the room. Note any stop at a step.
7. **The stick** while stepping or leaning: run, and step aside at the same time. He follows
   both, with no wall where there is none.
8. **Riding, mounting and dismounting** (1 min). No jump of the view.
9. **Fights, a finisher, a climb.** No pull of his body after them.
10. **The toggle.** `room_scale.txt` with `legacy`: the follow of before (log `LEGACY`). Then
    empty again.

The form: comfort 1 to 5 for steps 1, 3, 5 and 8; the inside of the body seen (where, which
pitch); sliding (none, a little, too much); walls (stopped right, too early, too late, into it);
stairs. To tune: `lead 6` or `lead 15` in room_scale.txt; `eye_floor 15` in anchor_bubble.txt if
the collar still shows looking far down; `eye_up 26` if the view feels too tall.
