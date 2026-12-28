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
4. **Its people.** A freed place gets its own people back: see "Its people" below. These are the
   game's own villagers, and the mod spawns none. overrun.txt `towns` gives a freed village no new
   garrison.

## Its people (2026-12-28, untested in the headset)

**Why nobody came.** The game does bring a freed place its people: the place's own *life* mission (its
NotOccupied, Ambient mission; a town's `_cleared` and `_shops`) turns on and starts its rosters.
overrun.txt `peds` then refused every one of them, unless the player was within 250 m of a freed
**village**. That never happened: a village falls with the last camp of its region, and no log has a
freed one. What falls first are farmsteads and roadblocks, which the book calls camps.

- Bout 407, 18:50:09: the freed farmstead's life mission came on; the refusals went from 784 to 820, and
  one woman of a kind not learned yet was made by 18:50:11 (where she stood is not logged; her kind was
  refused from then on).
- Bout 409, the player standing in that farmstead: its life mission had **13 rosters up, all 13 with no
  members** (occupation dumps 333 to 336). In Komatsu (dump 267): 25 of 29 empty, and 4 of 4 merchants'.

**What decides now** (`src/game/LiberationPeople.h`, pure): whose people they are, not where the player is.

| A villager the game asks for | Comes? |
|---|---|
| of the life mission of a place you hold | yes, by the phase's share (below) |
| of a freed town's shops mission (the merchants) | yes, whenever the game turns the shops on |
| of a place held, dug in, contested, raided or retaken | no |
| of no known place, standing nearest a place you hold (250 m, `town`) | yes, by the share |
| the same, on a road that is open to travellers | yes |
| the same, nearest an enemy place, or far from every freed one | no |
| a body of the roadside dead | yes, anywhere |
| anybody while the spirit start runs, at the title, or in a new game | no |

| Phase | Village | Camp (it has no shops to wait for) |
|---|---|---|
| Freed | 50% (`people_freed`) | 50% |
| Restored | 75% (`people_restored`) | all |
| Thriving | all | - |

A group comes whole or not at all, and nobody who was back is missing in a later phase. A phase that rises
shows at the next start of the place's rosters (ride away and back, or a load), so nobody pops in.

**When it empties.** The mod takes nobody away. A raided or lost place gets nobody new; its life mission
goes off with the retake (fortress.txt), and the game's own cleanup takes those who stand there once the player is
70 m away and not looking ([CORPSE-LIFETIME.md](CORPSE-LIFETIME.md) "The queue"). No roster is ended or released.

**Friendly travellers.** The friendly pools (Japanese 0, JapaneseTertiary 1, HutBuilder 19: pools 7, 11 and 14
in the logs) are capped to 0 on the overrun island. While the player is nearest a place they hold, within 400 m of it
(`roads`; anywhere in a region all taken back) and no enemy place is within 300 m, each may have **one** group
(`road_groups`), never more than its own cap. The game puts it within 150 m of the player. They close again
50 m later than they open; a group already out stays until the game takes it. The mixed pools (1, 2, 8 and 13)
were never capped and still are not: their Japanese and Ronin groups come as before, now with their villagers
on free ground.

**The people of the road groups were refused too, and so were the dead.** Joining every occupation dump's rosters with
their encounters (a systemic encounter's mission is its proxy's id):

| Encounter | Before overrun's `peds` (12-06 to 12-09 14:00) | Since (12-09 15:00) |
|---|---|---|
| Japanese camp (JapaneseTertiary) | 15 rosters, none empty, 50 members | 14 of 15 empty in the last one (12-18) |
| Roadside dead (JapaneseDead) | none empty | all empty in nearly every dump (573 of 674 rosters over all dumps) |

So a friendly encounter was placed and nobody made for it, even in the pools overrun never capped. The dead were
never meant (`battlefield.txt` opens their pool up); their bodies are villagers' kinds. They are now let in
everywhere, except while the spirit start runs. HutBuilder's three encounters have their missions Unavailable in
every task table: that pool gives nobody, whatever its cap.

**Bout 411, the follower probe** (refusals lifted 09:47:29.422 to 09:55:26):

- Settled: the two villagers made at 09:47:37.066 came with a JapaneseDead encounter (the pawns were 25 for the 7 s
  after the travellers were placed, then 27): bodies, not travellers.
- Settled: ronin "never drawn" rests on some 35 s of play. The game stood still from about 09:50:40 to 09:55:20.
- Settled: the enemies staggered "by another person" from 09:48:27 were a Halberdman, a DualSword, an Eaglemaster and
  a BanditArcher at one spot, with 0 allies in the world's list: Bandits against Mongols.
- Open: whether the travellers' and the camp's people were made. At the camp's point there were 8 pawns in the whole
  world, so its 50 were not standing there; the rosters had been ending in waves since 09:48:48 (1083 to 1376).
  Groups are followed in the log now, and say it.
- The probe cannot see all friends: `FollowerProbe.h JudgeDonor` calls a person hostile when the side test says the
  enemies' side, even if the game says ALLIED. That test (`+0x847D80`) only compares a team byte. And it logs nobody
  it calls hostile, dead or animal.

**The slot's book is read early.** The game starts rosters while it loads, 3 to 6 s before the player is in the world
(bout 410: slot read 12:22:00.599, load seen 12:22:03.632). So the book beside a slot is looked at the moment the game reads
the slot, for its people only.

**Where the places are.** `TsushimaVR Territory\places.txt` keeps each place's position, its life mission and its
liberation's state slot, as read on this PC (never in the repository). A marker can follow the player after a
load (bout 409: the freed farmstead read 99 m off, 45 m from the player), so only a reading from more than
150 m away is *sure*; the book uses the sure one, and a place that is not sure never opens a road. A first launch has no
file: people then come to a place ridden to, or from the next load on.

**A new game starts its book fresh.** The title reads the last save's slot for its own background and a new game reads none
(bout 254), so the new game kept the last save's book. Now it starts with every place occupied, and the old book is
kept as `before_new_game.txt`.

**Not done.** Eleven of the 14 villages have no mission of their own on the map's data, so their people come only by where they
stand, and only if the game has their life mission on. `fortress_react.txt` turns that on for Komatsu
and Azamo alone. The log's `mission 0x..., of no known place: N villager(s) by <village>` lines collect the missing links.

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
| `no_repopulate` | Freed places stay empty, and no friendly travellers. |
| `people_freed <%>` | How many of a place's people are back when it is Freed (50; 0..100). |
| `people_restored <%>` | The same for a Restored village (75; never under `people_freed`). |
| `roads <m>` | Friendly travellers within this of a freed place (400; 0..3000). |
| `road_groups <n>` | Their groups at one time, for each friendly pool (1; 0..4). |
| `no_roads` | No friendly travellers. |
| `villagers` | Logs only: what a villager spawn of our own would add (`would spawn 4 villager(s) at ...`). |
| `clear <m>` | How near Jin must be for a fight to start clearing a place (120). |
| `leave <m>` | How far Jin can go before an unfinished clearing is dropped (400). |
| `camp <m>` | How near a Mongol must be to count as standing in a place (80). |
| `region <m>` | How near a camp must be to its village (1500). |
| `town <m>` | The ground of a place: how near it people of no known place must stand to count as there (250). |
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
- `territory: people: the game reads auto.sav: its book looked at for the people of the load: 3 place(s)
  yours of 72, 25 life mission(s) known of 72 place(s)`: the early look.
- `overrun: people: this load: 246 villager(s) asked for by the game: 36 let in (36 of a freed place), 0
  held back ..., 210 refused (...)`: 15 s after a load.
- `overrun: people: you came to camp Farmstead 0x... (240 m): Restored (held by you): 36 of 36 people let
  in, in 13 group(s) (100% come in this phase); standing there now: 0`: on coming within 250 m of a village
  or a freed place, and again 20 s later or when the numbers change (at most 5 lines a visit). A held
  village: `0 of 14 people let in ..., 14 refused: 14 the enemy holds their place`.
  The game starts a place's rosters some 150 m from it (2026-12-28 09:48: a roadblock's 12 up at 139 m, none at
  167 m), so the first line often says `nobody of its own asked for yet`; the next has the numbers.
- `overrun: friendly group: Japanese (0x...) at (x, y), 120 m from you: so far after 8 s: 9 of 9 roster(s) up, 14
  member(s), 0 person(s) made, 0 alive`, then `its people are in the world ...` or `GONE: the game took it
  away after 25 s`, with how the game and the side test see the nearest one: every friendly or ronin group the
  game puts on the road.
- `overrun: roads: OPEN to friendly travellers: camp Farmstead 0x... (Restored) 180 m away, the nearest
  enemy place 561 m`, then a line for each pool: `pool 11 (Japanese, cap 0): the roads are open: cap 1
  (its own 4)`.
- `fortress:   left: ...: freed in the territory book (liberation.txt)` and
  `overrun:   camp left: ...: freed in the territory book`: a freed camp was not put back.
- `territory: the book saved with the game's auto.sav (...)`: at most once a minute.

## Unknowns (the headset test)

- Whether a camp's liberation mission turns Active when its fight begins. The kill rule covers it
  either way.
- Whether the garrison count is right in a fight: Mongols that run far from the place, and archers
  on towers.
- Whether the people let in stand and walk about as they should: nothing of "Its people" has been seen in
  the headset. Whether a roster's own place reads right (it decides only for people of no known place).
- A freed village still shows as occupied on the map wherever the game shows it so. overrun.txt
  `map` (off) also keeps drawing it until the next load.
- Region sizes: 1500 m is a guess. The load line says how many camps fall in no region.
