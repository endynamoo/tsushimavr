# The drawn katana stops at Jin's own body

The owner after the 2026-12-03 headset test: "katana doesn't collide with Jin but needs to".
The drawn blade went through Jin's torso, legs and arms. Now it stops there the way it stops
at walls and rocks (`physical_sword.txt`).

On by default. `no_sword_body.txt` in the game folder turns it off (the launcher's Sword tab:
"The drawn katana stops at Jin's own body"). It can be added or removed while playing.

## What it does

- **His body** is a set of capsules round his posed joints, in his model space, so his
  walking and turning do not move them, only his limbs (`src/game/SwordBody.h`):
  - the torso: two tubes side by side from 4 cm below the hips to the chest joint, 12.5 cm
    thick (with armour), 2 cm in front of the spine's joints;
  - each thigh (8.5 cm) and shin (6 cm);
  - both upper arms (6 cm), as the mod posed them one image ago;
  - the left forearm (5 cm) and palm (4 cm), only while the left hand is not on the hilt.
  Never the right forearm and hand, which hold it.
- **The blade** is ten places from the guard to the tip. Each goes from where it was drawn
  one image ago to where the player's sword has it; the first capsule it meets on the way
  gives a plane at that point of its surface. BladeTouch.h's solve then turns the sword
  round the hand and moves it (turn length from `physical_sword.txt`, 30 cm), and the right
  hand is drawn where the stopped sword is held, as at a wall. The controller buzzes.
- A fast swing cannot pass a thin arm or leg in one image. A leg or arm that moves onto the
  blade pushes it out the near way. Held against him, it slides along the curve of his body
  and settles: no jitter.
- It lets go when the player's sword is out of him again, and glides back (0.12 s).
- **Not stopped**:
  - in the game's own moves: finishers, pairs, counters, anything where the combat arbiter
    gives the game his body, and while the game has his arms (climbs, rolls);
  - at the scabbard: while the blade points at the mouth, and anywhere within 7 cm of the
    scabbard's path, so the blade still goes in at his hip;
  - while it is pulled to the hand, and when Jin is dead;
  - by a capsule that the blade is already in when it starts (just drawn across his belly),
    until both the player's blade and the drawn one are out of it;
  - pushed more than 40 cm or 69 degrees through him: it lets the body through rather than
    bend his wrist round, until the blade is out of him.
- It comes first, then the world's stop (`physical_sword.txt`) starts from the blade it
  left. On the horse it stays on (his legs over the saddle stop it too).

## The log

- `swordbody: the drawn katana stops at Jin himself: ON` / `off` when the file changes.
- `swordbody: the blade stops at Jin himself: ON` or `off, <why>` when the reason changes
  (`not in his hand`, `no grip`, `a finisher`, `the game has his arms`, `at the scabbard`,
  `pulled to the hand`, `Jin is dead`, `one of the game's moves`).
- Once a second while it touches: `swordbody: touching Jin in N of M images, up to X cm
  from the player's sword, P planes now; let through T, began in him B; U us at most`.

## Headset test

Start with the sword drawn, standing in the open (away from walls, so the world's stop does
not mix in). Record the test.

1. **Belly.** Hold the katana level in front of you with the right hand, the blade pointing
   left, and bring it slowly toward your stomach. The blade stops at Jin's belly and his
   hand goes back with it; the controller buzzes. Keep pushing a little: it stays there,
   steady, with no shaking.
2. **Slide.** Held against the belly, move the hand up and down: the blade slides along his
   torso, not into it.
3. **Thigh.** Point the blade down and bring it in against the front of the left thigh,
   then the right. It stops at the leg. Walk forward (stick) with it there: the leg pushes
   the blade, the blade does not shake.
4. **Left arm.** With the left hand off the hilt and held out in front, swing the blade
   slowly and then quickly into the left forearm. It stops on the near side, also fast.
5. **Two hands.** Put the left hand on the hilt and swing normally. Nothing stops the blade
   at the left forearm or hand.
6. **Through.** Push hard, far through the torso (more than about 40 cm). The blade lets go
   and passes through; pulled back out, it stops again next time.
7. **Draw.** Draw the katana from the scabbard across the belly: it comes out freely, with
   no jump.
8. **Sheathe.** Put it away at the left hip as usual: it goes into the scabbard as before.
9. **Finisher.** Make a finisher or a pair (a kill that the game takes over): the game's
   move plays as before, with no stop.
10. **Horse.** Mount and swing at both sides: the horse sword works as before; the blade
    stops at his legs over the saddle.
11. **Off.** Put `no_sword_body.txt` in the game folder: the blade goes through him again.
    Remove it: it stops again.

Report for each step: stops / does not stop / jitters / wrong side, and anything that
looks wrong in the log (`swordbody:` lines).

## Tests

`build\bin\sword_body_selftest.exe`: the capsules, a ray meeting a capsule, a swing into
the torso (never in him, held, steady over 60 images and the two eyes, lets go), a fast
swing through a thin arm in one image, a blade that starts inside, the scabbard's path,
off (glides, then nothing), pushed far through, a thigh moving onto the blade, and the hand
moved with the sword.
