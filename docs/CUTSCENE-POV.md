# POV cutscenes

> **Status (2026-12-10):** Seen in the headset on the intro (bout 131). In 0.2 the spirit start replaces most of the story's cutscenes, so this mostly matters for what is left.

The owner (2026-12-03): cutscenes should put the camera in Jin's head "for the ones we can",
with the player's head turning the view while the scene's animation plays. Anything we can't
do this way stays on the screen (the virtual screen on `main`, the floating screen on
`feat/floating-ui`).

This page has what is known about the game's cutscene cameras, the design, the switches and
log lines, and the headset test. The decisions and the smoothing are in
[`src/game/CutscenePov.h`](../src/game/CutscenePov.h) (tested offline by
`cutscene_pov_selftest`). The code that applies them is `PoseCutscene` in
[`src/game/CameraProbe.cpp`](../src/game/CameraProbe.cpp).

**Status: seen in the headset on the intro (bout 131, 2026-12-04): 69% of the opening scenes
in Jin's eyes, 0 comfort exits. Bout 133 tested the far shots from 12 m and the arms: the
arms worked (share 0.50 through calm shots) and the frame rate held, but the view
ping-ponged between his eyes and the screen. The dwell against that
([No ping-pong](#no-ping-pong)) is built and tested offline only.**

## What is known

Tags: **[live]** seen in a log of the running game, **[static]** read from the exe,
**[guess]** not checked.

### Who moves the camera

- Only 11 places call `View::SetPose` [static]. The return address of the call on the main
  view says who owns the camera ([POINTER-CHAINS.md](POINTER-CHAINS.md#the-camera)).
  `KindOf` in `CameraProbe.cpp` counts `+0x6740C1` as gameplay, `+0x9170CC` (warp) and
  other views as "other", and **every other owner as scripted**. Before this change a
  scripted image always went to the screen.
- **`+0xA38D31` is the menus.** In the 72 clip logs of 2026-12-03
  (`build/housekeeping/build/launcher/build/clips/*_log.txt`), every switch to a scripted
  camera was `+0xA38D31` (or `+0xA38841`, the same place on the old build), and each one
  came right after **B on the title screen** or **START** (the pause menu) [live]. Tonight's
  bouts have **no story cutscene and no dialogue**. In `bout126_log.txt` the floating UI's
  `-> cutscene or dialogue (the game's own camera)` at 22:48:29.341 came 0.14 s after
  `input: START pressed`: that "cutscene" was the pause menu. The floating UI's label is
  wider than the camera: `+0xA38D31` is the menu.
- **`+0xA33664` is a short in-engine shot with Jin in it** (on the old build
  `v1053.9.0623.1807`: `+0xA33174`, the same 0x4F0 shift as the menu place). It was seen in
  `build/housekeeping/captures/2026-11-30/touch-70af8bce.log` (14:32:54 and 14:33:56) and
  `ray-watch-0645ddac.log` (12:40:33) [live]:
  - It owned the view for **2.1 s** each time, in free play while Jin walked. Once it came
    0.3 s after `bow: release`; the other times there was no input but the stick. What
    triggers it is not known.
  - **GoTFix's cutscene FOV hook fired only during these shots**: 110 degrees on the first
    image, then 48.65 degrees, logged once a second (`fov: radians=...`). It did not fire in
    play or in menus [live]. The hook's place (`+0xA33701`) is in the same function as this
    `SetPose` call (`CutsceneFovShared`, `FovOwnerCutscene` in
    [SIGNATURES.md](SIGNATURES.md)) [static].
  - **Jin's skeleton kept being posed by the game during the shot**: the `head:` lines (from
    `PublishHeadOffset`, in his own pose job) went on once a second, and the ray log listed
    the threads posing Jin [live]. At the first gameplay image after the shot the mod
    found him again through `View +0x808` (`camlock: returned`, `anchor=jin`); during the
    shot itself `+0x808` was not read.
  - So for this kind of shot, a POV is possible: his pawn is readable and animated.
- The other scripted owners, `+0x5A0675`, `+0xA3381D`, `+0xA33899`, `+0xA34C6F`,
  `+0xA3517A`, `+0xA35DEF`, have never been seen live. **The owner of the story cinematics
  and of dialogue shots is still unknown** [guess: `+0xA33664` for cinematics, since it is
  the function with the cutscene FOV].

### Jin in a cutscene

- Seen: in the `+0xA33664` shots Jin is the gameplay pawn, animated by the game [live].
- Seen in the intro (bout 131, 10:16:02 to 10:18:16, video 7:48 to 10:03): the story
  cutscene is `+0xA33664` too, and `View +0x808` is a hero pawn that is **not** the one in
  play, but its skeleton is posed all along: 91 s of 133 in his eyes [live].
- Not known: whether story cutscenes use the same pawn, or a stand-in actor and hide or park
  the gameplay one ([POINTER-CHAINS.md](POINTER-CHAINS.md#not-found-yet), "Jin in a
  cutscene"). The design checks for both (see "Jin is in the scene" below).
- Jin's head: joint 18 is the eye anchor; joints 17 to 493 are the head, hair and helmet,
  hidden by collapsing them in the model-space pose (`CollapseHead`, built in). The game
  does not need to know.

### Movies, letterbox, FOV

- **Pre-rendered movies** (the game's video files): GoTFix's `movie_name` (`+0x7A3959`) and
  `movie_player` (`+0x7EB733`, the crop of a movie) [static]. Whether the main view is still
  posed during a movie is not known. The mod now marks when `movie_player` runs (a hook that
  only notes the time; GoTFix hooks the same place) and logs
  `patterns: movie player running` when it starts.
- **Letterbox**: GoTFix's `letterbox` place (`+0x6E7EFE`) is found but not patched. The
  mod's own detector looks for black bands in the image (`xr: letterbox ON`). On New Game
  (2026-11-21) the intro had a narrow FOV (`fov=0.563 rad`) but no bands [live, [the older hold](#the-older-hold-and-its-triggers)].
- **Cutscene FOV**: the game's shot is narrow (48.65 degrees above, 32 to 40 degrees in the
  intro). In Jin's eyes the headset's FOV is used instead, as in play (`OnSetFov`).

## Design

### Per image: Jin's eyes, or the screen

Every image of a scripted camera on the main view goes through `cutscenepov::Director`. The
first reason that holds sends it to the screen. The order:

| Reason (log text) | When |
|---|---|
| `off (no_cutscene_pov.txt)` | the switch is off |
| `cutscene_hold.txt` | the manual hold: always the game's shot |
| `skipping the cutscene (held A)` | a skip runs ([CUTSCENE-SKIP.md](CUTSCENE-SKIP.md)): the game's shot, sped up |
| `no headset view` | no head pose, or the headset is not in use |
| `the menu camera` | `+0xA38D31`: the title screen and the pause menu |
| `a camera listed as flat in cutscene_pov.txt` | a `flat <site>` line |
| `a pre-rendered movie` | `movie_player` ran in the last 0.3 s |
| `an unknown camera without the cutscene FOV code` | not `+0xA33664`, not a `pov <site>` line, and the cutscene FOV hook has not fired since the cutscene began |
| `Jin cannot be read` | `View +0x808` is not his pawn, or the read failed |
| `Jin's skeleton is not posed` | his pose job has not run for 0.15 s (a stand-in plays him, or he is hidden) |
| `the shot is far from Jin (the game's camera shows it)` | the game's camera is over 12 m from his head; back in his eyes once it is within 9 m for 1.5 s (see [Far shots](#far-shots)) |
| `staying on the screen a little (no ping-pong)` | his eyes would do, but the last switch was under 3 s ago, or the view left his eyes in the middle of this shot (see [No ping-pong](#no-ping-pong)) |
| `his head moves too hard (comfort)` | see Comfort |

The cutscene FOV hook is the evidence for "a cinematic": unknown scripted cameras without it
(such as photo mode, or a menu we don't know) stay on the screen. A camera can be added
with `pov <site>` once a log shows it is safe.

A short loss of Jin (a hitch, a skipped pose, under 0.2 s) keeps the last eye instead of
flashing the screen.

### Where the eye goes

- The eye: Jin's head joint as the game animated it (before any edit of ours; the mod's body
  turn and upright are stale in a cutscene and are left out), plus `eye_offset.txt` (8 cm up
  by default), as in play.
- Smoothed: across with 0.05 s, up and down with 0.12 s (the gait's bob).
- A **cut** (over 60 cm or 60 degrees in one image: the scene moved him) snaps the eye
  instead of gliding through the world.
- The heading follows the way his body faces, at most 45 deg/s (`yaw` in
  `cutscene_pov.txt`; 0 keeps the heading he had when the cutscene began).
- **The player's head on top**: all of its rotation, pitch and roll included. The game's
  own head turns and nods are not applied: the horizon never moves by itself.
- Straight ahead: the way Jin faces when the cutscene first puts the player in his eyes (the
  same as a return from a menu in play). The recenter button does it again.
- The player's head may lean and crouch up to 35 cm from where it was then (`lean`); it
  cannot walk out of Jin.
- Stereo in matched pairs (`stereo_on.txt`) works as in play.
- Jin's head is hidden only while the view is in his eyes. Nothing else of the gameplay body
  runs (no spine, legs, turn or combat): the game keeps his body. Only his arms take a share
  of the player's hands while the scene leaves them calm (see [Arms](#arms)).
- Each switch into his eyes fades in from black (dark for 80 ms, clear at 330 ms), with the
  comfort vignette's pass. Its pipeline is made the first time a cutscene goes into his eyes
  (after the other overlays, as the vignette's; `no_vignette_pipeline.txt` leaves it out), so
  the very first switch may come before it is ready and pop. A switch to the screen is a cut:
  the view must leave his eyes on the image the shot goes far, not after a fade.

### Far shots

The owner (bout 131, the intro): "there was an FPS drop on the intro. The far-away scene
wasn't rendered yet, then it kicked on and caused an FPS drop because it was trying to render
two different positions at the same time: where Jin was, and where the actor/camera for the
next scene was going." With alternate-eye rendering the game draws one image a frame from
the camera we give it, but its streaming and level of detail also follow the shot's own
place: with his eyes kept while the shot is elsewhere, two places are loaded and drawn. So a
shot far from Jin goes to the game's own camera (the floating screen), and the view comes back
to his eyes once the shot is near him again.

The evidence, `bout131_log.txt` (the cutscene from 10:16:02; the video starts at
10:08:13.6, so add 7:48 to the cutscene's seconds for the video):

| Cutscene s | Video | The shot from his head | View | `game: present fps` (shown) | `xr: loop frame` |
|---|---|---|---|---|---|
| 81 to 95 | 9:09 to 9:23 | 2 m, then 19.6 to 22 m (89 to 93 s), then 1.6 m | his eyes (all under 25 m) | 61 to 88 (31 to 45) | 14.0 ms (71 fps) |
| **96** | **9:24** | **cut to 15.6 m, drifting in to 5 m by 110 s** | his eyes | **60.7 -> 46 -> 44 -> 37** (32 -> 13) | **32.5 ms (31 fps)** at 10:17:40, 24 to 35 ms until 111 s |
| 111 | 9:39 | cut to 130.6 m: past 25 m | the screen | 39 to 44 (38 to 44) | 17 to 20 ms |
| 133 | 10:03 | the cutscene ends | play | 64 | 14.4 ms |

At 96 s the shot cut 15.6 m away while the view stayed in his eyes (under the old 25 m), and
the headset's loop fell from 71 to 31 fps at once; it stayed low (24 to 35 ms) for the 15 s the
view stayed in his eyes, and the loop was better (17 to 20 ms, each image shown) as soon as
the far shot went to the screen at 111 s. The shot of 111 s (130 m away) is the place that was
being loaded from 96 s on. Earlier shots of 19 to 22 m (89 to 93 s) did not drop the rate:
distance alone does not always cost, but the one shot that did was 15.6 m off. 12 m is
under it with room, and over the near shots that make up most of the scene: the first shot
of the cutscene at 11.6 to 11.8 m (behind him), and the 0.7 to 7 m shots.

Replayed on the log's once-a-second lines, the new rule leaves his eyes 7 times (at 18, 38,
62, 79, 89, 96 and 112 s) and comes back at 31, 47, 65, 81, 94 and 103 s: about 73 s of 134
in his eyes instead of 91, and none of the 96 to 103 s stretch that dropped the rate.

The rule (`Director`, `cutscenepov::Settings`):

- Past `distance` (12 m) from his head: the game's camera, on that image (unless the last
  switch was under 3 s ago: see [No ping-pong](#no-ping-pong)).
- Back in his eyes only once the shot is within `return` (9 m, 75% of the distance) for
  `wait` (1.5 s; 0.4 s until bout 133). A shot that drifts back in from 15 m stays on the
  screen until 9 m; a shot that flickers across the edge stays there too.
- A cutscene that starts with a far shot waits the same way.
- A torn read (no number) is not a far shot: it is `Jin cannot be read`, with its grace.
- The focus actor of the game's shot is not known (no pointer to it yet): the shot's camera
  stands in for it.

### No ping-pong

The owner (bout 133, the same intro with the 12 m rule): "there was a lot of ping-ponging
because there was uncertainty about whether it should be a theatre screen or a 3D view.
There should be a threshold where we don't let things ping-pong, so if it does switch, it's
after like 3 seconds, so it's not jarring." Bout 133's cutscene (11:02:01 to 11:05:10, video
3:02 to 6:11) switched 18 times; two were under 3 s apart: a 1.4 s near shot at 93.9 s
(between far shots of 19.5 m and 16.4 m) and a 0.9 s one at 165.3 s (before a 132 m shot).
The owner's marks (video 4:14, 4:43, 5:52) are at 71.7, 100.7 and 169.7 s in, just after
the switches at 61 to 65 s, 88 to 103 s and 165 to 166 s.

The rule (`Director`, `cutscene_pov.txt`):

- **Dwell** (`dwell`, 3 s): after any switch between his eyes and the screen, the view stays
  in its new place at least this long, for every reason that allows it:
  - a far shot under `veryfar` (40 m) waits out the dwell in his eyes (a short cost in
    frames), and leaves when it ends if the shot is still far; if the shot comes back near
    first, it was ridden out and the switch never happens;
  - a Jin who cannot be read (or whose skeleton is not posed) keeps the last eye through
    the dwell (the 0.2 s grace before);
  - a storm of cuts waits out the dwell;
  - back from the screen to his eyes waits for it too.
- **At once, dwell or not** (safety): a shot past `veryfar` (40 m: two far places loading is
  the worst; bout 131 and 133's 130 m shots), his head shaking or turning too hard (comfort),
  and the hard reasons (off, hold, the headset, a menu, a movie, the camera lists).
- **The rest of the shot on the screen**: once the view left his eyes in the middle of a
  shot (no camera jump on that image, such as a far shot that waited out the dwell, or a
  shot drifting out past 12 m), it is not back in his eyes until the game cuts to a new
  shot (its camera jumps over 2 m in one image), or after `shot` (20 s).
- **Back after 1.5 s near** (`wait`): a near shot shorter than that between two far ones
  stays on the screen.

Replayed through the new `Director` (the log's cutscene lines as its inputs: the distance,
the angle, Jin read and posed, and the shake, at 60 images a second between them; the game's
new shots guessed from the jumps between the lines), approximate:

| | Old rule (12 m, 0.4 s, no dwell) | New rule |
|---|---|---|
| Bout 133 | 18 switches, 2 under 3 s apart (closest 0.9 s), 38% in his eyes | **14 switches, none under 3 s apart (closest 4.1 s)**, 34% in his eyes |
| Bout 131 | 14 switches, 1 under 3 s apart (closest 1.6 s), 51% in his eyes | **12 switches, none under 3 s apart (closest 3.0 s)**, 43% in his eyes |

The old rule's replay of bout 133 gives the same 18 switches at the same seconds as the log
(within 0.6 s), so the replay is faithful. In bout 133 the new rule drops the 1.4 s near
shot at 94 s and the 0.9 s one at 165 s. The remaining switches follow the scene's own
cutting between Jin (near) and the others (far), 4 to 16 s apart; the shortest stay on the
screen is the 23.7 m shot at 61 to 66 s (5.4 s). Riding it out in his eyes would cost about
5 s of two places loaded; `veryfar` and `dwell` can be raised in `cutscene_pov.txt` for that.

The end-of-cutscene line counts the switches avoided (wanted, held back by the dwell or the
wait for a new shot, and then no longer wanted) and delayed (made once the dwell was over),
the closest two switches, and the game's shots seen.

### Arms

The owner (bout 131): "during the scenes where we are in 3D control of Jin (cutscenes seen
from his eyes), we should have some influence over the arms, to a degree, especially if Jin
is just on a horse or standing: you should be able to wave a hand."

In Jin's pose job, while the view is in his eyes (`PoseCutsceneArms`):

- Each controller is placed as in play (`PoseJinArms`): from the eye, turned from XR space by
  the view's heading, into his root's space. The arm is posed with the play arms' IK
  (`nativearms::PoseArm`, the torso's elbow guide, `elbow_lift.txt`), blended from the
  scene's hand by a share (`BlendFromHand`, as the finishers' control share).
- The share (`cutscenepov::ArmBlend`, per arm): `cutscene_arms.txt`'s share (0.5 by default)
  while the scene's wrist barely moves about his shoulder (under 25 cm/s: standing, sitting,
  riding at rest), none once it moves at 90 cm/s or more (a gesture, a grab, a fight), eased
  between. A busy arm stays the scene's for 0.6 s after it calms; the share comes in over
  about 0.5 s and goes in under 0.1 s. An untracked controller, a gap in the images, or a
  view out of his eyes: none.
- Only the arms (joints 499 to 585, with the hands and fingers). Never the spine, the legs,
  the body's turn, the props or the fingers' grips: a prop in his hand (the reins, a cup)
  stays where the scene puts it, so a hand that leaves it leaves by the share at most.
- `cutscene_arms.txt`: `<share> [<calm cm/s> <busy cm/s>]`, the share 0 to 1 (0 is off). No
  file: 0.5. In the launcher's Picture tab. Read live.

### Comfort

Measured on his head, every image:

- **shake**: how far its speed is off its own smoothed speed (cm/s). Walking (a 2 cm bob) is
  about 20 and a canter (6 cm) about 40; a fight or a fall is several hundred. Over 150: the
  screen.
- **turn**: how fast his body turns. Over 240 deg/s: the screen.
- **cuts**: three within 2 s: the screen.

Back in his eyes after 1.5 s of calm (shake under 60, turn under 90 deg/s, no cut storm).
Every limit can be changed in `cutscene_pov.txt`. A switch into his eyes fades in (above); a
switch to the screen is a cut.

## Switches

| File | What |
|---|---|
| `no_cutscene_pov.txt` | Off: every cutscene on the screen. On by default (the owner's rule: every gameplay feature ships on); read live, twice a second. In the launcher's Picture tab |
| `cutscene_pov.txt` | Optional. One `<name> <value>` a line, `#` for comments. Read live |
| `cutscene_hold.txt` | Still wins: the game's own camera, on the screen |
| `show_head.txt` | Shows Jin's head in his eyes too (for checking the anchor) |
| `eye_offset.txt` | `<forward> <up>` cm from the head joint to the eyes, as in play |
| `cutscene_arms.txt` | `<share> [<calm cm/s> <busy cm/s>]`: the player's share of his calm arms (0 is off). No file: 0.5. In the launcher's Picture tab. Read live |

`cutscene_pov.txt` names:

```
# cameras (SetPose return offsets, hex), up to 8 of each
pov A3381D        # in his eyes without the cutscene FOV code
flat A34C6F       # never in his eyes
distance 1200     # cm: past it, the game's camera (sets return to 75% of it)
return 900        # cm: his eyes again within this (at most the distance)...
wait 1.5          # s: ...for this long
dwell 3           # s: the least time between two switches (0: none)
veryfar 4000      # cm: a shot this far switches at once, dwell or not
shot 20           # s: after leaving mid-shot, wait at most this long for the next shot (0: no wait)
shake 150         # cm/s: too hard (calm again at 40% of it)
turn 240          # deg/s of his body: too hard (calm again at 37.5% of it)
calm 1.5          # s of calm before his eyes again
yaw 45            # deg/s: the view's heading follows his body (0: never)
lean 35           # cm the player's head may move
```

## Log lines

All start with `cutscene:`.

- `cutscene: started, camera +0x..., (cutscene FOV code ran|not yet, game fov N deg), Jin
  read|NOT read (pawn is|is NOT the one in play), skeleton posed N ms ago, head N m from
  the shot and N deg off its centre; movie playing|no -> in Jin's eyes|<reason>`: once, at
  the first image of a scripted camera other than the menu.
- `cutscene: N s in: the screen -> Jin's eyes|Jin's eyes -> the screen (<reason>); shake,
  turn, speed, head N m from the shot`: each switch.
- `cutscene: <mode> at N s, camera, fov code, head N m from the shot (N deg off), posed N ms
  ago, shake, turn, speed, eye=(x,y,z), heads hidden N`: once a second.
- `cutscene: Jin's head joint 18 axes (model space) x=(..) y=(..) z=(..), body heading N
  deg`: once a cutscene. For later: which of the head joint's axes is its forward, to follow
  his head turns and not only his body.
- `cutscene: N s in, the camera +0x... -> +0x...`: another owner took over mid-cutscene.
- `cutscene: ended after N s (why; camera): in Jin's eyes N s (N%), N switches (N avoided,
  N delayed by the dwell, the closest two N s apart; N game shots), N cuts, N comfort exits,
  N far shots, most shake, most turn; first image: <reason>; last on the
  screen for: <reason>`: at the end. "why" is the gameplay camera, the menu camera, or no
  scripted camera for a second.
- `cutscene: arms (share S): the player's share up to L left, R right; the scene's wrists up
  to N and N cm/s; posed N and N of N images`: once a second while in his eyes.
- `cutscene: settings (...)` (with the far shot's distance, return and wait),
  `cutscene: arms (...)` and `cutscene: POV cutscenes ON|off`: at start and on every change
  of the files.
- `vignette: wanted for the fade into Jin's eyes in cutscenes`, then `vignette: ready`: the
  first time a cutscene goes into his eyes.
- `patterns: movie_player mid hook installed` at start, `patterns: movie player running (a
  pre-rendered movie; N calls so far)` when a movie starts.

## With the floating UI (`feat/floating-ui`)

The two branches touch the same lines of `OnSetPose`. Merged, the scripted branch is:

```cpp
if (kind == CameraKind::Scripted) {
    g_lockedView.store(0, std::memory_order_relaxed);
    if (!PoseCutscene(ctx, view, site, frame, now)) {
        capture::RenderedView scripted;
        scripted.why = floatui::Why::Scripted;
        RecordView(frame, scripted);
    }
    return;
}
```

and `PoseCutscene` sets `rendered.why = floatui::Why::Play` (or a new `Why::Pov`, for the
floating UI's log). The floating UI then shows a POV image like play (its HUD parts, the
subtitles, included), and every other scripted image on its floating screen.

## Headset test (the owner)

**Heads-up.** This is the first time the view is in Jin's eyes in a cutscene. What may go
wrong: the inside of his head for one image at the start (he is hidden from his next pose
on); the view turning with him when he turns (at most 45 deg/s); black bars at the top and
bottom if the game letterboxes; a scene that looks wrong because a stand-in plays Jin. If
anything is uncomfortable, look away or close your eyes, and say "screen": the tester makes
`no_cutscene_pov.txt` in the game folder and every cutscene goes back to the screen at once
(no restart).

Before: deploy the build with `cutscene_pov.txt` absent (the defaults), `sync_marks.txt` on,
start the recording, then start the game.

1. **Menus stay flat.** Title screen, then START in play (the pause menu), then the map.
   - Expect: no `cutscene: started` line; the screen as before.
2. **The short shot (`+0xA33664`).** Free play with the bow: draw, shoot an enemy, and also
   walk around. It came twice in 15 minutes on 2026-11-30.
   - Expect: `cutscene: started, camera +0xA33664 ... -> in Jin's eyes`, then `ended after
     2.1 s ... in Jin's eyes 2.1 s (100%)`. In the headset: no flat cut, the view stays in
     his eyes.
3. **A dialogue.** Talk to a merchant or any named villager.
   - Expect: `cutscene: started, camera +0x...` with the camera's offset (new information),
     then either `in Jin's eyes` or a reason. Say whether the person you talk to is in front
     of you.
4. **A seated scene with Jin.** A hot spring, or a haiku spot.
   - Expect: in his eyes, low shake. Check the eye height and that his head is not seen.
5. **A story cutscene.** The known early one: **New Game** in a spare slot (the prologue on
   the beach at Komoda). It is on horseback, with cuts, and on 2026-11-21 its FOV was
   narrow ([the older hold](#the-older-hold-and-its-triggers)). Watch the first minute.
   - Expect: a `cutscene: started` line with the camera's offset, the pawn line ("is the one
     in play" or not), and how far the shot is from Jin. Either his eyes or a reason. Any
     `patterns: movie player running` line says a movie played.
6. **The switch.** In a cutscene in his eyes, make `no_cutscene_pov.txt`.
   - Expect: `POV cutscenes off`, then `Jin's eyes -> the screen (off ...)` at once. Remove
     it: back in his eyes.

Optional probe at step 5: save `draw_trace.txt` again while the cutscene plays, to get its
draw calls (`draw_trace_<n>.log`). It tells whether the letterbox bars are drawn by the game,
and what a movie frame is drawn with.

The form, for each step: comfort (1 to 5); was Jin's head or helmet seen; was the eye height
right; did the view turn or move by itself, and was it too much; did it drop to the screen,
and when; were the subtitles readable; black bars (yes or no).

To read the log: `Select-String -Path tsushimavr.log -Pattern 'cutscene:|movie|active
camera|fov: radians'`.

## Headset test: the intro

For the far shots and the arms (built 2026-12-04 after bout 131). The same intro scenes as
bout 131: the boat and beach opening, the cutscene of `+0xA33664` that ran 133 s from
10:16:02 (video 7:48 to 10:03).

Before: deploy the build with `cutscene_pov.txt` and `cutscene_arms.txt` absent (the
defaults: 12 m, share 0.5), `sync_marks.txt` on. Start the recording, then the game from
`TsushimaVR.exe`. Load the save before the intro's opening cutscene (or New Game in a spare
slot).

1. **The opening shots.** Watch the first 20 s.
   - Expect in the log: `cutscene: settings (the defaults): shots up to 12 m from Jin (the
     game's camera past it, his eyes again within 9 m for 1.5 s), at least 3.0 s between
     two switches ...` and `cutscene: arms (the
     defaults): the player's share 0.50`; `cutscene: started ... -> in Jin's eyes` (bout
     131's first shot was 11.6 m off, behind him: still his eyes); `vignette: wanted for the
     fade ...` then `vignette: ready`.
   - In the headset: his eyes; from the second switch into his eyes on, a short fade from
     black instead of a pop.
2. **The far shots.** Through the scene. In bout 131 the shots went far at about 17, 27, 37,
   62, 78, 89, 96 and 111 s in.
   - Expect: `Jin's eyes -> the screen (the shot is far from Jin (the game's camera shows
     it))` at each, the floating screen at once, and back in his eyes (with the fade) only
     once the shot is near him again. No flicker between the two at a shot's edge.
   - **The frame rate** at bout 131's 96 s (video 9:24: the shot cut 15.6 m away and the
     headset fell to 31 fps): now the screen. Expect `xr: loop frame` near 14 ms (71 fps)
     there instead of 32 ms, and no long stutter; say whether you felt a drop, and when.
   - At the end: `cutscene: ended ... N far shots` (about 7 in bout 131's scene), in his
     eyes about 55% (was 69%).
3. **Your arms, calm.** In a shot in his eyes where Jin stands or sits still (or rides at a
   walk), raise a hand in front of you and wave it, then lower it.
   - Expect: his arm goes about half way toward your hand, smoothly (no snap), and back to
     the scene's when you lower it. `cutscene: arms` lines with the share up to 0.50 on that
     side.
4. **Your arms, busy.** In a shot where Jin moves his arms himself (a gesture, takes
   something, a fight), hold your hands out of the way, then wave one.
   - Expect: the scene's arm, untouched (share 0.00 in the `cutscene: arms` line while the
     scene's wrist moves over 90 cm/s); his action is not broken. Say if a hand left
     something it was holding (the reins, an object).
5. **The arm switch.** In a calm shot in his eyes: make `cutscene_arms.txt` with `1` (all of
   it), then with `0` (off), then delete it.
   - Expect: `cutscene: arms (cutscene_arms.txt): the player's share 1.00` (his arm on your
     hand), then `0.00` (the scene's arms only), then `(the defaults)` again; at once each time.
6. **Optional A/B.** `cutscene_pov.txt` with `distance 2500` (the old limit), the same scene
   again: the far shots under 25 m stay in his eyes; compare `xr: loop frame` at the 96 s
   shot.

The form: comfort (1 to 5); a frame-rate drop felt (yes or no, when); did the far shots go to
the screen at the right moments, too often, or too late; did a switch pop or flicker, and did
the fade help; could you wave a hand; did his arm look natural at that share (more, less, or
right); did your arms ever break what the scene did (a grab, a gesture), and when; was his
head or helmet seen.

To read the log: `Select-String -Path tsushimavr.log -Pattern 'cutscene:|vignette:|present
fps|xr: loop frame'`.

## Headset test: no ping-pong

For the dwell (built 2026-12-04 after bout 133). The same intro cutscene as bouts 131 and
133 (about 3 minutes from the boat and beach opening).

Before: deploy with `cutscene_pov.txt` absent (the defaults), `sync_marks.txt` on; start the
recording, then the game from `TsushimaVR.exe`; load the save before the intro's cutscene.

1. **Watch the whole cutscene** without touching anything but your head. Press L3 (a mark)
   at any switch that felt jarring or too soon.
   - Expect: switches between his eyes and the screen only at the scene's own changes
     between Jin and far shots, never two within 3 s. In bout 133 the near shots at about
     94 s and 165 s in (1.4 s and 0.9 s long) flashed his eyes between two screens: now they
     stay on the screen. The 61 to 66 s far shot (23.7 m) still goes to the screen for about
     5 s.
   - At the end: `cutscene: ended ... about 14 switches (N avoided, N delayed by the dwell,
     the closest two 3.0 s apart or more ...)` (bout 133: 18 switches, the closest 0.9 s).
     Per-second lines may say `staying on the screen a little (no ping-pong)`.
2. **The frame rate** where a far shot waits out the dwell (a `delayed` count over 0): say
   whether you felt a drop there.
3. **Comfort still leaves at once.** The scene's last seconds (bout 133's 187.5 s: his head
   jolted at 150 cm/s): expect `Jin's eyes -> the screen (his head moves too hard (comfort))`
   at once, dwell or not.
4. **Optional:** `cutscene_pov.txt` with `dwell 5`, the same scene: fewer, later switches.

The form: comfort (1 to 5); any ping-pong left (yes or no, when, the L3 marks); did a far
shot stay in his eyes too long (a frame-rate drop); did a near shot stay on the screen too
long (you wanted his eyes); is 3 s right (shorter, longer).

## Not done yet

- Jin's own head turns: only his body's heading is followed. The head joint's axes are
  logged once a cutscene, to find its forward first.
- A fade when the view leaves his eyes for the screen (the view must leave on that very
  image, so it can only be a fade of the screen in, by the floating UI).
- The shot's focus actor (which pawn the game's shot looks at): the far-shot rule uses the
  shot's camera instead. A long lens on Jin from over 12 m goes to the screen too.
- Arms: the fingers keep the scene's grip, and the props stay with the scene's hand.
- Removing the letterbox in his eyes (GoTFix's `letterbox` place).
- Remembering a cutscene's choice: today each image decides, with hysteresis and the dwell.
- Knowing a shot's length ahead: a far shot of a few seconds between two of Jin still goes
  to the screen (bout 133's 61 to 66 s).
- Dialogue cameras: their owner is not known; they go to the screen unless the cutscene FOV
  code runs or the camera is listed with `pov`.

## The older hold and its triggers

Merged here from CUTSCENE.md on 2026-12-10 (the original is in [archive/CUTSCENE.md](archive/CUTSCENE.md)).
The hold is still in the code (`cutscene_hold.txt`, `CameraProbe.cpp`).

### Mechanism

The camera hook suspends all HMD writes while a cutscene is active. Suspension
means: no yaw, no toe-in, no IPD translation, and no camera palette write — the
game's scripted camera runs untouched.

Two triggers:

1. **Manual hold** — create `cutscene_hold.txt` in the game folder. The control
   thread polls it every 500 ms.
2. **Narrow-FOV heuristic** — the GoTFix `cutscene_fov` mid hook at
   `module+0xA33211` records the current FOV in radians; FOV below `0.55 rad`
   (~31°) is treated as a scripted/cinematic shot.

### Verified

Manual hold toggles cleanly:

```
camera: cutscene hold ON
camera: cutscene hold OFF
```

The FOV hook is installed:

```
patterns: cutscene_fov hit at 00007FF70FF03211 (module+0xA33211)
patterns: cutscene_fov mid hook installed at 00007FF70FF03211
```

### Verified automatic hold (2026-11-21)

Starting New Game on build `v1053.9.0623.1807` produced:

```
camera: cutscene hold (fov=0.563 rad, manual=0, letterbox=0)
camera: cutscene hold (fov=0.694 rad, manual=0, letterbox=0)
```

FOV hook samples matched (`32.27°`, `39.76°`), so the narrow-FOV rule suspends
HMD writes during the intro. Letterbox stayed 0 in this intro; the rule remains as
a second automatic trigger for letterboxed cinematics.
