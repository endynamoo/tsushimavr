# The Big Crunch: TsushimaVR 0.2

**Goal (the owner, 2026-12-05):** rebuild the game around the combat. The story mode is ripped out:
its NPCs, quests, cutscenes and scripted tutorials. You start at a coastal village, and the rest of
Tsushima is overrun by the Mongols. Far Cry style, you clear the whole map, plus our extra locations,
and you manage the villages you free so they are not taken back. Content pulled from Legends mode
where it can be.

Why: the story is where most of the VR jank lives (cutscenes, scripted cameras, tutorials that stop
time, young Jin, the scripted standoff). The combat is the mod's strongest part. 0.2 trades the
hardest VR problems for more of the best one.

**The start (the owner, 2026-12-05):** a new game's Start begins at the fallen katana on Komoda beach, after Lord Shimura is taken: Jin wakes among the dead, his sword in the sand. The prologue before it is skipped (completed through the task graph, see docs/CRUNCH-START-RESEARCH.md). The title menu's background is that same scene, so Start flows from the menu into play at that spot with no hard cut. With a save to load, the title menu is skipped and the game goes straight into it.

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
| **0.2b** | Clear and free | Every territory starts occupied; clearing a zone's camps frees its village; the state persists |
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
| A third faction | **Planned** (below), not before 0.2d |
| The mod's own save | Built (`feat/crunch-save`), off by default, waits for a live session |

**0.2b's first step:** a read-only dump of every map location's occupation and every roster
(`occupation_dump.txt`), and the owner's test of liberation, `crunch_occupy.txt`: on each load,
every place whose occupation mission is not complete is put back under Mongol control. The steps
and the live test are in [CRUNCH-OCCUPATION-RESEARCH.md](CRUNCH-OCCUPATION-RESEARCH.md), "Built".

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
