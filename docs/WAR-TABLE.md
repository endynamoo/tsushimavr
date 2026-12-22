# The war table (Big Crunch 0.2d, MVP)

Built 2026-12-10 on `feat/crunch-wartable` for the pre-beta. **Not run in the game or the headset
yet.** The physical table in the hub (objects you touch) is still the goal
([BIG-CRUNCH-0.2.md](BIG-CRUNCH-0.2.md)); this is the panel that comes first.

## What it is

- **A "War" page** (titled War table; one word a button since 2026-12-16) in the in-game VR menu (the menu button; `InGameMenu.h` AddPage), with two
  views:
  - **Map:** freed / occupied / raided / lost counts, the upgrades, the class worn, the places under
    raid (with the minutes since the raid began: 0.2c does not expose a raid's own clock yet), lost
    and held villages, and a top-down dot map of every place the territory book knows, coloured by
    state (red occupied, orange clearing, green freed, yellow raided, purple lost; settlements big),
    **north up, east right**, with an **N** over the box, **you** as a white ring with a short line
    where your head looks, and a legend as the last line (`N up  big=town  white=you  green=free
    red=held`). Rows: **Loadouts**, **Mark** (a zone here, zones.txt).
  - **Loadouts:** Samurai, Hunter, Ronin, Assassin (locked ones greyed, with what unlocks them; the
    worn one ticked; picking it again takes it off) and **Back** (to the map).
  - Since 2026-12-22 the map view starts with the campaign's chapter and the nearest village of yours with what
    it has waiting, and has a **Collect** row while a village is yours (docs/MACRO-LOOP.md 5.4). They come
    through `AddMapLines` and `AddMapRows` (WarTableGame.h).
  - The same day: a third such line says how that village's people are ("Azamo: Hungry. Food none, water
    cloudy"), and a **Feed** row is there while you are in it with Food to give (docs/MORALE.md). Three lines
    push out the class line (the Loadouts page shows it), and four rows fit: the test rows (Fortify) give way first.
  - Laser + trigger, or the stick + A, as the rest of the menu; B goes back to the first page.
- **Upgrades** from what is held now (`WarUpgrades.h`): a village held (freed, or raided and not lost
  yet) is a point, a fortress two, at most 12. Each point: 3% less damage taken, 4% more maximum
  health. Each raid held (Raided -> Freed) is 5% more Resolve gain (at most 10). Losing a village
  loses its point (worked out again from the book).
- **Loadouts**, unlocked by villages and fortresses ever freed: Samurai 0 (free), Hunter 1, Ronin 3,
  Assassin 5. None is worn until picked.

  | Class | Buffs (through `jin_buffs`' levers) |
  |---|---|
  | Samurai | damage taken x0.85, guard damage x0.75 |
  | Hunter | PerfectDodgeWindowMod x1.3, Resolve x1.1 |
  | Ronin | Resolve x1.35, HealingBonusScale +0.25 |
  | Assassin | PerfectParryWindowMod x1.3, ParryWindowMod x1.15, damage taken x1.1 |

  There is no lever yet for the bow (Hunter) or backstabs (Assassin). Legends' looks for Jin are not
  reachable (LEGENDS-LOOKS.md covers enemies' flavors only): the look is skipped and logged.

## Which way is north (the map's orientation)

The map is a bird's-eye view: **north at the top, east to the right**, the same scale both ways,
fitted round every place the book knows and you. Until 2026-12-14 it plotted x against **z** with
"-z north, assumed": wrong, because in this game **z is the height** (the shore spawn is at
z = -453 cm, about sea level; camera eyes on high ground are at z 2000..5000). So the old map drew
east-west against altitude. Now it plots **x and y**.

The world's axes, from the game's own places (Territory.h's x, y, z are the locations' `pos[0..2]`,
TerritoryGame.cpp; all in cm):

| Place | x | y | Where it is on Tsushima |
|---|---|---|---|
| Komoda town's square (`m_gp_occupation`, OWN-STORY.md) | -119000 | -329500 | the first village, on the south-west coast |
| The wake-up ridge above it | -103614 | -340897 | Komoda, inland |
| Omi village (the `p_omi_training` flashback, STORY-STAMP.md) | -75000 | 183000 | further north (Toyotama) |
| The bridge fight with the Khan (`t_fight_khan`) | 57135 | -255027 | Castle Kaneda, east of Komoda |
| The washed-ashore shore (`t_polycut_5_washed_ashore`) | 60334 | -266742 | below the bridge; Yuna waits up the slope to the west, at (48280, -279118) |

And the 683 map locations of the occupation dump (`occupation_dump_118.csv`, read only): x from
-1968 m to +1561 m, y from -7087 m to +6775 m. So:

- **y is north-south.** The island is about four times longer along y than along x (14 km by
  3.5 km), as the real Tsushima is (about 70 km by 18 km). Its densest end is low y (25 to 38
  locations a 500 m band, against 10 to 20 at high y): that is Izuhara, the south, the region with
  the most in it. Komoda sits a third of the way up from the low-y end (the real Komoda beach is at
  about 27% of the island's length from its southern cape). So **+y is north**.
- **x is east-west.** Komoda town is on the low-x coast (400 m from the dump's low-x edge at its
  latitude), and Komoda is on the west coast facing Korea, so **+x is east**. Two checks agree: the
  high-y (north) end leans toward +x, as the real island leans north-north-east; and x east, y
  north, z up is the usual right-handed frame.
- **The "Komoda shore" around (60000, -266500)** is not Komoda beach: it is the shore where you wash
  up after the bridge, 1.8 km east of Komoda town. On the map it is right of Komoda town and a
  little above it.

Spawn zones (SpawnZones.h) measure distances with x and y too, which matches.

`war_table_selftest` checks it: Komoda town plots below Omi, the shore plots right of Komoda town,
and changing every height moves no dot.

## How it reaches Jin

`jinbuffs::SetExtra` (new): the war table's buffs on top of `jin_buffs.txt`'s (`JinBuffs.h`
Combine: the scales multiply, a stat both name combines when the ops agree, else the file wins).
JinBuffs' three hooks go in the first time anything changes, so a player who never frees a village
or picks a class has nothing hooked. Safe mode never hooks.

## Saved

The book's own record (0.2b) holds the states. The war table keeps only the class worn and the
raids held, in `tsushimavr_war_table.ini` in the mod's save folder (`ModSaveGame.h` PlayerFolder:
one per player folder, not per game slot), written whole to `.tmp` and renamed.

## Switch: `wartable.txt` (shipped `on`)

`on` (or empty): everything. `off`: nothing (the page, if added, says it is off; the buffs are
withdrawn). Words: `no_buffs` (the page only), `no_upgrades`, `unlock_all` (testing),
`loadout <samurai|hunter|ronin|assassin|none>` (worn whatever the save says, for flat tests).

## Log lines

- `wartable: wartable.txt on (buffs on, upgrades on)`
- `wartable: its save read: loadout ronin, 2 raids held (0 lines not understood)`
- `wartable: opened (F freed, O occupied, R raided); you at (X, Y) m, seen N s ago, facing D deg (0
  east, 90 north)`, or `...; where you are is not known yet: no ring`
- `loadout: ronin chosen (spirit: Resolve x1.35, healing +25%)`, `loadout: ronin taken off`
- `upgrades: +3 from 2 villages (1 fortresses, 0 raids held): damage taken x0.91, max health x1.12, Resolve x1.00`
- `jin buffs: with the war table's: damage taken x..., ...`
- `wartable: no liberation part in this build: the war's book stays empty` (0.2b's `Global()` not
  linked in: the war table's own empty book stands in, by MSVC `/alternatename`)

## Guessed or untested

- Everything in game: the page, the hooks' effect, the save file.
- The map's orientation is worked out from the game's places (above), not yet seen in the headset.
- The "you" ring is the camera's eye from the last camera update (overrun's `LastView`, fresh within
  3 s), kept while the menu pauses the game. With no camera update yet (more_enemies' horde hooks
  not ready), there is no ring.
- MaximumHealth and the window mods through the stat getter: names from the exe; whether the game
  reads them there for Jin, and their base values, are not known.
- Raid time left: shown as time since the raid began until 0.2c exposes its clock.

Code: `src/game/WarTable.h` (the page), `src/game/WarUpgrades.h` (rules, switch, save),
`src/game/WarTableGame.cpp` (game side), `tests/war_table_selftest.cpp`.
