# Our quests in the game's own UI (research, 2026-12-15)

> **Status:** research, plus find-only probe lines behind the existing `quests.txt probe` dev
> word. Branch `research/quests-game-ui` (from `test/beta` c2b065b20). Nothing was run in the
> game, nothing written to the game folder or a save.

**The owner (2026-12-15):** get OUR quests (the mod's raid and fortress quests: `QuestBook.h`,
`quests.txt`, [QUEST-ACTS-RESEARCH.md](QUEST-ACTS-RESEARCH.md)) into the GAME's own UI: "that sounds
complex, let's research it". Scope: the banners, the journal, the map and guiding wind, and the
tracked-quest objective line.

Tags: **[static]** read from a read-only copy of `GhostOfTsushima.exe` (v1053.9.1110.1020,
29,413,840 bytes; pefile + capstone; the script property registrar replayed, record after a name =
the next name's, as CRUNCH-OCCUPATION says), **[live]** our logs (`tsushimavr*.log`, 2026-12-14/15;
the `quests.txt probe` has not run yet: 0 `quests: text` lines), **[guess]** inferred. Addresses
are offsets from the module base. Clean room: no other mod's code.

## Short answer

The game has **one door** for every banner, notice and objective line, and it takes a text id we
choose:

- **`PostMessage(kind, tbid, dict, -1)` at `+0x6EF210`** makes a HUD message item and hands it to
  `+0x6E5EF0`, which puts it in the right queue. 21 callers use it for alerts, tutorials,
  "location discovered" headers, the tagged-waypoint notice and mission-fail warnings [static,
  high].
- With the planned text override (the `Find(dict, tbid)` detour at `+0x4F1C50`), a text id **we
  invent** gets **our** words. Together they put a native banner up with our text, any time,
  without touching a mission or the save [static, high on the parts; the combination needs one
  probe run].
- The **tale start banner** is kind `0x44 MissionStart`. It is raised by `+0x6D9DB0` only for
  main, side, mythic and memory tales. **Camp liberation missions (Warcamp / Farmstead /
  Roadblock) never get it** (their kind's row is -1) [static, high]. So "re-word the camp's start
  banner" does not exist. Calling `PostMessage(0x44, ...)` ourselves is the only way to that look.
- **Journal:** a list of missions, filtered per row by `CanShowInJournal` `+0x6C3CC0` (task
  state, display flags, task flags). Rows cannot be added. A row's words are text ids on the
  mission's display record (title `+0x48`, description list `+0xA0`), so **re-wording a row is the
  text override**. Making a hidden row show means a state change (saved) or a display hook
  (untested) [static, high on the filter].
- **Guiding wind and map tracking:** the game keeps a **followed-waypoints list** (`+0x180F4E0`,
  count `+0x180F4E8`). A map destination is added and removed by the setter **`SetFollowed(obj,
  bool)` `+0x96E760`**. This is the same call the world map's "track" uses (`+0xBC7810`) and the
  one a followed tale's step waypoints use (`+0x8C75C0`). Following the raided village's own
  `CHeroDestination` should point the wind at it, with no new object [static, medium-high; the
  wind reading the list is the probe's to confirm].
- **The tracked tale:** `SetFollowedMission(graph, mission, ...)` `+0x6D68D0` writes
  `graph+0x108` (`+0x33C9DF8`). Camp missions may be followed (kind allowed), but only while
  Available or Active. The HUD objective line and the save slot's description then show that
  mission's texts, which the text override can re-word [static, high].

**Recommended first build:** **"native alerts"**, a `quests.txt` word (say `banner`), behind the
probe run:

1. the `Find` detour answers our own invented text ids (one reserved range);
2. `PostMessage` on the game's thread puts the game's own **Alert** (`0x09`) up, or a
   **MissionStart** (`0x44`) look if the probe run shows it draws cleanly without a mission
   in its dictionary. Used when a raid starts, ends or is lost, and when a fortress levels up;
3. our headset banner stays as the fallback (the game's notice already reaches the headset
   through the banner quad, FLOATING-UI).

Next: `pin`, following the raided place's destination (`+0x96E760`) for the guiding wind. Then
`hud`, re-wording the camp mission's objective while it is followed.

## Summary table

| # | What | Feasible? | The game's code / data | Saved? | Risk | Effort | The probe run must show |
|---|---|---|---|---|---|---|---|
| 1a | A banner with our text, raised by us | **Yes** | `PostMessage(kind, tbid, dict, -1)` `+0x6EF210` → `+0x6E5EF0` → queue `Enqueue` `+0x6E6000`; text via `Find` `+0x4F1C50` | No (HUD only) | Low: the game's own call; must run on the game's thread | **S-M** | which kind looks like a tale banner; that an invented tbid is looked up through `Find` when shown |
| 1b | Re-word the game's own banners | Yes, for the ones that fire | `Find` detour; the banner's tbid = the mission's title `M+0x48` | No | Low; per-tbid (one tale's title only) | S (built: `hud` scaffold) | the tbids (the new `quests: message:` lines) |
| 1c | The camp's own start banner | **No such banner** | `+0x6D9DB0`: kinds 0x14..0x16 have row -1 at `+0x1141580` | - | - | - | - |
| 2a | Re-word a journal row | Yes | Title `M+0x48` / rumoured `M+0x50`, description list `M+0xA0` (count `+0xA8`) → `Find` | No | Low | S (with 1b) | which rows the camp missions make |
| 2b | Add a journal row | **No** (fixed mission set) | `CanShowInJournal` `+0x6C3CC0`, its script `CAN_SHOW_IN_JOURNAL` `+0xBF73C0` | - | - | - | - |
| 2c | Show a hidden or completed tale's row as ours | Possible, not advised | Hook `+0x6C3CC0`, or move the task's state (saved, runs rules) | Hook: no; state: **yes** | Medium (hook) / **High** (state) | L | - |
| 3a | Guiding wind to our target | **Likely** | `SetFollowed(dest, 1)` `+0x96E760` on the place's `CHeroDestination` (class 0x116); list `+0x180F4E0` | Probably (the map's tracking persists) [guess] | Low-medium: the game's own setter; clear ours before leaving | **M** | that the wind turns; whether it is still followed after a reload |
| 3b | The map marker red / occupied | Yes (prior research) | `OCCUPIED_STATE` hook `+0x962080`, redraw `+0x963930` | No | Low | M | - |
| 3c | A quest icon for a tracked tale | Via 3a / 4 | The followed objects get the map's tracked mark (`+0x963E40`, `TaggedWaypoint` `0x26`) | as 3a / 4 | as 3a | (with 3a) | that a followed destination draws the tracked mark |
| 3d | The player's own map pin (`CWaypoint` 0x112) | Unknown | Created by the map UI; `CWaypointSnapshotComp` saves it | **Yes** | Medium | L | the existing waypoint dump |
| 4 | The tracked-quest HUD line with our words | Yes, while a camp mission is Available/Active | `SetFollowedMission` `+0x6D68D0` (`graph+0x108`); the line's texts are the mission's step `OBJECTIVE_TEXT`s → `Find` | `graph+0x108` probably saved [guess] | Medium: also re-words the **save slot's description** (`+0x51F430` reads the followed title) | M | the objective tbids; the followed pointer (new probe line) |

## 1. Banners

### The one door [static, high]

- **`+0x6EF210 PostMessage(int kind, int64 tbid, dict*, int param)`**:
  1. allocates a 0x60-byte item;
  2. fills it: kind `+0x30`, text id `+0x38`, the dictionary `+0x40` (ref-counted, may be null),
     the queue `+0x48` (0), `param` `+0x50`, `+0x54` = -1, a byte `+0x5A` = 1;
  3. calls `+0x6E5EF0(item, kind)`.

  The callers pass `param` -1, and some pass a null dictionary (`+0x8C6800`, an `InputHint`).
- **`+0x6E5EF0 SetKindAndEnqueue(item, kind)`:**
  - kind above 0x52: nothing;
  - otherwise it sets `+0x30`, finds the queue for the kind (`+0x6EFAC0`) and calls
    **`Enqueue(queue, item)` `+0x6E6000`** (its only caller).
  - The script's `ENQUEUE` native (`+0xCFF350`, on a placed `CUiMessage`) reaches the same
    function.
- **The queues** are registered by the HUD's script, `REGISTER_MESSAGE_QUEUE` (`+0xD003B0` →
  `+0x6593D0`), into the game object's table at `+0x348F7E0 + 0x3B8 + kind*0x18`. Each queue's
  `MESSAGE_UI_FACTORY` (`+0x810`) builds the item's on-screen widget.
- **The kinds**: the enum `0x11FA`, 83 names, read by the name parser `+0x817360` from `+0x17BC2A0`
  (now `QuestBook.h kMessageKinds`, self-tested). The ones that matter here:

  | Kind | Name | Who raises it [static] |
  |---|---|---|
  | 0x08 | MissionFailWarn | `+0x96F5C0`, `+0xA15110`, `+0xA4FAF0` ("leaving the mission area") |
  | 0x09 | Alert | `+0x905BE0` |
  | 0x23 / 0x24 | ObjectiveComplete / ObjectiveNew | the objective HUD `+0x6DBB60`, `+0x6D68D0`, `+0x75A9D0` |
  | 0x26 | TaggedWaypoint | the tracking refresh `+0x963E40` |
  | 0x2B | UnfollowedMissionUpdate | `+0x6D9DB0` (a tale that is not followed moved on) |
  | 0x36 | Tutorial | `+0xC4E1C0`: the tutorial's `HUD_TEXT` (`+0xF0`) with its `HUD_DICT` (`+0xF8`) |
  | 0x38 | ContextualTip | `+0x763180` |
  | 0x44 | **MissionStart** | `+0x6D9DB0` (tale start) |
  | 0x45 | DuelStart | the standoff/duel step `+0x8AE480` |
  | 0x46 | ActTitle | (script) |
  | 0x47 / 0x48 / 0x49 | HerodestDiscover / PrefectureDiscover / StrongholdDiscover | `+0x960960`: a destination's `LABEL` with its `LABEL_DICT`, unless `SUPPRESS_DISCOVERY_MESSAGE` (`dest+0x21E`) |

- **"EXPLORING TSUSHIMA / MAP AND JOURNAL NOW AVAILABLE / PRESS (>) TO VIEW"** (bout 257) is a
  tutorial notice (`0x36`, text and dictionary from the tutorial's data). The top-centre
  "KOMODA PREFECTURE" is `0x48 PrefectureDiscover` [static: the call sites; which one drew it:
  medium].

### The tale start banner [static, high]

`+0x6D9DB0 ShowMissionMessage(graph, mission M, kind)` is called by the task graph's state
handlers `+0x6C7E60` / `+0x6C8B90` (from the graph's change processor `+0x6BD920`, so a requested
change and a played one go the same way [medium]) and by the objective HUD `+0x6DBB60`.

1. M's task must be Available or Active (`graph+0x40`, stride 0x90: state `+0x54`), unless it is
   the current story mission.
2. **M's kind** (`M+0x40`, the enum at `+0x17C00B0`) must have a non-zero byte at `+0x1141558` and
   a row other than -1 at `+0x1141580`:

   | Kinds | Banner |
   |---|---|
   | Gold*, Silver* (main and side tales), Legends, LegendaryItem (mythic), Test, Memory | yes |
   | SilverHutBuilder, Bronze, **Warcamp, Farmstead, Roadblock**, Ambient, Collectible*, Systemic*, Environment, Duel, Lighthouse, Shrine | **no** |

3. `0x44 MissionStart`: refused when **`HideStartBanner`** (bit 1 of the display flags `M+0x60`).
   `0x2B UnfollowedMissionUpdate`: only for a tale that is not followed and has its journal row.
4. The item is made once per tale and kept at `graph+0x48[task]`:
   - its text is the tale's **title tbid `M+0x48`**;
   - its dictionary holds one value under the key `0x6A3F96AE2DB6`, a small mission reference
     (vtable `+0x11413C8`, the mission at `+0x28`): the banner's subtitle or icon [guess].

The display flags (enum `+0x82DF90`): 1 HideStartBanner, 2 HideAvailableBanner, 4
HideCompleteBanner, 8 HideJournalEntry, 0x10 HideObjectives, 0x20 SuppressTaskCompleteSound, 0x40
NoAbandon, 0x80 ForceWarningOnMissionStart. Only bit 1 is tested in the task code; the
available/complete bits were not found [static].

The **tale complete** card is a menu screen, not a message: screen 83 `RewardCelebration`, which
`progression.txt` already closes [live, 2026-12-15 11:31:38: `progression: the game put up a card:
screen 83 RewardCelebration`].

### Can we raise a banner ourselves? **Yes**

- **Kind `0x09 Alert`** (or `0x36 Tutorial`): `PostMessage(0x09, ourTbid, nullptr, -1)`. A null
  dictionary is a path the game uses itself. No mission, no task, no save.
- **Kind `0x44 MissionStart`**, the real tale look: the same call. The banner's widget may read the
  mission reference from the dictionary. Without it, it may draw with no subtitle, or not at all.
  The probe run first; the step after builds the same dictionary (`+0x91EE30` new dictionary,
  `+0x91F1A0` set a value) pointing at the place's own camp mission.
- **The text:**
  - a tbid **we reserve**, e.g. the range `0x47454E4B4F000000..FF` ("GENKO" + an index), never in
    the game's packages;
  - the `Find` detour returns our row for it;
  - `GetText` (`+0x4F1EF0`) tries the PC remap rows first, then `Find`, so an unknown id reaches
    the detour.
  - **Unknown:** whether the message widget lays its text out through `GetText` (19 callers) or
    another of `Find`'s 4 callers. The probe's `quests: text` lines show it.
- **The thread:** the game's own thread. The feature's `OnImage` (`Feature.h`: "OnImage ... on the
  game's thread") is where `TaskGraphGate` runs its requests, so the call goes there; the control
  thread only queues it.
- **Risks:**
  - a wrong kind's widget is a cosmetic mistake, nothing saved;
  - calling from a wrong thread can race the HUD's queues (a crash), so only `OnImage`;
  - a menu up: queue it until gameplay (the menu pauses the HUD);
  - the item is ref-counted; we never hold it (the game's callers drop theirs too: `+0x964C3C`).

## 2. The journal

### How a row is listed [static, high]

- The journal is screen 34 (GAME-MENU). Its script asks each mission's `CAN_SHOW_IN_JOURNAL`
  (registrar: `+0xBF73C0` → **`+0x6C3CC0 CanShowInJournal(graph, M)`**):
  - false if `M+0x60 & 8` (`HideJournalEntry`);
  - true for kind 0x13 (LegendaryItem);
  - false if the task is Unavailable (state `<= 0`);
  - else true if the task's byte `+0x5D` is set or its flags `+0x58 & 0x18` (the "known /
    discovered" bits, set by `SHOW_IN_JOURNAL_ON_AVAILABLE` / rumours [guess]).
- **`+0x6C3D00 CanFollow(graph, M)`:** not `HideObjectives` (0x10). For kinds 0x12 and 0x14..0x16
  (Legends, the camps) the camp's own record must agree (`+0x6CD5D0`, `+0x756FD0`). Then flags
  `+0x58 & 0x10` and state Available or Active.
- **A row's words**, the mission's display record M (`obj+0x188`):

  | Text | Where | Reader |
  |---|---|---|
  | Title | `M+0x48`; the rumoured title `M+0x50` while rumoured (flag 8) and Available | `DISPLAY_TITLE` `+0x764160` → `+0x6D99F0` |
  | Rumoured description | `M+0x58` | `+0x764120` |
  | Description | the last `{tbid, task}` in `M+0xA0` (count `+0xA8`) whose task has started | `DISPLAY_DESCRIPTION` `+0x764100` → `+0x6D9950` / `+0x6D98E0` |
  | Start prompt | `START_MISSION_PROMPT_TITLE` / `_SUBTITLE` (`+0x288`, `+0x290`) | data |

### What we can do

- **Re-word the camp missions' rows** (they are in the journal when the game lists them): the
  `Find` override on their `M+0x48` and description tbids. Per tbid, so one place's row only if
  the tbids are per place, or every camp of that kind if they are shared (the probe tells).
- **No new rows:** the list is the fixed mission set (11,222 tasks, QUEST-ACTS).
- **Re-use a finished or unused tale's row:**
  - It is shown under its state: a Complete tale lists as completed, not as ours to do.
  - Showing it as active means **requesting its task Active**. That is saved, runs its rules
    (`ADD_OBJECT_ON_*`, givers, scripts) and may start a story chain. **Rejected.**
  - A display-only hook on `+0x6C3CC0` could show an Unavailable tale's row (re-worded), but its
    state, objectives and "track" button would be the stale tale's. **Not advised.**
- **Our own journal stays the war table's Tales page** (built). The game's journal shows the camp
  rows the game already lists, with our words when `hud` is on.

## 3. The map, markers and the guiding wind

### The followed list [static, medium-high]

- **The list:** `+0x180F4E0` (pointer array), count `+0x180F4E8`, used by:
  - `+0x960810` AddFollowed;
  - `+0x9650F0` RemoveFollowed;
  - `+0x9688E0`, the per-frame update (from `+0x9149D0`): only objects of class 0x116/0x117 with
    `+0xE2 & 4`;
  - `+0x963E40`, the tracking refresh: classes 0x112/0x113 (`CWaypoint`) and 0x116/0x117
    (`CHeroDestination`, `CNavPainting`).
- **Correction (crash 2026-12-16 08:48, `+0x6E70A3`):** `+0x96E760` is the **waypoint's**
  setter (vtable `+0x121D190`, made by `+0x969520`), not the destination's. A `CHeroDestination`
  (vtable `+0x121CC10`, made by `+0x960140`) keeps its banner's counted pointer at `+0x240` and its
  discovery at `+0x248`, so `+0x96E760` on a destination wrote the pointer's high bytes
  (`+0x244`, `+0x245`) and the discovery's low byte, and the destination's update (`+0x968C90`)
  read through the broken pointer. The destination's own setter is **`+0x9665A0`** (its vtable's
  slot `+0x108` is `+0x962D20`, which jumps there): its byte `dest+0x220`, the followed list, then
  `+0x96E760` on its own waypoint `dest+0x228`. The pin uses that one (QuestBook.h
  `GuardPinTarget` checks the object first).
- **`+0x96E760 SetFollowed(obj, bool)`**, the script's `IS_FOLLOWED` setter on a waypoint
  (registrar, after `IS_IN_EXILED_AREA`):
  - the byte `obj+0x244`;
  - off: RemoveFollowed; on: AddFollowed;
  - then the refresh `+0x96B450`.

  It does **not** unfollow other objects; the callers do that.
- **Its callers:**

  | Caller | What it is |
  |---|---|
  | `+0xBC7810` | The world map's marker: marker `+0x281`, its destination at `+0x210`. The player's "track" on a map location |
  | `+0xBC8750` | The map menu |
  | `+0x8C75C0` | A tale's step waypoints, made followed when their tale is the followed one (`+0x756F50` reads `graph+0x108`) |
  | `+0x9665A0` | The destination itself |

- **The guiding wind** follows the followed objects [medium: by the callers above; the wind's
  own reader was not traced]. So **`SetFollowed(placeDest, 1)`** on the raided village's
  `CHeroDestination` (the registry walk the mod already does for `OCCUPIED_STATE`) should turn the
  wind there.
- **Rules for a build:**
  - first unfollow what the game has followed (keep the list, restore it after);
  - unfollow ours when the quest ends and before a load;
  - never follow two.
- **Saved?** The byte at `+0x244` is read by `+0x96D340` (`+0x96D555`, from the destination's
  update) and set again by `+0x96BA70`, which is in two .rdata tables (`+0x121D298`,
  `+0x129CA80`): likely the snapshot's restore. So a followed destination probably **survives a
  save** [guess]. It is a player-level choice, not a story state, so the risk is low: the worst
  case is the wind still pointing at a freed village after a reload. The build clears it at
  quest end; the probe checks the reload.

### Markers [static, high, from CRUNCH-OCCUPATION]

- **Red / occupied / danger:** the `OCCUPIED_STATE` hook `+0x962080` and the redraw `+0x963930`.
  Display only. Unchanged by this research.
- **The tracked mark** on a followed object comes from `+0x963E40`, which also raises
  `0x26 TaggedWaypoint`. Following the destination (3a) should draw it [guess].

### The player's map pin

- A `CWaypoint` (0x112) with `USER_WAYPOINT_ICON` on the world map, saved by
  `CWaypointSnapshotComp` (`+0x96C223`).
- How the map creates it was not traced. **Not needed:** following a destination (3a) gives the
  wind without making a pin.
- The probe's waypoint dump (built) shows a pin if the owner places one.

## 4. The tracked-quest HUD line

- **The followed tale** is `graph+0x108` (`+0x33C9DF8`). It is set only by
  **`SetFollowedMission(graph, M, bool, bool)` `+0x6D68D0`**, which:
  - refuses unless M is Available or Active and its kind's byte at `+0x1141558` is set. The camps
    (0x14..0x16) **may** be followed;
  - writes `+0x108`;
  - refreshes the tracked waypoints (`+0x963E40`);
  - raises `0x24 ObjectiveNew`.

  Its callers: the journal (`+0x984900`, `+0xA5FA00`), the map (`+0x963300`, `+0x96EE70`), the
  task handlers, and script natives (`+0x8A70C0..+0x8A72F0`).
- **The line's words:** the followed tale's title (`M+0x48`) and its active steps'
  `OBJECTIVE_TEXT` / `APPROACH_` / `RETURN_TO_OBJECTIVE_TEXT` (step `+0x5D8`, `+0x5E0`), drawn by
  the objective HUD `+0x6DBB60`. All are tbids, so the `Find` override re-words them.
- **For a raid:** the village's camp mission is Complete (freed) during a raid, so it cannot be
  followed. Raids get the line only through 1a (an Alert / ObjectiveNew-look message) and the wind
  (3a). For a fortress or camp being freed (Available/Active), following its own mission is the
  game's normal path.
- **Saved:** the followed tale is player state that the game restores [guess]. Also
  **`+0x51F430`** (from `+0x51D1A0`) formats the save slot's description from the followed tale's
  title. A re-worded title would be written into the save's description string: harmless text,
  but it stays. Keep `hud` off for followed-title tbids, or accept it.
- **Never** request `t_act_*`, `t_trophy_*`, `t_game_complete` or `m_gp_kill_khan`. None of the
  approaches here requests a task. `TaskGraphGate.h kForbidden` refuses them anyway.

## 5. Ranking and the first build

| Rank | Approach | Why |
|---|---|---|
| 1 | **1a native alerts**: `PostMessage` + reserved tbids through `Find` | No save, no mission, one call; covers raids, which no mission can |
| 2 | **3a wind / tracked mark**: `SetFollowed(placeDest, 1)` | The game's own track; one setter; clear on end |
| 3 | **1b / 2a / 4 re-wording** (`hud`): the camp missions' title, description and objective tbids | Built scaffold; needs the tbids; mind the save description |
| 4 | 3b map colours (`map`) | Prior research, display only |
| - | 2b / 2c journal rows, 3d pins | Not possible, or saved and risky |

**First build (after one probe run):** `quests.txt banner`.

- **Control thread:** `quests::Native(kind, text)` queues `{kind, text}`; the text gets a reserved
  tbid in the `Find` table.
- **`OnImage`, gameplay with no menu up:** at most one queued item every 2 s goes to
  `PostMessage(kind, tbid, nullptr, -1)`.
  - Byte-checked: `+0x6EF210`'s first 22 bytes and `+0x6E5EF0`'s `cmp edx, 52h`.
  - Logged: `quests: native: kind 9 Alert "<text>" (tbid 0x...)`.
- **Callers:** `ShowAlert` / `ShowBanner` (raids, fortress_react, the book), alongside the headset
  banner until the probe run shows the native one in the headset.
- **Self-tests:** the tbid range, and that the queue drops the same text within 2 s.
- **Then `pin`:** `SetFollowed` on the tracked quest's place destination, restoring the game's
  followed list when the quest ends.

### Built (2026-12-15, `feat/quests-native`; untested in the headset)

- **`banner`** (shipped): `quests::ShowAlert` / `ShowBanner` queue a short line (QuestBook.h
  `NativeLine`, `NativeRaid*`, `NativeLevel`, `BannerOf`), give it a text id from the reserved range
  `0x47454E4B4F0000xx` (256 slots, answered by the `Find` detour) and, in play with no menu up, call
  `PostMessage(0x09 Alert, tbid, nullptr, -1)` on the game's thread, one every 2 s. Checked:
  `+0x6EF210` (40 bytes), `+0x6E5EF0` (`cmp edx, 52h; ja`), the release `+0x7E0560`. The item is
  kept with one reference and the last one dropped, as the game's Alert caller (`+0x90619B`) does.
  The headset banner is the fallback: code not this build's, the call failed, or 15 s waiting.
  `banner_tale` uses `0x44 MissionStart` for the probe run.
- **Fix after the headset (2026-12-15 14:44: "Town is stronghold (level 3)" stayed up and ran out
  of its box):** the HUD's queue holds a message item only **weakly**: `Enqueue` (`+0x6E6000`) puts
  the item in its slot through `+0x8427A0(item+0x10, &slot)`, the item's weak list (the base
  object: vtable, refcount `+0x8`, weak list `+0x10..+0x20`, `+0x7E03F0`). So an Alert is up
  exactly as long as someone holds a reference: the game's own caller (`+0x905BE0`) keeps one while
  its condition lasts and drops it (`add [rcx+8], -1; call +0x7E0560`) when it clears. We held ours
  until the next banner, so it never went. Now ours is dropped `kNativeHoldMs` (6 s) after it
  went up (logged: `quests: native: the game's item ... let go after ... ms`). The lines are short
  (`kNativeLineMost` 24: "Stronghold: Town (3)", "Fortified: Farmstead (2)", "Raid: Komatsu",
  "Held: Komatsu", "Fallen: Komatsu", "Freed: Farmstead"), the place shortened before the label.
- **`pin`** (shipped): only the quest the player **picked** on the war table's Tales page (never
  an automatic one). Its place's `CHeroDestination` (found by the territory id, as TerritoryGame's
  `IdOf`) gets the destination's own `SetFollowed(dest, 1)` (`+0x9665A0`, 27 bytes, the vtable slot and
  the virtual's jmp checked; until 2026-12-16 it was the waypoint's `+0x96E760`, see the correction above). The place is written to
  `tsushimavr_quests.ini` (`pinned=`) **before** the game is asked; it is let go
  (`SetFollowed(dest, 0)`, found again by id, never through an old pointer) when the quest ends,
  another is picked, `no_pin` / `off`, and on the first play after a load if the save kept it. A
  place the player already followed is never recorded or unfollowed. Every 10 s ours is checked to
  be still followed; if the player or the game unfollowed it, it is left alone. Not covered: a save
  made while pinned, then the mod uninstalled (the game's own map track replaces it).

## 6. The probe (built here, `quests.txt probe`, find-only)

Added to `QuestsGame.cpp` (dev word; nothing replaced, nothing written):

- **The HUD's enqueue:** a detour on `Enqueue(queue, item)` `+0x6E6000` (16 bytes checked) logs
  each new {kind, text id} once:

  ```
  quests: message: kind 68 MissionStart, text 0x... (screen up: ...)
  ```

  The text itself is the existing `quests: text 0x... = "..."` line from the `Find` probe. The
  10 s line adds `N HUD messages enqueued, N kinds and texts seen`.
- **The followed tale and list**, every 10 s on the game's thread, one line when either changes
  (`+0xBF7A40` and `+0x9650F0` checked):

  ```
  quests: probe: the followed tale 0x... (task N, kind N, title text 0x..., display flags 0x..);
  N followed waypoint(s): 0x... (vtable +0x...)
  ```

**The owner's run (flat or VR, the mod's save; the save folder is backed up as usual).** Put
`probe` in `quests.txt`, then:

1. ride to a Mongol camp and let the game make its mission Active;
2. open the journal, track the camp, close it;
3. on the map, track a location (a village), then untrack it;
4. free the camp;
5. wait for a raid warning (`raids.txt test`);
6. place a map pin and remove it.

**Out of it:**

- the kinds and tbids of the camp's notices, the objective line, the "liberated" texts and the
  discover headers;
- the followed-tale pointer, kind and title for 2;
- the followed list's objects (a destination's vtable) for 3, and whether the wind turned;
- after a save and reload, whether 3's destination is still followed.

## Method

- **The exe:** a read-only copy in the scratch folder; pefile and capstone.
  - Rip-relative and `E8`/`E9` call indexes over `.text`; `.pdata` for function starts (chained
    unwind followed).
  - The registrar `+0xE7070..+0x32ADF1` replayed (5,723 names).
  - Enum names from the name parser `+0x817360`'s tables; mission kinds at `+0x17C00B0`; the
    banner allow tables at `+0x1141558` / `+0x1141580` read as bytes.
- **The logs:** 2026-12-14/15, read only. No `quests: text` lines yet, so the probe has not run.
- Nothing was run in the game.

## Sources

- Tales, tracking and the guiding wind as players see them:
  - Ghost of Tsushima, <https://en.wikipedia.org/wiki/Ghost_of_Tsushima> (the guiding wind
    replaces a waypoint marker; the player sets the target on the map).
  - The tale categories (main, side, mythic): <https://guides4gamers.com/ghost-of-tsushima/poi/main-tales/>.
- Earlier research: [QUEST-ACTS-RESEARCH.md](QUEST-ACTS-RESEARCH.md),
  [CRUNCH-OCCUPATION-RESEARCH.md](CRUNCH-OCCUPATION-RESEARCH.md), [GAME-MENU.md](GAME-MENU.md),
  [MAIN-MENU.md](MAIN-MENU.md), [FLOATING-UI.md](FLOATING-UI.md).
