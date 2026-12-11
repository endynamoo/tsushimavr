# The lean, and seeing inside the body

> **Status (2026-12-10):** ✅ confirmed in the headset (README: a spine that leans and a body that turns to your view).

Bout 181 (2026-12-05): the owner marked 14 jank moments with the both-stick double click. The
easy two were "the lean" and "being able to see inside the body". The screen recorder died at
1:37, so this is from the log alone (`spine:`, `head:`, `turn:`, `room:` and `anchor:` lines,
the 4 s before each `JANK MARK n`). Code: `src/game/LeanBody.h` (pure math,
`tests/lean_body_selftest.cpp`), wired in `src/game/CameraProbe.cpp` (`LimitLean`,
`PublishDrawnNeck`, `GuardEye`).

## Where the lean comes from

- **CameraProbe, camera update**: `nativespine::NeckLean(centre, restView)` is the player's
  neck since the last recentre (the view less a neck model, so looking around does not count).
  The room scale's moves of Jin shift the recentre with him, so this is what room scale has not
  yet followed.
- **CameraProbe `FollowSteps` (RoomFollow.h)**: the room scale does not follow while the stick
  moves Jin (`xr::PlayerMoving()`). Whatever the player drifts while running stays in the lean.
- **CameraProbe `PoseJinSpine` -> NativeSpine.h `PoseSpine`**: bends the spine so his neck base
  moves by that lean, up to 45 degrees of bend, at any speed.
- **NativePosture.h `Straighten`/`UprightHead`**: separately take out the game's own run lean
  (the head 28 cm ahead of the hips running against 7.5 standing).
- **EyeAnchor.h / `PublishHeadOffset`**: the eye anchor is his drawn head (upright, turned),
  plus `eye_offset.txt` (0 forward, 8 up); the player's head offset is added on top
  (`ComposeView`). **HeadTracking** gives that head pose.

## Bout 181, before

The spine lean (|lean|, cm) by Jin's speed, one line a second:

| speed (cm/s) | seconds | median | p90 | max | over 12 cm |
|---|---:|---:|---:|---:|---:|
| 0-50 | 89 | 3.5 | 24.0 | 50.2 | 19% |
| 50-150 | 12 | 3.9 | 17.9 | 44.3 | 17% |
| 150-350 | 50 | 8.9 | 31.9 | 41.8 | 36% |
| 350 and more | 92 | **14.0** | 27.5 | 45.5 | **60%** |

The game's crouch made no difference (median 6.8 crouched, 8.9 not; 38% over 12 cm in both),
so the cause is not the crouch animation: it is the player's drift while the stick runs him,
which the room scale does not take up. Running with over 12 cm: 27 seconds behind him, 26 to
his side, 2 ahead (median 21 cm behind). The neck moved up to 28.7 cm (median 8.3).

The head against the hips (level, cm): the game's head is 47 cm ahead of the hips running
(median), the drawn one 7.5 (Straighten works). Standing still the drawn head is 7.9 cm ahead
at the median but **63 cm at p90**: the game's hunched combat or crouch poses, where the
upright is not wanted, put his head far ahead and low; the eye goes with it.

At the marks (the 4 s before): marks 9, 10, 12, 13 and 14 had leans of 22 to 46 cm at 500 to
680 cm/s; marks 5, 6, 8, 14 had the drawn head 51 to 64 cm ahead of the hips; mark 6 also had
the room scale move the view by itself 12.3 cm in one image.

The "head unturned / drawn ... apart 64 cm" figures in `head:` lines are not a gap between the
eye and the body: they are the same head before and after the body turn (the turn swings it
around the hips).

## The fixes

1. **The lean** (`LimitLean`, every pose of Jin, both eyes share one): limited to 12 cm
   sideways, faded by Jin's speed (all of it under 150 cm/s, none over 350, smoothstep), then
   eased (0.2 s). The height part is the legs' and is not changed.
2. **The eye's guard** (`GuardEye`, every camera update): his drawn neck base (joint 12, after
   the spine) is published from each pose. The player's neck (the view less the neck model) may
   be at most 8 cm behind it along his facing, 20 cm to either side, and 10 cm under it; what is
   over moves the whole view (the anchor, so the lean and the hands do not change), eased over
   0.05 s. It is measured from the neck model, not the eyes, so looking up or down never sets it
   off. On foot only. Logged once a second while it acts: `lean: the eye's guard moved the view
   out of Jin's neck in N of M images, up to X cm ...`.
   Moving the eye was chosen over hiding meshes near it: the near plane (16.5 cm) already hides
   what is closest, and the rest of the torso is only seen from inside when the eye is in it, so
   keeping the eye out is the robust half.

`lean_body.txt` (on without it; listed in the launcher's switches and the uninstaller):

```
off 1            the lean as before, and no guard
max_lean 12      cm
fade_start 150   cm/s
fade_end 350     cm/s
ease 0.2         s
guard 1          0: no guard
guard_back 8     cm
guard_side 20    cm
guard_low 10     cm
eye_floor 12     cm over his neck base, up his chest; 0: no floor
eye_ramp 8       cm: the soft zone
eye_forward 3    cm in front of his neck base, near the floor
```

## After (bout 181 replayed through the new lean, ease left out)

| speed (cm/s) | median | p90 | max | over 12 cm |
|---|---:|---:|---:|---:|
| 0-50 | 3.5 | 12.0 | 12.0 | 0% |
| 50-150 | 3.9 | 12.0 | 12.0 | 0% |
| 150-350 | 2.7 | 7.7 | 12.0 | 0% |
| 350 and more | **0.0** | 0.0 | 0.0 | 0% |

What the spine no longer takes is the view's: over 150 cm/s a median 11.6 cm (p90 26.9, max
45.5) of the player's offset is left. The guard keeps that out of his neck: behind him past
8 cm and beside him past 20 cm, the view is held at the limit. So while running, the view stays
on his head (as without room scale) instead of his body leaning under it.

## Expected in the headset

- Running or sprinting: Jin's chest stays upright, no 20-45 cm leans; the view stays at his head.
  If the player drifted back while running, the view is held at most 8 cm behind his neck.
- Standing: lean as before up to 12 cm; past that the view goes on without his chest, and the
  room scale moves him as before.
- Hunched poses and crouch-walking: if the eye would end up under his neck base by more than
  10 cm, it is held up; check that looking down does not show the inside of the collar.
- Watch for: the view being held while leaning back hard standing still (guard_back 8 plus the
  12 cm of lean, then the room scale), and any steps in the view when the guard switches
  between behind and the side (eased, 0.05 s).

Not covered: the room scale still does not follow while the stick moves Jin; making it follow
(or recentre) after a run would take the drift away at its source.

## The collar hole (bout 183, with footage)

`bout183_marks_1to3.png` (marks 1 to 3, the 3 s before each; `bout183_part1.mp4`, 60 fps):
looking down while walking on a path (the log: `gaze-cam` -40 to -68 degrees at marks 2 and 3),
the player sees into Jin's chest armour from above. The armour's neck opening is open, and the
hollow inside of the torso, the shoulder-guard rings and the belt show through it as a dark
cavity, where a real body would show the chest's front and the tops of the shoulders.

The cause (high confidence for the opening, medium for the exact numbers):

- **The opening is open because the head is hidden.** `CollapseHead` (camlock's `hidden=` count
  climbs every image) scales joints 17 to 493 (skull, face, hair, helmet, mask) to 1e-4 onto the
  neck base, joint 12. The head mesh's neck goes with them, and the body's armour is a shell
  with nothing inside it at the neck. `eye_sphere_hide.txt` (off by default) hides only what
  reaches into the eye's sphere, but looking down that is the neck as well. NearCull.h (the
  saddle and the game's moves only) hides joints near the eye; it does not close the opening.
- **The eye sits over it.** The anchor is his head joint plus `eye_offset.txt` (0 forward, 8 up):
  about 23 cm over joint 12 and not in front of it, where real eyes are about 10 cm in front of
  the neck. Pitching down, the player's own neck brings the view about 7 cm forward and 16 cm
  down at 60 degrees (the neck model, 10.5 back and 14.7 down), so the eye ends up a few cm in
  front of joint 12 and 5 to 10 cm over it: right over the opening. The eye's guard
  (`guard_low` 10) allows that, and in bout 183 it acted in 40 of 116 images around mark 2 while
  the game's crouch came and went (`anchor: ... crouch, up to 25.4 cm from its target`).
- His shadows cannot be kept by editing joints: the pose buffer feeds every pass, shadows too
  (HEAD-SHADOW-PLAN.md section 2). So the head is missing from his shadow today, and hiding the
  collar's joints would take theirs too.

The fix (stage a, `collar.txt`, on by default): **a cap over the opening**, drawn with the gadget
meshes (render/GadgetMesh.h) after his body's occluders: a dark flat dome (`kCollarCap`, a unit
ball scaled 7.5 x 7.5 x 3 cm) on joint 12, 1 cm up his chest, in his chest's axes. Only the
player's view has it (the mod's own draw, after the game's frame), so his shadows are as they
were. Faces turned away are not drawn, so from under or inside it shows nothing; his arms and
hands in front of it hide it (the occluders). It is shown only while his head is hidden and his
body is not (thatch, the saddle's hide), and with the gadget meshes on (`no_gadget_meshes.txt`
off it). The gadget meshes do not have the game's depth yet, so the cap is drawn over whatever is
behind it: near the opening's front rim it may cover a sliver of the armour.

```
off 1          no cap (as before)
radius 7.5     cm, across
height 3       cm, its half height
up 1           cm from joint 12 up his chest
forward 0      cm from joint 12 along his chest's forward
```

Logged: `collar: the cap over Jin's neck opening ON/OFF (...)` when collar.txt is read, and
`collar: ... SHOWN` or `not shown: <why>` when that changes. Pure math in `src/game/CollarCap.h`,
tested in `tests/collar_cap_selftest.cpp`.

In the headset: look down while standing and while walking. The dark cavity, the rings and the
belt inside should be gone, with a dark matte patch where the neck would be. Check its size (too
small: the rings show at its edge; too large: it covers the armour's front rim) and tune
`radius`/`up` in collar.txt. Check that the hands pass in front of it, and that it is not seen
looking ahead. The next stage (docs/BODY-CULL-PLAN.md) brings the head back and culls in the view
only.

## The eye's floor (bout 187)

The owner, bout 187 (marks 21:16:46, 21:16:52, 21:17:03): "the camera needs to be anchored
better and given a ramp of how far it can sink down so it doesn't enter the torso." Looking or
leaning down, crouching, or Jin hunching (crouch-walk, combat stance), the eye sank into his
chest or collar and the inside of the armour showed. The guard measures the player's NECK, so it
never sees the eye pitching down around it; in bout 187 it pushed in 91 of 109 images, up to
29.4 cm, in the second the game's crouch started (21:16:43), and up to 7.2, 4.4 and 4.8 cm at
the three marks, but it only ever bounds the neck. Standing, the anchor is about 23 cm over joint
12 and right over it; at 60 degrees down the neck model puts the eye about 7 cm ahead and 7 cm
over it (5 to 10 cm), and hunched lower still.

The fix (`FloorEye`, every camera update, after the guard): the FINAL eye (the view's position
after every offset) is measured against his drawn neck base (joint 12) along his chest's up
(joint 10's up axis, published with the neck; world up when it cannot be read or is tilted more
than about 70 degrees):

- **height**: at least `eye_floor` (12) cm. Softly: nothing at or over floor + `eye_ramp`
  (20 cm), then a quadratic ease (the smooth maximum of the eye and the floor, 2 x ramp wide, so
  neither the push nor its rate ever steps), exactly on the floor at floor - ramp and under. The
  eye never goes under the floor. Looking down 60 degrees: 7 cm over becomes 12.3.
- **forward**: near the floor (weight 0 at floor + ramp, 1 at the floor, smoothstep), at least
  `eye_forward` (3) cm in front of the neck base along his facing, with half the ramp, so the
  eye cannot drop behind the collar's back rim. Standing (right over joint 12, 23 cm up) it does
  nothing.
- The whole view moves (the anchor, as the guard; the hands do not), eased over 0.05 s. On foot
  only: not riding (the saddle's view is anchored on its own), and not in cutscenes yet (his
  spine is not posed there, so his drawn neck is not published).
- Logged once a second while it acts: `lean: eye floor pushed the view up X cm (Y of Z images;
  now ... up, ... level); the eye A to B cm over Jin's neck base, C on average (...)`. Those
  heights are the numbers to tune `eye_floor` with.

Pure math in `LeanBody.h` (`SoftFloorPush`, `NearFloor`, `EyeFloorPush`), tested in
`tests/lean_body_selftest.cpp`.

In the headset: look down standing, walking, crouch-walking and in a combat stance. The view
should stop sinking softly a hand's width over his collar, with no step; standing and looking
ahead it must not move at all. If the inside still shows, raise `eye_floor` (15); if looking
down feels held up, lower it or widen `eye_ramp`.

## Replaced on foot by the anchor bubble (bout 189)

The owner, bout 189: "I still see through my body ... it feels like a ball on a chain." The
guard, the floor and the auto-centre chased each other (the guard moved the view, the auto-centre
moved his body under it, the guard measured the moved neck again: pushes of 27 cm at the median
and up to 74), and the eye sat over the neck opening. On foot they are replaced by the anchor
bubble (`anchor_bubble.txt`, on by default): the view rigidly on his drawn neck base, the eye
10 cm in front of it, and the player's neck free in a small bubble. See docs/CAMERA-ANCHOR.md.
`anchor_bubble.txt` with `off 1` brings this page's camera back. The lean limit above still
shapes his chest.
