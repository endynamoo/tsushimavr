# Dismemberment: a killing cut takes the head or a limb off

2026-12-06, branch `feat/dismember` (from `feat/parry-tune` d68298a). **UNTESTED IN GAME**: built
and checked offline (`dismember_selftest`, 100 checks, with the pinned exe). Research:
`build/housekeeping/captures/DISMEMBERMENT-RESEARCH-2026-12-06.md`.

Code: `src/game/Dismember.h` (the rules, no game code), `src/game/DismemberGame.cpp` (the
game's side), one call in `RealHit.cpp` per place a real hit lands (`ToDismember`), and
`dismember::Step` on the camera update in `CameraProbe.cpp`.

## What it does

The game has dismemberment as script natives it never calls itself. The mod calls them on a
killing real hit:

1. **Every real hit** (the blade's own, Mushin's strike, a hit on an animal) goes to the probe
   and the cut (`dismember::NoteHit`).
2. **A cut, not a slap.** It must kill (the hit's damage reaches his health), not be a thrust,
   have DamagePower's power `power` or more (1.0: a firm cut), and cross the limb at `across`
   degrees or more (45). The angle is between the limb's axis and the plane the blade sweeps
   (the blade, hilt to tip, and its motion): 90 is a clean cut across, 0 a slice along it.
3. **The part.** On an enemy with Jin's 655-joint rig (the probe compares the joint hashes at
   the neck, arms and legs), the bone the blade met: the neck (12-17), an upper arm or forearm
   (499-505-513, 546-553-561), a thigh or shin (595-597, 616-618), within a few cm of the
   meeting point, and its axis. Otherwise the height above his feet: the head from 145 cm, the
   legs under 85, the body between (an arm cannot be told), and the axis upright.
4. **He must die.** The cut waits up to 1.5 s for his death (life state 3, or no health and not
   downed): the game's script takes a hit an image or more after it is made.
5. **The gates** (each logged as `not cut: ...`): never Jin, his allies, any horse, Kage-Kubi's
   target (its own head cut stays), an animal only if it has rows; the game's Blood option on
   (`ignore_blood_option` overrides); he has rows, a free slot of three, was not cut already;
   at most `max` pieces lie about (6; the game despawns them after 10 to 20 s); the code found.
6. **The row.** Which of his fragment rows is the part: first the row table (`row <hex>
   <part>` in dismember.txt, then `kKnownRows` in Dismember.h, empty until a bout tells), then
   **learned**: the row whose part groups hide the physics entry the blade's ray struck (each
   group's u16 range `[+4, +6)` indexes person+0x300's 0x28-byte entries, and the ray gives one
   of them). With neither: no cut, and the log lists his rows.
7. **The cut**: `SETUP_DISMEMBERMENT(person, free slot, row key)` (+0x6A1010), the slot read
   back as set, then `DISMEMBER(person, slot, -1)` (+0x68F3D0). SEH-wrapped: a fault turns the
   cut off until the game restarts.
8. **The push**: a mid hook in DISMEMBER (+0x68F6EE, just after +0x9D4D00 made the piece) hands
   the piece over while the mod's own call runs. Its vtable must say kind 36
   (CDismemberFragment) and its +0x178 must be the velocity thunk (+0x591F50 calling +0x93F840,
   which stores the velocity at +0x1E0). The velocity: along the blade's motion at `push` (0.3)
   of its speed, at most `push_most` (900 cm/s), and `lift` (150 cm/s) up. The game's own is
   50 cm/s along the piece's own motion. Read back from +0x1E0 for the log.
9. **Blood** (only with the game's Blood option on): `SET_BLOOD_LEVEL(person, 1, blood)` (the
   body's blood, as the native calls +0x591870). `spot` also calls ADD_BLOOD_AT_POS_JOINT
   (+0x587250) at the cut, with guessed amounts: **off by default**, its floats' meanings are
   not known.

## The cut before the finisher (2026-12-07, bout 227)

With `finishers.txt` every killing swing pressed X for the game's finisher, so the cut never had
the kill (bout 227: no dismemberment at all). Now, when a swing would become the finisher,
`dismember::Qualifies` first asks whether its cut would take a part off: a killing cut, not a
thrust, `power` and `across` as set, the neck or a limb (by bone, by height or by the row table),
a row for it (the table, a learned collider, or `head_row`), and his state (Blood option, rows,
slots, pieces). If so, the swing is the player's own killing hit (its damage raised to his
health if the game's own attack would have killed but the swing alone would not), the finisher
is not started, and the cut follows his death as before. Every other kill stays the finisher.
The log: `finisher: swing N would kill X: the cut takes his HEAD off (struck head at 152 cm, by
height; ...): row 0 ..., piece kind 538 (the row table): the player's own killing cut, NO
finisher`, or `... no cut: <why> (...; his rows 0:...(kind 538, 0 ranges) 1:...): X for the
game's finisher`.

**The rows.** Bout 227's enemies (model F496EF4DCE: swordsmen, spearmen) all had two rows,
`218BEF2E38174589` (piece kind 538) and `3D1DB7463D0B575C` (piece kind 573), each hiding four
groups, with physics ranges 0-0: a struck collider never falls in a row, so only the table or
`head_row` can name one. The game folder's dismember.txt names the first as the head, a guess:
the cut's log line names the row, its piece kind and how it was chosen, and says how to rename
it if what fell was not the part. `head_row 0` or `head_row 1` is the quick A/B.

## dismember.txt

On **without the file** (probe and cut, following the game's Blood option). Words on any line:

| Word | Default | What |
|---|---|---|
| `off` | | nothing at all |
| `probe` | | the probe's logs only, no cut |
| `on` | yes | the probe and the cut |
| `quiet` | | no probe lines |
| `power <x>` | 1.0 | the least DamagePower power for a cut (0 to 3) |
| `across <deg>` | 45 | the least angle across the limb (0 to 90; 0 tests none) |
| `push <x>` | 0.3 | of the blade's speed, to the piece (0 to 2) |
| `push_most <cm/s>` | 900 | at most |
| `lift <cm/s>` | 150 | up |
| `blood <level>` | 1 | the body's blood level after a cut (0 none) |
| `spot` | off | also blood at the cut (amounts guessed) |
| `ignore_blood_option` | off | cut although the player turned Blood off (still no blood) |
| `max <n>` | 6 | pieces at once |
| `parts head arms legs` | all | which may be cut |
| `row <hex> <part>` | | that row is that part: `head`, `arm`, `arm_l`, `arm_r`, `leg`, `leg_l`, `leg_r` |
| `head_row <i>` | -1 | with no row named head, a neck cut takes his row i (an A/B) |

## The logs

At the start: each piece of the game's code `found` or `NOT found` (by its place, or its
signature), the Blood option and the piece's hook. Then:

- `dismember: probe <person> (vtable ...): definition ... (model ..., IS_BLOODY ..., stage
  table ...), N fragment row(s), N group(s), N joint(s) (Jin's rig | NOT Jin's rig), N physics
  entries, slots ...`, once per definition, and one line per row: its key, its fragment def's
  class (0x2EA), and each group it hides with its hash, mesh and physics ranges and children
  (`CHILDREN` marks a group with attachments: a hat or helmet), and its stumps.
- `dismember: probe hit <person> by swing N (a real hit): collider X = entry i of n, in row(s)
  R | in no row; nearest joint j (hash, cm); <part> (bone | by height) at H cm; across A deg;
  power P, KILLS`: for every real hit. **This line tells which row is which part**: hit his
  head and see which row holds the entry.
- `dismember: <person> HEAD cut by swing N (a real hit; power 1.40, across 72 deg, the neck):
  row 0 <key> (learned: its groups hold the struck collider) slot 0, piece <F> (vtable
  +0x1172778) pushed 7.5 m/s (reads back ...; despawn tick ...); his blood level 1.00`.
- `dismember: not cut: <person> by swing N (a real hit, head at the neck): <why>`.

## What is verified and what is not

- **Verified (disassembly, 2026-12-06; `dismember_selftest` on the pinned exe):** SETUP and
  DISMEMBER and their natives' thunks; the hook site's bytes and the call before it; the
  piece's vtable +0x20 (kind 36) and +0x178 -> +0x93F840 storing at +0x1E0; DROP's pairing of
  +0x178 with the velocity getter +0x93FE50; the game's push of 50; SET_BLOOD_LEVEL's native
  (mode 1); ADD_BLOOD_AT_POS_JOINT's argument order (from its native); the Blood option byte
  through the prefs writer that saves it as `show_blood`; the group table, the record's physics
  range into person+0x300's 0x28-byte entries; the rig's joint count and hashes.
- **Found while building it:** with joint -1, DISMEMBER moves the piece off his children to the
  world (+0x849830 -> vtable +0x30), so DROP's walk over person+0x2C8 does **not** find it
  afterwards; hence the hook.
- **Not verified (the first bout tells):** that the calls run cleanly on the camera update;
  which row is which part for each class; whether the struck physics entry lies in a row's
  ranges (the probe line says "in row(s)" or "in no row"); whether enemies share Jin's rig;
  the push's look; `spot`'s amounts; whether `show_blood` 0 means off (the name says so).

## In the headset

1. Fight a basic swordsman with the default (no file). Swing flat at his neck to kill.
2. Look for: his head (or whatever row it is) falls off and is flung along the swing; blood on
   him; no crash. A wrong part falling is harmless: the log names the row.
3. Send the log lines `dismember:`; then name the rows with `row <hex> head` and so on, or add
   them to `kKnownRows`.
4. If the Blood option is off in the game's settings: `not cut: ... Blood option off`.
