# Chi-Homura (血焔, "blood blaze"): the blade's life-stealing fire (UNTESTED IN GAME)

The owner, 2026-12-06: "Research what the Legends samurai drain health skill is. I want to use its
sword graphics for a skill that needs a name relating to life steal and fire. Left grip on
scabbard, right grip on katana, R3 click and the effect starts on sword and around Jin to give
him an aura of it." The name is one constant (`chihomura::kName`); the owner chose Chi-Homura.

Code: `src/game/ChiHomura.h` (the rules, tested in `tests/chi_homura_selftest.cpp`),
`src/game/ChiHomuraGame.cpp` (the game's side). Research, with the exe's offsets and the
sources: `build/housekeeping/captures/LIFE-FIRE-SKILL-2026-12-06.md`.

## The Legends ability it follows

The Legends Samurai's **Spirit Pull** ("While active, your Spirit Pull passively siphons health
from a nearby enemy", rank 1, 36 s;
[Fextralife](https://ghostoftsushima.wiki.fextralife.com/Samurai+Abilities+and+Perks)). In the
exe the Samurai's role ability is the **vampire sword**: `RoleAbilityVampsword`, with the kinds
`VampLeech` (Spirit Pull), `VampExplode` (Explosive Blade), `VampTaunt`, `VampSwordHeal`, the
stats `VampLeechCount` and `VampExplodeRadiusScale`, and next to them `FireBladeLegends`. Their
effects are data in the archives: no effect ID for them is in the code.

## How it plays

1. **The pose** (`chihomura::PoseOf`, a weapon of the katana class: `IsKatanaClass`, to move
   into the weapon system's `weapon::WeaponClass`). The owner, 2026-12-07: "Even if the scabbard
   is floating or whatever, just go ahead and allow it to be triggered whenever you put the
   katana-class weapons sheathed and do that gesture." **Sheathed** (stored, sheathed, being
   drawn, or sliding with the blade still in it): the left grip holds the scabbard or is pressed
   within 60 cm of it (or anywhere, when its distance is not known), and the right grip holds
   the hilt or is pressed within 35 cm of it (NativeDraw's `hold` and `reach`). **Drawn**: as
   before, the left grip holds the scabbard and the sword is in the right hand. The katana in
   the left hand (dual wield) is not it. Every tap it does not take is logged with its reason
   (`Chi-Homura: the click refused: the right grip is not on or near the hilt (the tap goes on
   to Kage-Kubi or the crouch)`).
2. **The click**: a tap of the right stick click (R3, read through OpenXR's right stick click
   action and StickShift's tap). With the pose held the tap is Chi-Homura's: neither the game's
   crouch nor Kage-Kubi gets it (`input: the right stick click's tap is Chi-Homura's`).
3. **The gate**, in order: off, no Jin, the pose let go, dead, downed, a cutscene, a menu, on the
   horse, a game move or Kage-Kubi running, it burns already, the cooldown (from the end), not
   enough Resolve. A refused click buzzes lightly and logs `Chi-Homura: the click refused: ...`.
4. **It lights**: the cost is spent (Mushin's way: `mushin.txt`'s `resolve at`; free while
   Resolve is not known, free with `infinite_resolve.txt`), both hands buzz, the focus sound
   plays, and `Chi-Homura: BEGINS (the sword sheathed|drawn): ...`.
5. **While it burns** (12 s, or until the sword goes back into its scabbard after it was drawn
   out into the hand; a blade that only slid in the scabbard is no draw, bout 227):
   every hit Jin (or his weapon) lands on a person of another team gives Jin back `steal` (25%)
   of the health the hit took, never above his most, never reviving him
   (`Chi-Homura: drain N: X lost 40.0 (amount -40.0): Jin 50.0 -> 60.0 of 150.0`), with a tick
   in the right hand. The game's hit is read at the start of its damage function (`+0x694180`,
   HitLog's hook): the amount at hit `+0x94` kept to the target's health (`+0x1974`); Jin's
   health is written at `+0x1974` (his most at `+0x1970`).
6. **It ends** (`Chi-Homura: ENDS (why): N drain(s), H health stolen`): its time, the sheathe,
   death or downed, a cutscene, a menu, `off`, or the pose job stalling for a second. The kept
   effects fade out (`fade`), the cooldown starts.

## The effects

All are the game's own particle effects, spawned on the game's thread (the steady blend hook) by
the game's spawn `+0x5B4600(out, owner, tag, effect, entity, joint, offset)`; each ID is first
looked up in the loaded library (`[+0x20B6818]`, read only): an ID that is not loaded is never
spawned (`NOT in the library`). A looping effect is kept and stopped at the end (`+0x5B9530`,
then released as the game does); a one-shot is spawned again every `every` (0.4 s).

- **The blade** (`effect <hex>`, up to 4): attached to Jin's katana (his thing of kind 7) at
  `blade points` (3) points from `blade from` (20 cm) to `blade to` (80 cm) along its local Z
  (`blade joint`, its root by default).
- **The aura** (`aura <hex>`, up to 4): attached to Jin, `aura up` (90 cm) above his root.
- **The drain** (`drain <hex>`): at each drained enemy, 1.2 m above his feet. Default: the
  game's blood shot `0xBEC8C1DA3C341B99` (its own code spawns it), so a drain shows something
  before the vampire sword's effects are found. `drain 0` turns it off.

**The fallback until the IDs are found:** no blade or aura effect (logged once a burn:
`no blade effect named (FALLBACK: effect <hex> ...)`), the blood shot at each drain, the buzzes
and the focus sound. The heal works without any effect.

### The library's list, the picks by name, and `cycle` (2026-12-07)

Bout 227 lit it with nothing named: nothing showed. Now, when no blade or aura effect is named
(or with `list` in `chi_homura.txt`), the first burn reads the loaded library (`[+0x20B6818]`,
the entries Lookup `+0x5B54E0` searches, and each entry's runtime record `[[lib+0xF0]+i*8]`) and
logs every effect once: `Chi-Homura: list 17/328: <hex> (<name>) [+8 <hex>, record <addr>]`.
A name is looked for in the entry's other 8 bytes and the record's first 0x100 bytes (text in
place, a pointer to text, or to the game's counted string); whether the shipped game keeps any
is what the first list shows.

- **Names found**: the blade, the aura and the drain are picked by name when none is named
  (`NameScore`: a fire on a blade or sword, `FireBladeLegends` first; a fire, ember or aura on
  a body; the vampire sword's leech or drain), logged as `Chi-Homura: effect: blade <hex>
  (<name>) picked by its name`. A named `effect`/`aura`/`drain` always wins.
- **No names** (`list: NO names in the library`): put `cycle` in `chi_homura.txt`. Light it,
  draw the sword, and each R3 tap while it burns puts the library's next effect on the blade
  (`Chi-Homura: cycle 17/328: blade <hex> (...)`), with a light buzz; the tap restarts its clock
  and there is no cooldown. `cycle <n>` starts at the n-th. Then name the ones that look right
  with `effect <hex>` and `aura <hex>` and take `cycle` out.

Each spawn is logged once: `Chi-Homura: effect: blade <hex> (<name>) spawned on ...`.

### Finding the IDs: `probe`

`chi_homura.txt` with `probe` hooks the game's spawn (read only, its bytes checked) and logs
each new effect once per place: on Jin, on one of his things (the katana, the scabbard), spawned
by him, or within `probe radius` (5 m) of him:

`Chi-Homura: probe: effect 1234ABCD... ON JIN: entity ..., joint 12, offset (0, 0, 90), owner ... (Jin), tag "...", from +0x...`

At most 400 lines. Then light the katana with **Way of the Flame** (story mode's burning
sword, Mythic Tale "The Undying Flame", if learned), stand by a fire, throw a fire bomb, use
the healing and the Ghost weapons; the lines `on one of Jin's things` with a joint are blade
candidates, `ON JIN` ones aura candidates. Try each with `effect <hex>` / `aura <hex>`.
The Legends effects may not be loaded in the story at all: then the library check says so.

## chi_homura.txt (a development switch: on without the file)

| Word | Default | Range |
|---|---|---|
| `off` / `on` | on | |
| `time <s>` | 12 | 1 to 120 |
| `steal <share>` (of each hit's damage) | 0.25 | 0 to 2 |
| `cooldown <s>` (from the end) | 30 | 0 to 600 |
| `cost <Resolve>` | 1 | 0 to 10 |
| `sheathe 0` (sheathing does not end it) | 1 | |
| `effect <hex>` (the blade's, up to 4) | none | |
| `aura <hex>` (up to 4) | none | |
| `drain <hex>`, `drain 0` | the blood shot | |
| `blade points <n>` | 3 | 1 to 8 |
| `blade from <cm>`, `blade to <cm>` | 20, 80 | 0 to 150 |
| `blade joint <n>`, `aura joint <n>` | -1 (the root) | -1 to 4095 |
| `aura up <cm>` | 90 | 0 to 250 |
| `every <s>` (a one-shot spawned again) | 0.4 | 0.05 to 10 |
| `fade <s>` (a kept effect's fade at the end) | 0.4 | 0 to 5 |
| `probe`, `probe radius <m>` | off, 5 | up to 50 |

## Not built yet

- **The burn on enemies.** The game has its own melee fire (the stats `MeleeBurnChance`,
  `MeleeBurnDuration`, `MeleeBurnDmgScale`; the hit-reaction flag `0x100000 Ignite`), but where
  Jin's stats live and which request field carries the flag are not known.
- **The game's own vampire sword** (`VampLeech`, `FireBladeLegends` as a buff on Jin): how the
  game gives a hero a buff was not traced.
- **A heal through the game** (`HEAL_HIT_POINTS`, `SET_HEAL_HIT_POINTS` natives): not traced; the
  plain write of `+0x1974` is used.

## Test plan (the first bout)

1. Start the game from the launcher with no `chi_homura.txt`. The log at start:
   `Chi-Homura: the game's particle code found ...` and `chi_homura.txt not there (on by default): ON`.
2. In a fight, left grip on the scabbard, right grip on the hilt, tap the right stick click:
   `BEGINS`, a strong buzz, no crouch. Without the pose the tap still crouches; with the tanto it
   is still Kage-Kubi.
3. Get hurt, then land hits: `drain N ... Jin a -> b`, the health bar rising, a red burst (the
   blood shot) on each drained enemy.
4. Sheathe after drawing: `ENDS (the sword went back into its scabbard)`; tap again at once:
   `refused: still cooling down`.
5. With `probe` in `chi_homura.txt`: use Way of the Flame if Jin has it, a fire bomb, a fire;
   send the log.
