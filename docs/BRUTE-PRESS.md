# Brutes press (2026-12-17)

The owner, headset, bout 370: "Brutes roll too much they should attack more and be aggressive and
that can close them out."

Status: built, **untested in the headset**. Addresses are of build v1053.9.1110.1020. [log] = from
bout 370's log, [static] = read from the code, [guess] = not confirmed.

## What was found

The census looks once a second; "near" is alive and within 12 m [log]:

| Kind | Near, s | No order to attack | In an attack | Sidesteps asked / played | Refused: attacking |
|---|---|---|---|---|---|
| Brute (3 of them) | 26 | 16 (62%) | 7 | 7 / 7 | 1 |
| Shieldman, SpikeShieldman | 180 | 95 (53%) | 13 | 10 / 8 | 2 |
| Skirmisher | 304 | 156 (51%) | 21 | 18 / 17 | 13 |
| Halberdman | 395 | 221 (56%) | 39 | 16 / 14 | 9 |
| Archer | 136 | 57 | 16 | 11 / 11 | 0 |
| Spearmen, bandits | 52 | 21 | 7 | 9 / 0 (no such dodge, or no melee update) | 5 |

- **The rolls were the mod's.** A brute sidestepped once in 4 s near the player; a skirmisher once in
  18 s, a halberdman once in 28 s. Each took up to 1.5 s, in which his AI's other movement requests
  waited (31 to 38 of them). In the recording, 10:16:16 to 10:16:25, the brute rolls three times, at
  17.1, 19.9 and 23.4 s: the three `sidestep:` lines. His class has no evade set and no react rules
  (`defend: class 10`), so the node's evades cannot play. The game's own dodge step (+0xAA0250) was not
  logged: the tally counts it now.
- **Between rolls he had no order to attack.** "No order" above is role 2 (wait), or role 0 (attacker)
  with instruction 0. Two causes:
  1. He joined the fight after the wave was set. Roles are given when a wave starts, so he waited for the
     next one: 10:15:15 to 10:15:20, at 1 to 4.5 m, taking four cuts and never told to attack.
  2. Arrow waves. In 58 of the 75 seconds in which archers shot, **no** melee enemy near had an order,
     though `more_attackers.txt` has them attack then. Found [static]: the ranged waves' update picks
     an attack (+0xA7B1F0) only for the shooting role, so a melee attacker told to attack (3) there has
     none picked for him.
     Why most of them show instruction 0 and not 2 or 3 is **not found**; the tally's third line counts
     what the hook does with them.
- **Told is not attacking, for the light ones.** Skirmishers were told to attack in 86 of their 304 s
  and in an attack in 21. Skirmisher AC4000 stood told at 2 to 4.5 m from 10:15:12 to 10:15:19, in a melee
  wave and an arrow wave, and never swung. So their own brains hold them too; why is **not found**. The
  tally counts the updates their brains spend at an attack's start step.
- When a brute was told with an attack picked, he came at once: 10:16:24.38 the melee wave, 24.49 in his
  attack from 3.0 m; 10:00:48 from 8.5 m to 2.0 m in a second, then the swing.

## What was built

`src/game/BrutePress.h` (the rules, `brute_press_selftest`), `BrutePressGame.cpp`.

1. **The sidestep by kind** (`enemy_dodge.txt`, after its numbers): `brute 0.05`, `shield 0.05`,
   `light 1`: each kind's share of the sidestep's chance. These are the defaults without the words. A
   brute is the game's heavy body (Brute, HeavyShieldman, HeavyAxeman, FireLancer, OniBrute); a shield
   bearer any other archetype with "Shieldman" in its name.
2. **The press** (`more_attackers.txt`, each on its own line): `press on|off`, `press_range 20` (m),
   `press_turn 12` (s). One heavy enemy at a time, the nearest; after his turn another one's, if there is
   one. Before his director's wave is updated, a presser with role 2 gets role 0, in melee, arrow and
   grenadier waves only (never a standoff's, a duel's or a retreat's). In the ranged waves he gets an attack
   picked as a melee wave picks one, and is then told to attack, or to close in until his wait is over.
   Nobody else's orders change. No boss presses.
3. **Fair.** His attacks, their warnings, his waits between them (the game's, 1/4 as long since
   2026-12-03) and the damage are as they were. With a broken guard he never presses, and the game's
   own stagger still stops him.

The game's own dodge step is **not** held back: to refuse its request leaves the step aiming and
starting whatever action he had. It is only counted.

## The log

- `dodge: enemy_dodge.txt: ON (...); of that chance a brute has x0.05, ...`
- `dodge: E (Brute, brute) keeps his ground: his kind has x0.05 of the chance`
- `brute press: ON: ...`, `brute press: E (Brute) presses, N m away`,
  `brute press: E made an attacker of the melee|ranged wave (he was told to wait), N m away`
- Every 10 s of a fight: attacks begun (and updates at the start step: many and no attack means his own
  checks refuse it, none means he never gets there), sidesteps and the game's own dodges by kind; then the distance
  brutes kept and what they were told; then what the ranged waves' hook did with melee attackers.

## Not known until the headset

- Whether an attack picked in a ranged wave also starts there (the same calls work in a melee wave).
- Whether the role holds: `made an attacker N time(s)` near the number of the presser's looks means the
  game sets it back each update.
- Whether a brute told to attack for longer keeps attacking as promptly as the two times seen.
- Whether a brute who always presses is too much: `press_range`, `press off`.
