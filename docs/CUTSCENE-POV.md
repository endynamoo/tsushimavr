# POV cutscenes

The owner (2026-12-03): cutscenes should put the camera in Jin's head "for the ones we can",
with the player's head turning the view while the scene's animation plays. Anything we can't
do this way stays on the screen (the virtual screen on `main`, the floating screen on
`feat/floating-ui`).

This page has what is known about the game's cutscene cameras, the design, the switches and
log lines, and the headset test. The decisions and the smoothing are in
[`src/game/CutscenePov.h`](../src/game/CutscenePov.h) (tested offline by
`cutscene_pov_selftest`). The code that applies them is `PoseCutscene` in
[`src/game/CameraProbe.cpp`](../src/game/CameraProbe.cpp).

**Status: built and tested offline only. Nothing here has been seen in the headset.**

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
  (2026-11-21) the intro had a narrow FOV (`fov=0.563 rad`) but no bands [live, CUTSCENE.md].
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
| `no headset view` | no head pose, or the headset is not in use |
| `the menu camera` | `+0xA38D31`: the title screen and the pause menu |
| `a camera listed as flat in cutscene_pov.txt` | a `flat <site>` line |
| `a pre-rendered movie` | `movie_player` ran in the last 0.3 s |
| `an unknown camera without the cutscene FOV code` | not `+0xA33664`, not a `pov <site>` line, and the cutscene FOV hook has not fired since the cutscene began |
| `Jin cannot be read` | `View +0x808` is not his pawn, or the read failed |
| `Jin's skeleton is not posed` | his pose job has not run for 0.15 s (a stand-in plays him, or he is hidden) |
| `the shot is far from Jin` | the game's camera is over 25 m from his head (another place, or a stand-in) |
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
  runs (no arms, spine, legs, turn or combat): the game keeps his whole body.

### Comfort

Measured on his head, every image:

- **shake**: how far its speed is off its own smoothed speed (cm/s). Walking (a 2 cm bob) is
  about 20 and a canter (6 cm) about 40; a fight or a fall is several hundred. Over 150: the
  screen.
- **turn**: how fast his body turns. Over 240 deg/s: the screen.
- **cuts**: three within 2 s: the screen.

Back in his eyes after 1.5 s of calm (shake under 60, turn under 90 deg/s, no cut storm).
Every limit can be changed in `cutscene_pov.txt`. There is no fade yet: a switch between
his eyes and the screen is a cut.

## Switches

| File | What |
|---|---|
| `no_cutscene_pov.txt` | Off: every cutscene on the screen. On by default (the owner's rule: every gameplay feature ships on); read live, twice a second. In the launcher's Picture tab |
| `cutscene_pov.txt` | Optional. One `<name> <value>` a line, `#` for comments. Read live |
| `cutscene_hold.txt` | Still wins: the game's own camera, on the screen |
| `show_head.txt` | Shows Jin's head in his eyes too (for checking the anchor) |
| `eye_offset.txt` | `<forward> <up>` cm from the head joint to the eyes, as in play |

`cutscene_pov.txt` names:

```
# cameras (SetPose return offsets, hex), up to 8 of each
pov A3381D        # in his eyes without the cutscene FOV code
flat A34C6F       # never in his eyes
distance 2500     # cm: the shot may be this far from his head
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
- `cutscene: ended after N s (why; camera): in Jin's eyes N s (N%), N switches, N cuts, N
  comfort exits, most shake, most turn; first image: <reason>; last on the screen for:
  <reason>`: at the end. "why" is the gameplay camera, the menu camera, or no scripted
  camera for a second.
- `cutscene: settings (...)` and `cutscene: POV cutscenes ON|off`: at start and on every
  change of the files.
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
   narrow (CUTSCENE.md). Watch the first minute.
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

## Not done yet

- Jin's own head turns: only his body's heading is followed. The head joint's axes are
  logged once a cutscene, to find its forward first.
- A fade at a switch (needs the compositor).
- Removing the letterbox in his eyes (GoTFix's `letterbox` place).
- Remembering a cutscene's choice: today each image decides, with hysteresis.
- Dialogue cameras: their owner is not known; they go to the screen unless the cutscene FOV
  code runs or the camera is listed with `pov`.
