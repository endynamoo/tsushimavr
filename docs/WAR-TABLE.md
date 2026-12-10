# The war table (Big Crunch 0.2d, MVP)

Built 2026-12-10 on `feat/crunch-wartable` for the pre-beta. **Not run in the game or the headset
yet.** The physical table in the hub (objects you touch) is still the goal
([BIG-CRUNCH-0.2.md](BIG-CRUNCH-0.2.md)); this is the panel that comes first.

## What it is

- **A "War table" page** in the in-game VR menu (the menu button; `InGameMenu.h` AddPage), with two
  views:
  - **Map:** freed / occupied / raided / lost counts, the upgrades, the class worn, the places under
    raid (with the minutes since the raid began: 0.2c does not expose a raid's own clock yet), lost
    and held villages, and a top-down dot map of every place the territory book knows, coloured by
    state (red occupied, orange clearing, green freed, yellow raided, purple lost; settlements big).
    One row: **Loadouts**.
  - **Loadouts:** Samurai, Hunter, Ronin, Assassin (locked ones greyed, with what unlocks them; the
    worn one ticked; picking it again takes it off) and **Back to the map**.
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
- `wartable: opened (F freed, O occupied, R raided)`
- `loadout: ronin chosen (spirit: Resolve x1.35, healing +25%)`, `loadout: ronin taken off`
- `upgrades: +3 from 2 villages (1 fortresses, 0 raids held): damage taken x0.91, max health x1.12, Resolve x1.00`
- `jin buffs: with the war table's: damage taken x..., ...`
- `wartable: no liberation part in this build: the war's book stays empty` (0.2b's `Global()` not
  linked in: the war table's own empty book stands in, by MSVC `/alternatename`)

## Guessed or untested

- Everything in game: the page, the hooks' effect, the save file.
- The map's axes: x and z as the ground, -z north (Territory.h does not say).
- MaximumHealth and the window mods through the stat getter: names from the exe; whether the game
  reads them there for Jin, and their base values, are not known.
- Raid time left: shown as time since the raid began until 0.2c exposes its clock.

Code: `src/game/WarTable.h` (the page), `src/game/WarUpgrades.h` (rules, switch, save),
`src/game/WarTableGame.cpp` (game side), `tests/war_table_selftest.cpp`.
