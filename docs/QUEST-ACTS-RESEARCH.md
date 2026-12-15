# Quests and Acts: our own mission framework (research, 2026-12-15)

> **Status:** research; the first step is built (see "First build"). Branch `research/quest-acts` (from `test/beta` de874d2a1). No code,
> nothing run in the game, nothing written to the game folder or saves.

**The owner (2026-12-15):** "For the quest system, research how to manipulate the Acts so we can
put it in a custom Act status we control, so we can start building our own mission framework to
alert users of raids and fortresses to take."

Tags: **[static]** read from a read-only copy of `GhostOfTsushima.exe` (v1053.9.1110.1020,
29,413,840 bytes; pefile + capstone), **[live]** seen in our logs (`tsushimavr*.log`, 2026-12-14/15),
**[data]** the task-name table of the player's own `game.sprig.xpps` (STORY-STAMP.md "Method"; not
in the repo), **[guess]** inferred. Addresses are offsets from the module base. Clean room: no
other mod's code; public sources are cited at the end.

Builds on: [STORY-STAMP.md](STORY-STAMP.md) (the task graph, the request, the rules), 
[CRUNCH-OCCUPATION-RESEARCH.md](CRUNCH-OCCUPATION-RESEARCH.md) (map locations, `OCCUPIED_STATE`,
markers), [FORTRESS-REACT-RESEARCH.md](FORTRESS-REACT-RESEARCH.md), [RAIDS.md](RAIDS.md),
[LIBERATION.md](LIBERATION.md), [WAR-TABLE.md](WAR-TABLE.md), [MAIN-MENU.md](MAIN-MENU.md) (text
ids), [GAME-MENU.md](GAME-MENU.md) (the 88 screens), [FLOATING-UI.md](FLOATING-UI.md) (the game's
HUD in the headset).

## Short answer

1. **There is no Act variable to set.** An Act is a handful of ordinary tasks in the task graph
   (`t_act_2_start` .. `t_act_2_end`, `t_act_3_*`, `t_act_4_*`, `t_act_iki_*`) [data], and the
   game reads progress only through task states and the missions' rules [static, STORY-STAMP
   section 1]. So a "custom Act 4 / post-story" value cannot be written anywhere, and nothing can
   be out of range. **Our Act is the mod's own state** (a "war phase" in the mod's save), read by
   the mod's systems. The game's act tasks stay as the story stamp leaves them.
2. **Don't move the game's act tasks.** A queued change runs the missions' rules, forwards and
   backwards (bout 253's flashback, bout 256's Iki start). Completing `t_act_3_start` or
   `t_act_4_*` would start story missions, warps, gear grants, fog and boundary changes. The end
   tasks (`t_act_4_end`, `t_game_complete`, `t_epilogue`) unlock NG+ and trophies.
3. **New missions can't be created at runtime.** The graph is the package's fixed set of 11,222
   tasks [data]. Banners, journal entries, objectives and markers are all data on those tasks
   (`SHOW_IN_JOURNAL_ON_AVAILABLE`, `HideStartBanner`, `OBJECTIVE_TEXT`, ...) [static]. What we can
   do:
   - **reuse the missions we already drive:** the camps' own liberation missions (overrun,
     fortress, raids). They already bring the game's own start and liberated banners, the
     objective line, the occupied map marker and the journal [live];
   - **change their words:** every on-screen text is a text id (tbid) looked up through one small
     function, `+0x4F1C50`. A hook there can answer our own text for the tbids we choose [static,
     high];
   - **put our marks on the map:** the map marker follows `OCCUPIED_STATE` (`+0x962080`); hook it
     and redraw with `+0x963930` (display only, nothing saved) [static, high, from
     CRUNCH-OCCUPATION].
4. **The framework, in one line:** a pure **quest book** in the mod. It is fed by the territory
   book (raids, liberation, fortress_react), kept in the mod's save, and shown four ways:
   - the headset banner (exists);
   - a "Tales" list on the war table (our journal);
   - the game's own HUD text, through the tbid hook;
   - the map marker, through the `OCCUPIED_STATE` hook.

   Completion is whatever our systems say. The game's save is written only where the camps'
   missions already are (overrun, fortress), through `TaskGraphGate`.
5. **Smallest first step:** a find-only **text-id probe**. It logs each tbid → text the game looks
   up, once each, plus counts of the live waypoint and message-queue objects. One flat or VR run
   (approach a camp, free it, put a map pin) tells us which tbids to override. In parallel, the
   pure `QuestBook.h` and the war table's "Tales" list, which need no game writes.

## Summary table

| What | Controllable? | How | Risk |
|---|---|---|---|
| The current Act | **No variable exists**; the act tasks can be requested | `+0x6C2520` on `t_act_*` | **High**: the rules start story missions, warps and fog; the end tasks give NG+ and trophies. Don't. |
| Our own Act ("war phase") | **Yes** | The mod's save (`ModSaveGame.h PlayerFolder`), read by raids, overrun and fortress_react | None to the game |
| Camp / fortress mission state | Yes (done today) | `TaskGraphGate` → `+0x6C2520` / `+0x6C5B80` | Medium: the game saves it (the mod's save folder, backed up); rules run |
| Game banners and objective text | **Their words**, yes | Detour `+0x4F1C50` (`Find(dict, tbid)`): our row `{tbid, utf8}` for chosen tbids | Low: a read-only lookup, 4 callers. Must be lock-free and stay off for unknown tbids |
| When a game banner shows | Only through a mission's state | The camp's own mission (Available → Active on approach → Complete) | Medium (as above) |
| Journal (game's, screen 34) | Indirectly (the missions it lists, their texts) | As above + the tbid hook | Medium; a mission's journal flag is data |
| Journal (ours) | **Yes** | A "Tales" page on the war table (`InGameMenu.h AddPage`) | None |
| Map marker / label / danger icon | **Yes, display only** | Hook `+0x962080` `OCCUPIED_STATE`, then `+0x963930(dest)` | Low; nothing saved |
| Map pin / guiding wind to a raid | **Unknown** (probe) | The live `CWaypoint` objects (class 0x112) through the registry `+0x1ED1FD0` | Unknown until probed; the pin is saved (`CWaypointSnapshotComp`), as a player's own is |
| Headset alert | **Yes** (exists) | `debugpanellayer::ShowBanner` / `ShowAlert` (raids, fortress_react) | None |
| New missions / tales | **No** | The graph is fixed data | - |
| Trophies | Avoid | Never request `t_trophy_*`, `t_game_complete`, `t_act_4_end`, `m_gp_kill_khan`, `m_gp_ngp_*` | Steam achievements are account-wide, not in the save |

## 1. The Act: where it lives and what reads it

### Storage [static + data]

- **The task graph** (`CTaskGraph` at `+0x33C9CF0`, class 0x202):
  - every task's state: 0 Unavailable, 1 Locked, 2 Available, 3 Active, 4 Complete;
  - the running rows (0 none, 1 active, 2 complete).

  The game saves it as ordinary progress (`CTaskGraphSnapshotComp`) (STORY-STAMP section 1).
- **The acts are tasks** [data, names from the package table]:

  | The game's Act | The data's tasks |
  |---|---|
  | Prologue | none (missions `m_gp_invasion` .. `m_gp_storm`) |
  | Act 1, Izuhara | `t_act_2_start`, `t_act_2_recruit_ishikawa/masako/straw_hat`, `t_act_2_rescue_taka`, `t_act_2_enter_kaneda`, `t_act_2_storm_kaneda`, `t_act_2_end` |
  | Act 2, Toyotama | `t_act_3_start`, `t_act_3_word_shogun`, `t_act_3_peasant_army`, `t_act_3_armor_sakai`, `t_act_3_launch_attack`, `t_act_3_end`, `t_act_3` |
  | Act 3, Kamiagata | `t_act_4_start`, `t_act_4_reunite_allies`, `t_act_4_scout_izumi`, `t_act_4_contact_shimura`, `t_act_4_attack_khan`, `t_act_4_end`, `t_train_act_4` |
  | Iki | `t_act_iki_start`, `_investigate`, `_allies`, `_defeat_eagle`, `_warship`, `_stronghold`, `_end` |
  | Load screens | `t_game_story_load_screen_01..04` |
  | The end | `t_epilogue`, `t_game_complete` |

- **No other progression store was found.** The strings `Chapter1..3` / `RaidChapter1..3` are
  Legends' (in the list with `RaidTrials*`, `Survival*`). The script's fact store
  (`SET_FACT_VARIABLE`, `GET/SET/INC/DEC_FACT_PATH`) exists, but no act-named fact is in the
  package's names [static + data; the facts' own names are not read: medium].

### What reads it [static + earlier notes; medium]

- **Regions:** no region lock variable. Izuhara, Toyotama and Kamiagata are gated by:
  - the act tasks' missions: `MISSION_BOUNDARY`, `PUSH/POP_MISSION_LOCK_ON_*`;
  - the fog natives (`ERASE_FOG_OF_WAR_*`).

  The north is open to ride into in Act 1, only fogged and harder (STORY-STAMP "Region and act
  gates").
- **Which tales are offered:** each mission's `PREV` / `AVAILABLE_IF_ANY_PREV` / `REQUIRE_RULE`
  links. These are task properties in the registrar near `SHOW_MISSION_START_BANNER_ON_COMPLETE`
  (`+0x1E182C..+0x1E3363`), with `AUTO_COMPLETE_IF_REGION`, `..._NEW_GAME_PLUS`,
  `..._COMPLETED_LAST_GAME`, `DISCOVER_ON_AVAILABLE` and `ACTIVATE_RUMOR_ON_COMPLETE`. Side tales
  follow the main tales: public guides list Norio's tales and Kamiagata's main tales as unlocked
  by earlier main tales [Fextralife, guides4gamers].
- **Occupation and the map:** per place, from its own Occupied-kind mission (`OCCUPIED_STATE`),
  not from the act (CRUNCH-OCCUPATION 1).
- **Enemy rosters:** owned by missions (liberation rosters) or by the systemic pools (the
  patrols). The systemic missions carry their tier in their names (`m_sm_wild_mongols_vs_nature_t1..t5`,
  `m_sm_*_level_NN`) [data]. Which tier a region spawns is not tied to an act task in anything
  read [guess].
- **NPCs, shops, fast travel:** the missions' `ADD_OBJECT_ON_*` rules and the shop lock
  (`LiberatedHub`) (CRUNCH-OCCUPATION 4). Fast travel per place uses `OCCUPIED_STATE` and the
  kind's `FAST_TRAVEL_ALLOWED`.
- **Weather and time:** set by the missions' steps (`SET_TIME_OF_DAY`, `SET_WEATHER`,
  `WEATHER_REQUEST_THUNK`) [static, names]. Not an act value.

### A value "outside the story"

- **No integer exists**, so there is nothing out of range to crash on.
- The nearest thing, "every act task Unavailable" or "Act 1 open with its story missions never
  made available", is **what the story stamp already produces** (STORY-STAMP stamp A: the prologue
  complete, `m_gp_*` of acts 2..4 left Unavailable). It is the state the beta runs in [live: the
  spirit start, bouts 253 onwards].
- **Completing the act tasks to make it "Act 4"** is unsafe:
  - their rules run on a queued change, both ways (STORY-STAMP "Unknowns" 1, bout 253);
  - Iki's tasks started the Iki story from a camp's rules (bout 256, `IkiGate.h`);
  - the end tasks unlock NG+ and trophies.

  **Safe values: leave the act tasks alone.**

## 2. How missions are defined and shown

### The data, per task [static: the registrar `+0xE7070..+0x32ADF1`, the record before each name]

- **Task properties:** `PREV`, `AVAILABLE_IF_ANY_PREV`, `CHECKPOINT` (`+0xCF1DB0`), `SAFE_FOR_LINEAR`,
  **`SHOW_MISSION_START_BANNER_ON_COMPLETE`**, **`SHOW_IN_JOURNAL_ON_AVAILABLE`**,
  `MISSION_BOUNDARY`, `AUTO_COMPLETE*`, `DISCOVER_ON_AVAILABLE`, `ACTIVATE_RUMOR_ON_COMPLETE`,
  `CAN_SHOW_IN_JOURNAL`, `CAN_ABANDON`, `TRY_ABANDON`.
- **Mission display flags**, one enum [static, strings `+0x1198018..+0x1198100`]:
  - `OnAvailable`;
  - the banners: `HideStartBanner`, `HideAvailableBanner`, `HideCompleteBanner`, `HideBanner`;
  - the journal and objectives: `HideJournalEntry`, `HideObjectives`, `OnlyObjectiveUi`, `HideUi`;
  - the rest: `SuppressTaskCompleteSound`, `NoAbandon`, `ForceWarningOnMissionStart`.

  So **the "new tale" (available), start and complete banners, and the journal entry, are shown
  by the game on a mission's state changes unless its data hides them** [static, high on the
  names; medium on the trigger, inferred from the flag names].
- **Objectives** (step properties near `OBJECTIVE_TEXT`, `+0x26AA2E..+0x26BF0C`):
  - the texts: `GOAL_UI`, **`OBJECTIVE_TEXT`**, `APPROACH_OBJECTIVE_TEXT`,
    `RETURN_TO_OBJECTIVE_TEXT`, `SUPPRESS_OBJECTIVE_TEXT`, `COMPASS_LABEL`;
  - the objective's group and count: `OBJECTIVE_GROUP`, `OBJECTIVE_UI_COMPLETION_BEHAVIOR`,
    `SHOW_OBJECTIVE_COUNT`;
  - the waypoint: `REQUIRE_DISCOVER_WAYPOINT`, `WAYPOINT_DELAY`, `OVERRIDE_WAYPOINT_KIND`,
    `SET_HAS_DISCOVERED_WAYPOINTS` (`+0xCF1890`).

  The counters' natives: `ADD_CUSTOM_COUNT` `+0xCF20C0`, `IS_OBJECTIVE_COMPLETE` `+0xCFF4B0`,
  `GET_OBJECTIVE_COUNT` `+0xCF2140`, `SET_OBJECTIVE_COUNT` `+0xCFF4D0`,
  `ARE_ALL_OBJECTIVES_COMPLETE` `+0x89C190`, `COMPLETE_ALL_OBJECTIVES` `+0xCFF4A0`. Each is the
  record before its name, which is the registrar's order: `ENSURE_TASK_COMPLETE` checks as
  `+0xCF1F80`, as CRUNCH-OCCUPATION says.
- **The texts are text ids** (tbids, 64-bit), e.g. `OBJECTIVE_TEXT`, `INTRO_BANNER_TBID`,
  `ENEMY_NAME_TBID`, `TITLE_TEXT`.

### The UI pieces [static: the class-name table `+0x17BD4A0`, id = index]

| Class | Id | What [guess from the name unless said] |
|---|---|---|
| `CUiMessage` / `CUiMessageQueue` | 0x3F / 0x40 | The HUD's message stack: banners and notices. Properties `MESSAGE_KIND`, `VISIBLE_MESSAGES`, `INSERT_DIRECTION`, `SHOW_SELF` `+0xCF2400`, `HIDE_SELF` `+0xCFF7F0`, `DEQUEUE_ALL` `+0xCF23F0`, `TRY_DEQUEUE` `+0xCF2410`. Enqueue flags (`FMSGENQ`): `DiscardIfSameKindActive`, `DiscardActiveSameKind`, `CombineWithExisting`, `PreferNewMessages`, `InsertCentered` |
| (sequence command) | - | **`EnqueueMessage`**: a mission script step, in the command list with `TriggerUi`, `ShowSimpleDialog`, `FadeOut` (the name table at `+0x17B6A28`). So messages are pushed by the missions' scripts, not by a native we can call [static, medium] |
| `CStepUi`, `CStepMarker`, `CStepActionMarker` | 0x3D, 0x39, 0x38 | The objective line and the objective's world marker |
| `CMapIconMarker`, `CMapUiMarker`, `CUiMarker` | 0x3B, 0x3C, 0x35 | Map and world icons |
| `CWorldMap`, `CCompass` | 0x49, 0x4A | The map and the compass |
| `CWaypoint`, `CWaypointSite` | 0x112, 0xEE | Waypoints. Saved: `CWaypointSnapshotComp`. The map pin: `USER_WAYPOINT_ICON`, `TaggedWaypoint`, `ArrivedAtWaypoint` |
| `CNavPainting` | 0x117 | The guiding wind (screen 26) |
| `CStartMissionMenu` | 0x30 | "Start the tale?" (screen 75) |
| `CMissionCrierManager` | 0x26C | Criers and rumours offering tales |
| `CMission`, `CTask`, `CHeroDestination`, `CRoster` | 0x186, 0x184, 0x116, 0x1AD | As in CRUNCH-OCCUPATION |

- **Every live object of a class** can be listed through the registry at `+0x1ED1FD0`:
  `reg + 0x194C8 + id*0x10`, next at `obj+0x70` (CRUNCH-OCCUPATION 1). This is proven for
  `CHeroDestination` [static, high]. For the UI classes the same chain is likely, but **unproven**:
  the probe checks it.
- **The HUD reaches the headset already:** the right-hand banner region ("EXPLORING TSUSHIMA",
  notices) and the top pop-ups are cut from the flat image onto their own quads (FLOATING-UI
  "The pop-ups and the banner at the right"). So whatever the game's own banner says shows in VR
  with no new drawing [live, bout 257].
- **The journal** is screen 34 (GAME-MENU). It lists missions by state where
  `CAN_SHOW_IN_JOURNAL` and the flags allow.

### What the camps already do [live, 2026-12-15 `tsushimavr.1.log`]

```
[11:28:42.333] territory: camp Roadblock 0xDADA3EF11FBD2F7B clearing (its liberation mission is active) (occupied -> clearing)
[11:31:38.957] progression: the game put up a card: screen 83 RewardCelebration (SHOWN, active): closed (progression.txt off)
[11:31:51.215] territory: camp Roadblock 0xDADA3EF11FBD2F7B freed (the game's liberation) (clearing -> freed)
```

- The game turned the camp's mission Active by itself when Jin came near. It ran the fight and
  completed it, with its reward card (stamped out by `progression.txt`).
- The kinds in the fortress lines are the liberation missions' kinds: `Roadblock`, `Farmstead`,
  `Gold` (story), `Silver` (side tale), `Ambient`, ...
- **So a camp is already a working "tale"**, with the game's banner, objective, marker and
  journal. Raids already turn a lost camp back to Available through `RetakeForRaid` (FORTRESS
  "Re-occupation").

### What the mod can create or reuse

| Piece | Create | Reuse |
|---|---|---|
| A mission / task | No (fixed data) | The camps' and fortresses' own Occupied-kind missions (already driven). **Not** the stamped-out story missions: their `ADD_OBJECT_ON_AVAILABLE` brings givers and scripts |
| Banner text | - | Override the tbids those missions' banners use (hook `+0x4F1C50`) |
| Objective text | - | The same, for the camp mission's `OBJECTIVE_TEXT` tbid(s) |
| Map marker | - | `OCCUPIED_STATE` hook + redraw: red / occupied label / danger for a raided place, display only |
| Map label | - | `LABEL_OCCUPIED` (`dest+0x168`) is a tbid: the same text override (e.g. "<village> (raided)") |
| Waypoint / guiding wind | - | The player's map pin, if the probe finds how it is set (unknown) |
| Journal | Ours (war table) | The game's lists the camp missions it already shows |
| Text with a place's name | - | Texts are formatted with a dictionary (`GetText(out, tbid, dict, flag)` `+0x4F1EF0`; `SetTextDictTbidValue`). An override can hold the finished string itself |

### The text hook in detail [static, high]

- `+0x4F1EF0 GetText(out, tbid, dict, flag)`:
  1. the PC remap rows `+0x149BE20..+0x149C760`;
  2. then `+0x4F1C50(+0x149BE08, tbid)` at `+0x4F1F84`.

  The mod already byte-checks this site (`GameMenuGame.cpp kGetTextAt`, `kLookupAt`).
- `+0x4F1C50 Find(dict, tbid)`:
  - for each loaded language package, a `bsearch` over its sorted rows `{int64 tbid, const char*
    utf8}` (`package+0x18`, count `+0x20`);
  - it returns the row pointer, or 0. `GetText` reads the text at `[row+8]`.
  - **4 callers**: `+0x4F14AE`, `+0x4F17AD`, `+0x4F19AE`, `+0x4F1F84`. 19 places call `GetText`.
- **The override:** a detour on `+0x4F1C50`. If the tbid is in the mod's table, it returns a
  pointer to the mod's own row `{tbid, utf8}`, which stays alive for the whole session; otherwise
  it calls the original.
  - Text boxes lay out again only when marked dirty (MAIN-MENU "Where the text is laid out"). A
    changed string shows the next time the game puts that text up, which is what banners do.
  - The table is swapped whole (an atomic pointer to an immutable table); never a lock on the
    caller's thread.
- **Which tbids?** Unknown, so the probe comes first. It needs:
  - the start, complete and available banners' title tbids for a camp's mission;
  - its objective text;
  - the "EXPLORING TSUSHIMA" line;
  - the camp's `LABEL_OCCUPIED`.

  The kinds' texts are shared: every Farmstead has the same "Liberate the farmstead" style text
  [guess]. So an override names one active quest at a time, which matches "one raid at a time"
  (RAIDS.md).

## 3. Design: our mission framework

### Our Act: the war phase

- **Where it lives:** a mod-save value (`tsushimavr_quests.ini` in `ModSaveGame.h PlayerFolder`,
  written whole to `.tmp` and renamed, as the war table does). It is **not** a game task.
- **The phases:**

  | Phase | When | What it does |
  |---|---|---|
  | 0 Landfall | After the spirit start | Today's world: everything overrun |
  | 1 Resistance | First village freed | Raids start |
  | 2 Counter-offensive | N fortresses freed | Fortresses grow (fortress_react's ladder) |
  | ... | | |

- **What reads it:** the raids' rate, overrun's garrison sizes, the fortress levels, and the text
  on the war table. One pure function `PhaseOf(book)` worked out from the territory book keeps it
  consistent after any load. Storing it is only for the "phase reached" banner.

### The quest book (pure, `src/game/QuestBook.h`, `quest_book_selftest`)

- **A quest:** `{key (the place's liberation task id + kind), kind (Raid | Fortress | Free),
  place name, level, state (Offered, Active, Done, Failed, Expired), since, deadline}`.
- **Fed only by the territory book's moves**, through the existing listeners. Each move:

  | Territory move | Quest |
  |---|---|
  | freed → raided (`raid warned`) | Raid Active: "Mongols are raiding <place>" with the deadline from raids.txt |
  | raided → freed (`raid beaten`) | Done |
  | raided → freed (`fizzled`) | Expired |
  | raided → lost | Failed |
  | a fortify level up (fortress_react `LevelBanner`) | Fortress Offered: "<place> is fortified, level N" |
  | occupied → clearing | Active |
  | clearing → freed | Done |

- **The tracked quest:** at most one, the nearest Active raid, else the one the player picked on
  the war table.
- **Persistence:** the book is derived again from the territory book on every load (which is
  saved with `auto.sav`, LIBERATION.md). The ini keeps only the tracked quest, the
  acknowledged ones and the war phase.
- **The game's save is never written for a quest.** Only for the camp states that raids, overrun
  and fortress_react already write, behind `TaskGraphGate`, with the backup.

### Presenters (each its own word in `quests.txt`, all on in the beta once tested)

1. **`alert`:** the headset banner on every new or ended quest, and the log line. This exists in
   raids and fortress_react; moving it here keeps one voice.
2. **`journal`:** a "Tales" view on the war table. Active and offered quests with their distance
   and compass word (RAIDS.md's), the done ones greyed. Picking one tracks it.
3. **`hud`:** the tbid override. The tracked quest's title and objective replace the camp
   mission's own texts (and "EXPLORING TSUSHIMA" while nothing of the game's is tracked). It
   needs the probe's tbids, a table in `QuestBook.h`, and a self-test that no tbid is overridden
   twice.
4. **`map`:** the `OCCUPIED_STATE` hook. A raided place shows occupied (red, danger) until it is
   held or lost. The game's own task flips it when it is lost (`RetakeForRaid`).
5. **`pin`** (after the probe): the player's map pin on the tracked raid, so the guiding wind
   blows there. Only if the probe finds a clean setter; otherwise a mod-drawn marker (the raid's
   smoke column already exists).

### Completion

Completion is always the mod's systems: `raids:` held / lost, `territory:` freed, fortress_react
levels. The game's mission completing a camp is one of those signals, never the only one; a quest
never waits on a game objective.

## 4. Risks

| Risk | Where | Guard |
|---|---|---|
| **Story roll-back or start** | Any request on `t_act_*`, `m_gp_*`, Iki | Never asked. The quest framework asks nothing of the graph itself |
| **Save corruption** | The game saves the graph and the pin | Graph writes stay the existing ones (`TaskGraphGate`, the mod's save folder, backup before the first write, `fortress_changes.txt`). No quest state goes into the game's save |
| **Softlock** | A camp mission left Active with a pushed lock | Camps have been run Available/Active/Complete since 0.2 (overrun, the 11:28 log); raids' retake is still untested in game (RAIDS.md) |
| **Trophies** | `UNLOCK_TROPHY_ON_*` rules on a mission the mod completes | The quest book completes nothing. Fortress_react's restore (Complete requests on town missions) should be checked against trophy rules in its next run (the story probe logs `t_trophy_*` changes) |
| **Wrong text everywhere** | A tbid shared by many places | One tracked quest at a time; the override cleared when it ends and at every load; probe first |
| **Hook threading** | `+0x4F1C50` from UI and loading threads | A lock-free table, no logging on the hot path (count, log every 10 s) |
| **The HUD cut** | The banner quads (FLOATING-UI) | Nothing new: the same texts in the same places |
| **A game update** | Every address | Byte checks as `GameMenuGame.cpp` does; refuse with one log line |

## 5. The first build step

**The text-id probe** (find-only, a dev word, off with no file). For example `quests.txt` with
`probe`, not in the shipped defaults until the framework ships.

1. Detour `+0x4F1C50` (byte-checked as `kLookupAt`). Log each tbid the first time it is looked up
   (`quests: text 0x... = "..." (screen up: N <name>)`), at most 2000 a session. The hot path only
   pushes the id into a lock-free set; the control thread writes the lines.
2. Every 10 s, count the live objects of classes 0x3F, 0x40, 0x112, 0xEE and 0x3B through the
   registry (`quests: live: N messages, N queues, N waypoints, ...`). When the count of `CWaypoint`
   changes, dump its first 0x100 bytes once, which shows what a map pin is.
3. **The owner's run (flat or VR, the mod's save):**
   1. approach a free camp and let the game make it Active (the start banner);
   2. free it;
   3. put a pin on the map and take it off;
   4. wait for a raid warning (`raids.txt test`).
4. **Out of it:**
   - the tbids for the start / complete / objective / "EXPLORING TSUSHIMA" / `LABEL_OCCUPIED`
     texts;
   - whether the UI classes are in the registry;
   - a first look at the pin.

**At the same time, with no game risk:**

- `QuestBook.h` + `quest_book_selftest`, fed by the territory listeners;
- the war table's "Tales" view;
- `alert` moved from raids and fortress_react into the book.

`hud` and `map` follow the probe; `pin` follows a second look.

## First build (2026-12-15, `feat/quest-framework`)

`quests.txt` (shipped `on`): `src/game/QuestBook.h` (pure, `quest_book_selftest`) and
`src/game/QuestsGame.cpp`. Untested in the game.

- **The quest book**, fed by the territory book's moves (its listener) and its fortify levels (a
  sync whenever the book's revision moves), found again on every load (quiet: no banners for 30 s).
  Raid: `raid warned` opens it Active; `raid beaten` Done, `fizzled` / a load's reset Expired,
  `raid lost` Failed. Fortress: level 1..3 on a Mongol-held place opens it Offered (its level
  follows); clearing Active, giving up Offered, freed Done.
- **Our Act, the war phase:** `PhaseOf(book)`: 0 Landfall (no village held), 1 Resistance (a
  village held), 2 Counter-offensive (and 5 camps or castles), 3 Turning tide (half of all places).
  Kept with the journal's pick in `tsushimavr_quests.ini` in the mod's save folder; the first time
  a phase is reached, a banner.
- **`alert`:** raids' alerts and fortress_react's level banners now go through
  `quests::ShowAlert` / `ShowBanner` (the same text twice within 2 s dropped); the book adds the
  ends nobody else says ("Tale done: <place> is free", a raid that came to nothing, an attempt
  started).
- **`journal`:** the war table's map view has a **Tales** row (Mark a zone here moves to the tales'
  view); the tales show the phase, up to three quests (distance and direction, the tracked one
  ticked; picking one tracks it) and the ended ones greyed.
- **`probe`** (dev): the detour on `+0x4F1C50` (its 40 bytes checked) logs
  `quests: text 0x... = "..." (screen up: N <name>)` once per id (2000 at most), every 10 s
  `quests: probe: N text lookups ...` and `quests: live: N messages (CUiMessage), ...`; when the
  `CWaypoint` count changes, its first 0x100 bytes (4 dumps at most).
- **`hud`, `map`:** scaffolded, off: `QuestBook.h HudTexts()` is empty until the probe's run, so
  nothing is replaced; `map` only logs that it is not built.
- **The gate's guard:** `TaskGraphGate.h kForbidden` (every `t_act_*`, `t_trophy_*`,
  `t_game_complete`, `m_gp_kill_khan`; 81 ids from the package table): any request on one is
  refused whoever holds the gate, each one logged (`task graph gate: ... REFUSED: a story act,
  ending or trophy task`).

## Unknowns

1. Which tbids the camp missions' banners and objectives use, and whether they are per kind or
   per place (the probe).
2. Whether the banners fire on a queued state change the same as on a played one (the 11:28 /
   11:31 run was played; the probe run shows a requested one through a raid's retake).
3. How the player's map pin is set (`CWaypoint` / `TaggedWaypoint`), and whether a mod-set pin
   moves the guiding wind.
4. Whether the UI classes (0x3F, 0x40, 0x112) are in the class registry.
5. The trophy rules on the camp and town missions fortress_react and overrun complete.
6. Whether `SET_FACT_VARIABLE` facts carry any progression the story reads (no act-named fact was
   seen).

## Method

- **The exe:** a read-only copy in the scratch folder.
  - Name → native: replay the registrar, where the record **before** a name is its own; checked
    on `ENSURE_TASK_COMPLETE` → `+0xCF1F80`.
  - Class ids: the class-name table at `+0x17BD4A0`.
  - Call counts: by scanning `E8 rel32`.
  - Strings: the dump of the copy.
- **The names:** the `game.sprig.xpps` table (STORY-STAMP "Method"); only identifiers are cited.
- **The logs:** `tsushimavr.1.log` (2026-12-15), read only.
- Nothing was run in the game.

## Sources

- Ghost of Tsushima: setting, the three regions, the acts. Wikipedia,
  <https://wikipedia.com/wiki/Ghost_of_Tsushima>.
- Main, side and mythic tales per region, and tales unlocked by earlier main tales:
  - <https://guides4gamers.com/ghost-of-tsushima/poi/main-tales/>
  - <https://ghostoftsushima.wiki.fextralife.com/Lake+Izuhara>
- The act structure as players see it (Act 2 "Retake Castle Shimura"):
  <https://gamerguides.com/ghost-of-tsushima/guide/walkthrough/act-2-retake-castle-shimura>.
- The region map: <https://www.gamesradar.com/au/ghost-of-tsushima-map/>.
