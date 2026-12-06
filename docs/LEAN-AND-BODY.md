# The lean, and seeing inside the body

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
