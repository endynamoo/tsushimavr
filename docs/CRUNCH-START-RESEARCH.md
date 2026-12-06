# The Big Crunch: a clean start state (research spike, 0.2a)

Research for `docs/BIG-CRUNCH-0.2.md`
(branch `docs/big-crunch`): spike 1 (a clean start state, and what erasing the story breaks), plus a first
look at spike 2 (occupation and liberation). 2026-12-05.

**Everything here is [static]**: read from a copy of the installed `GhostOfTsushima.exe` with pefile and
capstone. Nothing has been seen in the game yet. Its offsets agree with the other notes
(`TRY_FAST_TRAVEL` `+0xCEAC60`, the CSystemicManager and `+0x6984B0` from
[RE-NOTES.md](RE-NOTES.md)). Confidence is given for each finding. No game data is in this repo, only
addresses, names and method.

## The answer in short

**The game keeps all its progress in one task graph.** The story, side tales, map discoveries, a
location's "completed" state, the intro's "played" flag and the missions that free occupied places are
all tasks in a single `CTaskGraph` (global at `+0x33C9CF0`). Each task has a state (unavailable,
available, complete). The graph is saved with the game (`CTaskGraphSnapshotComp`). A mission's data
lists what it gives or takes when it becomes available or complete: gear, abilities, stances,
technique points, health, items, mission locks, the loaner horse and objects (NPCs, props) added or
removed.

**The game ships its own tool for jumping ahead: tester loadouts.** `CTesterLoadout` is a data object
with `ENSURE_TASK_AVAILABLE`, `ENSURE_TASK_COMPLETE`, `ENSURE_ITEM_COUNT`, `FILL_ITEM_INVENTORY`,
`ENSURE_HERO_UPGRADE_POINTS`, `ENSURE_GEAR_EQUIPPED` and `INCLUDE_TESTER_LOADOUT`. Its native code
is in the retail exe and runs when the hero spawns (`+0x8AAA82` → `+0x973C50`). It completes tasks
through the graph's own request (`+0x6C2520`). This is the clean start the developers used for
testing, and it is how 0.2a should do it.

**Recommended 0.2a approach:** do not delete or block the story. **Complete it**, the way a tester
loadout does: on a new game, put the main story's tasks (and the intro's) into the complete state
through `+0x6C2520`, on the game's thread, so the game itself runs each mission's
`..._ON_COMPLETE` rules (rewards in, story NPCs out, mission locks popped) and saves the result as
ordinary progress. Which tasks to complete is not known yet. A read-only **task-graph dump** at
several points of the owner's saves will show it (see "First experiment").

## 1. How a new game reaches the open world

### The task graph [static, high confidence on the structure]

- **Classes** (names at `.rdata` `+0x1175510..`): `CTask`, `CTaskGroup`, `CMission` (a task group
  with objectives), `CTaskSeparator`, `CRewardTask`, `CUpgradeTask`, `CHeroUpgradeTask`,
  `CGearUpgradeTask`, `CTrainerTask`, `CGossipTask`, `CTaskGraph`, `CTaskThunk` / `CTaskGroupThunk` /
  `CMissionThunk`, `CTaskProxySite`, `CTaskgraphAttacher`, `CTaskGraphSubscription`.
- **The graph's global:** `+0x33C9CF0` (the `this` of every graph call below).
  - `+0x33C9CF0 + 0x100` (= `+0x33C9DF0`): an int, the graph's readiness. A find needs it at least
    its 4th argument (2 for "ensure complete"); a state request needs at least 2.
  - `+0x33C9CF0 + 0x238`: the request queue that state changes go into (`+0x6BD610` adds a slot).
  - `[+0x33C9D18]`: the array of task pointers, indexed by a task's word at `+8`. A task group's
    children are the index range `[task+0x36, task+0x38)`; `task+0x34` is a word index (likely the
    parent, -1 when none); `task+0x54` a byte flag that also lets a request through.
- **A task path** is a struct of 0x30 bytes: up to 5 qword ids and a count at `+0x28` (`+0x6D1010`
  joins two paths only while their counts sum to under 5). Ids are 64-bit ids from the data, not
  name hashes (the same finding as the script ids in [CUTSCENE-SKIP.md](CUTSCENE-SKIP.md)).
- **The calls** (all inside the tester loadout's task pass `+0x971640`):
  - `+0x6D1010(graph, path, 0, 2)` → task, or 0: find a task by path.
  - `+0x6D0950(graph, path)` → a namespace/group entry, or 0 (then each child in its index range is
    handled).
  - `+0x6C4040(graph, task index word, word, 0)` → bool: a check made before each change (likely
    "already in that state"). Not decoded.
  - **`+0x6C2520(graph, task, state, 1, flag byte on the stack)`**: queue a state change. `state` 1 for
    "ensure available" (`+0x971760`), **2 for "ensure complete"** (`+0x9718FA`). It writes a request
    of kind 1 (`[slot]=1, +8 task, +0x18 state, +0x28 the 4th argument`) into `graph+0x238`,
    only when `[+0x33C9DF0] >= 2` and (`[+0x3496740] == 3` or `task+0x54 == 0`). 11 callers in the
    exe (`+0x9165A1`, `+0x9166A2`, `+0x9166BF`, `+0x91B649`, `+0xC2B5A3` and the loadout's six).
  - `+0x6C5B80(graph)`: called right after the loadout's task pass and before its item pass (likely
    "process the queue now").
- **Task states:** 1 available, 2 complete [static, from the loadout's two calls]; 0 is very likely
  unavailable (script members `IS_UNAVAILABLE`, `IS_AVAILABLE`, `IS_COMPLETE`, `IS_DISCOVERED`).
- **Script natives on the graph** (descriptor → function, the registrar `+0xE7070..+0x32ADF1`):
  `IS_COMPLETE` `+0xCF1EF0` (the task's vtable `+0x48`), `COMPLETE_IF_AVAILABLE` `+0xCFF200`
  (vtable `+0x50`), `ADD_TASK` `+0xCF1E50` → `+0x896450`, `TASK_RULE` `+0xCFEE50` → `+0x9F5E10`,
  `NOT_TASK_RULE` `+0xCF1BB0` → `+0x9F5320`, `HAS_COMPLETED_MISSION` `+0xCFA100` → `+0x8632A0`,
  `MISSION_TO_START` `+0xCE90D0` → `+0xC06540`, `SUPPRESS_COMPLETE_TASK` `+0xCF20A0`,
  `COMPLETION_TASK_PATH` `+0xCED520` → `+0x965840` (looks the path up in the graph through
  `+0x764510`). Medium confidence on each name-to-function pair: the "shift by one" warning in
  RE-NOTES applies (checked here for the loadout's entries, which are not shifted).

### What a task carries [static, high confidence that the fields exist; their meaning is from the names]

The task data's script fields (strings `+0x1286BF8..+0x1287AF0`, in this order in the exe):

- **Links:** `PREV_TASKS`, `NEXT_TASKS`, `AVAILABLE_IF_ANY_PREV`, `PARENT_TASK_GROUP`, `CHILD_TASKS`,
  `ENTRY_TASK`, `exit_task`, `REQUIRE_RULE`, `END_RULE`, `COMPLETION_SUBSET_REQUIRED`.
- **Auto-complete:** `AUTO_COMPLETE`, `AUTO_COMPLETE_IF_NOT_BUILDK`, `AUTO_COMPLETE_IF_ULF_UNLOCKED`,
  `AUTO_COMPLETE_IF_PLATFORM`, `AUTO_COMPLETE_IF_REGION`, `AUTO_COMPLETE_IF_NOT_REGION`,
  `AUTO_COMPLETE_IF_NEW_GAME_PLUS`, `AUTO_COMPLETE_IF_COMPLETED_LAST_GAME`, `COMPLETE_IF_AVAILABLE`,
  `REQUEST_COMPLETE_IF_AVAILABLE`, `WAS_COMPLETED_IN_LAST_GAME`.
- **What it does when it becomes available or complete:** `ENABLE_HERO_ABILITY_ON_*`,
  `STANCE_REWARD`, `ADD_STAT_BONUS_ON_*`, `GIVE_GEAR_ON_*`, `ENABLE_GEAR_SLOT_ON_*`,
  `TALENT_POINTS_ON_COMPLETE`, `HEALTH_PIECES_ON_COMPLETE`, `SAMURAI_POINTS_ON_COMPLETE`,
  `NINJA_TOOL_POINTS_ON_COMPLETE`, `STANCE_UNLOCK_POINTS_ON_COMPLETE`,
  `OMAMORI_SLOT_PIECES_ON_COMPLETE`, `ZANSHIN_HEAL_PIECES_ON_COMPLETE`,
  `HERO_UPGRADE_POINTS_ON_COMPLETE`, `ENABLE_GEAR_ABILITY_ON_*`, `UNLOCK_ITEM_ON_*`,
  `ADJUST_INVENTORY_MAX_ON_*`, **`ADD_OBJECT_ON_*` / `REMOVE_OBJECT_ON_*`** (what spawns and goes with
  a mission), `UNLOCK_TROPHY_ON_*`, **`PUSH_MISSION_LOCK_ON_*` / `POP_MISSION_LOCK_ON_*`**,
  `ENABLE_LOANER_HORSE_ON_COMPLETE` / `DISABLE_...`, `UNLOCK_NEW_GAME_PLUS_ON_AVAILABLE`,
  `ACTIVATE_RUMOR_ON_COMPLETE`, `EXPERIENCE_ON_COMPLETE`.
- **Other:** `CHECKPOINT`, `CHECKPOINT_RESPAWN_NPC`, `WARP_TO_CHECKPOINT`, `MISSION_BOUNDARY`,
  `NPC_LIMIT`, `STREAM_LOCATION`, `COMPLETED_BY_*` (volume, interact, tandem usable, sequence, route,
  breakable, item, message, locus, counter, roster), `MISSION_LEVEL`, `TASK_ID`, `task_path`.

So the "map open, fast travel, merchants, gear, techniques" of Act 1's end are **rewards and locks of
Act 1's tasks**, not separate global flags. No "act" or "chapter" variable was found for the story:
`Chapter1..3` (`+0x1161BE8`) and `RaidChapter1..3` are Legends mode's.

### Other progress the game keeps [static]

- **The intro:** the hero's data has `INTRO_PLAYED_SAVE_TASK` (a task path, property at `+0xA40` of
  that data): the intro's "played" state is a task too.
- **Map locations** (the class that has `LABEL_OCCUPIED` `+0x170`, `COMPASS_LABEL` `+0x178`,
  `DISCOVERY_VOLUME` `+0x180`, `FAST_TRAVEL_SPAWN` `+0x1F8`, `FAST_TRAVEL_ALLOWED` `+0x200`,
  `IS_IN_EXILED_AREA` `+0x218`; registered at `+0x31502A..+0x31872F`): discovery is saved as a task
  (`DISCOVERY_SAVE_TASK_PATH`, `SET_DISCOVERY_SAVE_TASK_DIRECT`), completion too
  (`COMPLETION_TASK_PATH`, `SET_COMPLETION_TASK_DIRECT`). `FAST_TRAVEL_SPAWN_MISSION_INCOMPLETE` is a
  second fast-travel spawn used while a mission is not complete.
- **Fog of war** (script natives): `ERASE_FOG_OF_WAR_FOR_WORLD_AT` `+0xCF2C40` → `+0x7F0560`,
  `ERASE_FOG_OF_WAR_FOR_WORLD_AND_SAVE_AT` `+0xD00130` → `+0x7F06C0`,
  `ERASE_FOG_OF_WAR_FOR_WORLD_IN_VOLUME` `+0xCF2C70`, `ERASE_FOG_OF_WAR_WITHIN_REGION` `+0xD00190` →
  `+0x7FA250`, `ADD_FOG_OF_WAR_FOR_WORLD` `+0xD00100` → `+0x7F0610`, `RESET_FOG_OF_WAR_FOR_WORLD`
  `+0xCED230` → `+0x7FA7E0`. "Map open" is likely these plus the discoveries.
- **Fast travel:** `CAN_FAST_TRAVEL` `+0xCF9180` → `+0x8EF350(hero, ...)`, `TRY_FAST_TRAVEL`
  `+0xCEAC60`. The restart flags (RE-NOTES "The clock") have 0x10 FastTravel and 0x800
  **TriggerDevLoadout**.
- **Dev warp options** (enum named by `+0x82D6B0`): 1 NetConfig, 2 **CompleteAllStory**, 4
  **CompletePrevMission**, 8 Power, 0x10 TaskThunk. Who reads them was not found (the enum is named
  through reflection, `+0x828FF6`). Restart option names nearby (`+0x1197498..`): `RespawnAll`,
  `RollbackToCheckpoints`, `ResetMissions`, `ReloadTaskGraphState`, `SuppressAutoSaveUntilDone`,
  `AcknowledgeHeroUpgrades`, `DevMsnWarpDefault`, `TriggerDevWarpOrUwarpLoadout`, `DevWarpFlags`,
  `IgnoreTaskRules`. The developers had a "complete all story" warp; whether its code is in the
  retail exe is **unknown**.

### The tester loadout in detail [static, high confidence]

- Script class members (descriptors `+0x18AD328..+0x18AD988`): `APPLY_ONLY_ON_DEBUG_OR_NORMAL_BUILDS`,
  `ENSURE_TASK_AVAILABLE` `+0xCF1F80`, `ENSURE_TASK_COMPLETE` `+0xCFF260`, `ENSURE_ITEM_COUNT`,
  `FILL_ITEM_INVENTORY` `+0xCFF250`, `ENSURE_HERO_UPGRADE_POINTS` `+0xCF1F30`,
  `ENSURE_GEAR_EQUIPPED` `+0xCFF240`, `ENSURE_GEAR_UNEQUIPPED`, `ENSURE_GEAR_SLOT_UNEQUIPPED`,
  `ENSURE_COSMETIC_EQUIPPED`, `INCLUDE_TESTER_LOADOUT` `+0xCFF2C0`, `TASKS_TO_ENSURE_COMPLETE`.
- The loadout object's lists: `+0xF0` task paths to make available, `+0x108` task paths to complete
  (0x30 each), `+0x120` item kinds to fill, `+0x138` (item, count) pairs, `+0x150`, `+0x168`,
  `+0x180` gear, `+0x198` included loadouts.
- **Apply:** `+0x973C20` / `+0x973C50` = `+0x971640` (tasks, through the graph calls above), then
  `+0x6C5B80(graph)`, then `+0x9712E0` (included loadouts first, then items on the hero through
  `+0x8E3C20` / `+0x8E3B80` and `+0x8F6F70`, gear, upgrades).
- **Who applies it:** `+0x8AA940` (a hero method; rdi the hero) runs `+0x973C50` on the list at
  `hero+0x7F8` (filled from the hero data's `ADD_TESTER_LOADOUT`, registered at `+0x1F4AEC`) and on
  the loadout at `[[hero+0x5B8] → +0x75C570()]+0x188`. In retail both are very likely empty.

## 2. How story NPCs and quests are spawned and held

- **Quests are tasks;** their people and props come from the task's `ADD_OBJECT_ON_AVAILABLE` /
  `REMOVE_OBJECT_ON_COMPLETE` and from **rosters** (`CRoster`, `CRosterSnapshotComp`; the roster hooks
  are in [INTRO-HORDE.md](INTRO-HORDE.md): MaySpawn `+0xB93120`, MakeMember `+0xB93BC0`, AddToList
  `+0x5F5970`). A mission can also hide everyone else (`HIDE_NPCS_RULE`) and limit NPCs
  (`NPC_LIMIT`). [static, medium: from the field names]
- **Quest givers:** `MISSION_CRIER_COMPONENT` / `CMissionCrierManager` (`SET_CAN_BE_MISSION_CRIER`,
  `RUMORED_MISSION_FROM_STEP`, `MISSION_CRIER_ABUSE_COOLDOWN`): side tales are offered through criers
  and rumours (`ACTIVATE_RUMOR_ON_COMPLETE`, `ADD_RUMOR_PREREQ`). Markers come from the task's
  availability (`SHOW_IN_JOURNAL_ON_AVAILABLE`, `DISCOVER_ON_AVAILABLE`).
- **Story characters:** `IS_STORY_CHARACTER` `+0xCF1220` → `+0x6910F0(character, id)`: looks the id up
  in a list of ints at `character+0x16C0` (through `+0xACAC50`). So a character carries story tags,
  and the mod can ask the same question in the add hook. [static, medium]
- **Every character added to the world** goes through `+0x6984B0` (slot `0x60` of CStep, CStepSwap
  and CHorse); the mod already hooks it (`src/debug/AllFoes.h`).

**What a mod could do, best first:**

1. **Complete the story's tasks** through `+0x6C2520` (state 2). The game removes the mission's
   objects, pops its locks, gives its rewards (unverified) and saves it. Nothing half-done is left.
2. **Leave chosen tasks unavailable** (never make them available) for content we do not want to
   start. Risk: a later task that needs it as `PREV_TASKS` stays locked.
3. **Block spawns** in the add hook (`+0x6984B0`, with `IS_STORY_CHARACTER`'s list): a backstop only.
   The mission still runs without its people: objectives, markers and locks stay, and it can block
   progress or soft-lock.
4. **Skip the scripts** (stop a mission's script): not found as a native call, and it would leave the
   graph half done. Rejected, as the cutscene skip did ([CUTSCENE-SKIP.md](CUTSCENE-SKIP.md) (b)).

## 3. What breaks if the story is skipped

| Area | Why | With the "complete it" approach |
|---|---|---|
| Gear, techniques, stances, health, slots | They are `..._ON_COMPLETE` rewards of story tasks | Given, **if** the queued state change runs the rewards (unknown: the tester loadout also grants items and gear itself, which hints that it may not). If not: a loadout-style item and gear pass (`+0x9712E0`'s calls) |
| The map, fog, fast travel | Discoveries are tasks; fog is erased by scripts; fast travel has mission locks | Discoveries can be completed the same way; fog through the natives above; locks popped when their tasks complete |
| Merchants, upgrades | Vendor kinds (`VendorSwordsmith`, `VendorBowyer`, ... `+0x1172258`) sit at hubs (`MajorHub`, `MinorHub`, **`LiberatedHub`**); upgrade shops (`SHOPK_FOR_UPGRADES`). Some vendors may be story people | Unknown which ones the story owns. The dump shows it |
| The horse | `ENABLE_LOANER_HORSE_ON_COMPLETE` and the intro's horse | Comes with the tasks |
| Saves, autosaves | Progress is the graph, saved by the game (`CTaskGraphSnapshotComp`); `SuppressAutoSaveUntilDone` | The crunched state is ordinary progress and survives save and load. It is **permanent** in that slot: the mod must say so and use a new slot |
| New Game+ | `AUTO_COMPLETE_IF_COMPLETED_LAST_GAME`, `UNLOCK_NEW_GAME_PLUS_ON_AVAILABLE` | Completing the ending's task may unlock NG+ and trophies (`UNLOCK_TROPHY_ON_COMPLETE`). Stop short of the ending's tasks |
| Mission locks | `PUSH_MISSION_LOCK_ON_AVAILABLE` with no matching pop | A story task left available but never completed can leave a lock on. Complete whole groups |

## 4. Occupation and liberation (spike 2, first look)

- **A location's occupied state is its own:** the location class has `OCCUPIED_STATE` (an enum:
  `NotOccupied`, `Occupied`, `Dangerous`, `DangerousWhileOccupied`, names at `+0x17C0050`),
  `LABEL_OCCUPIED` (its label while occupied, `+0x170`), `danger_kind`, and two **script-side**
  members, `MISSION_FOR_OCCUPATION_KIND` and `REGISTER_OCCUPATION_MISSION` (descriptor type 0x3000, no
  native function: written in the game's scripts), with `REGISTER_REPLAY_MISSION` / `REPLAY_MISSION`
  next to them. So **a location registers a mission that frees it**, and it is occupied while that
  mission is not complete [static, medium: from names and layout].
- **Map icons:** a marker flag `Occupied` (with `IsNew`, `Tagged`, `FastTravel`, `HasBadge`,
  `Replayable`, named by the switch around `+0x82DC13`), and the hub kinds `MajorHub`, `MinorHub`, `LiberatedHub`
  (`+0x17BB6E8`). Tertiary locations (name table near `+0x17B5BD0`): campground, cemetery, fishing station, hermit
  house, **outpost**, refugee camp, roadside inn, watchtower; also `Stronghold`. Trophies
  `Liberator`, `MassEviction`, `GoodRiddance`, `NewSafeHaven` count liberations.
- **Camps to villages:** not found statically. Most likely the village's occupation mission has the
  camp's tasks as `PREV_TASKS` or `CHILD_TASKS` [guess]. The dump settles it.
- **Can the mod drive it?** Yes, if the above holds: occupied = the occupation mission's task is not
  complete. Freeing = completing it (`+0x6C2520`, state 2); re-occupying = putting it back to
  available (state 1). Whether the graph accepts going back from complete is **unknown** (the
  loadout only goes forward; `ResetMissions` and `ReloadTaskGraphState` exist). Our own village
  state (raids, retaking) should live in the mod's save, with the game's task as the visible part.
- Not the same thing: `IS_OCCUPIED` (`+0x2E3C38`) is about a spot in use, and `OccupiedAwareness`
  is an NPC's "busy" awareness.

## 5. Saves [static]

- Folder: `Documents\Ghost of Tsushima DIRECTOR'S CUT\<steam id>\` (OneDrive here):
  `auto.sav`, `manual_%04i` and `backup_%02i` (format strings `+0x112ED50`, `+0x112ED40`; used in
  `+0x517BC0`, `+0x530380`, `+0x531060`, the place to learn the current slot for the mod's own save).
- A save is about 320 to 340 KB: a 16-byte header (a dword 0x14E, the file size, a 32-bit value
  that is likely a checksum, a dword 0x32), then data with high entropy and **repeated 8-byte blocks**:
  a block cipher in ECB mode, most likely. Not decoded. The only Blowfish table in the exe
  (`+0x12D2F70`, its key setup `+0xEEFE86`) sits with the TLS library's code; that it encrypts saves
  is **not** shown.
- The approach above does not need the format: the game saves the graph itself. The mod's village
  state goes into its own file next to the slot, as BIG-CRUNCH.md says.

## Unknowns

1. **Which tasks** make "Act 1 done" (and which are the story's, side tales', discoveries' and
   occupations'). No task names or paths are known.
2. Whether a queued state change (`+0x6C2520`) **runs the `..._ON_COMPLETE` rules** (rewards, removed
   objects, popped locks), or only sets the state.
3. The task struct's **state field** and its name or path fields (only `+8`, `+0x34..+0x38`, `+0x54`
   are known). The vtable's `+0x48` (IS_COMPLETE) can be called instead of reading a field.
4. Whether the graph allows going back (complete → available) for re-occupation.
5. Whether "CompleteAllStory" / "CompletePrevMission" still have code in the retail exe.
6. The save's cipher and key.
7. How camps tie to villages.

## Recommended approach for 0.2a

1. **Read first** (no writes): a task-graph dump probe (below), run on several of the owner's saves.
2. From the diffs, build the **crunch set**: the task paths that a finished Act 1 has complete, plus
   the rest of the main story's groups, minus the ending (NG+, trophies). Store it as **ids and our own
   names in a mod file** (ids, not game data or text).
3. **Apply** on a new game, once, after the intro's opening fight (or at its first gameplay frame
   after `INTRO_PLAYED_SAVE_TASK`): queue state 2 for each task through `+0x6C2520` from the game's
   thread (the camera hook, as the cutscene skip does), then `+0x6C5B80`. Then erase the fog and
   warp to the coastal village. If rewards do not come with it, give them as the loadout does.
4. **Backstop:** the add hook drops a character whose `IS_STORY_CHARACTER` list holds one of the
   story's ids, only when its mission is complete (a straggler).
5. **The save:** the game keeps the crunched graph. The mod marks the slot as crunched in its own
   file, keyed by the slot name.

This is one small native call in a loop, on data the game already understands, and it saves itself.
The alternatives (blocking spawns, stopping scripts, editing the encrypted save) each leave the
graph half done.

## First experiment

**A read-only task-graph dump (`task_dump.txt`), no headset needed.** It can run in the flat window,
and in the headset once it works.

- From the camera hook, once the graph is ready (`[+0x33C9DF0] >= 2`), walk `[+0x33C9D18]`: for each
  task write its index (`+8`), `+0x34..+0x38`, `+0x54`, its vtable (the class), the result of its
  `IS_COMPLETE` vtable call (`+0x48`) under SEH, and the first 0x100 bytes as hex (to find the state,
  path and name fields). One file per load.
- Load, one after the other: the new-game save (`auto_newgame_20261121.sav`), a save just after the
  intro, a save after Act 1 (the owner's 2024 manual saves, `manual_0001..0009`, span the story), and
  the newest. Diff the dumps offline: the tasks that change from available to complete between "after
  the intro" and "after Act 1" are the crunch set's first draft.
- **Then** one write test on a throwaway slot: complete one small side tale's task through
  `+0x6C2520` and watch whether its reward, its marker and its NPCs go, and whether it is still
  complete after a save and a load.

Back up the save folder before any write test (the owner's saves are also in OneDrive).

## Method

The exe was copied to a scratch folder. Strings were listed with their addresses; code references
were found with an index of every rip-relative displacement in `.text`; the script natives'
descriptors were rebuilt by simulating the registrar's stores (`+0xE7070..+0x32ADF1`, 9548 named
descriptors, 1810 with a function); functions were cut by `.pdata` and disassembled with capstone.
The save files were copied and only their headers and byte statistics were read. The data archives
(`cache_pc\psarc\*.psarc`, `DSAR` containers with compressed chunks) were not opened: no quick,
non-destructive reader was at hand, and the mission data in them would be game data anyway.

## The task dump (`task_dump.txt`, built 2026-12-05)

The first experiment above, as a dev probe: `src/game/TaskDump.cpp` (game side),
`src/game/TaskDumpFormat.h` (pure part, checked by `task_dump_selftest`), `tools/task_diff.py`
(the diff, `--selftest` checks it). A development switch in the launcher's list, removed by the
uninstaller with its `task_dump_*.txt` files.

**Read-only.** It copies memory with reads that tolerate bad pointers (SEH), calls nothing of
the game's and writes nothing to it. Off unless `task_dump.txt` is in the game folder when the
game starts.

### When it dumps

From the camera hook (the game's thread) it watches the readiness `[+0x33C9DF0]`, the task array
`[+0x33C9D18]` and the count. Once the graph is ready (`>= 2`, an array, a count of 1..16384)
and has stayed so for 2 s, it copies the graph: **once after each load** (it became ready, or the
array or count changed), and **again each time `task_dump.txt` is saved** (as `draw_trace.txt`
re-arms). The copy is made on the game's thread (a short hitch); the control thread writes it to
`task_dump_<n>.txt` (the first free n) in the game folder and logs
`taskdump: N tasks (U unreadable; a unavailable, b available, c complete, d other) to
task_dump_<n>.txt (why; ready R; graph vtable as expected)`.

### What it writes

A header (the reason, the counts by state, the graph's vtable check and pointers), the graph's
first 0x300 bytes, then per task:

```
task <slot> at 0x<ptr> index <+8> state <n> <name> parent <+0x34> children [<+0x36>,<+0x38>) kids <+0x24>+<+0x22> flag54 <+0x54> head <+0>
  000: <16 bytes> ... (the task's first 0x100 bytes)
  state record
  s00: <16 bytes> ... (its 0x30-byte state record)
```

`head` is the first qword: `+0x..` when it points into the image (a vtable, the class), else the
raw value.

### New static findings, made for the probe [static]

- **The task's state is not in the task.** The graph keeps a state record per task:
  `[graph+0x30]` (`[+0x33C9D20]`) is an array of 0x30-byte records indexed by the task's word at
  `+8`, and the **state is the low 4 bits, signed, of the dword at record `+0x20`**. So reads the
  graph's own state query, **`+0x6D9B30`, slot 0 of the graph's vtable `+0x1141298`** (written by
  its constructor `+0x6BADB0`): four instructions, a leaf that only reads. It is called with a
  task's word index at `+0x6D57B4`, whose caller compares the result with 2; the same field is
  read inline at `+0x6D32A4`. High confidence.
- So the probe's "is complete" is this read, done by the probe itself. It checks that the graph's
  first qword is `+0x1141298` and says so in the header and the log line.
- **The task's vtable `+0x48` (`IS_COMPLETE`) is not called:** the exe has no RTTI for the task
  classes, so their `+0x48` implementations could not all be found and checked for side effects.
  The graph's query answers the same question.
- `[graph+0x50]` (`+0x33C9D40`) is an int16: the number of tasks (and of state records); the
  loops over every state use it (`+0x6BF975`, `+0x6C0C07`).
- The task's first qword is compared with -1 at `+0x4E7927` and used as an id: likely the task's
  64-bit id, not a vtable. `+0x0A` is a word index into the array at `[graph+0x38]`.
  `+0x24` / `+0x22` (first, count) index the word list `[+0x33C9BC8]`: a task's children in the
  graph's walks (`+0x6D5900`). The range `[+0x36, +0x38)` above is read on the records of
  `[graph+0x38]` (`+0x6D57D3`), so on a task it may mean something else; the dump has the raw
  bytes either way.
- A second state set, 8 bytes per index (low 3 bits a signed state, flags at `+4`), is used by the
  graph's update (`+0x6BF920`, `+0x6C2980`); where its live copy is kept was not found. The dump's
  graph head (0x300 bytes) has the pointers to look for it.

### How the owner runs it (no headset; the flat window is enough)

1. **Back up the save folder** (`Documents\Ghost of Tsushima DIRECTOR'S CUT\<steam id>\`, also in
   OneDrive). The probe writes nothing there, but saves are loaded and the game may autosave.
2. Put an empty `task_dump.txt` in the game folder (or turn it on in the launcher's dev list),
   then start the game **from the launcher**.
3. Load the saves **one at a time, in story order**, and after each wait for the log line
   `taskdump: ... to task_dump_<n>.txt` (about 2 s after the world shows) before loading the
   next. Write down which n is which save:
   1. the new game (`auto_newgame_20261121.sav`; the game lists only `auto.sav`, `manual_NNNN`
      and `backup_NN`, so this copy has to be put in a free manual slot first, from the backup);
   2. a save just after the intro (after the opening fight, on the beach);
   3. `manual_0001` .. `manual_0009` (the owner's 2024 saves, which span the story), oldest first;
   4. the newest save.

   Loading from the pause menu or going back to the title both work. If no line comes after a
   load, save `task_dump.txt` again (that forces a dump) and note it.
4. Quit, and diff each pair in order:
   `python tools/task_diff.py task_dump_1.txt task_dump_2.txt > diff_1_2.txt` (then 2 and 3, ...).
   `--all` also shows pointer changes; `--limit N` lists more tasks.

### What the diff shows

1. **State changes**, grouped: e.g. `1 available -> 2 complete: 213 tasks` with their indexes.
   Between "after the intro" and "after Act 1" this is the crunch set's first draft. Tasks are
   matched by index; check that a task's `head` (likely its id) is the same in both, in case a
   load builds the graph in another order.
2. **Offsets that change across many tasks**, flagged `STATE-LIKE` when most of their changes
   are small ints flipping (`s+0x20`, the state dword, should be one). Others flagged there are
   candidates for the "discovered" bit, flags, or counters.
3. **Each changed task** with its changed fields, `old -> new`, state-like ones first (`*`), and
   the low 4 bits decoded for small changes.
4. **The graph's head**: what changed in its first 0x300 bytes between the two loads.

Pointers differ between any two loads and are left out by default.
