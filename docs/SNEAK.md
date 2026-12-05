# Sneaking

The owner, 2026-12-04 (bout 174): "It's rough trying to sneak. I hit the crouch button, but I
still get detected like I'm not crouching. Adjust it so it's easier to sneak."

Code: `src/game/Sneak.h` (header only: the crouch from his hips, the keeper, `sneak.txt`),
`src/game/CameraProbe.cpp KeepCrouch` (each pose of Jin), `src/xr/ViGEmGamepad.cpp
LastStandButton`, `src/game/RoomMove.cpp GameFight`. Test: `build\bin\sneak_selftest.exe`.

## What bout 174 says

The game's crouch is a toggle on B (Circle) out of a fight; in a fight B is the dodge. The mod
reads the crouch from his hips in the game's own pose (before the mod's): about 95 cm over his
root standing or walking, 68 to 71 in the crouch, 24 to 34 in a roll.

- **The game's crouch did hold.** In the stealth parts (22:36 to 22:46, 22:54) his hips stayed
  at 69 to 71 cm for tens of seconds at a time; the only times they went over 85 were loads
  after being spotted (22:44:33, 22:54:02) and a scripted scene (22:54:56). No B, LB, X or Y
  reached the game in 22:36 to 22:46, so neither the mod's buttons (its LB holds for blocks, its
  X for attacks, the thatch hop's A or B) nor the VR menu's B block stood him up there.
  Confidence: medium-high (from the log; the recording was not gone through frame by frame).
- **The mod misread it (a mod bug, fixed).** The line between standing and the crouch was
  70 cm, right where the crouch sits, so the eye anchor saw the crouch start and end several
  times a second (`anchor: the game's crouch STARTS ... ends (hips 70 cm up)`, 300 lines), and
  learnt his "standing" head from crouched frames (131 to 137 cm instead of about 160). The view
  followed that: the crouch looked and felt like it came and went. The line is now 82 cm
  (`NativePosture.h kHipsTall`), and the keeper reads the crouch with a gap (crouched at or
  under 80, standing over 86, for 0.15 s). Confidence: high.
- **Blind sneaking (the likely main cause).** The eyes had the world without the game's UI
  (docs/FLOATING-UI.md), so the enemies' awareness meters (the white, then yellow, then red mark
  over a head that is noticing Jin) were never shown: the player could not see an enemy
  noticing him until it was too late, which plays exactly like "detected as if not crouching".
  Fixed with the prompts in the world (FLOATING-UI.md, "Prompts in the world"): out of a fight
  the eyes have the game's UI again. Confidence: medium (the recording would show the meters).
- **A real crouch did nothing for the game.** Crouching in the room only lowered Jin's body
  (docs/CONTROLS.md said "looks only"); a VR player ducks behind cover by instinct and is then
  standing for the game. Now it crouches him (below).

## The keeper (on by default)

- **The player's own crouch crouches Jin.** The player's head 25 cm down (the legs' drop, the
  tanto's "crouched") for 0.3 s while Jin stands: one B. Standing up again for 0.3 s: one more B,
  only if it was the keeper that crouched him (a crouch of the player's own B stays).
- **A crouch that ends with no button is put back.** If his crouch ends and no button that
  may stand him up (A, B, X, Y, LB, RB, L3, LT, RT, the player's or the mod's) was down in the
  0.8 s before, one B 0.25 s later. Nothing the player asked for stood him up.
- **Never** in a fight (the game's fight flag: B is the dodge there), off his feet (riding, in
  the air, in a finisher, the mod without control), in a scripted shot or for 2 s after one, or
  within 0.8 s of a button. At most one B a second; after 3 presses that did not crouch him it
  waits for a crouch that holds 10 s, or the player standing up for 2 s.
- **The player's B wins:** if the player stands Jin up with B while still crouched in the room,
  the keeper leaves him standing until the player stands up for real.

The log: `sneak: keep=1 body=1 body_drop=25 cm notice=0.50 ...` when `sneak.txt` is read,
`sneak: the game's crouch ON (hips 70 cm up; ...)` and `off` at each change, and `sneak: B
pressed: the player crouches: Jin crouches too (...)`, `... the player stands up: Jin stands
too`, `... his crouch ended with no button: put back`.

## sneak.txt

`name number` lines (`=` or `:` allowed, `#` starts a comment), read again when saved; without
the file, the defaults:

| Name | Default | What |
|---|---|---|
| `keep` | 1 | Put back a crouch that ended with no button (0: off) |
| `body` | 1 | The player's own crouch crouches Jin (0: off, "looks only" as before) |
| `body_drop` | 25 | cm the player's head is down for "crouched" (10 to 80) |
| `notice` | 0.5 | The enemies' noticing while crouched (0.1 to 1): **not found yet, changes nothing** |

## The enemies' noticing: not found

The owner asked for the enemies' detection to be slower while Jin is crouched (`notice`, half).
No detection, suspicion or awareness rate of the game's AI is known to the mod: `docs/RE-NOTES.md`
has the AI's flags (`BattleAwareness`, `AwareOfAttacker`), not a rate or a meter. Static RE of
the executable was out of this change's reach (no game files read), so `notice` is read and
logged and changes nothing. To find it (static first, byte-checked writes only):

1. The awareness meter is UI: the game must feed it a 0-to-1 value per enemy. With
   `hud_trace.txt` the UI pass's draws are known; the meter's draw takes its fill from a
   per-enemy float. A memory search for a float rising 0 to 1 on one enemy while he notices
   Jin (in the census's person, near the AI block at `[person + 0xB8]`, whose flags are at
   `+0x218`) gives the field.
2. A write breakpoint on that field (DebugTools) gives the function that raises it; its rate
   is a constant or a tuning value multiplied by dt. Scaling the increment by `notice` while
   the crouch is on (`sneak::CrouchSense`) is then a hook at that write, checked against the
   bytes as RoomMove's hook is.

## To check in the headset

- Press B out of a fight: Jin crouches and stays crouched while walking; the log has one
  `sneak: the game's crouch ON`, not dozens of anchor lines.
- Crouch for real for half a second: Jin crouches (`sneak: B pressed: the player crouches`);
  stand up: he stands. Lean down to look at something for a moment: nothing.
- Press B while crouched for real: Jin stands and stays standing until you stand up.
- In a fight, B is still only the dodge: no `sneak: B pressed` lines while the census shows
  attackers.
- Sneak up on an unaware enemy: his awareness meter shows over his head (the prompts in the
  world), and the assassination prompt shows.
- Swim and climb while crouched: no stray B (watch for `sneak: B pressed` in water; the keeper
  has no swimming check yet).
