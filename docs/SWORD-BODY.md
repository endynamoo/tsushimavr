# The drawn katana stops at Jin's own body

> **Status (2026-12-10):** 🧪 experimental (README: every weapon stops at Jin's body, walls, rocks and trees).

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
    scabbard's path, so the blade still goes in at his hip (his body only: the scabbard
    itself still stops it there, below);
  - while it is pulled to the hand, and when Jin is dead;
  - by a capsule that the blade is already in when it starts (just drawn across his belly),
    until both the player's blade and the drawn one are out of it;
  - pushed more than 40 cm or 69 degrees through him: it lets the body through rather than
    bend his wrist round, until the blade is out of him.
- It comes first, then the world's stop (`physical_sword.txt`) starts from the blade it
  left. On the horse it stays on (his legs over the saddle stop it too).

## His armour (2026-12-10)

The owner: "The blades can still go through Jin, but I think it's because of his armor, so we
just need to make his actual physical mesh a collider layer." The capsules above were his bare
body; the drawn armour stands out of it, so a blade stopped at the bare body looked as if it
went into the breastplate, the shoulder guards and the skirt's plates.

Now the capsules are his bare body plus how far his armour stands out, by region
(`SwordBody.h` `Armour`), for every held blade (the katana, the tanto, an enemy weapon in the
hand) in either hand:

| Region | Default (cm) | Where it comes from |
|---|---|---|
| `torso` | 3 | added to both torso tubes all round |
| `chest` | 3 | the tubes moved forward: the front is 20.5 cm from the spine, where the gadgets were measured on the armour (19 to 21 cm, bouts 68 and 101; at 14 to 16 they were inside it) |
| `shoulder` | 5 | the shoulder guards: a capsule from 3 to 15 cm down each upper arm, 6 + 5 thick |
| `arm` | 1.5 | the upper arms (sleeves) |
| `forearm` | 1.5 | the bracers: 6.5 cm from the forearm's line, as measured (bouts 116 to 118) |
| `skirt` | 5 | the skirt's plates: a capsule from each hip joint to 45% down the thigh, 8.5 + 5 thick |
| `thigh` | 2.5 | the thigh plates |
| `shin` | 1.5 | the greaves |

The shoulders, the skirt, the thighs and the shins are not measured: the defaults are generous.
The palms are not padded. The exemptions are as before and carry to the armour: never the
forearm and palm of a hand on the weapon (the holding hand, a second hand on the hilt, the
wipe's pinch), and in a reverse grip neither the upper arm nor the shoulder guard of the hand
that holds it; never his body within 7 cm of the scabbard's path; not stopped by what the
blade starts in (a draw across his belly) until it is out.

`blade_layers.txt` (the collision layers' switch) takes these words:

```
body armour off        # his bare body, the capsules as before (on by default)
body_pad shoulder 8    # cm, by region: torso chest shoulder arm forearm skirt thigh shin, or all
```

The log says `swordbody: the held blades stop at his armour, round his bare body: torso 3.0,
chest 3.0, ...` when the file is read or changes, and once a second at most
`collide: the katana stopped at his left shoulder guard (pad 5.0 cm); 0 held back` at a new
part's first touch. Which armour he wears is not read yet (the armour probe in `gear.txt` can
find his chest piece); one set of pads serves every outfit until per-outfit pads are measured.

## The scabbard, the tanto's sheath and the other blade (bout 169)

The owner: "The katana and the scabbard don't have physical colliders for each other. They
don't interact, and they should." Now they do, by the same stop (`src/game/Scabbard.h`, four
more capsules after his body's in `SwordBody.h`):

- **The katana's scabbard**: two capsules along its curve (2.6 cm), from its mouth to its end
  (88.5 cm), where it is shown: on the belt or in the left hand. Not while it lies dropped.
- **The tanto's sheath**: one capsule (2 cm), from its mouth to 2 cm past the tanto's tip, on the
  belt or in the left hand (docs/TANTO.md).
- **The other blade**: the tanto lying where it fell, while the katana is in the hand. Both
  blades are never drawn at once (the right hand holds one: `TantoMayBeTaken`,
  `KatanaMayBeTaken`), so "blade against blade" is the one in the hand against the one lying
  there, or in its sheath (that sheath's capsule).
- The katana's blade and the tanto's blade both stop at all of them, with the plane solve, the
  hand drawn where the stopped blade is held, and the slide along them. They are thin, so the
  blade is tested between its ten places too (three more between each two): a scabbard cannot
  slip between them.
- **Its own sheath's mouth**: a blade lined up with its OWN sheath (within 45 degrees of its
  axis), its tip within 4 cm of the sheath's line past its radius and from 12 cm in front of the
  mouth to all the way in, is not stopped by that sheath (`scabbard::MouthOpen`): it goes in. Near
  the katana's mouth the whole stop is off anyway (`at the scabbard`), as before, so the
  sheathe's acceptance (NativeDraw.h `Enters`) is unchanged; the tanto's too
  (`at the tanto's sheath`).
- The scabbard's path (7 cm round it) still leaves only his BODY out, never the scabbard, the
  sheath or the other blade.
- The first touch of one is a small Impact tick in the right controller (0.3; 0.45 for the
  other blade), through haptics.txt's `impact` (Haptics.h); the stop's own buzz goes on as at
  his body.
- `no_sword_body.txt` turns these off with the body.

## The log

- `swordbody: the drawn katana stops at Jin himself: ON` / `off` when the file changes.
- `swordbody: the blade stops at Jin himself: ON` or `off, <why>` when the reason changes
  (`not in his hand`, `no grip`, `a finisher`, `the game has his arms`, `at the scabbard`,
  `pulled to the hand`, `Jin is dead`, `one of the game's moves`).
- `swordbody: the katana met the katana's scabbard` (or `the tanto's sheath`, `the other
  blade`) on its first touch; `swordbody: the tanto at its own sheath's mouth, in line: it may
  go in` / `it stops there again`.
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

12. **Scabbard (bout 169).** Hold the scabbard out in the left hand and bring the drawn katana
    slowly across it, then swing at it: the blade stops on it, with a small knock in the right
    controller, and slides along it. Then put the katana away into the held scabbard: it goes in.
13. **Sheath.** With the katana drawn, push its blade against the tanto's sheath at the right
    front of the belt: it stops. Draw the tanto and touch the katana's scabbard at the left hip
    with it: it stops. Put the tanto away: it goes into its sheath.
14. **Blades.** Drop the tanto, draw the katana and touch the tanto on the ground with it: it
    stops on it.

Report for each step: stops / does not stop / jitters / wrong side, and anything that
looks wrong in the log (`swordbody:` lines).

## Tests

`build\bin\sword_body_selftest.exe`: the capsules, a ray meeting a capsule, a swing into
the torso (never in him, held, steady over 60 images and the two eyes, lets go), a fast
swing through a thin arm in one image, a blade that starts inside, the scabbard's path,
off (glides, then nothing), pushed far through, a thigh moving onto the blade, and the hand
moved with the sword. `build\bin\scabbard_selftest.exe`: the scabbard's and the sheath's
capsules, the katana and the tanto stopped by them and by the other blade (never in them, 1 cm
apart along the blade), the scabbard's path not leaving them out, the own-mouth exception (and
the tanto going into its own sheath unstopped), the tanto's sheathing on the belt and the wider
one with its sheath held, the left hand's choice, the held sheath, and scabbard.txt's blunt
hits.
