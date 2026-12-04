# Standoffs in VR: status

2026-12-03, branch `feat/standoffs`. The plan is [STANDOFF-PLAN.md](STANDOFF-PLAN.md). Its
first section is the owner's direction of the night: start with the scabbard and the thumb,
stay in VR, and play it like a quick-time event. Everything here is built and tested offline
only: **nothing has run in the game yet.** The probe of plan step 1 (`standoff_probe.txt`)
has not had its bout either, so the game state that the feature reads is still the static
reading, marked **[guess]** below.

## How it plays

1. **Start.** Walk up to enemies. Hold the scabbard with the left grip and click the left
   stick: the thumb pushes the hilt up (the koiguchi). If enemies who allow a standoff are in
   front, that push is the game's D-pad up, and the game starts its standoff. Anywhere else
   the push starts a draw, as before.
2. **In VR.** The standoff's cameras stay in Jin's eyes in the headset. No flat screen opens,
   and the floating UI does not take over.
3. **The wait.** The thumb keeps the hilt up while the left hand holds the scabbard. The right
   hand takes the hilt and stays still: Y is held for the player. The controllers tick at each
   step of the standoff, and pulse hard when the enemy attacks.
4. **The strike.** A real fast draw-cut lets Y go. The game judges the timing, its strike
   plays from Jin's eyes, and the katana is in his hand. A draw-cut on a feint loses, as a
   thumb would in the flat game.

## What is done

- **The switch.** `standoffs.txt` turns it on. It is on by default: it is in the launcher's
  tested settings (`src/launcher/LauncherCore.h`, the Combat tab), following the owner's rule
  that every gameplay feature ships on. `tools/uninstall.ps1` removes it, and
  LAUNCHER-SETTINGS.md lists it. The file is read again while playing. Its words (on any
  line):
  - `phases 2 3` takes only those phases of the helper as the wait;
  - `screen` keeps the standoff's camera on the virtual screen;
  - `any` sends D-pad up on every thumb push with the sword in the scabbard. The game decides
    then, for when the mod's roster does not see unaware enemies.
- **The start** (`StandoffInput.h` `FoesAhead`, `Starter`; `Standoff.cpp` `ThumbClick`;
  called in CameraProbe.cpp `DriveDraw`). A left stick click with the scabbard held and the
  sword in it reads the roster (`debugtools::NearFoes`). A living enemy within 15 m and
  45 degrees of the head's heading, with `AllowStandOff` in his AI flags (when readable), and
  nobody attacking Jin within 10 m: D-pad up goes to the game for 150 ms
  (`input::PressDpadUp`). That click starts no draw by hand. If the helper's phase leaves -1
  within 3 s, the log says the push started it; otherwise it says that the game refused. Each
  push logs why it was or was not a standoff, with the roster's counts.
- **The koiguchi in a standoff** (`NativeDraw` `Input::standoff`). The thumb holds the hilt
  8 cm out of the mouth while the left hand holds the scabbard, with no draw behind it, also
  with the right hand on the hilt. Letting go of the scabbard lets it slide back.
- **Detection** (`Watch`). Each image, the pose job reads the phase of the game's one
  `CStandoffHelper` (`+0x34983C0`, phase at `+0x98`). A standoff runs while the phase is
  0 to 5 after it was seen at -1. A standoff of over 60 s is taken as stuck. If the phase is
  readable but has not been -1 after 30 s, the log says so once (a `TODO` line).
- **It stays in VR** (`KeepView`, used in `KindOf`). From the press until the standoff and
  its strike are over, the game's cameras count as the player's. The view hangs on Jin's
  head, as for `first_person_cameras.txt`. The floating UI (feat/alpha-next) opens its screen
  only for a scripted camera, so it stays away without any change on that branch. The log
  says when the view is kept and when it is the game's again.
- **The hold** (`Hold`). While the standoff waits, the right hand on the sheathed hilt, still
  (under 120 cm/s) for 0.2 s, or a drawn katana with its tip still for 0.3 s, holds Y for the
  player. It goes through `input::HoldY` with a 250 ms lease, renewed every image, so Y can
  never stick. This Y comes after `SwordButtons`, which still keeps the player's own Y from the
  game while the sword is put away. Letting go of the hilt does not release Y.
- **The cues** (`Cue`, `xr::CuePulse`). Both controllers tick softly (0.3, 40 ms) at each
  change of the helper's phase in a standoff. They pulse hard (0.9, 120 ms) when an enemy
  enters Jin's ring of incoming attacks (not waiting): his attack is coming. A feint may be in
  the ring too [guess].
- **The release.** Y goes up (`input::ReleaseY`, kept up for 300 ms) on the first image of:
  - a **draw-cut from the sheath**: the hilt is pulled away from the scabbard (NativeDraw's
    `pull`) at 300 cm/s or more, by at least 15 cm in the last 150 ms, over at least 3 images,
    with no tracking jump over 15 cm in one image. A slow draw never releases;
  - a **drawn swing**: the tip at 1200 cm/s (`BladeBlock::kSoftSwing`), or the hand at
    600 cm/s when the tip's speed is not known.

  A swing less than 250 ms after Y went down is ignored, and logged once as "too early".
- **The timing window is the game's.** The mod never judges it. What is known about the
  window is in STANDOFF-PLAN.md ("The game's timing window"): it comes from the enemy's
  behaviour script, and no millisecond value is known yet. The log has the numbers to measure
  it.
- **The strike has the body.** From the release, `realhit::Finishing` includes the strike, so
  the finisher hand-over, the combat arbiter, real hits, blocks and sheathing treat it as one
  of the game's moves. It lasts at least 1.2 s, then until the phase is -1, and at most 2.4 s.
  It is never ended in the middle. When the game draws for the strike with the right hand on
  the hilt, the katana is in his hand at once. A chained standoff goes on: a hand on the hilt
  again, or a still drawn blade, holds Y again.
- **Tests.** `standoff_input_selftest` (99 checks): the switch's words, the phase watch, the
  hold, the release, the strike and the chain, enemies in front (the range, the cone, the
  flags, a fight), the start (the press, a push while it starts or runs, a refusal, nobody in
  front, `any`, the sword out, a fight, no scabbard), the cues and the view.
  `native_draw_selftest` has 6 standoff cases, among them the koiguchi held up and the thumb
  push outside a standoff still drawing. `launcher_selftest` counts 35 tested settings. All
  57 self-tests pass, and the log formats check passes.

## What is not done, and why

- **The roster may not see unaware enemies.** It is built for fights. If every push logs
  "no enemy in front" with enemies in front, use `any` until a better source is found.
- **Which phases are the wait**, and whether -1 is "no standoff", are [guess]es. Every phase
  counts until the probe shows which ones are the wait.
- **Whether Y is the strike** (`ReleaseAttack2` 30 or `ReleaseTriangle` 46) is a [guess]. Both
  are Y on the pad.
- **The game's windup flag** for the cue (`IS_TARGET_IN_STANDOFF_WINDUP`) is not found.
  The ring of incoming attacks stands in for it.
- **A highlight**: not built (the cues come first).
- **Comfort**: the standoff's cameras may move Jin (the approach). The view stays on his head
  from the headset. If it is uncomfortable, use `screen`.
- **A known risk.** With every phase counted, a phase after the win (the outro), if there is
  one, also counts as the wait. A still drawn blade then holds Y, which out of a standoff is
  the heavy attack. `phases ...` narrows it.
- **Signatures** for `+0x34983C0`: not added. The pin of the game build covers it for now.

## The test bout (headset)

Put `standoff_probe.txt`, `plan_probe.txt` and `melee_tags.txt` (empty files) in the game
folder (`standoffs.txt` is on by default). Deploy, start the recording, start the game.

1. **The log at start.** Look for `standoff: standoffs.txt: start with the thumb push ... ON`
   and `standoff probe: installed`. After 30 s of play there must be no `TODO the helper's
   phase has not been -1` line.
2. **The thumb push, no enemies.** Hold the scabbard, click the left stick: the hilt comes up
   and the draw goes on as before. The log says `thumb push: no enemy in front ...`.
3. **The start.** Walk up to a group of unaware enemies, face them, hold the scabbard and
   click the left stick. The log should say `thumb push: D-pad up for the game's standoff`, then
   `the thumb push started the game's standoff` and `START, phase N`. If it says `no enemy in
   front` with `0 living of 0 in the roster`, write `any` in `standoffs.txt` and try again.
4. **In VR.** The approach and the face-off stay in Jin's eyes (`the view stays in Jin's
   eyes`). No flat screen, and no floating screen. Is it comfortable?
5. **The wait.** The hilt stays up under the thumb. The right hand takes the hilt and stays
   still: `Y HELD for the player`. The controllers tick at the standoff's steps. Jin does not
   draw, and does not start a heavy attack.
6. **A clean win.** Wait for the strong pulse and the attack, then make a fast draw-cut:
   `RELEASE ... draw-cut from the sheath at N cm/s ...`. The enemy dies, the strike stays in
   Jin's eyes, and the katana is in his hand.
7. **A feint.** Draw on his feint: Jin should lose. Did the strong pulse come on the feint?
8. **A slow draw** must not release, and neither must letting go of the hilt.
9. **The chain**, if Jin has it: hold the drawn blade (or the hilt) still, then swing fast: a
   second RELEASE and a second kill.
10. **After it.** The view is the game's again where it should be. The draw by hand, the
    thumb push, blocks and real hits work as before, and Y is not stuck.
11. Optionally, `screen` in `standoffs.txt`: the standoff's camera is on the screen again.
12. Quit, keep the log, and remove the three probe files.

**What to send back from the log:** every `standoff:` line, and the `input: Y` and `input:
D-pad up` lines. From these:
- **The start**: the roster's counts at each thumb push, and whether `any` was needed.
- **The wait's phases** at `Y HELD`, the cues and `RELEASE`. Put them in `standoffs.txt` as
  `phases ...`.
- **The window**: the time from `cue: an enemy attacks` to `RELEASE`, against a win or a loss,
  and `Y held N ms`. "Too early" lines say whether 250 ms is too long.
- **The draw-cut's speed and travel**, to check 300 cm/s and 15 cm.
- **The strike's length**: from RELEASE to the phase going back to -1.
- From `plan_probe`/`melee_tags`: the reason (30 or 46) and the strike's ability key.

**If it goes wrong:** delete `standoffs.txt` (it is read again while playing). Y is let go at
once, the thumb push is the draw's again, and the standoff's cameras are the game's.
