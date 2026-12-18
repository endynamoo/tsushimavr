# The tales bridge: the game's own tales and our Tales (research and first build, 2026-12-18)

> **Status:** research and a build on `feat/tales-bridge`, all shipped with `quests.txt` (`on
> no_banner pin tales_follow`): `tales` (read only), `tales_follow` (the picked camp followed as
> the game's own tale) and `hide_game_tales` (the game's main, side and mythic tales off its
> journal, display only). Untested in the game.

**The owner (2026-12-18):** "We need to dig through to see how we can control the in game tales
system and hook it to our tale system."

Tags: **[static]** a read-only copy of `GhostOfTsushima.exe` (v1053.9.1110.1020, 29,413,840 bytes;
pefile + capstone), **[live]** our logs (bouts 369-378), **[guess]** inferred. Addresses are offsets
from the module base. Builds on [QUESTS-GAME-UI-RESEARCH.md](QUESTS-GAME-UI-RESEARCH.md) (banners,
journal rows, the pin), [QUEST-ACTS-RESEARCH.md](QUEST-ACTS-RESEARCH.md) (the task graph, our book)
and [STORY-STAMP.md](STORY-STAMP.md). Clean room: no other mod's code.

## Short answer

- **A tale is a mission node in the task graph.** The game has no separate "tale" list: the
  journal, the HUD's objective line, the guiding wind and the banners all read the same nodes and
  their states [static, high].
- **The one door for "tracking" is `SetFollowedMission(graph, node, 1, 1)` `+0x6D68D0`.** The
  journal's track, the map's, and the missions' own scripts all call it with exactly those
  arguments; `(graph, 0, 1, 1)` lets go. It writes `graph+0x108`, follows the tale's step
  waypoints (the wind) and puts the objective line up [static, high]. Its third argument also
  clears the map's own tracked marker through `+0x96EE70` [medium on that meaning].
- **Our camp tales ARE game tales; towns may have none.** A place's liberation mission is its
  location's Occupied-kind slot (the node the fortress code re-occupies, `FortressGame.cpp
  ReadPlaces`). The game lets camps (Warcamp, Farmstead, Roadblock) be followed, so "our Tale
  tracked as the game's own" is one call of the game's own function: no new rows, no raw writes.
  - **Fixed 2026-12-18 (live 09:55:29, "not in the graph"):** the pick was a Town
    (`0x26691D0AC6151C5F`) whose location has no occupation missions at all (`occupied=none`,
    `occupation_dump_280.log`); its place id is its label. `TalesBridge.h MapPlace` now goes
    place -> location -> Occupied slot, and logs each place once: a camp's tale (followed), no
    liberation mission (the pin only), a story mission (`m_gp_*`: the story hide's, never
    followed), or another kind (not ours).
- **Raids can't be followed.** A raided village's mission is Complete, and the game refuses it.
  Raids keep the pin (the destination's own setter, shipped) [static, high].
- **New journal rows can't be made** (fixed data). Rows can be re-worded through the `Find` text
  detour, or hidden by a display-only hook on `CanShowInJournal`.

## 1. How the game's tales work

| Piece | Where | What [static unless said] |
|---|---|---|
| The graph | `+0x33C9CF0` | Nodes by slot `[+0x38]`, states by slot `[+0x40]` (0x90 each), slot count `+0x52` (u16), readiness `+0x100` (2 = up), **followed tale `+0x108`** |
| A tale (mission node) | `nodes[slot]` | `+0x0` id, `+0x8` type (0 = mission), `+0xA` its state slot, `+0x40` kind (MSNK, `Fortress.h MissionKindName`), `+0x48` title text id, `+0x60` display flags |
| Its state | `states[slot]` | `+0x54` 0 Unavailable, 1 Locked, 2 Available, 3 Active, 4 Complete; `+0x58` flags and `+0x5D` "known" (the journal's); `+0x48` the runtime mission object, whose `+0x188` points back at the node (`+0x6CD5D0`, `+0x756FD0`) |
| Kinds the player sees | MSNK | Gold* = main, Silver* = side, LegendaryItem = mythic, Warcamp/Farmstead/Roadblock = camps, Memory = flashbacks; the rest (Ambient, Collectible*, Systemic*, Shrine, ...) are activities |
| Journal list | screen 34 | `CanShowInJournal(graph, node)` `+0x6C3CC0` (pure): not `HideJournalEntry` (flag 8); a mythic always; never Unavailable; else known byte or flags `0x18` |
| Track (follow) | `+0x6D68D0` | Refuses a kind above 0x21 or not in the table `+0x1141558`, or a tale not Available/Active (unless the current story tale). Followable: every Gold*, Silver* (not HutBuilder), Legends, LegendaryItem, **Warcamp, Farmstead, Roadblock**, CollectibleGroup, Test, Memory |
| Can it be tracked? | `CanFollow(graph, node)` `+0x6C3D00` (pure) | Not `HideObjectives` (0x10); camps also need their camp record in state 2 (`+0x6CD5D0` → `+0x756FD0`); flags `0x10` and Available/Active |
| Objective line and marker | the followed tale's steps | `OBJECTIVE_TEXT` / `APPROACH_` / `RETURN_TO_` (text ids) drawn by `+0x6DBB60`; its step waypoints made followed by `+0x8C75C0` (the wind) |
| Start banner | `+0x6D9DB0`, kind `0x44 MissionStart` | Main, side, mythic, Memory only; **camps never** (their row in `+0x1141580` is -1) |
| Unfollowed tale moved on | kind `0x2B UnfollowedMissionUpdate` | Only for a tale in the journal |
| Complete | screen 83 `RewardCelebration` | The reward card; `progression.txt` closes it at once [live: bout 377 13:13:52] |
| Failed | screen 77 `MissionFail` (+ warnings `0x08 MissionFailWarn`) | The same screen as a death [live: bout 377 13:14:20, "spirit: Jin DIED", then screen 77] |
| State changes | `+0x6BD920` → `+0x6C7E60` / `+0x6C8B90` | One path for a played change and a requested one; the requests go through `TaskGraphGate` (`+0x6C2520`) |

What the player gets when a tale is followed: the HUD objective line, the journal's tick, the
guiding wind to its current step, the save slot's description (`+0x51F430` reads the followed
title) [static, high].

## 2. What we can read (no risk)

Everything above: each mission node, its kind, title and state, whether the journal lists it,
and the followed tale. The read side needs no hook: `GraphNow` / `ReadTale` in `QuestsGame.cpp`,
1024 slots an image (one pass every 10 s, no frame hitch). Titles come from the game's own
text lookup (`Find(+0x149BE08, id)`, the original, as `GetText` calls it at `+0x4F1F84`).

## 3. What we can drive, and how

| Drive | Through | Saved? | Risk | State |
|---|---|---|---|---|
| Track our picked fortress tale as the game's own | `SetFollowedMission(graph, node, 1, 1)` `+0x6D68D0`, after `CanFollow` `+0x6C3D00` | The followed tale, as the player's own track is [guess: high] | Low-medium: the game's own call with its callers' arguments; the guard below | **Built: `tales_follow` (dev)** |
| Let ours go | `SetFollowedMission(graph, 0, 1, 1)`, only while ours is still the followed one (as `+0x755630`) | as above | Low | Built |
| The player's track of a camp becomes our pick | Read `graph+0x108` | Our ini only | None to the game | **Built: `tales`** |
| Our words on the followed camp's objective line | The `Find` detour (built, `hud` scaffold) on the node's title `+0x48` and its steps' objective ids | No | Low; a camp kind's texts may be shared, and the save slot's description takes the title | Next |
| Hide the game's own tales in the journal | A display-only detour on `CanShowInJournal` `+0x6C3CC0` ("no" for main, side and mythic kinds) | No | Low-medium (the journal and its map mark `+0x98314B`; banners, givers and map icons stay) | **Built: `hide_game_tales`, shipped** |
| Turn the game's tales off for real | Their tasks Unavailable (story stamp) | **Yes**, runs their rules | High | Not advised; story agent's |
| A tale banner for our tales | `PostMessage(0x44, ...)` (built: `banner_tale`) | No | Low | Shipped off (owner 12-16: our ink banners) |

**Never:** a raw write to `graph+0x108`, a node, its flags or a state (the pin crash of 12-16 was
a wrong setter on the wrong object). Every write here is the game's own function, byte-checked,
called on the game's thread in play with no menu up, inside `__try`.

**The guard before a follow** (`TalesBridge.h GuardFollow`, each refusal one log line): the node
is in the last pass and is still the node at its own slot; type 0; its runtime mission's `+0x188`
points back at it; a camp's kind; Available or Active; the game's `CanFollow` says yes. Then the
call, then `graph+0x108` read back. Refused: looked at again every 30 s or on a new pick. A failed
call: never again until a new pick.

**Ours is never forced back** (`PlanFollow`): if the player tracks another tale, or ours ends, ours
is forgotten (`Lost`). A tale the player tracked is taken over only by a new pick on the war table.
A load forgets ours. The picked camp found followed already (a save that kept it, or the
player's own track, which `tales` makes the pick) is ours from then on (`Adopt`).

## 4. The bridge plan

1. **`tales` (built, ships on):** the census of the game's tales (by kind and state, how many in the
   journal), each move of a main, side, mythic or camp tale, the game's followed tale, and the
   player's track of one of our camps adopted as our pick (the pin follows it). With `probe`: every
   tale the journal lists, with its title, once a load.
2. **`tales_follow` (built, shipped):** the war table's fortress pick is followed as the game's own
   tale.
3. **`hud` on the followed camp:** our quest's words on its title and objective ids through the
   `Find` detour; `probe` names the step ids. Mind the shared ids and the save slot description.
4. **The game's tales in our book:** a read-only "game tale" kind in the Tales page (the census's
   tales), so one journal shows both.
5. **`hide_game_tales` (built, shipped):** the game's main, side and mythic tales off its journal.
6. **The complete card:** stays closed (`progression.txt`), the owner's decision.

## 5. The owner's decisions (2026-12-18: "1) For now yes but we will bring it back. 2 yes 3 closed")

1. **Hide the game's own side tales** (and the main and mythic ones), for now: `hide_game_tales`,
   with `on`; `show_game_tales` brings them back.
   - **How, and why this way:** a display-only detour on `CanShowInJournal` `+0x6C3CC0`. It
     answers "no" for the kinds `TalesBridge.h HideFromJournal` names (Gold*, Silver*,
     LegendaryItem, Memory); the camps, Legends and activities are answered as the game does.
   - Not the story hide's display flags (`StoryHide.h`: it writes byte `+0x60` of the 51 `m_gp_*`
     nodes). Writing the same byte on ~100 more nodes would be a second writer of game data, with
     a put-back to keep right across loads. A detour writes nothing, needs nothing restored, and
     `show_game_tales` is the game's own journal at once. Never the graph's states (saved, runs
     rules).
   - What it does not do: the hidden tales' start banners, their givers and their own map icons
     stay (a tale started at a giver still plays, its objective line too). The flag 8 test
     inside the function still runs first, so the story hide's nodes stay hidden either way.
   - `CanShowInJournal`'s callers: the journal script's `CAN_SHOW_IN_JOURNAL` (`+0xBF73CB`) and
     `+0x98314B` (a mission's journal mark, map side) [static, high]. Its 16 first bytes are
     checked before the hook.
2. **`tales_follow` shipped on** (`on no_banner pin tales_follow`; the old texts migrate through
   `ShippedHistory.h`).
3. **The reward card for our camp tales stays closed** (`progression.txt`, as now).

## 6. The headset test, and the lines to look for

`quests.txt`: the shipped `on no_banner pin tales_follow` (add `probe` for the full journal list).

0. In play: `quests: tales: the journal's CanShowInJournal (+0x6C3CC0) checked and hooked ...` and
   `quests: tales: hide_game_tales: ...`. Open the game's journal: no side tales; after it,
   `quests: tales: the journal asked about N listed tales so far, N of them the game's own kept off`.

1. Load the save; in play: `quests: tales: the task graph's mission nodes (+0x6CD5D0) checked ...`,
   `quests: tales: the game's tales: main N available, ...` and
   `quests: tales: the game's followed tale (as loaded): ...`.
2. War table, Tales: pick a dug-in camp: `quests: tales: place 0x... (Farmstead) -> its liberation
   mission 0x... (Farmstead, ...): its camp's tale: followable`, then
   `quests: tales: the picked camp's tale ... followed as the game's own` (or `NOT followed: <why>`).
   A town with no tale: `place 0x... (Town) -> no liberation mission in the game ...` (pin only).
   Look: the objective line, the journal's tick, the wind.
3. Track another tale in the game's journal: `... is no longer the game's followed tale ...:
   forgotten`. Track the camp in the game's journal: `quests: tales: the game's track of ... adopted`.
4. Free the camp: `quests: tales: the game's camp tale ... Active -> Complete`.

## Sources

- Tales, the journal and the guiding wind as players see them:
  <https://en.wikipedia.org/wiki/Ghost_of_Tsushima>,
  <https://guides4gamers.com/ghost-of-tsushima/poi/main-tales/>.
- Earlier research: the documents linked at the top.
