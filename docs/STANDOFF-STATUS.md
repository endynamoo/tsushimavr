# Standoffs in VR: status

2026-12-04, branch `feat/standoffs-2` (from `feat/alpha-next`). The plan is
[STANDOFF-PLAN.md](STANDOFF-PLAN.md). This page follows the owner's design of 2026-12-04:

> "Grip it and then your thumb stays on the thumb rest, and that'll kick up a slow motion, and
> then we QTE through enemies with VR motion swings. And we'll tween through the animations
> like we have been doing for the finishers."

Everything here is built and tested offline only: **nothing has run in the game yet.** The
probe of plan step 1 (`standoff_probe.txt`) has not had its bout either. What the feature
reads from the game is still the static reading, marked **[guess]** below. Each part says
whether it is **UNTESTED IN GAME** and whether it **NEEDS A PROBE BOUT** before it can be
trusted.

## How it plays

1. **Start.** Walk up to enemies. Hold the scabbard with the left grip and rest the left
   thumb on the thumb rest (touch it, do not click anything). After 0.4 s, if enemies who
   allow a standoff are in front, the mod presses the game's D-pad up, the game starts its
   standoff, and the thumb is shown pushing the hilt up (the koiguchi). The left stick click
   (L3) never starts one: the owner uses L3 as a test marker.
2. **In VR.** The standoff's cameras stay in Jin's eyes in the headset. No flat screen opens,
   and the floating UI does not take over.
3. **The wait.** The left hand keeps the scabbard. The right hand takes the hilt and stays
   still: Y is held for the player. The controllers tick at each step of the standoff, and
   pulse hard when the enemy attacks.
4. **The first strike** (as built before). A real fast draw-cut lets Y go. The game judges
   the timing, and its slow-motion first kill plays from Jin's eyes. A draw-cut on a feint
   loses, as a thumb would in the flat game.
5. **The chain.** After the first kill, the next enemies of the game's chain come one at a
   time (if Jin has the chain skill). Each is cut by a real swing of the right hand: fast, and
   a cut (any direction), not a thrust. Each swing taps Y for the game, which plays its own
   chained kill, and the game has Jin's body for it the same way it has it for a finisher (the
   arms ease into the game's animation and glide back after). Up to 3 by default.

## What is done

### The switch

`standoffs.txt` turns it on. It is on by default (in the launcher's tested settings,
`src/launcher/LauncherCore.h`, the Combat tab), following the owner's rule that every
gameplay feature ships on. `tools/uninstall.ps1` removes it, and LAUNCHER-SETTINGS.md lists
it. The file is read again while playing. Its words, on any line:

- `phases 2 3`: only those phases of the helper are the wait;
- `screen`: the standoff's camera stays on the virtual screen;
- `any`: the thumb's start sends D-pad up with no enemy known in front, and the game decides
  (for when the mod's roster does not see unaware enemies);
- `stick`: start with the thumb resting on the left stick (touched, not clicked), even on a
  controller with a thumb rest;
- `chain N`: at most N chained kills by swings, 0 to 5 (default 3; 0: none);
- `hold`: the chain as the first strike (a still hand holds Y, a swing lets it go) instead of
  a swing tapping Y (see "The chain" below);
- `slowonly`: a chained swing counts only while the game's own time is slowed.

### The start: the thumb rest (UNTESTED IN GAME)

`StandoffInput.h` `RestBeat`, `FoesAhead`, `Starter`; `Standoff.cpp` `ThumbRest`; called each
image in CameraProbe.cpp `DriveDraw`; the sensors come from `xr::LeftThumbSensors`
(HeadTracking.cpp, the `lresttouch` and `lsticktouch` actions, bound to
`/user/hand/left/input/thumbrest/touch` and `.../thumbstick/touch` in the Touch profile).

- **The beat.** The left grip holds the scabbard (NativeDraw's `hold[0]`), the sword is in it,
  and the thumb rests on the thumb rest for 400 ms (`kRestBeatMs`). Then the start is asked
  once. If nobody was in front, it is asked again every second while the thumb stays
  (`kRestRetryMs`), so the player may turn to face the enemies with the thumb already down.
  Once D-pad up went out, no more until the thumb is lifted or the scabbard let go.
- **L3 is never the start.** A left stick click blocks the start for 1 s (`kClickBlockMs`) and
  restarts the beat. The click stays what it was for the draw by hand (NativeDraw's thumb
  push), outside a standoff.
- **No thumb-rest sensor.** When the thumb rest's action is not there (OpenXR reports it
  inactive, logged as -1), the thumb resting on the left stick is the start instead: touched,
  not clicked, and the stick pushed less than 0.25 (pushed further is walking). `stick` in
  `standoffs.txt` forces this.
- **Facing enemies who allow it** (unchanged): a living enemy within 15 m and 45 degrees of the
  head's heading, with `AllowStandOff` in his AI flags (when readable), and nobody attacking Jin
  within 10 m: D-pad up goes to the game for 150 ms (`input::PressDpadUp`). If the helper's
  phase leaves -1 within 3 s, the log says the start worked; otherwise that the game refused.
- **The koiguchi.** On the image D-pad up goes out, NativeDraw is told of a thumb push with
  the standoff's freeze on, so the hilt comes up 8 cm and no draw starts.
- **The log**: which sensor the start reads (`the start reads the thumb rest (thumb rest 1,
  stick touch 0; -1 is not there)`), every beat's answer with the roster's counts, and L3
  while the thumb rested. The existing `thumb sensors:` line of HeadTracking still logs each
  change of the raw sensors and the controller's profile.

### The view, the wait and the first strike (as built, UNTESTED IN GAME)

Unchanged from the first build:

- **Detection** (`Watch`). The pose job reads the phase of the game's one `CStandoffHelper`
  (`+0x34983C0`, phase at `+0x98`) [static]. A standoff runs while the phase is 0 to 5 after
  it was seen at -1, and not for over 60 s. **NEEDS A PROBE BOUT**: that -1 is "no standoff"
  and which phases are the wait are [guess]es.
- **It stays in VR** (`KeepView`): from the start until the standoff and its strikes are over,
  the game's cameras count as the player's.
- **The hold** (`Hold`): the right hand on the sheathed hilt, still (under 120 cm/s) for 0.2 s,
  or a still drawn blade for 0.3 s, holds Y with a 250 ms lease renewed every image.
- **The cues**: a soft tick in both hands at each phase change, a hard pulse when an enemy
  enters Jin's ring of incoming attacks (a feint may too [guess]).
- **The release**: a draw-cut from the sheath (the pull at 300 cm/s or more, 15 cm in
  150 ms, over 3 images, no tracking jump) or a drawn swing (tip 1200 cm/s, hand 600 cm/s)
  lets Y go (`input::ReleaseY`, kept up 300 ms). A swing under 250 ms after Y went down is
  ignored. **The timing window is the game's**: the mod never judges it.
- **The strike has the body**: from the release, `realhit::Finishing` includes it (at least
  1.2 s, then until the phase is -1, at most 2.4 s, never ended in the middle).
- **Whether Y is the strike** (`ReleaseAttack2` 30 or `ReleaseTriangle` 46) is a [guess].

### The chain: swings through the next enemies (UNTESTED IN GAME, NEEDS A PROBE BOUT)

`StandoffChain.h` `SwingWatch`, `Chain`; driven in `Standoff.cpp` `Drive`.

- **The swing** (`SwingWatch`). Read from the right controller (the wrist in the world, from
  `DriveDraw`), never from the shown blade: in the chain the game's animation has the blade,
  so its tip speed is the game's, not the player's. A swing is the hand at 500 cm/s or more
  (`kChainHand`, the tip about twice that) over the newest 40 ms and at least 3 images, with
  at least 15 cm of travel. Its way is `swingaim::Classify` over the last 150 ms against
  Jin's facing (the head's heading): any of the 8 cuts counts, a thrust does not. One swing
  is one cut: the hand must slow under 200 cm/s (`kChainRearm`) before the next counts, and
  the first strike's draw-cut disarms it. A jump of over 25 cm in one image starts it over.
  Contact with the enemy is never needed: this is a QTE, not a hit.
- **The chain** (`Chain`). Armed by the first strike's release, while the standoff runs:
  - for 600 ms (`kChainGapMs`) nothing counts, so the draw-cut's follow-through is not a cut;
  - then each cut taps Y for 150 ms (`input::HoldY` with a lease that is never renewed) and
    is a `Cut`;
  - **the tween**: from the tap, the game has Jin's body (`StrikeHasBody`, so
    `realhit::Finishing`, so the finishers' `FinisherGate` and its smooth ease, the combat
    arbiter, real hits and sheathing all treat it as one of the game's moves), at least 1.2 s
    and at most 2.4 s, never ended in the middle. No new tween code: it is the finishers' own;
  - 400 ms after a tap the next swing may already cut (a quick chain, the body staying the
    game's); otherwise his body comes back between kills;
  - it closes after `chain N` cuts, after 6 s with no swing (no next enemy came), or when the
    standoff ends (a cut in progress keeps the body for its 1.2 s).
  - After the first strike, with the chain by taps, the still hand no longer holds Y in that
    standoff (a held Y there would be a press the game never asked for).
- **Slow motion.** The mod has **no slow motion of its own**, and none was added. What exists:
  `SlowMotion.h` reads the game's time scale, a float at `+0x149EE00` (0.1 after a perfect
  parry or dodge, seen in recordings), and `BlockHit.cpp` uses that reading. **Nothing writes
  it**, and no setter of it (the function the game calls to slow its time, or the stack of
  slow-motion requests it likely keeps) has been found. Writing the float itself would be a
  guess (the game probably sets it again every frame), so the mod does not. The owner's
  "kick up a slow motion" therefore relies on the game's own: the chained kills of the flat
  game play in slow motion [from the flat game, not checked in memory]. The mod logs the
  scale whenever it changes during a standoff, and at the chain's opening and each cut.
  `slowonly` makes the chain count only while the game is slowed, once the bout shows that
  it is. **To add the mod's own slow motion**, the bout must first find the writer: break on
  writes to `+0x149EE00` during a perfect parry (or a chain), and give its caller a signature.
- **What the bout must answer** [guess until then]:
  - does the game's chain want a **press** of Y (a tap, the default) or a **hold and a
    release** (`hold`)? If the taps do nothing, try `hold` in `standoffs.txt`;
  - does the helper's phase stay 0 to 5 through the chain, or go -1 between kills (then the
    chain closes after the first)? `END` and `chain: over ... the standoff ended` in the log
    tell;
  - does the game slow its time in the chain (`the game's time is SLOWED (scale 0.10)`)?
  - is 500 cm/s of the hand right for a swing, and 600 ms long enough after the draw-cut?
  - **a known risk**: if the phase stays 0 to 5 after the standoff (an outro), a swing then
    taps Y, which out of a standoff is the heavy attack. `phases ...` or `chain 0` limits it.

### Tests

`standoff_input_selftest` (162 checks): the words (with `stick`, `hold`, `chain N`,
`slowonly`), the phase watch, the hold, the release, the strike, enemies in front, the start
(by a beat now), **the thumb's beat** (the beat, once and its repeats, spent, a new hold, the
stick's touch not counting with a thumb rest, no scabbard, the sword out, L3 blocking, the
fallback on the stick, a pushed stick, a click, `stick`, no sensor at all), **the swing**
(armed only after slowing, a cut to the right, overhead, a thrust that is no cut, a slow move,
a tracking jump, an untracked hand, Jin's facing not known, disarmed by the draw-cut) and
**the chain** (off before the first strike, the gap, a cut, a quick next cut, the body back
between kills, a thrust, `slowonly`, all cut, idle, the standoff ending while armed and in a
cut, `chain 0`), the cues and the view. `native_draw_selftest` has the standoff cases.
All 70 self-tests pass, and the log formats check passes.

## What is not done, and why

- **The mod's own slow motion**: no writer of the time scale is known (above). Not guessed.
- **The roster may not see unaware enemies.** If every beat logs "no enemy in front" with
  enemies in front, use `any` until a better source is found.
- **Which phases are the wait**, whether -1 is "no standoff", and **whether Y is the strike**
  are [guess]es for the probe bout.
- **The game's windup flag** for the cue (`IS_TARGET_IN_STANDOFF_WINDUP`) is not found. The
  ring of incoming attacks stands in for it.
- **A chain direction per enemy** (cut toward the side he comes from): not built. Any cut
  counts; the log has each swing's way and angle to decide.
- **Signatures** for `+0x34983C0` and `+0x149EE00`: not added. The pin of the game build
  covers them for now.

## The test bout (headset)

Put `standoff_probe.txt`, `plan_probe.txt` and `melee_tags.txt` (empty files) in the game
folder (`standoffs.txt` is on by default). Deploy, start the game from the launcher, start the
recording.

1. **The log at start.** `standoff: standoffs.txt: start with the thumb on the thumb rest ...
   ON` and `standoff probe: installed`. After 30 s of play there must be no `TODO the helper's
   phase has not been -1` line.
2. **The sensor.** Hold the scabbard (left grip) and rest the thumb on the thumb rest, away
   from enemies. The log should say `the start reads the thumb rest (thumb rest 1, ...)` and
   `thumb rest (...): no enemy in front ...`. Nothing else happens, no draw starts.
3. **L3 is not the start.** With the scabbard held and the thumb resting, click L3: the log
   says `the left stick click while the thumb rested: no start`. No D-pad up line.
4. **The start.** Walk up to a group of unaware enemies, face them, hold the scabbard, and
   rest the thumb on the thumb rest. After about half a second the hilt comes up under the
   thumb, and the log says `thumb rest (the thumb rest): D-pad up for the game's standoff`,
   `the thumb push started the game's standoff` and `START, phase N`. If it says `no enemy in
   front` with `0 living of 0 in the roster`, write `any` in `standoffs.txt` and try again.
5. **In VR.** The approach and the face-off stay in Jin's eyes. Comfortable?
6. **The wait.** The right hand takes the hilt and stays still: `Y HELD for the player`. The
   controllers tick at the steps. Jin does not draw or start a heavy attack.
7. **The first strike.** Wait for the strong pulse and the attack, then a fast draw-cut:
   `RELEASE ... draw-cut from the sheath`. The enemy dies in slow motion, from Jin's eyes.
8. **The chain** (Jin needs the chain skill). After the first kill: `chain: armed`, then
   `chain: OPEN`. As each next enemy comes, swing the katana hard (a cut, any direction):
   `chain: CUT 1, Y tapped: a swing ...`. Does the game kill him? Does Jin's body ease into
   the kill and back, as in a finisher? Then the next: `CUT 2`, `CUT 3`. Note whether
   `the game's time is SLOWED` appears, and when.
   - If the taps do nothing (the enemy cuts Jin down), write `hold` in `standoffs.txt` and try
     a chain again: a still hand holds Y, a swing lets it go.
   - Try one thrust: `chain: a fast thrust ... is not a cut`.
9. **A feint** on the first strike: draw on his feint, Jin should lose.
10. **No thumb-rest controller** (if one is at hand): the thumb resting on the left stick,
    untouched otherwise, starts it (`the start reads the left stick touched`).
11. **After it.** The view is the game's again where it should be; the draw by hand, L3's
    thumb push, blocks and real hits work as before, and Y is not stuck.
12. Quit, keep the log, and remove the three probe files.

**What to send back from the log:** every `standoff:` line, the `thumb sensors:` lines, and
the `input: Y` and `input: D-pad up` lines. From these:
- **The start**: the sensor read, the roster's counts at each beat, and whether `any` was
  needed. Is 0.4 s of thumb right?
- **The wait's phases** at `Y HELD`, the cues and `RELEASE` (then `phases ...`).
- **The window**: from `cue: an enemy attacks` to `RELEASE`, against a win or a loss.
- **The chain**: tap or `hold`; the phase through the chain; the time scale; each `CUT`'s
  speed, travel and way; the time from `OPEN` to each cut.
- From `plan_probe`/`melee_tags`: the reason (30 or 46) and the ability keys of the strike and
  of the chained kills (`StandOffSubsequent`).

**If it goes wrong:** delete `standoffs.txt` (it is read again while playing). Y is let go at
once, and the standoff's cameras are the game's. `chain 0` turns off only the chain.
