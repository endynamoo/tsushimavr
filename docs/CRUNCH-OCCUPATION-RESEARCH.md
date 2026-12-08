# The Big Crunch: occupation and liberation (research spike, 0.2b)

Research for [BIG-CRUNCH-0.2.md](BIG-CRUNCH-0.2.md), step **0.2b "clear and free"** (and the groundwork
for 0.2c, raids and retaking). It follows `docs/CRUNCH-START-RESEARCH.md` (branch
`research/crunch-start`), which covers the task graph, tester loadouts and saves. 2026-12-06.

**Everything here is [static]**: read from a copy of the installed `GhostOfTsushima.exe` (the same
build as the other notes: the CSystemicManager at `[+0x34EEDA0]`, the task graph at `+0x33C9CF0`)
with pefile and capstone. Nothing has been seen in the game. Confidence is given for each finding.
No game data is in this repo: only addresses, names and method.

## The answer in short

1. **A map location's occupation is not stored anywhere of its own. It is read from the task graph.**
   Map locations are `CHeroDestination` objects (class id 0x116; `CNavPainting` 0x117 derives from
   it). Each one holds up to two **occupation missions** (task pointers at `dest+0x1C0`, one per
   kind: 0 = NotOccupied, 1 = Occupied). The script property `OCCUPIED_STATE` (`+0x962080`) picks
   the "current" one of the two by its task state and returns **1 Occupied** while the Occupied-kind
   mission is the current one and not complete, **0 NotOccupied** once it is complete (or the
   NotOccupied-kind mission is current), **-1** for a location with no occupation mission. [static, high]
2. **Liberating a place = completing its Occupied-kind mission; occupying it = that mission not being
   complete.** The location subscribes to the task (`+0x6D4510`) and refreshes its map marker when the
   task changes (`+0x962FB0` message handler → `+0x964F20`, `+0x963930`). The map's occupied label, the
   occupied marker flag, the danger icon and the fast-travel arrival point all read `OCCUPIED_STATE`.
   Since the task graph is saved by the game, **the occupied state persists for free**. [static, high]
3. **Camps are not tied to villages in the engine.** Each occupied place (farmstead, warcamp,
   roadblock, outpost...) is its own location with its own liberation mission; no "zone" object links
   camps to a village. The "clear a zone's camps to free its village" rule is **ours**: a mod table
   (zone → camp task ids, village task id) plus one state request. [static, medium: nothing
   links them in the code; the data could still chain them with `PREV_TASKS`, which the probe shows]
4. **The occupying Mongols belong to the liberation mission, not to the systemic manager.** They are
   `CRoster` members owned by a task (`roster+0xD8`), counted by the roster (`+0x228` total,
   `+0x238` undefeated, `+0x244` dead), and an objective completes on `ON_ROSTERS_DEFEATED` /
   `ON_ROSTERS_DEAD` (with `DEFEATED_THRESHOLD_KIND/COUNT`). The systemic pools are the wandering
   patrols only. [static, medium]
5. **Going back (retaking) is mechanically possible but untested.** The graph's state request
   (`+0x6C2520`) accepts state 0 (unavailable), 1 (available) and 2 (complete) without looking at the
   current state, and the core setter (`+0x6BF920`) has no "no going back" guard. Whether the
   mission's own rules complete it again, and whether its dead rosters come back, is **unknown** and
   needs a live test. [static, medium]
6. **Vendors are data-gated by a "shop lock":** `SHOPK` = {Swordsmith, Bowyer, Tailor, Trapper,
   GeneralStore, BlackDye, WhiteDye, RedDye, Ferryman}, `SHOPLOCK` = {MajorHub, MinorHub,
   **LiberatedHub**}. A LiberatedHub shop is a vendor that opens once a place is liberated. No native
   property reads `SHOPLOCK`: it lives in the game's data. [static, medium]

**Recommended for 0.2b:** do not build a new occupation system. Drive the game's: make every
territory's Occupied-kind missions available on the crunched start, let the player complete them by
fighting, and free a zone's village (complete its mission through `+0x6C2520`) when the mod's zone
table says all its camps are done. **For 0.2c:** keep the mod's own village state as the truth (the
mod's save), and show "retaken" through a hook on `OCCUPIED_STATE` (`+0x962080`) plus our own raid
spawns, rather than rolling the game's tasks back, until a live test shows that rollback is clean.

## A correction to the earlier notes: the descriptor shift

The script property registrar (`+0xE7070..+0x32ADF1`) writes each descriptor's name pointer, then a
record (hash, type, native function, flags, field offset, three accessor slots), then the next name.
**The record after a name belongs to the next name**, not to the name before it. Evidence:

- The record after the name `IS_NEW_IN_MAP` (`+0x318142`) holds the native `+0xCEAED0` → `+0x960E50`,
  which **sets** bit 2 of `dest+0x248`: that is `CLEAR_IS_NEW_IN_MAP`. The record after
  `OCCUPIED_STATE` holds `+0x9617F0`, which **reads** bit 2 and the "discovered" bits: that is
  `IS_NEW_IN_MAP`. The record after `CLEAR_IS_NEW_IN_MAP` holds field `+0x1E0` with a class check
  for 0x1AD (`CRoster`) in `+0x961900`: that is `FOLLOW_OBJECT`.
- The same hash (`0xE44840045CFE9591`) follows two different names (`CLEAR_IS_NEW_IN_MAP` at
  `+0x3182B9` and `IS_ICON_IN_RANGE` at `+0x2B20E3`); in both places the **next** name is
  `FOLLOW_OBJECT`.
- Types line up only with the shift: `DISCOVERY_VOLUME` and `LOCAL_VOLUME` become volumes (type
  0x20B1) and `FAST_TRAVEL_SPAWN`, `FAST_TRAVEL_SPAWN_MISSION_INCOMPLETE` and `WAYPOINT_ANCHOR` become
  spawn points (0x2009), where without it a label is a volume.
- The tester loadout agrees: `ENSURE_TASK_AVAILABLE` → `+0xCFF270` → `+0x971C10` fills the list at
  `+0xF0`; `ENSURE_TASK_COMPLETE` → `+0xCF1F80` → `+0x971CB0` fills `+0x108`; `ENSURE_ITEM_COUNT` →
  `+0xCFF260` fills the (item, count) pairs at `+0x138`.

So CRUNCH-START's **list offsets and states stand**, but several of its **name → native pairs are one
off**: `ENSURE_TASK_AVAILABLE` is `+0xCFF270` (not `+0xCF1F80`), `ENSURE_TASK_COMPLETE` `+0xCF1F80`,
the task's `IS_COMPLETE` is `+0xBF78F0` (vtable `+0x38` ≥ 2), `COMPLETE_IF_AVAILABLE` is `+0xCF1EF0`,
`SUBSCRIBE_OBJECT` `+0xCFF200`, `SET_COMPLETION_TASK_DIRECT` `+0xCED520`, and **`+0xCF1220` →
`+0x6910F0` (the int list at `character+0x16C0`) is `HAS_TRAIT`, not `IS_STORY_CHARACTER`**
(`IS_STORY_CHARACTER` is `+0x6923F0`, a call through the character's vtable `+0x228`). RE-NOTES
already says "the descriptors hold the field before the name" (IS_HERO_HORSE); this confirms it for
the whole registrar. [static, high]

## 1. The occupation state

### Map locations: `CHeroDestination` [static, high]

- Class ids (the class-name table at `+0x17BD510 - 8*0xE`, i.e. `CStep` = 0xE): **0x116
  `CHeroDestination`**, 0x117 `CNavPainting`, 0x118 `CHeroDestBoundary`, 0x1AD `CRoster`, 0x186
  `CMission`, 0x184 `CTask`, 0xB2 `CEncounter`.
- **Every live object of a class** is in a static registry at `+0x1ED1FD0`: `+0x85F2A0(reg, id)` =
  `reg + 0x194C8 + id*0x10`, a slot whose qword is the first object; each object's next is at
  `obj+0x70`. The game itself walks ids 0x116..0x117 this way (`+0x962238..+0x962316`,
  `+0x963850`). [static, high for locations; the same chain for other classes is likely]
- `dest+0x28` → the location's **data** (its definition):
  - `data+0x90` int: the location **kind** (0..0x2F, 48 kinds; the property `kind`, `+0xBF89F0`).
  - `data+0x98`, `data+0xA0`: 64-bit **task ids of the occupation missions** for kind 0
    (NotOccupied) and kind 1 (Occupied), or -1. These are what `REGISTER_OCCUPATION_MISSION` /
    `MISSION_FOR_OCCUPATION_KIND` set in the game's scripts (both are script-side members; no native
    writes `+0x98/+0xA0`).
  - `data+0xA8`: the **replay mission** id (`REPLAY_MISSION` = `+0xBF9230`).
- On the location itself:

| Field | What | Source |
|---|---|---|
| `+0x160` | label (string id, -1 none) | `+0x963A86`; reset `+0x9601C8` |
| `+0x168` | **`LABEL_OCCUPIED`**, used instead while occupied | `+0x963A74..+0x963A86` |
| `+0x170` | `LABEL_DICT` | registrar |
| `+0x178`, `+0x180` | `DISCOVERY_VOLUME`, `LOCAL_VOLUME` | registrar |
| `+0x188` (count `+0x1B0`) | discovery save task path | `AVAILABILITY_STATE` `+0x966E70` |
| **`+0x1C0`, `+0x1C8`** | **occupation mission task pointers, kind 0 and 1** | `+0x9668B0` |
| `+0x1D0` | replay mission task pointer | `+0x963166` |
| `+0x1E0` | `FOLLOW_OBJECT` (may be a `CRoster`) | `+0x961900` |
| `+0x1F0` / `+0x1F8` | `FAST_TRAVEL_SPAWN` / `FAST_TRAVEL_SPAWN_MISSION_INCOMPLETE` | `+0x9624F0` |
| `+0x200` | `WAYPOINT_ANCHOR` | registrar |
| `+0x228` | the **map marker** object | `+0x963930` |
| `+0x248` | `DISCOVERY_STATE` flags (bit 2 "seen", bits 0x1C discovered) | `+0xBF8880`, `+0x960E50` |
| `+0x268` (count `+0x290`) | completion task path | `+0x966E70` |
| `+0x298` | byte: "the current occupation mission is the one that just changed" | `+0x9630C2` |
| `+0xE2` bit 4 | active (streamed in / registered) | `+0x966918`, `+0x962283` |

### Who writes it [static, high]

- **Registration**, `+0x9630E0` (a `CHeroDestination` vtable method, run when the location starts):
  for kind 0 and 1, `+0x9668B0(dest, data[+0x98 + 8*kind], kind)`. `+0x9668B0` looks the id up in the
  graph (`+0x6D0870(graph, id)`), stores the task at `dest+0x1C0[kind]`, subscribes the location to
  it (`+0x6D4510(graph, task, dest)`) and refreshes the marker. The replay mission goes to `+0x1D0`.
- **Fallback**, `+0x962A10` (another vtable method): if `dest+0x1C0` is still empty, the location's
  **owning task** (the word at `dest+0xD8`, through `+0x6D0820`) is registered as kind 0. So a plain
  location reads NotOccupied.
- **Updates**: the message handler `+0x962FB0` (on the component at `dest+0x130`): message 0xA7 (a
  task changed; its id at `msg+8`) sets `dest+0x298` and calls `+0x966CF0`; message 0xA9 refreshes the
  marker when the id is one of `+0x1C0/+0x1C8/+0x1D0`.
- **Nothing else writes `+0x1C0/+0x1C8`.** The state only changes because the tasks change.

### How it is read [static, high]

- **The current occupation mission**, `+0x963760(dest)`: in the mode where the byte `[+0x1D865F8] == 2`
  (`+0x59A970`; very likely Legends or mission replay, unconfirmed) it is `dest+0x1D0`. Otherwise the
  one of `dest+0x1C0[0..1]` with the "most active" task state: Active (3) > Available (2) > Locked (1)
  > Complete (4) > Unavailable (0).
- **The raw task state** `+0x6CB490(task)` = `[[+0x33C9D30] + (int16)task[+0xA] * 0x90 + 0x54]`
  (`+0x33C9D30` is `graph+0x40`), with the values of the enum at `+0x17BCF08`: **0 Unavailable, 1 Locked,
  2 Available, 3 Active, 4 Complete** (`is_active` = `+0xBF7670` tests 3). The script's own view
  (vtable `+0x38`) is coarser: 1 available, ≥ 2 complete (`IS_AVAILABLE` `+0xBF77C0`, `IS_COMPLETE`
  `+0xBF78F0`).
- **`OCCUPIED_STATE`**, `+0x962080(dest)`: no current mission → -1; current mission Complete → 0;
  current mission is `+0x1C0[i]` → i; it is the replay mission (`data+0xA8`) → 1; else -1. The enum
  names at `+0x17C0050` split into two enums: OccupiedState {0 NotOccupied, 1 Occupied} (type 0xDB)
  and DangerKind {0 Dangerous, 1 DangerousWhileOccupied} (type 0xDC, `danger_kind` `+0x962060`).
- `MISSION_FOR_OCCUPATION_KIND(kind)` = `+0xCF88E0` → `+0x9628E0`: the task id of `+0x1C0[kind]`.
  `mission` = `+0x9628B0`: the current occupation mission's id.

### How the map shows it [static, high on the reads, medium on what each flag looks like]

- **Marker refresh** `+0x963930(dest)` (marker at `dest+0x228`): reads `OCCUPIED_STATE`; when the
  location's kind shows occupation (kind table byte `+0x1C`) and the state is 1, it sets the marker's
  occupied flag (`+0x96A020(marker, 2)`); the marker's label is **`LABEL_OCCUPIED` (`+0x168`) while
  occupied**, else `label` (`+0x160`) (`+0x96EA20`).
- **Danger icon** `+0x961560`: the kind's danger kind (kind table `+0x18`): 0 → always dangerous, 1 →
  dangerous only while `OCCUPIED_STATE == 1`.
- **Fast travel** `+0x9624F0` (called from the fast-travel code at `+0x8EF44B` and `+0xCAB7B7`): while
  occupied, you arrive at `FAST_TRAVEL_SPAWN_MISSION_INCOMPLETE` (`+0x1F8`) when it is set, else at
  `FAST_TRAVEL_SPAWN` (`+0x1F0`). Whether fast travel to an occupied place is allowed at all is the
  kind's static byte (`FAST_TRAVEL_ALLOWED` = `+0x961480`, table `+0x121CAD0`, 6 bytes per kind).
- **Per-kind table** (48 entries of 0x24 bytes at `+0x34EA200`, defaults set by `+0x967320`, filled
  from data by the script native `ADD_WAYPOINT_PIN_VARIATION` → `+0x659210` → `+0x966270`): `+0` icon
  id, `+4..+0x14` ranges, `+0x18` danger kind, `+0x1C` shows occupation, `+0x1D` discoverable /
  waypoint while undiscovered, `+0x1E` advertisable, `+0x1F`, `+0x20` flags.
- **Fog of war:** no link to occupation was found. The location module never calls the fog natives
  (`+0x7F0560`, `+0x7F06C0`, `+0x7FA250`, `+0x7F0610`); fog follows discovery and the scripts.

### Can the mod set a location occupied or free? [static, high on the means; medium on side effects]

- **Through the game (persists in its save):** queue a state change of the Occupied-kind task
  (`dest+0x1C8`) with `+0x6C2520(graph, task, state, 1, flag)`, then `+0x6C5B80(graph)`, on the
  game's thread. State 2 (complete) frees it; the location updates itself through its subscription.
- **Display only (the mod's own state):** hook `+0x962080` and return 1 or 0 for the locations the
  mod says are retaken or held, then call `+0x963930(dest)` to redraw the marker. The label, occupied
  flag, danger icon and fast-travel point all follow, and the game's save is untouched.
- **Do not** write `dest+0x1C0/+0x1C8` directly: the game re-registers them on every start
  (`+0x9630E0`), and the subscription would point at the wrong task.

## 2. Camps to villages, and what completes them

- **No engine link between a camp and a village** [static, medium]. A location has at most two
  occupation missions; there is no list of "camps that free this place". In the original game each
  occupied place is its own location and its own liberation mission (the mission-kind names that
  start at `+0x17C00B0` with Gold, Silver..., include **Warcamp, Farmstead, Roadblock** at
  `+0x17C0150`, with Ambient, Collectible, Shrine, Duel...). A
  "village freed by its camps" chain, if the data has one, would be the village mission's
  `PREV_TASKS` / `REQUIRE_RULE`: the probe below shows it.
- **What completes a liberation mission** is its objectives, in the data [static, medium: names and
  fields only]. The objective classes carry `ON_ROSTERS_DEFEATED` (`+0x788`) / `ON_ROSTERS_DEAD`
  (`+0x7A8`) with fail texts and sequences, `DEFEATED_THRESHOLD_KIND` (`+0x7F0`) /
  `DEFEATED_THRESHOLD_COUNT` (`+0x7F4`), `ENCOUNTER` (`+0x7E8`), `ROSTER_SURVIVAL_COUNT` (hostages),
  `ON_WAVE_DEFEATED`, and the task's `COMPLETED_BY_ROSTER` / `_COUNTER` / `_VOLUME` / ... So "all
  enemies dead" (rosters defeated), "the leader killed" (a roster with `IS_LEADER` members, or a
  threshold) and "hostages freed" (survival count) are all data choices per mission. The waypoint
  kinds name the same choices: `ObjectiveKill`, `ObjectiveChampion`, `ObjectiveRescue`,
  `ObjectiveDefend`, `ObjectiveSabotage`, ... (the enum at `+0x17BD200`).
- **Setting a task back to available** [static, medium]: `+0x6C2520` queues a request (kind 1, state
  at `+0x18`) for any state. Its only checks are the graph's readiness (`[+0x33C9DF0] >= 2`), the task's
  lock byte (`task+0x54`, ignored when `[+0x3496740] == 3`) and, for states above 0, a content gate
  (`+0x6C4450`: the task's category byte `task+0x50` against the mask at `graph+0x234`). It does **not**
  compare with the current state. The queue runs through `+0x6C5B80` → `+0x6D1BE0` (case 1 →
  `+0x6BF920`), which writes the new state into the transaction with no backward guard. The game also
  rolls tasks back itself on a mission restart (`ResetMissions`, `RollbackToCheckpoints`,
  `ReloadTaskGraphState` at `+0x1197578..`). **Unknown:** whether a completed liberation mission put
  back to available re-runs its `ADD_OBJECT_ON_AVAILABLE` (respawns its camp), whether
  `AUTO_COMPLETE*` / `COMPLETE_IF_AVAILABLE` rules complete it again at once, and what the journal
  and trophies (`Liberator`, `MassEviction`, ...) do.

## 3. What spawns the occupying Mongols

- **The mission's own rosters** [static, medium]. A `CRoster` knows its owning task (`roster+0xD8`
  word; `mission` = `+0xB4AF70` → `+0x6CD560(graph, word)`). Counts: `TOTAL_COUNT` `+0x228`,
  `UNDEFEATED_COUNT` `+0x238`, `DEFEATED_COUNT` = total - undefeated (`+0xBF6CA0`), `DEAD_COUNT`
  `+0x244`, `ARE_ALL_DEFEATED` `+0xBF72A0` → `+0xB4A000(roster, 4, 0)`, `ENSURE_DEAD` `+0xCFB4D0` →
  `+0x9455A0`. Encounters (`CEncounter`, `ENCOUNTER`, `SPAWN_VOLUMES`, `RESPAWN_DELAY`,
  `ARE_ROSTERS_SPAWNED_AND_READY` `+0x89C540`) place them. The task's
  `ADD_OBJECT_ON_AVAILABLE` / `REMOVE_OBJECT_ON_COMPLETE` (CRUNCH-START) are what bring a camp's
  objects in and take them out.
- **Not the systemic manager.** `CSystemicManager` (RE-NOTES "Open-world spawns") spawns the
  wandering groups and ambushes from its pools; `more_enemies.txt` only scales those. It does not own
  camp garrisons.
- **The mod already reaches rosters:** INTRO-HORDE's hooks (MaySpawn `+0xB93120`, MakeMember
  `+0xB93BC0`, AddToList `+0x5F5970`) add members to a live Mongol roster. That is a way to "re-arm" a
  camp without touching the task graph.
- **Re-arming the game's way:** the sequence commands `ReviveRoster` / `UnspawnRoster` /
  `FlushUnspawnManager` exist (enum names at `+0x11607D8..`, descriptors `REVIVE_ROSTER` `+0x2BFEBC`,
  `UNSPAWN_ROSTER` `+0x2C0045`); their handler was not found. Roster deaths are saved state
  (`CRosterSnapshotComp`, `CMemberStatusSnapshotComp`), so a freed camp's dead stay dead unless
  something revives them. [static, medium on existence, unknown on use]
- `CHeroDestination` has **no snapshot component of its own** (the list of `*SnapshotComp` classes has
  task, roster, encounter, counter, waypoint, but no destination): another sign that occupation lives
  in the tasks.

## 4. Hubs, vendors and what liberation unlocks

- **Shops** [static, medium]: the reflection type `SHOPK` (type 0x1F1, names at `+0x17BB700`):
  Swordsmith 0, Bowyer 1, Tailor 2, Trapper 3, GeneralStore 4, BlackDye 5, WhiteDye 6, RedDye 7,
  Ferryman 8. `SHOPLOCK` (0x1F2, `+0x17BB6E8`): **MajorHub 0, MinorHub 1, LiberatedHub 2**; also
  `DONLOCK` (donations). Mapped through the name parser `+0x817360` (its jump tables give type
  0x1F1 → `+0x17BB700`, 0x1F2 → `+0x17BB6E8`), and `SHOPK_FOR_UPGRADES` (gear, `+0xCF8010`) has type
  0x11F1. No script descriptor has type 0x11F2: the shop lock is a data field (the vendor's), not a
  native property.
- **What liberation unlocks** comes from the liberation mission's `..._ON_COMPLETE` rewards and objects
  (vendors and villagers added, `ADD_OBJECT_ON_COMPLETE`), the LiberatedHub shop lock, the location's
  occupied label and fast-travel point switching back, and the trophies. Fast travel itself: the
  kind's `FAST_TRAVEL_ALLOWED` byte and `CAN_FAST_TRAVEL` (`+0x8EF350`).
- **Hooks for 0.2d upgrades** (proposals): the liberation task's state change (the location's
  message 0xA7 in `+0x962FB0`, or polling `+0x6CB490`), the location registry walk to find the
  village, and roster membership (allies that join, through the horde hooks) for "recruits".

## Unknowns

1. The **48 location kinds' names** (`data+0x90`): not resolved; the probe logs the number, the
   label id and the position, which is enough to tell villages from camps.
2. Whether a **completed liberation mission can be made available again** cleanly (respawn, journal,
   trophies, auto-complete rules). Static code allows the request; only a live test settles it.
3. Whether **the data chains camps to a village** (`PREV_TASKS` of the village mission). The probe
   dumps each mission's parent and the graph's link words, which shows it.
4. What `[+0x1D865F8] == 2` is (the mode that uses the replay mission as the occupation).
5. The `ReviveRoster` sequence command's handler.
6. The vendor objects: which data holds `SHOPLOCK`, and whether vendors are story people (CRUNCH-START
   unknown 1 still applies).

## Recommended approach

### 0.2b, clear and free

1. **Read first:** the probe below, on a new-game save, a mid-Act 1 save, a save just before and just
   after liberating one farmstead (the owner's 2024 saves span the story). Diff: which occupation
   tasks exist, which are Unavailable in a new game, and whether any village mission waits on camp
   missions.
2. **Start occupied:** in the crunched start (after the 0.2a crunch set), request state 1 (available)
   for every location's Occupied-kind task (`dest+0x1C8`) that is Unavailable or Locked, through
   `+0x6C2520` then `+0x6C5B80`, on the game's thread. Act 2/3 camps then exist from the start. Check in
   the headset that their rosters spawn when streamed in (performance: BIG-CRUNCH hole 5).
3. **Clear:** the player fights; the game completes each camp's mission itself and saves it.
4. **Free the village:** the mod's own **zone table** (in a mod file: zone → camp task ids, village
   task id; ids only, no game data) is checked on each task change (subscribe, or poll the few task
   states twice a second). When all of a zone's camp tasks read Complete (4), request state 2 for the
   village's Occupied-kind task. The game then shows it freed, swaps the label, the marker and the
   fast-travel point, and keeps it in its save.
5. **Persist:** nothing extra for the game's part. The mod's save (CRUNCH-START, BIG-CRUNCH hole 3)
   only needs the zone table's version and which zones it has already freed.

### 0.2c, raids and retaking

1. **The mod's state is the truth** (held, under attack, retaken), in its own save next to the slot.
2. **Raids** are ours: systemic or roster spawns near the village (the horde hooks and
   `more_enemies.txt` machinery), telegraphed by a signal fire, on the mod's timer.
3. **Retaken** is shown by **hooking `OCCUPIED_STATE` (`+0x962080`)** to return 1 for retaken
   villages and calling `+0x963930(dest)`; the map then reads it as occupied (label, flag, danger,
   fast-travel point) with no change to the game's tasks. Freeing it again: our own fight, then the
   hook returns the game's value.
4. **Only after a live test** of item 2 in "Unknowns": consider the game's way instead (state 1 on the
   village's Occupied-kind task, so the game respawns its garrison). If it re-adds the camp cleanly,
   it is the better one, because the game's own fight and liberation then run again.

## First experiment (design only, not run)

**A read-only `occupation_dump.txt`, written once per load.** It runs in the flat window too.

- **When:** from the camera hook (the game's thread), once the graph is ready
  (`[+0x33C9DF0] >= 2`) and the location system is up (`[+0x34EA1D0] != 0`), and again on demand with a
  key, so a dump before and after a fight can be diffed. Everything under SEH; no writes.
- **Walk:** for class id in 0x116, 0x117: `p = [+0x1ED1FD0 + 0x194C8 + id*0x10]`; while `p`:
  log, then `p = [p+0x70]` (stop after 4096 objects).
- **Per location:** its pointer and vtable; `data = [p+0x28]`; `kind = [data+0x90]`; the occupation
  ids `[data+0x98]`, `[data+0xA0]`, replay id `[data+0xA8]`; labels `[p+0x160]`, `[p+0x168]`; flags
  `[p+0x248]`, `[p+0xE2]`; the position (the transform the game reads through `+0x93C070`, or the
  marker's); `OCCUPIED_STATE` by calling `+0x962080(p)`. For each of `[p+0x1C0]`, `[p+0x1C8]`,
  `[p+0x1D0]` that is set: the task's id `[t]`, index words `[t+8]`, `[t+0xA]`, raw state
  `+0x6CB490(t)`, the parent word `[t+0x34]`, the child range `[t+0x36..+0x38)`, the lock byte
  `[t+0x54]`, the category byte `[t+0x50]`, and the first 0x60 bytes in hex (to find the link fields).
- **Rosters (second section):** the same walk for class id 0x1AD (`CRoster`): pointer, owning task
  word `[r+0xD8]` and that task's id and raw state, total `[r+0x228]`, undefeated `[r+0x238]`, dead
  `[r+0x244]`. This ties each camp's Mongols to its liberation mission.
- **One line each**, tab-separated, sorted by task id, so two dumps diff cleanly. Store ids and numbers
  only (the label ids are numbers, not text).
- **Diff plan:** before and after liberating one farmstead: its Occupied-kind task goes from 2 or 3 to
  4, `OCCUPIED_STATE` from 1 to 0, its rosters' undefeated count to 0. New game vs Act 1 end: which
  occupation tasks are Unavailable at the start (the "start occupied" set for 0.2b).
- **Then one write test** on a throwaway slot (after the 0.2a write test): request state 1 on one freed
  farmstead's task, and watch whether its Mongols return, its marker turns occupied, and it stays
  so after a save and a load. Back up the save folder first.

## Built: the dump and `crunch_occupy` (0.2b, first step, 2026-12-06, not run yet)

Branch `feat/crunch-occupation`. The pure rules are in `src/game/Occupation.h` (checked by
`occupation_selftest`), the game side in `src/game/OccupationGame.cpp`, the diff in
`tools/occupation_diff.py`. Both switches are **dev switches**, off without their file, in the
launcher's development list and removed by the uninstaller (with the dumps they write). Nothing has
run in the game yet.

### `occupation_dump.txt` (read only)

- **When:** on the game's thread (the camera hook), **once per load**: a new Jin (`[+0x34DBC30]`
  changes on every load), then the graph ready (`[+0x33C9DF0] >= 2`), the location system up
  (`[+0x34EA1D0] != 0`), not the title world (`game+0x1E9C8`, as MainMenuGame.cpp reads it), and the
  gameplay camera up for 5 s without a menu or cutscene in between. Also on **Ctrl+F9** (the game's
  window in front) or **L3+R3 held for a second** (VR).
- **What:** the walk and the fields of "First experiment" above, as designed: every `CHeroDestination`
  and `CNavPainting`, then every `CRoster`. For a roster, its owning task is `[[+0x33C9D18] + word*8]`
  and its mission the game's own `+0x6CD560(graph, word)` (as `+0xB4AF70` does).
- **Where:** `tsushimavr.log` gets a summary (how many locations, how many with an Occupied-kind
  mission, `OCCUPIED_STATE` counts, the Occupied-kind missions by state, the locations by kind with how
  many are occupied, the rosters). The game folder gets `occupation_dump_N.log` (one tab-separated line
  per location and roster, with pointers, vtables as `+offset` and each task's first 0x60 bytes in hex)
  and `occupation_dump_N.csv` (one compact row each, no pointers). N counts up from the first free
  number; nothing is overwritten.
- **The CSV:** `key,what,kind,occupied,t_not_occupied,s_not_occupied,t_occupied,s_occupied,t_replay,
  s_replay,label,label_occupied,discovery,active,x,y,z,total,undefeated,dead`. A location's key is
  `loc:<Occupied-kind task id>`, else `loc0:<NotOccupied task id>`, else `place:<label>:<x>:<y>:<z>`; a
  roster's is `roster:<owning task id>` (numbered `#2`, `#3`... in a stable order). For a roster row,
  `t_not_occupied/s_not_occupied` hold its **owning task** and `t_occupied/s_occupied` its **mission**.
  `occupied` is `OCCUPIED_STATE` (1, 0, -1; -9 when the call failed). States are raw (0 Unavailable, 1
  Locked, 2 Available, 3 Active, 4 Complete).
- **The diff:** `python tools/occupation_diff.py OLD.csv NEW.csv`, or `--dir "<game folder>"` for the
  two newest. It lists rows that came and went, the occupation tasks whose state changed, the
  `OCCUPIED_STATE` changes and the rosters whose counts changed (`--all` for every changed field).

### `crunch_occupy.txt` (the owner's design: the whole map starts under Mongol control)

On each load, once the world has settled (the same watch as the dump; `delay <s>`, 5 s by default;
a switch that appears while Jin is already in the world counts as a load too),
every location's **Occupied-kind mission** (`dest+0x1C8`) that is **Unavailable (0) or Locked (1)** is
requested **available (state 1)** through the graph's own request `+0x6C2520(graph, task, 1, 1, 0)`
(the tester loadout's arguments), then the queue is run once (`+0x6C5B80`). Each request is logged
(task id, its state before, the location's kind, label and place); 2 s later every requested task's
state is read again and the log says how many changed and which did not (a set lock byte or the
request's content gate `+0x6C4450` refuse silently). With the dump on as well, a dump is taken 4 s
after the requests, so the load's dump shows the result.

The rules (`PlanOccupation`, all in the selftest):

- **Only the Occupied-kind slot** is ever requested: never the NotOccupied mission (`+0x1C0`), never the
  replay mission (`+0x1D0`), and not a task that is also one of those for its location.
- **Never a task in play** (Available, Active) and **never a completed one** (a place already freed),
  unless the file says **`all`**: then completed ones are requested available too, which re-occupies
  freed places. **`all` is RISKY**: whether a completed liberation mission put back runs again cleanly
  (its camp respawning, its journal entry, its trophies, rules that complete it again at once) is
  unknown ("Unknowns" 2). Use it only on a throwaway slot, with the save folder backed up.
- **Story missions are left alone.** Only the location's occupation mission is touched, and by default
  not a task that **more than one map location registers** (a region's or the story's; nav paintings,
  which may share their place's mission, do not count). The mission's own kind is **not found in
  memory yet**: its enum is `MSNK` (reflection type 0x230, names from `+0x17C00B0`: Gold 0 and its
  companions' tales are the story, Silver the side tales, Warcamp 20, Farmstead 21, Roadblock 22), but
  no field of a task holding it was found statically. Until it is, the dump shows the candidates, and
  `skip <id>` (or `only <id>`, `kinds <k>`) keeps any story one out. The task heads in the dump's .log
  are where a byte equal to 20/21/22 for camps and 0 for story missions would show the field.
- Every task is changed once, even when two locations register it.
- Words in the file (case-blind, `#` comments): `off`, `dry` (log only, change nothing), `all`,
  `shared` (allow tasks several locations register), `only <id>...`, `skip <id>...`, `kinds <k>...`,
  `delay <seconds>`. Ids in hex (`0x...`, as the dump writes them) or decimal.

**Correction (2026-12-08, `feat/fortress-reoccupy`):** a location's `+0x1C0/+0x1C8` slots hold the
graph's task **node** (found by id through `+0x6D0870`), not the runtime task the request takes. The
tester loadout (`+0x971795`) passes `tasks[node+0x32]` (the array at `+0x33C9D18`), and the queue
(`+0x6D1C73`) and the setter (`+0x6BF947`) index the transaction with the queued task's `+8` word.
A node's `+8` is its type byte (0), so a request on the node would have changed task 0. A live
read showed the request's lock check is skipped in this build's mode (`[+0x3496740] == 3`), so
that would have happened. `crunch_occupy` now requests the runtime task, checked (its `+8` equals
the index, its `+0xA` slot equals the node's). The node's `+0x40` is its mission kind (MSNK: 20
Warcamp, 21 Farmstead, 22 Roadblock for every camp; the towns' and castles' are Gold or Silver).

### What is guarded

- **The build:** 19 byte checks against v1053.9.1110.1020 before anything runs (`kSpots` in
  OccupationGame.cpp): the registry's slot function `+0x85F2A0` (`+0x194C8`, 0x10 a class), the game's
  own walk `+0x962238` (the `lea` of `+0x1ED1FD0`) and its next pointer `+0x9622DE` (`+0x70`), the
  location system's flag `+0x96220C`, `OCCUPIED_STATE` `+0x962080` with its reads of `+0x1C0[i]`
  (`+0x9620C0`) and `data+0xA8` (`+0x9620DF`), the raw task state `+0x6CB490` (`[+0x33C9D30]`, 0x90 a
  slot, `+0x54`), the registration's `data+0x98 + kind*8` (`+0x963120`), the location's kind
  `+0xBF89F0`, the roster's counts `+0xBF6CA0` and task word `+0xB4AF70`, `+0x6CD560`, the place
  `+0x93C070`, the title world's hash `+0x50FD50`; and, for `crunch_occupy` only, the request
  `+0x6C2520` (its start, its readiness check of `+0x33C9DF0` and its queue at `graph+0x238`) and the
  queue's runner `+0x6C5B80`. One failed read check: no dump and no request; one failed write check:
  dumps only, and `crunch_occupy` says it is off.
- **Every read** goes through SEH (`Copy`), and every call into the game (`OCCUPIED_STATE`, the place,
  a task's mission, the request, the queue) is wrapped in SEH too. Pointers must look like heap
  pointers (not in the image, canonical, 8-aligned) before they are followed; a walk stops at 4096
  objects or at the first pointer that is not heap-like; a task slot under 0 is not read.
- **The layout:** a location counts as good when its data pointer reads, its kind is in 0..0x2F and its
  vtable is in the image. If a quarter or more of the locations are not good, `crunch_occupy` does
  nothing and says why. The dump logs how many were not good.
- **The world:** nothing runs in the title world, before the graph is ready, or without a Jin; a
  request is made only if the graph is still ready on that frame.
- **The threads:** reads and requests run on the game's thread; files and log lines are written on the
  control thread from what the game's thread handed over.

### Live test (the owner's steps)

Back up `Documents\Ghost of Tsushima DIRECTOR'S CUT\<steam id>\` first, and use a **throwaway slot**
for every step after the first: the requests are saved with the game's own progress and cannot be
undone by deleting the switch. Start the game from TsushimaVR.exe; the flat window is enough.

1. **Dump on a save.** Put an empty `occupation_dump.txt` in the game folder. Load an existing save
   (the owner's mid-Act 1 one is the most telling) and play 5 s: `occupation_dump_1.csv` and `.log`
   appear, and the log has the summary. Look at the kinds and how many Occupied-kind missions are
   Unavailable.
2. **Turn on `crunch_occupy`, reload and dump again.** Save to a throwaway slot. Put
   `crunch_occupy.txt` in the game folder (first with the single word `dry` to see the list in the log;
   then empty). Load that slot: after 5 s of play the log lists each request and, 2 s later, how many
   took; 4 s after the requests `occupation_dump_2` is written. If a request names a story mission,
   add `skip <its id>` and start again from a fresh copy of the slot.
3. **Look at the map.** Open the map: the places the requests named should show as occupied (the
   occupied label and marker, the danger icon), and fast travel to them should arrive at the
   "mission incomplete" spot. Ride to one: its Mongols should be there once it streams in. Check the
   frame rate near it (BIG-CRUNCH hole 5).
4. **Free one farmstead and dump again.** Clear one occupied farmstead the normal way, let the game
   show it liberated, then press Ctrl+F9 (or hold L3+R3 for a second): `occupation_dump_3`.
5. **Diff.** `python tools/occupation_diff.py --dir "<game folder>"` (dumps 2 and 3), and dumps 1 and
   2 by name: 1 → 2 should show the requested tasks going 0/1 → 2 and `OCCUPIED_STATE` going to 1;
   2 → 3 the farmstead's task going 2/3 → 4, its `OCCUPIED_STATE` 1 → 0 and its rosters' undefeated
   count to 0. Then save, reload and dump once more: the farmstead stays freed and the others stay
   occupied (the state persists in the game's save).

Send back the log, the dumps (CSV and .log) and what the map showed.

## Address list

| What | Address | Confidence |
|---|---|---|
| Object registry (class id → first object; next at `+0x70`) | `+0x1ED1FD0`, slot `+0x194C8 + id*0x10` (`+0x85F2A0`) | high |
| `CHeroDestination` / `CNavPainting` / `CRoster` class ids | 0x116 / 0x117 / 0x1AD | high |
| Location system started flag | byte `+0x34EA1D0` | high |
| Per-kind table (48 × 0x24) | `+0x34EA200` (init `+0x967320`, fill `+0x966270`) | high |
| Static per-kind bytes (48 × 6) | `+0x121CAD0` | high |
| Register occupation missions (from data) | `+0x9630E0` → `+0x9668B0(dest, id, kind)` | high |
| Fallback: owning task as kind 0 | `+0x962A10` | high |
| Current occupation mission | `+0x963760` | high |
| `OCCUPIED_STATE` | `+0x962080` | high |
| `MISSION_FOR_OCCUPATION_KIND` | `+0xCF88E0` → `+0x9628E0` | high |
| `danger_kind` | `+0x962060` | high |
| `IS_NEW_IN_MAP` / `CLEAR_IS_NEW_IN_MAP` | `+0x9617F0` / `+0xCEAED0` → `+0x960E50` | high |
| `AVAILABILITY_STATE` (discovery / completion paths) | `+0x966E70` | high |
| Task-change messages for a location | `+0x962FB0` (0xA7, 0xA9) | medium |
| Marker refresh (label, occupied flag, icon) | `+0x963930` | high |
| Danger icon choice | `+0x961560` | medium |
| Fast-travel arrival point | `+0x9624F0` | high |
| Raw task state | `+0x6CB490` (`[+0x33C9D30] + slot*0x90 + 0x54`) | high |
| Task state enum (0..4) | names at `+0x17BCF08` | high |
| Task by id / subscribe | `+0x6D0870(graph, id)` / `+0x6D4510(graph, task, obj)` | high / medium |
| State request / process queue / one request / set state | `+0x6C2520` / `+0x6C5B80` / `+0x6D1BE0` / `+0x6BF920` | high |
| Content gate in the request | `+0x6C4450` | medium |
| Roster's mission, counts | `+0xB4AF70`; `+0x228`, `+0x238`, `+0x244` | high |
| `SHOPK` / `SHOPLOCK` name tables | `+0x17BB700` / `+0x17BB6E8` | medium |
| Mission-kind names (Warcamp, Farmstead, Roadblock) | `+0x17C0150..` (enum from `+0x17C00B0`) | medium |

## Method

The exe was copied to a scratch folder and read with pefile and capstone, using an image of the
sections, an index of every rip-relative displacement in `.text` and `.pdata` for function bounds.
The script property registrar was disassembled linearly and each descriptor record rebuilt from its
stores; the record-to-name shift was found and checked as described above. Enum names were mapped to
type ids through the jump tables of the name parser `+0x817360`. Class ids came from the class-name
table that `CStep` (0xE) is in. No game data was opened and nothing ran in the game.
