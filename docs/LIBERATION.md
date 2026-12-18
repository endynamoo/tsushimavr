# Liberation: clear and free (Big Crunch 0.2b)

**Status (2026-12-10): built for the pre-beta and NOT run in the game.** Branch `feat/crunch-liberation`.
Switch `liberation.txt`, shipped as `on`. The plan is in [BIG-CRUNCH-0.2.md](BIG-CRUNCH-0.2.md), and the
research behind it is in [CRUNCH-OCCUPATION-RESEARCH.md](CRUNCH-OCCUPATION-RESEARCH.md).

## The territory book

`src/game/Territory.h` is the map model that 0.2b, 0.2c (raids) and 0.2d (the war table) share. Every
place has a state: occupied, clearing, freed, raided or lost. `TerritoryGame.cpp` defines
`territory::Global()` and fills it:

- **What goes in:** once each load settles, every map location of these kinds:
  - **camps:** Farmstead, Roadblock, Warcamp;
  - **villages:** Town, MajorHub;
  - **fortresses:** Castle.
- **Ids:** a place's id is its liberation mission's task id, which is fortress.txt's key. A location
  without one uses its NotOccupied mission's id, or else its label.
- **Regions:** the engine does not tie camps to villages. In the mod's rule, every village is a region,
  and each camp or fortress belongs to the nearest village within 1500 m (`region <m>`).
- **Kept beside the saves,** in `TsushimaVR Territory\` in the player's save folder (the same place as
  equipment's records):
  - `<slot>.txt` is written each time the game writes that slot (`auto.txt`, `manual_0001.txt` ...).
  - `current.txt` is written 2 s after the last change.
  - When the game reads a slot, that slot's book is loaded. Without one, every place starts occupied.
  - Fast travel keeps the book in memory.
  - A new game with no slot read starts fresh.
  - All writes are atomic: a temp file, then a rename.
  - Slot reads and writes come from equipment's NxSave hooks (`equipment::SlotFeedNow`). If those
    hooks are not in, the book uses `current.txt`.

**2026-12-18 (docs/MACRO-LOOP.md WP1, the keystone of the macro loop):** the garrison is counted by
its mission, each place keeps its first place, the book is version 3, places have phases, and a fall
is judged by play style (Unseen, Swift, Unbroken, Warband). Built, NOT run in the headset.

## The loop

1. **Every territory starts occupied.** This is the book's default. The game's camps are put back by
   overrun.txt `camps` and fortress.txt `reoccupy`. Both now leave alone any place the book holds as
   freed or raided.
2. **Clearing.** When Jin is within 120 m (`clear`) and the fight begins, the place goes to
   **clearing**. The fight begins when a Mongol standing in the place falls, or when its liberation
   mission turns Active.
   - **The garrison is counted by its mission** (2026-12-18; CAMPS-AND-FORTRESSES.md "minimal
     change" 1). Every roster with a hostile fighter standing is read once a tick, and its task word
     (`+0xD8`) is resolved to its mission (`fortress::GarrisonsByMission`). A camp's garrison is the
     rosters of its own liberation mission, which is the book's id, plus the mod's own members within
     80 m (`camp`). Before, every Mongol within 80 m plus Jin's distance counted (patrols, systemic
     groups, the next camp): across bouts 368 to 397 only one camp was ever freed by its garrison.
   - A place whose mission was never seen with a roster this load (not streamed in, a town's
     garrison made by overrun) is still counted by distance, as before. `by_distance` counts every
     place that way.
   - **Each place keeps its first place.** A marker read again after a reload in a fight can follow
     Jin (CAMPS-AND-FORTRESSES.md 4); the book keeps the first real reading and logs any later one
     more than 30 m away.
   - **Freed** when the game completes the place's liberation mission while Jin is within 400 m. That
     is the game's own liberation.
   - **Freed** when every Mongol seen in the place has been down for 3 s.
   - **Back to occupied** if Jin rides off past 400 m (`leave`) first.
3. **The region's village.** A village whose region has camps or fortresses is freed once none of
   them is still the Mongols'. A lost camp holds the village. A village with no camps in its region is
   cleared like a camp, by its own garrison.
4. **Its people.** While Jin is within 250 m (`town`) of a freed village, overrun.txt `peds` lets
   villagers start again. These are the game's own villagers, and the mod spawns none. overrun.txt
   `towns` gives a freed village no new garrison.

## Phases (docs/MACRO-LOOP.md 2.1)

Derived from the book, no new states (`territory::PhaseOf`):

| Phase | Book | Held by |
|---|---|---|
| Held | occupied, level 0 | the Mongols |
| Dug in 1, 2, 3 | occupied, fortress_react level 1..3 | the Mongols |
| Contested | clearing | nobody: the fight |
| Freed | freed, restore 0..1 | you |
| Restored | freed, its people back (restore 2) | you |
| Thriving | freed, its shops open (restore 3) | you |
| Under threat | raided | a raid |
| Retaken | lost | the Mongols |

Each change is logged (`territory: phase: <place>: Dug in 2 -> Dug in 1 (held by the Mongols)`), with a
summary after each load and every 10 minutes. The War page shows them.

## A fall: the play-style verdicts (docs/MACRO-LOOP.md 1.2)

When a place falls (freed, not a raid held), its attempt is judged and shown on the ink banner
(`Farmstead freed: Unseen, Unbroken`):

- **Unseen:** its encounters never reached Alarmed while it was being cleared, and nobody SPOTTED
  you (the relief director's report, WP3, once it is in).
- **Swift:** they knew (Alarmed), and it fell within 90 s (`swift <s>`) of the first alarm with no
  relief arrived (the stand-in for the relief clock until WP3's director reports arrivals).
- **Unbroken:** you did not die at it this session. The nearest dug-in Mongol place within 1.5 km
  drops one level.
- **Warband:** followers came and none was lost (WP6; never earned before followers exist).

The loot and supplies of Unseen and Swift and Warband's veterancy belong to the gear, economy and
follower packages: they get every fall through `territory::ListenFalls`. A loud fall leaves heat at
the place for the raids' threat (Critical 60, Alarmed 30, for 30 minutes; a guess until WP3's heat).

## The book's version 3

Each line gains `stockMs heatMilli lastVisitMs` (the economy's stock, the heat left, the last
visit), the header is `territory 3`. A v2 reader reads its eight fields and ignores the rest; a v3
reader reads a v2 line with the three at 0.

**Nothing is written to the game's task graph.** A freed village's story or side-tale mission is not
completed, so the game's map still shows it as the game has it (see "Unknowns").

## liberation.txt

The file is read live. Words can come in any order, and `#` starts a comment.

| Word | What it does |
|---|---|
| *(empty)* or `on` | Everything above, with the defaults. |
| `off` | Same as having no file. |
| `no_repopulate` | Freed villages stay empty: peds keeps refusing villagers. |
| `villagers` | Logs only: what a villager spawn of our own would add (`would spawn 4 villager(s) at ...`). |
| `clear <m>` | How near Jin must be for a fight to start clearing a place (120). |
| `leave <m>` | How far Jin can go before an unfinished clearing is dropped (400). |
| `camp <m>` | How near a Mongol must be to count as standing in a place (80). |
| `region <m>` | How near a camp must be to its village (1500). |
| `town <m>` | How near Jin must be to a freed village for its villagers to come back (250). |
| `by_distance` | The garrison counted by distance for every place, as before 2026-12-18. |
| `no_rewards` | No play-style verdicts, banner or Unbroken softening on a fall. |
| `swift <s>` | Swift: the fall this soon after the first alarm (90). |

## The log (`tsushimavr.log`, lines start `territory:`)

- `territory: liberation.txt on: clear 120 m, ...`: the switch was read.
- `territory: load N: the read slot's book (auto.sav), read: P place(s): ...`: a load and where its
  book came from (`a fresh book`, `none yet: every place occupied`, `kept in memory`).
- `territory: P place(s) read from L map locations: C camp(s), V village(s), ...; N village
  region(s) hold camps ...`: the book filled after the load.
- `territory: camp Farmstead 0x... clearing (a Mongol fell in it) (occupied -> clearing)`
- `territory: camp Farmstead 0x...: its garrison counted by mission: 3 roster(s) of its mission, 9
  standing (the mod's own near: 0), 85 m away` (once per place and way of counting per load; `by
  mission (all down)`, `by distance`).
- `territory: camp ...: its alarm is up (Alarmed): Unseen lost; Swift if it falls within 90 s`
- `territory: camp Farmstead 0x... freed (its garrison is dead, by mission: 3 roster(s)) (clearing ->
  freed)`, or `freed (the game's liberation)`.
- `territory: FALL: camp ... (why, was dug in 2): Unseen, Unbroken; heat left 0; Unbroken: camp ...
  310 m away dug in 2 -> 1`, then `territory: banner: "Farmstead freed: Unseen, Unbroken"`.
- `territory: phase: camp ...: Contested -> Freed (held by you)`
- `territory: camp ... occupied (Jin rode off before it fell) (clearing -> occupied)`
- `territory: village Town 0x... freed (its region's 3 camp(s) and fortress(es) are free) ...`
- `territory: village ...: its villagers may come back ...`, then `Jin is in a freed village: its
  villagers may start again`.
- `fortress:   left: ...: freed in the territory book (liberation.txt)` and
  `overrun:   camp left: ...: freed in the territory book`: a freed camp was not put back.
- `territory: the book saved with the game's auto.sav (...)`: at most once a minute.

## Unknowns (the headset test)

- Whether a camp's liberation mission turns Active when its fight begins. The kill rule covers it
  either way.
- Whether the garrison count is right in a fight: Mongols that run far from the place, and archers
  on towers.
- Whether the game's villagers do come back to a freed village once peds lets them. Overrun's `pools`
  (not shipped) and the story stamp may still keep them out. Our own villager spawn is not built:
  it would need a villager roster to host the members.
- A freed village still shows as occupied on the map wherever the game shows it so. overrun.txt
  `map` (off) also keeps drawing it until the next load.
- Region sizes: 1500 m is a guess. The load line says how many camps fall in no region.
- A new game started from the title after another save was played in the same launch keeps the old
  book, because no slot is read.
