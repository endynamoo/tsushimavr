# The Big Crunch: Genkō: Fallen Tsushima 0.2

> **Status (2026-12-10):** Plan of record for 0.2. Parts are built and not yet run in the game: [LIBERATION.md](LIBERATION.md), [RAIDS.md](RAIDS.md), [WAR-TABLE.md](WAR-TABLE.md), [FORTRESS.md](FORTRESS.md); the spirit start is ✅ ([STORY-STAMP.md](STORY-STAMP.md)).

**Goal (the owner, 2026-12-05):** rebuild the game around the combat. The story mode is ripped out:
its NPCs, quests, cutscenes and scripted tutorials. You start at a coastal village, and the rest of
Tsushima is overrun by the Mongols. Far Cry style, you clear the whole map, plus our extra locations,
and you manage the villages you free so they are not taken back. Content pulled from Legends mode
where it can be.

Why: the story is where most of the VR jank lives (cutscenes, scripted cameras, tutorials that stop
time, young Jin, the scripted standoff). The combat is the mod's strongest part. 0.2 trades the
hardest VR problems for more of the best one.

**The start (the owner, 2026-12-05):** a new game's Start begins at the fallen katana on Komoda beach, after Lord Shimura is taken: Jin wakes among the dead, his sword in the sand. The prologue before it is skipped (completed through the task graph, see docs/CRUNCH-START-RESEARCH.md). The title menu's background is that same scene, so Start flows from the menu into play at that spot with no hard cut. With a save to load, the title menu is skipped and the game goes straight into it.

**How 0.2 shipped it (2026-12-09, the Samurai update):** the start became the **spirit start**
(docs/STORY-STAMP.md, docs/PLACE-JIN.md): a new game plays the intro's beach ride in VR, and when the
archer's shot throws Jin off his horse, the view fades to black, the prologue is stamped complete,
the grown Jin is placed on the shore after the bridge, and the view fades back in. The title-menu
scene above is not built. The overrun parts in 0.2: `overrun.txt` (camps occupied, towns garrisoned,
friendlies out), the war scale (`more_enemies.txt` `96 48 24 size 9 garrison 9 animals 3`), the
mod's Oni groups (`oni.txt`, 4 of 6), and the battlefield dead (docs/BATTLEFIELD-DEAD.md).

## Holes to close first

1. **The other open source project** (story-mode research, dropping 2026-12-06). Check its license
   the day it drops. MIT/BSD/Apache: we can adapt code, with credit. GPL: reference only, as with
   OFXR-Bridge, 3Dmigoto and VRto3D (docs/RESEARCH.md); nothing copied into our MIT code. Nothing in
   this plan depends on it existing.
2. **What erasing the story breaks.** Story scripts also unlock the map, fast travel, merchants,
   gear upgrades and techniques. Deleting them blindly can break progression and saves. We need a
   known clean start state: the map open, gear granted or unlockable, and no quest flags that
   respawn story NPCs.
3. **Saves.** Village state (freed, under attack, retaken) is ours, and the game will not save it.
   The mod needs its own save, keyed to the game's save slot, written atomically, and versioned.
4. **Legends mode is separate.** Its enemies (Oni, spirits), classes and arenas may sit in data the
   open world never loads. Classes as loadouts: likely possible. Legends enemies in the open world:
   uncertain, a research spike.
5. **Performance.** A whole overrun map means many live enemies. Spawning must follow streaming
   (only near the player), with limits measured in the headset, not only on a flat screen.
6. **"Village management" is undefined.** Defence only, or resources, upgrades and recruits too? It
   is the largest scope risk. One loop ships in 0.2; the rest waits.
7. **No VR menus yet** beyond the guide. Management needs an interface.

## Building on it

- **The game's own occupation.** It already has Mongol camps, occupied villages and liberation.
  "Overrun" means every territory starts occupied, using the game's camps and forts, plus our extra
  spawns (`more_enemies.txt`, the systemic manager hooks in docs/RE-NOTES.md "Open-world spawns"),
  rather than a new system from scratch.
- **One core loop:** clear a zone's camps, and its village is freed. Freed villages get Mongol
  raids on a timer: defend them, or they are retaken. Freed villages give upgrades: supplies, allies
  who join your fights, fast travel.
- **Raids must not become a chore** (Fallout 4's "another settlement needs your help"): rare,
  telegraphed (a signal fire you can see from afar), rewarding, and answerable by choice. Losing a
  village should hurt, but exploring must never be punished.
- **Variety over count:** our own locations and ambushes matter more than raw enemy numbers, so the
  camps do not all play the same. Each camp is a 10 to 20 minute VR session: scout, choose stealth or
  a standoff, then fight.
- **VR-native interfaces:** a war map on a table in your home village (the territory, the raids to
  come), and a village board to manage each one. Physical objects you touch, not flat menus.
- **Progression:** Legends-style classes or loadouts unlocked by freeing regions, in place of the
  story's technique tree.
- **Our own locations:** the zones, ambushes and villages the owner designs, added on top of the
  game's map as the loop matures.

## Order of work

| Step | What | Done when |
|---|---|---|
| **0.2a** | Strip the story; a stable start at the coastal village; the mod's save | A new game starts at the village with the map open, no story NPCs, and survives save/load |
| **0.2b** | Clear and free ([LIBERATION.md](LIBERATION.md), built 2026-12-10, untested) | Every territory starts occupied; clearing a zone's camps frees its village; the state persists |
| **0.2c** | Raids and retaking | Freed villages are raided on a timer; losing a defence retakes the village |
| **0.2d** | Management and the war table | The war map and village board in VR; upgrades from freed villages; Legends loadouts if the spike allows |
| Later | A third faction | Legends enemies and Legends-class samurai fight in the open world beside the Mongols (below) |

Each step ships on its own.

## Progress (2026-12-06)

| Item | State |
|---|---|
| Spike 1, a clean start state | Research done (`research/crunch-start`); the read-only task dump built (`feat/task-dump`) |
| Spike 2, occupation and liberation | **Research done** ([CRUNCH-OCCUPATION-RESEARCH.md](CRUNCH-OCCUPATION-RESEARCH.md)): occupation is derived from the task graph (`CHeroDestination`'s occupation missions, `OCCUPIED_STATE` `+0x962080`) |
| The occupation dump (`occupation_dump.txt`, read only) | **Done and run:** 638 map locations, 308 of them with occupation missions (in the test build `test/rolling-3`) |
| `crunch_occupy.txt` (every place back under Mongol control on each load) | Built, not run yet |
| Spike 3, Legends content | Research done (`research/crunch-legends`) |
| Dynamic events while travelling (the owner, 2026-12-06) | **Research done** (`docs/DYNAMIC-EVENTS-RESEARCH.md`, branch `research/dynamic-events`): the game's systemic manager already schedules weighted encounters by pools, site kinds and rules; the road network and spawn sites can be read; proposed: an event director on top of it, and Jin buffs through the damage function, Resolve's gain and the stat getter |
| The systemic probe (`systemic_dump.txt`, read only) and Jin's buffs (`jin_buffs.txt`) | Built 2026-12-07 on `feat/title-and-crunch`, not run yet (below) |
| A third faction | **Planned** (below), not before 0.2d |
| The mod's own save | Built (`feat/crunch-save`), off by default, waits for a live session |
| **0.2b clear and free** (2026-12-10, pre-beta) | **Built, not run** (`feat/crunch-liberation`, [LIBERATION.md](LIBERATION.md)), switch `liberation.txt`, shipped on. The territory book (`Territory.h`, `territory::Global()`) is filled from the map each load and kept per game slot beside the saves. A camp or fortress goes from occupied to clearing to freed by the game's liberation or by its garrison dying. A region's village is freed once its camps are. Freed places are not put back by fortress/overrun, and the game's villagers may start near a freed village. Nothing is written to the task graph |
| 0.2d the war table, MVP (2026-12-10) | **Built, not run** (`feat/crunch-wartable`, [WAR-TABLE.md](WAR-TABLE.md)): a War table page in the in-game VR menu (counts, dot map, raids, upgrades, loadout), upgrades from villages held and raids held, four Legends-style loadouts through Jin's buffs (no Legends look for Jin yet); `wartable.txt`, shipped on |
| Fortresses: take, hold, spread (2026-12-08, beta gate) | **Built, not run** (`feat/fortress`, [FORTRESS.md](FORTRESS.md)): `fortress.txt` logs every fortress near Jin, its garrison and alarm (`probe`), and counter-attacks a fortress just liberated (`counter`) |
| 0.2c Raids and retaking (2026-12-10, pre-beta) | **Built, not run** (`feat/crunch-raids`, [RAIDS.md](RAIDS.md)): `raids.txt` (shipped `on`) raids a freed place rarely (one at a time, ~25 min of play, never in a fight, 250 m to 1.5 km from Jin), warns with a headset message and a smoke column, fights with the fortress loop's counter-attack, and retakes a lost camp on the map (mod save only); moves the territory book Freed -> Raided -> Freed or Lost |

**0.2b's first step:** a read-only dump of every map location's occupation and every roster
(`occupation_dump.txt`), and the owner's test of liberation, `crunch_occupy.txt`: on each load,
every place whose occupation mission is not complete is put back under Mongol control. The steps
and the live test are in [CRUNCH-OCCUPATION-RESEARCH.md](CRUNCH-OCCUPATION-RESEARCH.md), "Built".

## Built: the systemic probe and Jin's buffs (2026-12-07, not run yet)

Both are development switches, off with no file, from
[DYNAMIC-EVENTS-RESEARCH.md](https://github.com/endynamoo/tsushimavr/blob/research/dynamic-events/docs/DYNAMIC-EVENTS-RESEARCH.md)
(branch `research/dynamic-events`) sections 5 and 6. Every piece of the game's code they rely on
is found first, at its place or by its pattern, and logged (`systemic dump: 38 of 38 pieces of the
game's code found ...`, `jin buffs: 5 of 5 ...`); with a piece missing that part does nothing.

- **`systemic_dump.txt`** (read only; [`src/game/SystemicDump.h`](../src/game/SystemicDump.h)):
  once per load (5 s after the world settles) and on Ctrl+F10 or L3+R3 held 1 s, on the game's
  thread: the systemic manager `[+0x34EEDA0]` (state, the four properties, every pool with its
  kind, cap, live count, cooldown, radius, site and encounter masks; every weighted site kind and
  its entries with their proxy's `SYSENCK` kind; every configured proxy; the live slots with
  where each spawned encounter stands from Jin), the live systemic objects, the pawn count, the
  time of day; the road network `[+0x35059C0]` (roads by kind, the ones near Jin, the nearest
  point); the spawn-site list `[+0x34EEDC8]` near Jin by `SYSSITEK`; systemic sites, reject
  volumes, prefecture volumes and routes near Jin; and **every task** of the task graph
  (`+0x33C9CF0`: tasks by word `[+0x28]`, count `+0x50`) with its graph state (`[+0x40]` + slot ×
  0x90 + 0x54: Unavailable, Locked, Available, Active, Complete), its running row's state
  (`[+0x30]` + word × 0x30 + 0x20, low 4 bits: 1 active, 2 complete, as `+0x764890` reads it) and
  its mission (the nodes `[+0x38]` walked up as `+0x6D0820` does) in `systemic_tasks_N.csv`:
  the list of every task 0.2 needs before completing or suppressing any. While on, a light log
  of the manager's state changes and every spawn (a log-only hook at `+0x9FA9F0`, in when the file
  is there at the game's start). Words: `off`, `no_tasks`, `no_light`, `radius <m>` (300).
  (`feat/task-dump`, not merged, has an older task dump; this one adds the running rows and
  missions.)
- **`jin_buffs.txt`** ([`src/game/JinBuffs.h`](../src/game/JinBuffs.h)): `damage_taken 0.6`,
  `guard_taken 0.6`, `resolve_gain 1.5`, `stat HealingBonusScale + 0.5`, `log`, `off`; read live.
  Jin only, three mid hooks put in the first time the file is there: the damage step's join
  `+0x854533` (r12 = r13 = Jin, xmm7 health and xmm9 block damage, after his Defense and before
  the lethal checks), the stat getter `+0x8EB23E` (rdi, rbx, xmm0) and AddResolve's join
  `+0x8E2A41` (rbx, xmm6 above 0). The log: the first changes, then a count every 10 s.

**The owner's run (flat, a throwaway save):** an empty `systemic_dump.txt`; load the save, ride
a road for a minute, press Ctrl+F10 once; send `tsushimavr.log`, `systemic_dump_*.log` and
`systemic_tasks_*.csv`. Then `damage_taken 0.6` and `resolve_gain 1.5` in `jin_buffs.txt`, take
a few hits and parries, send the log (`jin buffs: a hit on Jin: health damage A -> B`).

## Later: a third faction (the owner, 2026-12-06)

After the Mongols' loop works, a third side joins the island's war:

- **Legends enemies** (Oni, the spirits and their summoners) and **samurai with Legends classes and
  costumes** (samurai, hunter, ronin, assassin), each fighting with their class's kit.
- **An enhanced swordsman AI**: the samurai duel like Legends' best fighters, not like the open
  world's swordsmen.
- **Boss and special-character moves spread across the classes**: the moves the game keeps for its
  bosses and named duellists given to ordinary members of a class, so any fight can turn into a duel.

It depends on research spike 3 (what the open world can load from Legends) and on the faction rules
(who fights whom, and whose camps these are). Not scheduled before 0.2d.

## Research spikes (first)

1. **A clean start state** (0.2a): how a new game reaches the open world; which flags or scripts
   unlock the map, fast travel, merchants and upgrades; what deleting or disabling story NPCs and
   quests breaks. Static RE plus the save format.
2. **The game's occupation and liberation** (0.2b): how territories are marked occupied or freed,
   how camps tie to villages, and whether it can be driven by the mod.
3. **Legends content** (0.2d): what the open world can load from Legends (classes, enemies, gear).
4. **The other project** (when it drops): license, what it found, what we can use.

## Not in 0.2

Multiplayer, Legends' online co-op, a full economy, the story in any form.
