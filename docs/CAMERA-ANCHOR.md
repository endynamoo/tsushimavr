# The camera anchor and its bubble

Status (2026-12-05): built on `feat/anchor-bubble` (from `test/stereo-jank`), tested offline
(`anchor_bubble_selftest`, 75 checks; all 101 selftests pass), **not tested in the headset**. On
by default; `anchor_bubble.txt` with `off 1` gives back today's camera (the eye anchor, the eye's
guard and floor).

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
unchanged). As he moves, the view travels with him toward the player's real head. While the stick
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
- **The flashback's young Jin: not used** (his rig is not the grown one).
- **The game's crouch:** his neck goes down with him at once (no spring, no crouch mode). A real
  crouch drops his legs as before (`DropGoal`); the neck as drawn includes that drop, so the view
  follows the player 1:1. Where his legs cannot follow, the bubble holds the view 5 cm under his
  neck pivot.

## 6. Settings and the log

`anchor_bubble.txt` (on with no file; in the launcher's list of switches and the uninstaller's),
one `name value` a line, `#` comments:

| Name | Default | What |
|---|---|---|
| `off` | - | `off 1`: today's camera (the eye anchor, the guard, the floor, the auto-centre) |
| `joint` | 12 | the anchor: 12 (neck base) or 10 (chest; then measure `eye_up` from it) |
| `eye_forward` | 10 | cm in front of the anchor, the eye looking level |
| `eye_up` | 22 | cm over it |
| `forward`, `back`, `side`, `up`, `down` | 15, 5, 15, 10, 5 | the bubble's half axes for the player's neck, cm |
| `soft` | 3 | cm: the cushion inside the edge |
| `handover` | 0.2 | s: the blend in and out (never in play) |
| `near_hide` | 14 | cm: his trunk's parts this near the eye hidden on foot; 0 off |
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
