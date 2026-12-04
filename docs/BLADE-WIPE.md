# Wiping the blade (blade_wipe.txt)

2026-12-04. Built, not run in the game. Marks as in RE-NOTES.md: **[static]** read in the
exe or the code, **[guess]** inferred, not seen live.

## The owner's request

"We need a grab anchor for the katana. Now that it has physical collision, if we hold it in
one hand and then lay the blade into the other hand, there should be a grab anchor that lets
us animate wiping the blood off the blade, like you can in the default game. Use the
animation they already have and do the same trick we've done for every other animation:
treat it like a QTE where you push through the animation with your hand and the animation
takes a lot of control. Keep it limited to the upper half of the body, so the player can
still move around."

## What the game does, and what is known

- **No blood-wipe move is known in the mod's notes.** Nothing in RE-NOTES.md,
  COMBAT-DESIGN.md, the move keys of HeavySwing.h (X's light opener, Y's heavy attack) or the
  plan probe's logs names a wipe, a chiburi or a "clean blade" action. No blood state on the
  katana (a material or decal flag) has been found either. **[static]**
- **The game's put-away is D-pad right** (HeadTracking.cpp `StowAsked`: "the game's way to put
  a weapon away"), and it plays an animation of about 2.7 s (NativeDraw.h). In the flat game
  Jin flicks the blade before he sheathes it after a fight. **[guess]**: that flick is the
  "wipe" the owner means, and it is the first part of the put-away. No separate input for it
  is known on the Xbox pad that the mod drives (ViGEm has no touchpad; the PlayStation
  touchpad gestures map to other buttons on PC, not checked).
- **What the mod already does when the game puts the sword away by itself**: if the sword
  is in the player's hand, and the put-away was not the player's own D-pad right, the mod
  asks the game to draw it again (NativeDraw.h, `redrawing_`). So a put-away started by the
  mod leaves the blade in the hand. **[static]**
- **The game's speed for one animation cannot be set.** No per-move playback rate is known
  (only the game's slow motion, which slows everything: SlowMotion.h). So "pushing through"
  is built as the finishers are: the game plays its move at its own speed, and the player's
  hand decides how much of Jin's arms it gets, and when it ends.

## What is built

`src/game/BladeWipe.h` (pure, `blade_wipe_selftest`, 130 checks), used in
`PoseLateArm` and `PoseOneArm` (CameraProbe.cpp).

1. **The anchor.** With the katana drawn in the right hand (not pulled, not at the
   scabbard), the left grip pressed with the left palm (7 cm along the fingers from the wrist)
   within 9 cm of the blade's line, past the guard (sword Z 13 or more; the hilt stays the
   hilt's) and at least 12 cm from the end, takes the blade. The left hand glides onto it in
   0.12 s: its palm on the blade's back (on the side the hand came from: the sword's +Y or
   -Y, 4 cm from the line), its fingers along the blade toward the tip, curled over it, and
   the thumb on the far flat. The fingers take a pinch pose (FingerPose.h `kLeftBlade`, not
   measured: the game has no such grip). The hand rides on the blade wherever it goes. The
   left forearm and palm are left out of the blade's stop at Jin's body (SwordBody.h) while
   it holds, as they are on the hilt. A press there is the wipe's, never the hilt's.
2. **The stroke.** The hand slides along the blade with the player's palm. Pulled back
   toward the guard first, the stroke starts there. A stroke is 30 cm toward the tip (or to 6
   cm short of the tip, if that is nearer). At 12% of it the wipe **starts**: the mod presses
   D-pad right for 120 ms (the game's put-away) and from then on only forward travel counts.
3. **The share.** Jin's arms are blended toward the game's animation as far as the hand has
   pushed: the share rises with the stroke and is full at 35% of it (the animation leads),
   coming in over 0.2 s. The sword arm gets up to 85% of the game's (`right`), the left arm
   none (`left` 0: it stays on the blade, and the blade goes where the game's flick takes the
   right hand). The hand's turn goes with it (the flick turns the blade). Only the arms: the
   spine, legs, walk and room scale stay the player's (`g_control` is not touched).
4. **The ends.** The stroke reaching its end, or `follow` ms (1200) after the start: finished,
   and the arms glide back to the player's in 0.5 s. A hand that stops pushing for 0.8 s,
   lets go, leaves the blade (16 cm, or 45 cm once started), or anything that forbids it: the
   wipe is cancelled, and the arms glide back the same way. After a finished wipe the hand
   stays on the blade until the grip is let go, and takes nothing again before that.
5. **Never** in the game's own moves (`HeroInFinisher`: finishers, counters, pairs), in a
   standoff (`standoff::FreezeDraw`), while climbing or rolling (the hand is not posed then),
   riding, dead, with the bow up or a gadget in the left grip, or with the left hand on the
   reins or the hilt.
6. **Settings.** `blade_wipe.txt`, words on any line: `none` (no game move, and the arms stay the player's: the anchor and the
   stroke only) or `stow` (the default), `follow <ms>` (200 to 5000), `right <0-1>`, `left
   <0-1>`, `probe` (the lines below 10 times a second instead of twice). On by default in the
   launcher (the Sword tab) and removed by `tools/uninstall.ps1`.
7. **Log lines.** `wipe: the left hand TAKES the blade ...`, `wipe: STARTED ...`,
   `wipe: FINISHED (...)`, `wipe: CANCELLED (...)`, and while it holds and for 4 s after a
   start: `wipe: <state>, N% of the stroke, ..., the game's share S (sword arm R), ...;
   Jin's action A, the game has the sword DRAWN / PUT AWAY, T s since the start`.
   `fingers: the left hand PINCHES the blade` when the fingers take the pinch.

**Blood**: not built. No blood state of the katana is known (point 3 of the request). If the
game's put-away clears it, the put-away started here clears it too.

**Known risks** [guess]:

- The put-away's animation may bring the sword arm toward the left hip after the flick. The
  default `follow` of 1200 ms is a guess of where the flick ends; the probe bout finds it.
- The game puts the sword away, and the mod draws it again: its draw animation may show on
  the arms (they are the player's then) and its sound plays. If that is bad, `none` keeps
  only the anchor and the stroke.
- The flick moves the blade fast: a real hit may be counted if an enemy is within reach (not
  kept out).
- The blade's back is taken as 1.5 cm from its line on either side (not measured): the palm
  may sit a little in or off the blade.

## The probe bout

What the owner does (about 5 minutes; record it as every test):

1. `blade_wipe.txt` with one line: `none probe`. Start the game, finish a fight (a camp, or
   two or three bandits on a road), the sword drawn and bloody.
2. **The game's own put-away.** Press D-pad right on the controller mapping (the game's
   put-away) once, standing still, and once walking. Watch Jin's arms from the mirror of the
   game window or a recording: does he flick the blood off before sheathing? Is the flick
   only the arms while walking? The log has the `input: D-pad right pressed` line, and the
   `move:` lines (melee trace) if they are on.
3. **The anchor.** Draw again. Lay the blade into the open left hand past the guard, close the
   left grip: the left hand should snap to the blade's back, the fingers pinching. Slide it
   toward the tip, slowly and quickly, stop half way, let go. With `none`, nothing of the
   game plays: only the hand.
4. **The wipe with the game.** `blade_wipe.txt` with `stow probe`. Wipe again, after a fight
   and away from enemies. Say whether the flick shows, whether Jin's legs and the walk stay
   the player's, where the sword arm goes, and whether the sword comes back to the hand.
5. Send the log and the recording.

Reading it: the `wipe:` lines 10 a second give Jin's action and whether the game has the
sword drawn against the time since the start. Where the action changes after the D-pad right
and before the sword is PUT AWAY is the flick: `follow` should end there (it is 1200 ms now).
If the action never changes, the put-away did not start (the press came too short, or the
game refuses it with the sword in the mod's hand): send the log. If the arms follow a move
that looks like sheathing, `follow` is too long.

## The headset test (after the probe)

1. Empty `blade_wipe.txt` (or tick "Wipe the blade" on the launcher's Sword tab). Expect
   `wipe: blade_wipe.txt ON: the game's move the game's put-away (D-pad right), followed for
   at most 1200 ms, the sword arm up to 85% and the left arm up to 0% the game's` once.
2. Draw. Lay the blade in the left hand past the guard and close the grip: `wipe: the left
   hand TAKES the blade` and `fingers: the left hand PINCHES the blade`. The hand on the
   blade's back, on the side it came from.
3. Close the grip on the hilt instead: the hilt's hold as before (`anchor: the left hand
   TAKES the hilt`), never the wipe.
4. Slide toward the tip while walking: `wipe: STARTED`, the flick on the sword arm, the legs
   still walking; `wipe: FINISHED (...)` and the arms back within half a second.
5. Stop half way: `wipe: CANCELLED (the hand stopped)` after 0.8 s; let go half way:
   `CANCELLED (let go)`. The arms glide back, no jump.
6. In a fight, during a finisher or a standoff: no wipe.
7. Report how the flick looks, whether the share should be more or less (`right`), whether
   the left arm should follow the game too (`left`), and the `follow` that ends it at the
   right moment.
