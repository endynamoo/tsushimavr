# Never stuck: a way to draw and to put away, always

> **Status (2026-12-10):** Built. Drawing and sheathing the katana are ✅ in the README.

The owner (2026-12-04): "Make sure we never gate ourselves out of being able to sheathe or
unsheathe and end up stuck in a loop where we can't go one way and have to go the other way."

## What went wrong (bout 163)

The katana was drawn from 20:24:43 to 20:29:42. From 20:26:31 the player tried to put it away
for two minutes: eight times at the mouth with the scabbard held, all refused as `ANGLE`
(the blade turned 91 to 161 degrees from the scabbard's line), and four blade wipes whose
D-pad right (`blade_wipe.txt` then pressed the D-pad alone) the game ignored, the log saying
`the game has the sword DRAWN` after each. It went in at last at 20:29:41. Since then the
wipe sends the game's whole sheathe gesture, and 92911d9 takes the blade in up to 110 degrees
turned. The rest of bouts 160 to 167 show no state stuck half-way: the longest Sliding was
the thumb's koiguchi (4.9 s, held by the left grip), and the long Held stretches are fights.

## The ways out

| Way | Does | Where |
| --- | --- | --- |
| The game's sheathe gesture on the pad | D-pad right held (right stick click and the left stick right), the right stick right. Never kept from the game, whatever the sword does. With a D-pad held, the right stick is never a snap turn. | `SwordButtons.h`, `StickShift::StickToGame`, `HeadTracking.cpp` |
| The game's draw on the pad | X or Y pressed twice within 0.4 s with the sword put away (or on its way): the second press reaches the game, for as long as it is held. One press still cannot draw it. | `SwordButtons::kTwiceMs` |
| VR put-away escape | The right hand on the hilt, held where the hilt of a sheathed sword is (within 19.8 cm, `kReach[1]`), the right grip down, for 1 s: put away, whatever its angle, its speed or how long it has been out. The hand must have left that place since it was drawn, so a sword drawn by the escape is not put back by holding still. Not in the game's own moves, nor with the scabbard on the ground, nor in a fight (bout 208: it put the sword away mid-fight, as in bouts 174 and 183; the game's fight flag, or an enemy who attacked or was hit within 8 s and 15 m, `roommove::InFight`). | `NativeDraw.h` `HiltAtMouth`, `kEscapeMs` |
| VR draw escape | Both hands on it at the scabbard (they took hold as for a draw) for 1 s without a pull, the blade still (within 2 cm: a hand pushing the thumb's raised hilt back down is not stuck): drawn, the blade comes out by itself. Not in a standoff, where the game draws for its strike (the pad's double press is the way there). | `NativeDraw.h` `BothOnIt` |
| Tanto put-away escape | Its tip within 10 cm of its sheath's mouth, the grip down, for 1 s: back into its sheath at any angle. | `Tanto.h` `kEscapeReach` |
| Watchdog | Drawing or Sliding that has not moved for 3 s (no change of state, hold, the game's sword, or 1 cm of travel) goes to what the game has: stored; or drawn, in his hand if the right hand still holds it, else shown put away (the game's timer puts it away). Not the thumb's koiguchi, which the left grip holds and letting go ends (since bout 208 the koiguchi is no draw: put away with the hilt up, it is never in Drawing or Sliding). | `NativeDraw.h` `Watch`, `kWatchdogMs` |

No mutual lockout: the tanto and the katana share the right hand (`TantoMayBeTaken`,
`KatanaMayBeTaken`), and every state of the tanto ends in its sheath or on the ground once the
grip is let go, which frees the katana; a katana in his hand can always be put away. The
reins and the bow only take grips (letting go gives them back), the bow is also `busy` (no
redraw), and Mushin and the blade wipe's latch only read the sword. `native_draw_selftest`
`TestNoLockout` runs all 6 tanto states, 4 katana states and the 32 combinations of reins,
bow, wipe, Mushin and standoff with the real pieces.

## The log

- `draw: ESCAPE: the hilt held at the scabbard for 1000 ms with the right grip: put away
  whatever the angle (the game's timer puts it away)`
- `draw: ESCAPE: both hands held it at the scabbard for 1000 ms: drawn without the pull
  (game=N)`
- `draw: WATCHDOG SLIDING had not moved for N ms (hold=L/R): the game has it DRAWN, now HELD`
- `input: X or Y pressed twice with the sword put away: it reaches the game (its own draw
  from the pad, the escape)`
- `tanto: ESCAPE: its tip held at the mouth for 1.0 s, put away whatever its angle`

## Tests

`native_draw_selftest` (`TestNeverStuck`: both escapes, the watchdog in Sliding, inserting
and Drawing, the koiguchi left alone, the pad in all 256 sword states, the lockout table),
`tanto_selftest` (the tanto's escape). `TestMoving` now walks for less than the escape's
second: both hands resting on the sword longer than that draw it.

## Headset test

1. Draw, then hold the hilt at the scabbard mouth with the blade pointing the wrong way, grip
   down: after a second it is put away (`draw: ESCAPE`).
2. Grip the hilt and the scabbard and do not pull: after a second it comes out.
3. Pull it half out and hold still: after 3 s it is in the hand (`draw: WATCHDOG`).
4. On the pad: right stick click held, left stick right, then the right stick right, with
   snap turn on: the game puts it away. Put away, Y twice quickly: the game draws it.
5. Tanto: tip at its sheath's mouth at an angle, a second: back in its sheath.
6. Watch for unwanted escapes: resting both hands on the sword while walking (draws after a
   second), a low guard with the right hand near the left hip (puts it away after a second).
