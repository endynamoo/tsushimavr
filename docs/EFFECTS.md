# Effects: what the mod shows, and with which of the game's effects (2026-12-15)

The owner (2026-12-15, 13:37 and 13:41): "There is a smoke bomb going off repeatedly and I am
standing near it" and "It should have an actual long smoke trail ... The smoke bomb effect being
used for everything has to be changed to the appropriate and correct unique effect."

This page is the table of every place the mod makes a visual effect with the game's smoke bomb,
the effect each one should have, and what can be reached today. Code: `src/game/SmokeAtPoint.h`
(the rules), `src/game/SmokeAtPointGame.cpp` (the spawn, the silent bombs, the signal column).

## What the game gives us to make an effect at a point [static, build v1053.9.1110.1020]

| Way | What it makes | Reachable? |
|---|---|---|
| The ammo spawn `+0xBABA70(kind 0..30, matrix)` (SmokeAtPoint.h) | any of the 31 quick-fire ammo kinds, at a point, with no throw; a bomb is fused by PRIME `+0xBB0460` | **yes**, used since 2026-12-06 |
| TriggerPsys `+0x747E30(psys, entity)` (docs/GRASS-TOUCH.md, `EFFECT-CATALOGUE-2026-12-08.md`) | a particle system (resource kind 0x3C8) as a child of an entity, placed in that entity's frame | **only for a psys found in a resident prefab table** (by the hash of its name). Grass touch, Ibuki and Chi-Homura found none of their names in the tables near Jin, and the global psys index scan finds 0 to 1 distinct psys by name per session (tsushimavr.log 13:18 and 13:29 on 2026-12-15) |
| The audio spawn `+0x5B4600` | sounds only (the 2026-12-08 finding: it is the audio events, not effects) | for sounds |

The 31 ammo kinds (names at `.data +0x17BC980`): Arrow, FireArrow, FireArrowNoDamage,
PoisonArrow, SpiritArrow, OniArrowMortar, OniArrowMortarFragment, HwachaArrow, MongolFlashBomb,
MongolGrenade, FlashBomb, FireBomb, FireBombLethalShockwave, FireBombNoDamage, CannonProjectile,
ThrowingDaggerMongol, ThrowingBottleMongol, FireBombHero, ThrowingDagger, **SmokeBomb (19)**,
StickyBomb, FireBlade, LegendsPickup, Caltrop, HealingGourd, DirtThrow, OniShieldMolotov,
WeakenBurst, ThrowingDaggerSpirit, ThrowingDaggerHeavy, ThrowingDaggerFire. **None is a signal
column or a lasting smoke.**

The rising smoke columns over Mongol camps, burning houses and campfires are **level-placed
prefabs with their psys inside**: the level makes them, never a script call or a native
(`EFFECT-CATALOGUE-2026-12-08.md`, "Not found": `campfire`, `campfire_smoke` only match short
names in core). The exe's names `SmokeCloud`, `CollectEffectsSmoke`, `CollectEffectsSmokePoint`
(`+0x1191338`, `+0x116B750`, `+0x116B790`) are effect-script node names beside `OniAura` and
`WindupEffectsDodge`, not effect resources. So a real signal column needs one of: (a) the psys
of a placed camp smoke found live (stand by a Mongol camp's column with Chi-Homura's or grass
touch's `probe`, read the psys children under the nearest placed prefab), then (b) an entity to
hang it on at the place (a made ammo object would do: TriggerPsys on it, `+0xF0` = -1, `+0x120` =
the lift). Neither (a) nor the copy of a placed prefab is known yet: **the next research step**.

## The table

| Where | Code | What it should look like | What it uses now | Status |
|---|---|---|---|---|
| A fortified place's signal (levels 1 to 3) | `FortressReactGame.cpp` LookLadder | a tall smoke column rising over the place, seen from far | a **column of 3 to 5 silent smoke bombs** (2.5 m up, then every 5.5 m: up to 24.5 m), every 25 s while the onryō is **120 to 800 m** away, **never nearer** | changed 2026-12-15; the game's camp column psys: research (above) |
| A raid's warning signal | `RaidsGame.cpp` Handle(Signal) | the same signal column | a column of 3 silent smoke bombs, every 20 s while Jin is 120 to 800 m away, never nearer | changed 2026-12-15 |
| Kage-Kubi's smoke | `KageKubiGame.cpp` | a real smoke bomb (the player's kit) | the smoke bomb | correct: a smoke bomb is meant |
| Kemuri (jutsu) | `JutsuGame.cpp` | a smoke bomb jutsu (its name is "smoke") | the smoke bomb, 3 when empowered | correct |
| The player's thrown smoke bomb | `CameraProbe.cpp` direct throw | the smoke bomb | the smoke bomb | correct |
| Genjutsu's swap / blink | `GenjutsuGame.cpp` Smoke | a ninja's vanishing puff | the smoke bomb | acceptable (the game's own vanish is a smoke bomb); a Legends vanish psys would be better if found |
| The spirit's spawn | `SpiritGame.cpp` (spirit.txt `spawn_fx`) | the Legends spawn-in effect (`fxp_spawn`, SpiritFxGame.cpp) | the Legends effect when found, **the smoke bomb only as its fallback** (its sounds dropped by `sound`) | correct order; the Legends row is often not found (13:18 and 13:30 logs) |
| Ghost Host: a ghost shows or vanishes | `RealHit.cpp` GhostShow, toggle | the Legends spawn-in / spawn-out | the smoke bomb, and the spawn-in's sound | stand-in until the Legends psys is reachable |
| The Oni's abilities | `OniAbilitiesGame.cpp` | the Legends mortar and molotov | OniArrowMortar / OniShieldMolotov, or FireArrow / ThrowingBottleMongol when the Legends templates are not loaded | correct (no smoke) |

## The fixes of 2026-12-15 (fix/fortress-smoke)

1. **Never beside the player.** A signal is for seeing from afar: fortress_react's and the raids'
   columns are made only while the onryō is between `smoke_near` (120 m) and `smoke` (800 m) away.
   Near the place nothing is made and nothing repeats; walking back out past 120 m shows it once due.
2. **Less often, taller.** Every 25 s (fortress_react, `smoke_every`), every 20 s (raids), as a
   column of 3/4/5 bombs for levels 1/2/3 (raids: 3), 5.5 m apart, so it reads as one rising column.
3. **Silent.** The column's bombs are muted for 6 s after they are made: the game's audio spawn
   hook (`+0x5B4615`, SpiritGame.cpp, installed at the start whatever spirit.txt says) drops every
   sound a muted bomb owns (its cue set to -1, the game's own "no sound"). The player's own bombs,
   Kage-Kubi's and Kemuri's keep theirs.
4. **"NOT STARTED" was a wrong verdict, not a leak.** The log's made bombs read `started yes, list
   slot 46` at 0.25 s and `started NO, list slot -1` at 1 s, with their place moved and their
   trigger passed: the bomb went off, and the game took it off the update list and cleared its
   started bit itself. The watch now remembers that it saw the bomb started, and logs `GONE (set
   off and retired by the world ...)`; `NOT STARTED` is kept for a bomb never seen started.

## Words

`fortress_react.txt`: `smoke <m>` / `smoke_far <m>` (800; 100..3000), `smoke_near <m>` (120;
0..500), `smoke_every <s>` (25; 10..120), `no_smoke`. `raids.txt`: `smoke_range <m>` (800),
`smoke_near <m>` (120), `no_smoke`.

## Log lines

- `fortress_react: <place> (level N, D m away): its far signal: K of B silent smoke bomb(s) made
  in a column 2.5 to X m up (again every 25 s while 120..800 m away; none nearer; S bomb sound(s)
  dropped so far)` (once a place, then once a minute).
- `fortress_react: <place> (level N) is D m away, nearer than smoke_near 120 m: no signal smoke
  while this near` (once a place).
- `smoke at a point: ammo 19 MADE ... for a fortified place's far signal`, then `... the ammo 19
  made 1000 ms ago (...): GONE (set off and retired by the world ...)`.
- `raids: <place> signal: smoke column made (3 bomb(s), silent; again every 20 s while Jin is
  120 m to 800 m away, never nearer)`.
