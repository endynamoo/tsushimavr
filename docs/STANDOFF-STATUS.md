# Standoffs in VR: status

2026-12-03, branch `feat/standoffs`. The plan is [STANDOFF-PLAN.md](STANDOFF-PLAN.md). Built and
tested offline only: **nothing here has run in the game yet.** The probe of plan step 1
(`standoff_probe.txt`) has not had its bout either, so the game state that the feature reads is
still the static reading, marked **[guess]** below.

## What is done

- **The switch.** `standoffs.txt` turns it on. It is on by default: it is in the launcher's
  tested settings (`src/launcher/LauncherCore.h`, the Combat tab), following the owner's rule that
  every gameplay feature ships on. `tools/uninstall.ps1` removes it, and LAUNCHER-SETTINGS.md
  lists it. The file is read again while playing. An empty file takes every phase of the
  game's standoff helper as the wait. `phases 2 3` (the first line) takes only those, so the
  probe's findings can be applied without a new build.
- **Detection** (`src/game/StandoffInput.h` `Watch`, read in `src/game/Standoff.cpp`). Each
  image, the pose job reads the phase of the game's one `CStandoffHelper` (`+0x34983C0`,
  phase at `+0x98`). "A standoff runs" means the phase is 0 to 5 after it was seen at -1. If
  the phase never reads -1, nothing ever starts. A "standoff" that lasts over 60 s is taken as
  stuck and ignored until the phase is -1 again. If the phase is readable but has not been -1
  after 30 s, the log says so once (a `TODO` line).
- **The hold** (`Hold`). While the standoff waits:
  - the right hand on the sheathed hilt, still (under 120 cm/s) for 0.2 s, or
  - a drawn katana in the right hand, its tip still for 0.3 s,

  holds Y for the player on the virtual pad (`input::HoldY`, renewed every image with a 250 ms
  lease, so it can never stick). This Y is added after `SwordButtons`, which still keeps the
  player's own Y from the game while the sword is put away. Letting go of the hilt does not
  release Y. The hand can take the hilt again.
- **The release.** Y goes up (`input::ReleaseY`, kept up for 300 ms) on the first image of:
  - a **draw-cut from the sheath**: the hilt is pulled away from the scabbard (NativeDraw's own
    `pull`) at 300 cm/s or more, by at least 15 cm in the last 150 ms, over at least 3 images,
    with no tracking jump over 15 cm in one image. A slow draw never releases;
  - a **drawn swing**: the tip at 1200 cm/s (`BladeBlock::kSoftSwing`), or the hand at
    600 cm/s when the tip's speed is not known (real hits off).

  A swing less than 250 ms after Y went down is ignored and logged once ("too early"),
  because the game may not have seen Y held yet. **The mod never judges the timing window.**
  The game does, as it does for the thumb. A release on a feint loses, as in the flat game.
  The log gives the numbers for that: how long Y was held, and how long the phase had run.
- **The strike has the body.** From the release, the game's strike has Jin's body
  (`realhit::Finishing` includes it, so the `FinisherGate`, the combat arbiter, real hits,
  blocks and sheathing all treat it as one of the game's moves). This lasts at least 1.2 s,
  then until the phase is -1 again, and at most 2.4 s (GameMove's Standoff profile). It is
  never ended in the middle (bout 23's crash). A chained standoff (`StandOffSubsequent`) goes
  on from there: a hand on the hilt again, or a still drawn blade, holds Y again, and the next
  fast swing releases it.
- **No draw by hand in a standoff** (`NativeDraw` `Input::standoff`). A pull on the hilt is
  the draw-cut and not a draw by hand: no draw starts, no draw button is pressed, and the blade
  stays in the scabbard. A sword that the game puts away for the face-off is not drawn again.
  When the game draws for its strike while the right hand holds the hilt, the katana is in his
  hand at once. It then stays drawn and held, as after any draw, and letting go of the grip
  drops it, as always. After the standoff the draw by hand works as before.
- **Tests.** `standoff_input_selftest` (62 checks): the switch's text, the phase watch (armed
  by -1, stuck, unread), the hold (still, settling, a fast reach is not ready, drawn), the
  release (draw-cut, slow draw, an 8 cm flick, a tracking jump, too early, the drawn swing and
  its grade, the hand standing in for the tip, no hilt), the strike's length and the chain.
  `native_draw_selftest` has 4 new standoff cases. `launcher_selftest` counts 35 tested
  settings.

## What is not done, and why

- **Which phases are the wait** is not known. Every phase 0 to 5 counts until the probe shows
  which ones are the wait. `phases ...` in `standoffs.txt` narrows it.
- **Whether -1 is "no standoff"** is a [guess] from the static reading of the helper's update.
- **Whether Y is the strike** (`ReleaseAttack2` 30 or `ReleaseTriangle` 46) is a [guess]. Both
  are Y on the pad, so this works either way, as long as the standoff's input is Y at all.
- **Whether the face-off puts the sword away.** Both paths are built (the sheathed hilt and
  the still drawn blade).
- **Start from a pose** (plan step 4) is not built. The standoff starts from the game's own
  D-pad up (hold the right stick click and push the left stick up).
- **Comfort** (plan step 3): the face-off camera stays on the virtual screen, as today.
- **Signatures** (plan step 5) for `+0x34983C0` are not added yet. The pin of the game build
  (ModSwitches.h) covers it for now.
- **Haptics on the enemy's windup** (`IS_TARGET_IN_STANDOFF_WINDUP`): not built.
- **A known risk.** With every phase counted, a phase after the win (the outro), if there is
  one, also counts as the wait. A still drawn blade then holds Y, which out of a standoff is
  the heavy attack. The probe's phases will fix it. Until then, `phases ...` is the way to
  narrow it.

## The test bout (headset)

Put `standoffs.txt` (on by default), `standoff_probe.txt`, `plan_probe.txt` and
`melee_tags.txt` (empty files) in the game folder, deploy, start the recording, start the game.

1. **The log at start.** Look for `standoff: standoffs.txt: hold the hilt, release with a
   draw-cut: ON (the wait is phase 0 1 2 3 4 5 ...)` and `standoff probe: installed ...`.
   There must be no `standoff: TODO the helper's phase has not been -1` line after 30 s of
   play. If there is one, the phase is not what was read: send the log.
2. **Start a standoff** near unaware enemies: hold the right stick click and push the left
   stick up (D-pad up). In the log: `standoff: START, phase N` and the probe's
   `standoff: phase -1->N` lines.
3. **Hold.** The right hand takes the sheathed hilt and stays still. The log says
   `standoff: Y HELD for the player (the hilt held still)`, and `input: Y pressed`. Check that
   Jin does not draw and does not start a heavy attack.
4. **A clean win.** Wait for the enemy's attack, then make a fast draw-cut. The log says
   `standoff: RELEASE, Y up: draw-cut from the sheath at N cm/s ... Y held N ms, phase P for
   N ms`. The enemy dies and the katana is in Jin's hand. `the strike gives his body back`
   follows 1.2 to 2.4 s later.
5. **A feint.** Release on his feint. Jin should lose and take the hit, as in the flat game.
6. **A slow draw** must not release (no RELEASE line), and neither must letting go of the
   hilt.
7. **The chain**, if Jin has the skill: the next enemy steps in. Hold the drawn blade still
   (or the hilt again): `Y HELD` again. Then swing fast: a second RELEASE and a second kill.
8. **After it.** The draw by hand, blocks and real hits work as before, and Y is not stuck
   (no `Y HELD` without a standoff).
9. **The drawn path.** Start a standoff with the sword drawn, if the game allows it. Hold it
   still, then swing: a RELEASE `drawn swing ... (soft|perfect)`.
10. Quit, keep the log, and remove the three probe files (`standoffs.txt` stays).

**What to send back from the log:** every `standoff:` line, and the `input: Y` lines. From
these:
- **The wait's phases.** Which phases are current at `Y HELD` and `RELEASE` on the win, and
  on the loss. Put them in `standoffs.txt` as `phases ...`, and later make them the default in
  `StandoffInput.h`.
- **Is 250 ms too short?** A "too early" line on a real attempt says that `kMinHoldMs` is too
  long. A RELEASE that the game ignored (no strike) says it is too short.
- **The draw-cut's speed and travel**, to check 300 cm/s and 15 cm against real draws.
- **The strike's length**: the time between RELEASE and the phase going back to -1, for
  `kStrikeMinMs` and `kStrikeMaxMs`.
- From `plan_probe`/`melee_tags`: the reason (30 or 46) and the ability key of the strike.

**If it goes wrong:** delete `standoffs.txt` (it is read again while playing). Y is let go at
once, and the mod no longer holds or lets go of Y in standoffs.
