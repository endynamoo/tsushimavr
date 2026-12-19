# The story stamp: a new game in our world (research and design, 2026-12-09)

> **Status (2026-12-10):** Research and design; the spirit start built from it is ✅ in the README. The rest is open.

Branch `research/story-stamp`, from `test/rolling-24` (df1315f). Target: the beta, Fri 2026-12-18.
Part of the Big Crunch ([BIG-CRUNCH-0.2.md](BIG-CRUNCH-0.2.md)).

**The owner's direction (2026-12-09):** the seamless boot is always on. The first launch boots
into our hub, the VR main menu (`docs/VR-MAIN-MENU.md` on `research/vr-main-menu`). From there a
new game skips the intro, stamps out **all** the story missions, and the player loads into **our**
world, not the game's. Additions the same day:

- **Every location is enemy territory.** Take out the friendly NPCs, the shops and the merchants
  too.
- **The player starts where Jin woke up after the Khan threw him off Castle Kaneda's bridge.**
  From there the whole island is overrun. In the lore, Jin died on that bridge: the player is not
  Jin.
- **The player starts unarmed.** No katana, tanto, bow, gadgets or armour. The first kill is
  with bare hands (the mod's hand-to-hand). The player then takes that enemy's weapon (the enemy
  weapon pickup) and armour. The player's own katana and armour are hidden in the world, to be
  found after a few hours of play.

Tags:

- **[live]**: read from the owner's game this week, from the 28 task dumps
  `systemic_tasks_1..28.csv` (2026-12-07 to 12-09, all from one save).
- **[static]**: read from the player's own install, read only. This covers the exe, the earlier
  notes' addresses, and the unpacked package `game.sprig.xpps` in `C:\Apps\_tools\got_misc`.
- **[guess]**: inferred.

No game data is in this repo. The task and mission names below are identifiers, cited as facts,
as the other notes cite `m_lm_menu`. The tool that names a dump's ids reads the player's own
package and is not committed (see "Method").

## Short answer

1. **The story is the task graph, and it has names.** The package `game.sprig.xpps` holds a
   table of `(task id, name)` for all 11,222 tasks and missions. Every id in the owner's dumps
   resolves to a name. So the story missions (`m_gp_*`, 51 on Tsushima and 16 on Iki), the acts
   (`t_act_2_*` .. `t_act_4_*`), the technique and gadget unlocks (`huptask_*`), the gear
   (`guptask_*`), the trainers (`t_train_*`), the map discoveries (`herodest_discovery_*`) and
   Iki's gate (`t_iki_*`) are all known by name and id [live + static].
2. **The prologue, in the data's order** (the cutscene packages' names agree):
   - `m_gp_invasion`, then `m_gp_invasion_2`: Komoda beach. Jin wakes among the dead.
   - `m_gp_occupation`: he wakes on a ridge and gets his armour and katana back in a held village.
   - `m_gp_escape`: Yuna, the stables, the horse is picked, the map.
   - `m_gp_assault`: Castle Kaneda, the bridge, the Khan. It ends with `t_polycut_broken`, the
     throw from the bridge.
   - **`m_gp_storm`: `t_polycut_5_washed_ashore`**, the shore where he wakes after the fall. Then
     the wind, Yuna again, the whistle and the horse, the storm's release, and
     `t_warp_to_pampas_field` + `t_hero_script_ride_into_field`: the open world begins.

   **The owner's spawn is the start of `m_gp_storm`**, after the throw from the bridge.
3. **Recommended path (beta): a plain new game in the mod's save, with no story run.** After the
   graph is up, stamp it:
   - **Complete** (request state 2) the prologue's missions, through `m_gp_storm`, plus the open
     world's gates. This is the tester loadout's own request `+0x6C2520`.
   - **Never make** the rest of `m_gp_*` available.
   - **Put Jin at the washed-ashore spot.** The probe below records its coordinates.

   Plan for each stamp to be checked in a live run before it ships. **The beta's safe fallback:** a
   plain new game in the mod's save, the cutscene skip on, and the story left as it is.
4. **Probe built:** `story.txt` with `probe`, read only. It runs at the title, through a new game
   and the whole prologue, and it logs every task's change with where Jin stood. One play of the
   prologue gives:
   - the stamp's exact list of task changes;
   - the washed-ashore coordinates;
   - what unlocks when.
5. **The probe run is done** (2026-12-09, bout 247). The spawn is `(60334, -266742, -453)`, the
   armour is `t_fade_out_and_equip_armor` and the katana is `t_inside_armory_collect_katana`.
   Stamp A is about 270 requests. The 8 prologue missions take 72.5 min flat, 33 of them in
   cutscenes. See "From the 2026-12-09 flat run".

## 1. How the story is built at runtime

### The task graph [static, CRUNCH-START-RESEARCH and CRUNCH-OCCUPATION-RESEARCH; live layout]

- **The graph:** one `CTaskGraph` at `+0x33C9CF0`. It holds tasks by word (`[+0x28]`, count
  `+0x50`), running rows by word (`[+0x30]`, 0x30 each, state at `+0x20`), nodes by slot (`[+0x38]`,
  type byte `+8`, 0 for a mission, parent `+0xC`), states by slot (`[+0x40]`, 0x90 each, `+0x54`)
  and its readiness at `+0x100`. A task: `+0` id, `+8` word, `+0xA` slot.
- **Two states:**
  - The graph's: **0 Unavailable, 1 Locked, 2 Available, 3 Active, 4 Complete.**
  - The running row's: 0 none, 1 active, 2 complete. Loose tasks (no slot: trophies, cosmetics,
    the upgrade tasks) have only this one.
- **The request:** `+0x6C2520(graph, runtime task, state, 1, flag)` queues a change. Its `state`
  is a request code (1 available, 2 complete), not the graph's 0..4.
  - It checks only the readiness, the lock byte (skipped in this build: `[+0x3496740] == 3`,
    [live]) and a content gate `+0x6C4450`.
  - `+0x6C5B80(graph)` runs the queue.
  - **Use the runtime task `[[+0x33C9D18] + word*8]`, not the node** (the 2026-12-08 correction in
    CRUNCH-OCCUPATION-RESEARCH).
  - The game saves the result as ordinary progress (`CTaskGraphSnapshotComp`).
- **A mission's rules run on its state changes:** `ADD_OBJECT_ON_*` / `REMOVE_OBJECT_ON_*`,
  `GIVE_GEAR_ON_*`, `ENABLE_HERO_ABILITY_ON_*`, `PUSH/POP_MISSION_LOCK_ON_*`,
  `ENABLE_LOANER_HORSE_ON_COMPLETE`, `UNLOCK_TROPHY_ON_*`, `AUTO_COMPLETE_IF_*` and others.
  Whether a queued change runs them, or only sets the state, is **the main unknown** (CRUNCH-START
  "Unknowns" 2). The probe's write test settles it.
- **What starts each part:** the graph itself. There is no "act" variable [static]. The data's
  acts are tasks [live], in loose groups:
  - `t_act_2_start`, `t_act_2_recruit_*`, `t_act_2_enter_kaneda`, `t_act_2_storm_kaneda`,
    `t_act_2_end`;
  - `t_act_3_start` .. `t_act_3_end`;
  - `t_act_4_start` .. `t_act_4_end`;
  - `t_act_iki_*`;
  - the load screens `t_game_story_load_screen_01..04`.

  The data's act 2 is the game's Act 1 (Izuhara), act 3 is Toyotama and act 4 is Kamiagata. The
  prologue has no act task. Missions start through `PREV_TASKS` / `REQUIRE_RULE` links that the
  dump cannot see.
- **The intro's "played" flag:** `INTRO_PLAYED_SAVE_TASK` on the hero's data (`+0xA40`), a task
  path [static].
- **Roots:** `t_root_single_player` (complete), `t_root_legends_mode`, `t_root_replay`, and
  `t_root_legends_mode_*_missions` [live].

### What the owner's save shows [live: dumps 1..28, one save, mid Act 1]

| What | Count / state |
|---|---|
| Task words / distinct ids | 14,207 rows, 10,059 ids (the same id can sit at several words) |
| Missions | 972 (by prefix: `m_sm` 174 systemic, `m_am` 159, `m_sp` 73, `m_rb` 70, `m_ih` 57, `m_ec` 56, **`m_gp` 51 story**, `m_fx` 49, `m_bp` 43, `m_lm` 34 Legends, `m_wc` 18 warcamps, `m_li` 16 liberations, ...) |
| Prologue missions | `invasion`, `invasion_2`, `occupation`, `omi_training`, `escape`, `assault`, `storm`: all **Complete** |
| Act 1 (Izuhara) | `funeral`, `yuna_backstab`, `ishikawa_intro`, `masako_intro`, `rescue_taka`, `clear_komatsu`, `hook`, `meet_ryuzo`, `stray_dogs`: Complete. `rescue_shimura`: **Available** (the act's end). `t_act_2_end`: none |
| Acts 3, 4, Iki | All `m_gp_*` Unavailable. `t_act_3_*`, `t_act_4_*`, `t_iki_unlock`, `t_act_iki_start`: none |
| Iki entitlement | `t_iki_acquired_entitlement`, `t_iki_acquired`, `t_iki_acquired_ps5`: **complete** (the DLC is owned and marked). `t_iki_unlock`: none |
| Region guidance | `t_game_story_izuhara_guidance`: complete |
| Gadgets | `t_unlock_ninja_tools` complete. `huptask_throwing_dagger_unlock`, `fire_bomb_unlock`, `smoke_bomb_unlock`, `sticky_bomb_unlock`, `windchime_unlock` complete. Upgrades active |
| Stances | `huptask_stone_stance`, `water_stance`, `wind_stance`, `moon_stance` complete |
| Techniques | `huptask_*` (melee_reversal, roll, assassination_unlock, focus_unlock, heal_unlock, standoff, dash_attack, ...), each row complete, active or none |
| Horse | `cosmetic_*_horse_default` complete (`t_heroscript_horse`'s complete row is `m_am_dogar`'s, not the prologue's). The horse pick is in `m_gp_escape` (`t_pick_horse`, `t_picked_*_horse`) |
| Health / resolve | `t_hero_maximum_health_NN_alt`, `t_hero_maximum_meter_NN` (rows complete up to 03) |
| Between dumps | Only 1 to 3 tasks changed from dump to dump (a collectible's tasks; a gift shrine). The graph is stable across loads of one save |

### Region and act gates

- **Izuhara, Toyotama, Kamiagata** have no region lock variable [static]. They are gated by the
  act tasks and their missions' `MISSION_BOUNDARY`, `PUSH_MISSION_LOCK_ON_*` and fog. The fog has
  its own natives: `ERASE_FOG_OF_WAR_FOR_WORLD_AT` `+0xCF2C40`, `..._WITHIN_REGION` `+0xD00190`,
  `RESET_FOG_OF_WAR_FOR_WORLD` `+0xCED230` (CRUNCH-START).
  - The game does not fence the north: it is open to ride into during Act 1, only fogged and
    harder.
  - [guess, from the names] Completing `t_act_3_start` / `t_act_4_start` (the act tasks, **not**
    the missions) may lift the act's soft gates.
- **Iki** is gated by `t_iki_unlock` and `t_act_iki_start`; `t_iki_intro_lock_fast_travel` and
  `t_iki_intro_disable_summon_hero_horse` act inside the Iki intro. Getting to Iki is a story
  boat ride (`m_gp_iki_onboard`). **Iki is out of the beta.** Leave every `t_iki_*` and
  `m_gp_iki_*` alone (and the `m_*_iki_*` content); the entitlement stays as the game has it.
- **The ending, NG+ and trophies:** never complete `t_game_complete`, `m_gp_kill_khan`,
  `m_gp_ngp_*`, `t_mix_new_game_plus` or `t_trophy_*`. Completing them would unlock NG+ and
  trophies on the player's account.

## 2. Ways to start a new game in our world

### (a) New game, then stamp the graph [recommended]

1. A new game in the mod's save (see section 5, "The save").
2. Once the graph is up (readiness 2) and the hero exists, request **complete (2)** for the
   **prologue set**: every task of `m_gp_invasion`, `invasion_2`, `occupation`, `omi_training`,
   `escape`, `assault`, and `storm` up to the shore. Do it the tester loadout's way: the runtime
   task, `+0x6C2520(graph, task, 2, 1, 0)`, then `+0x6C5B80`. This happens on the game's thread
   (the camera hook), with the realm or the black quad still up.
3. **Don't complete the Act 1 story missions.** They hold the friendly people (Yuna, Taka,
   Kenji, Ishikawa, Masako...) and their `ADD_OBJECT_ON_COMPLETE` adds people and shops. Leave
   them Unavailable. If one became Available when the prologue completed, it is the story's next
   step (`m_gp_funeral` / `m_gp_yuna_backstab`, [guess]). The stamp then:
   - requests it back to unavailable (state 0, which the request accepts: CRUNCH-OCCUPATION 5);
   - or, if that soft-locks, hides its marker and givers (b).
4. Grant what the story would have given. See the unlock list in section 3.
5. Put Jin at the spawn (section 3, "Spawn"), with Sunshine's daytime, and have the game save
   (`AutoSaveGameState` `+0xD08F40` [static]).

**Why this way:**

- It is the developers' own path (tester loadouts, `ENSURE_TASK_COMPLETE`).
- The game saves it.
- Nothing half-run is left: a completed mission pops its locks and takes its objects.

**Risks:**

- **The rules may not run** on a queued change (unknown 2). Then rewards, objects and locks stay,
  and the mod must give the unlocks itself (the tester loadout's item and gear pass `+0x9712E0`)
  and pop locks.
- **A soft-lock:** a mission left Available with a pushed lock (`PUSH_MISSION_LOCK_ON_AVAILABLE`)
  can block fast travel or the horse. The probe's write test on `m_gp_storm` shows it.
- **`AUTO_COMPLETE_IF_*` and `REQUIRE_RULE`s** may complete or reopen tasks on their own. The
  probe logs every change, so that shows.
- **A new graph after a load:** the stamp runs once per mod save. The mod marks the save as
  stamped in its own file (see "The save").

### (b) Suppress the story's givers and markers (with (a), not alone)

- **Never make the story available:** the stamp keeps `m_gp_*` of acts 2 to 4 at 0. A mission that
  is never available shows no marker, spawns no giver (`ADD_OBJECT_ON_AVAILABLE`) and starts no
  script.
- **Criers and rumours** (`MISSION_CRIER_COMPONENT`, `CMissionCrierManager`, `t_crier_*`,
  `t_gossip_*` 212 tasks) offer side tales. Leaving the tales (`m_sp_*` 73, `m_bp_*` 43) unavailable
  silences them.
- **Backstop:** the add hook `+0x6984B0` (`src/debug/AllFoes.h`, read only today) can refuse a
  character whose mission is one we stamped out. This is risky for any mission still running: its
  objectives would wait forever for that character.
- **Not this:** stopping a mission's script (not found as a native, leaves the graph half done;
  rejected in CRUNCH-START and CUTSCENE-SKIP).

### (c) Start from a prepared save

- **Prepare once:** play (or stamp) a new game to the shore, and keep that save as the mod's
  template, copied into the mod's save at "Start fresh".
- The save is encrypted (CRUNCH-START 5): it cannot be made offline, only copied.
- **Risks:**
  - The save has the owner's Steam id in its folder; whether it is tied to the account inside
    is unknown.
  - Shipping a save made by the game is shipping game-made data. The project rule is no
    unshippable dependencies: features must work without game-derived files.
- **So (c) is a developer shortcut only** (a test slot to reload while building), not the
  shipped path.

## 3. What our world needs at the start

### Spawn: the shore after the bridge

- **Where:** the start of `m_gp_storm`, its cutscene `gp_storm_washed_ashore_a10`
  (`t_polycut_5_washed_ashore`) [static]. Below Castle Kaneda's bridge, on the Izuhara coast
  [guess from the story]. The mission then warps Jin to the pampas field
  (`t_warp_to_pampas_field`), the open world's first shot.
- **Its coordinates are not in any file we read.** The cutscene packages hold no plain world
  position we could find. **The probe records them:** in a play of the prologue, the lines for
  `m_gp_storm`'s first tasks (Available -> Active) carry Jin's place. The ids are in the owner's
  dumps; the names come from the package table.
- **How to put the player there:** no mod code moves Jin yet. The candidates:
  - `WarpToCheckpoint` `+0xD14910` with the mission's checkpoint (static only);
  - a fast-travel request (`TRY_FAST_TRAVEL` `+0xCEAC60` only answers yes or no);
  - **writing Jin's place while the black quad is up** (his transform, as the arrival move moves
    him), the way the mod already writes object transforms for taken weapons (`+0x150` and
    `TransformChanged` `+0x5930B0`).

  The last is the most in our hands. Do it while the realm hides the frame, then let the ground
  ray settle him.
- **Lore:** the player is not Jin. The look is a beta-later item (headwear and masks hide the face
  today: `HEADWEAR.md`). The names are ours.

### Unlocks to grant (the stamp's "give" list)

Request complete (2), or the item and gear pass where that is a better fit:

| Want | How | Note |
|---|---|---|
| Open world entered | Prologue set complete, through `m_gp_storm` | `t_hero_script_ride_into_field` is the story's last step into the world |
| The horse | `m_gp_escape`'s pick (`t_pick_horse` with one `t_picked_*_horse`), `cosmetic_saddle_horse_default`, `cosmetic_armor_horse_default` (complete from the new game); whistle `t_train_player_whistle` (`m_gp_storm`). Not `t_heroscript_horse`: that one is `m_am_dogar`'s (2026-12-09 run) | The pick sets which horse; choose one, complete only it |
| Map, fog | `m_gp_escape` ends with `t_polycut_map`; fog through the natives (`ERASE_FOG_OF_WAR_WITHIN_REGION` for Izuhara at first) | `herodest_discovery_*` (328) stay undiscovered: discovery is part of play |
| Stances | `huptask_stone_stance` first; water, wind and moon as rewards for taking regions | The beta can give all four |
| Techniques | `huptask_melee_reversal`, `roll`, `melee_dodge`, `dash_attack`, `sprint_attack`, `parry_arrow`, `heal_unlock`, `wounded_heal_unlock`, `standoff` | The base kit, as Act 1's start has it |
| Gadgets | `t_unlock_ninja_tools`, `huptask_throwing_dagger_unlock`, `smoke_bomb_unlock`, `sticky_bomb_unlock`, `fire_bomb_unlock` | The mod's gear slice holds gadgets in its own satchel too (`gear.txt`): pick one owner per gadget |
| Ghost tools | `huptask_assassination_unlock`, `focus_unlock` | `huptask_fear_unlock`, `horse_rush_unlock` later |
| Bow | `t_train_bow_acquired` and the bow item | With the unarmed start, the bow is found, not given |
| Health | `t_hero_maximum_health_01_alt` .. as rewards | Not at the start |
| Trainers | `t_train_*` complete | Silences the tutorials' pop-ups (VR jank) |
| Iki | nothing | Out of the beta |

The probe's prologue run shows which of these the prologue itself completes; the stamp only adds
what is missing.

### The unarmed start

- **How the prologue already does it [live names]:**
  - `m_gp_invasion` and `invasion_2` hand out `t_give_temp_gear_nosave` (temporary gear, not
    saved).
  - `m_gp_occupation` has `t_collect_armor`, `t_fade_out_and_equip_armor`,
    `t_inside_armory_collect_katana` and `t_polycut_sword_recovery`.
  - `m_gp_storm` starts with `t_hero_gear`.
  - `m_gp_funeral` has `t_give_funeral_gear`.

  So **the story gives gear by tasks**. A new game has no saved gear before `m_gp_occupation`
  gives it [guess, from "temp gear nosave"].
- **Two ways:**
  1. **Leave the gear tasks out:** complete the prologue set *except* `t_collect_armor`,
     `t_fade_out_and_equip_armor`, `t_inside_armory_collect_katana` and `m_gp_storm`'s
     `t_hero_gear`. Do it in a test slot first. The probe's prologue run shows exactly which task
     puts the katana and armour into the inventory (the gear lines change with them).
  2. **Take it away afterwards:** the tester loadout's `ENSURE_GEAR_UNEQUIPPED` /
     `ENSURE_GEAR_SLOT_UNEQUIPPED` and `ENSURE_ITEM_COUNT` (items at count 0), through
     `+0x9712E0`'s calls [static]. Unequipping is researched only by name. Removing the katana
     item is not researched at all.
- **Risks (the game assumes a katana):**
  - The mod's punch damage uses the katana's weapon object, so it works sheathed. A taken enemy
    sword's hits do the same (`Unarmed.h`, `WEAPON-SYSTEM.md`). With no katana in the inventory,
    that object may not exist. **Test first:** does Jin with no katana still have a weapon object
    (a hidden one)? If not, the punch needs its own damage path.
  - Draw and sheathe: LB draws. The arm guards already avoid LB (`ArmMayPressLB`). The game's
    draw with no katana is unknown.
  - The game's combat moves (stances, parry) are katana moves. Without one, the game may fall
    back to fists, or refuse. The bow and the gadgets are separate items.
  - **Safer variant for the beta:** keep the katana in the inventory but **hide it and lock its
    use** (the mod already draws its own blade models and intercepts LB). It "appears" when the
    stash is found. The game's data stays whole, and the experience is the same.
- **The first weapon:** the enemy weapon pickup (`enemy_weapons.txt take`, E3: katanas, sabers,
  elite swords; spears and shields are seen but not taken) after a hand-to-hand kill
  (`hand_to_hand.txt`).
  - Armour from the enemy: **not researched** (`research/armour` has no commits yet).
  - The armour is not on the enemy as an item. The likely way is to give the player a game armour
    piece (the gear natives) when he strips a body [guess].

### The hidden stash (katana and armour)

- **Our own pickup:** `GearGame.cpp`'s `AddGround(item, at, why)` puts a pickup at any position.
  - Today: the mod's own mesh, at most 12, 15 minutes, not saved.
  - For the stash: a fixed list of stash spots in the mod's file, re-added on each load until
    taken. "Taken" lives in the mod's save.
- **Placement:** a few hours in, "not deep": inside a cleared camp's walls (the first warcamp
  freed, for example), so freeing it reveals the stash. A marker after N camps (a rumour line)
  [design].
- **Taking it:** the mod un-hides the katana and unlocks its use (the safer variant), or gives the
  item back (`ENSURE_ITEM_COUNT`). Armour: equip it through `ENSURE_GEAR_EQUIPPED`.

### Every location enemy-held

What the game can flip [static + live, `Occupation.h`, `FORTRESS.md`, `CRUNCH-OCCUPATION-RESEARCH.md`]:

| Location kind | Its occupation mission | Can the mod make it held? |
|---|---|---|
| Farmstead (3), Roadblock (4), Warcamp (5) | Occupied-kind mission, kinds 21, 22, 20: **all 55 camps** | **Yes.** `crunch_occupy.txt` requests unfinished ones available (1). `fortress.txt reoccupy` puts freed ones back. Garrisons are the mission's rosters |
| Town (0), Castle (25) | Gold (story) or Silver (side tale) missions | **Not by occupation.** Their "occupied" is a story mission. Make them hostile by spawning (below) |
| Other locations (shrines, inns, hot springs...) | none (`OCCUPIED_STATE` -1) | Through spawns only |

**The steps for the build agent (fortress system), in order:**

1. On the stamped save, with `crunch_occupy` on:
   - request **available (1)** every camp's Occupied-kind task (`dest+0x1C8`, the runtime task).
     State 0/1 means never started, so these are fresh camps.
   - Leave the town and castle missions (MSNK Gold/Silver, the node's `+0x40`) alone.
2. **Freed camps go back** (`fortress.txt reoccupy`): a camp freed this session is re-occupied on
   a timer.
   - On the owner's save, 14 were reoccupiable.
   - The garrison's return is unproven: does the mission's roster respawn when it goes back
     to 1?
   - Try one camp in a throwaway slot first.
3. **Towns, villages and castles held:** the spawn system (`SpawnSystem.h`, factions Mongol and
   Oni) places garrisons at the town's place (`CHeroDestination` place, kind 0 / 25), plus the
   systemic pools (below). The mod's own "held" state lives in its save. Fallen members are put
   back out of Jin's view (overrun.txt `refill`). The map shows them held for drawing only: the
   marker refresh is told 1, `OCCUPIED_STATE` `+0x962080` itself is not hooked, so the scripts
   and fast travel see the game's value (overrun.txt `map`, [OVERRUN-MAP.md](OVERRUN-MAP.md)).
4. **Liberation is ours:**
   - A camp freed and held (FORTRESS "Hold") counts toward its zone.
   - A zone's town is freed when the mod's zone table says so.
   - Only then may the game's liberation rules add villagers and vendors back
     (`ADD_OBJECT_ON_COMPLETE`, `LiberatedHub` shops). Or never, if the world stays enemy-only.

### Friendly NPCs out

| Who | Where they come from | How to take them out | Risk |
|---|---|---|---|
| Story people (Yuna, Taka, Kenji, Ishikawa, Masako, Shimura...) | Story missions' `ADD_OBJECT_ON_*`, their rosters | Never make those missions available (a) | Low: nothing waits on them |
| Side-tale givers, criers, gossip | `m_sp_*`, `m_bp_*`, `t_crier_*`, `t_gossip_*`, the crier manager | Leave the tales unavailable | Low |
| Merchants and shops | Hub shops (`SHOPLOCK` MajorHub / MinorHub / LiberatedHub, `SHOPK` Swordsmith .. Ferryman), placed in the data; some added by missions | Hubs are data: hide by the add hook (backstop) or leave as ghosts. The trainers `t_train_shop_*` stay complete | Medium: a shop's person may be a roster member that a mission counts on |
| Villagers, refugees (ambient) | Systemic pools (`m_sm_*` 174), encounter kinds Japanese, JapaneseTertiary, JapaneseDead, RoninOnly..., sites TertiaryCampground, CrierRefugee, CrierPriest... | Set the friendly pools' cap to 0 (manager `[+0x34EEDA0]`, pool `+0x28`; the systemic dump reads them), or refuse those proxies' spawns at `+0x9FA9F0` | Medium: written only after a live read of the pools (the systemic dump, already run 28 times, has them) |
| Town crowds (settled villagers) | The town's own rosters and data objects | The add hook `+0x6984B0` refuses PedMale / PedFemale (archetype 14/15, flag 0x20000) **outside** a mission | High: a roster that counts its members can wait forever; refuse at MaySpawn `+0xB93120` (the roster asks first) rather than after |
| Allies in fights (samurai, ronin) | Systemic encounters (Japanese / Ronin), side 1 | Pools as above | Low |

**Rule:** remove at the source (never available, pool caps, MaySpawn), and use the add hook only
as a backstop. Freeing a live roster member crashed the AI in bout 241. Members are retired
through the game's "defeat member" `+0x9455A0` instead.

### Time and weather

`sunshine.txt` (`hour 12`, Clear at priority 50) at the spawn. The storm of `m_gp_storm` is the
story's; it is gone with the stamp.

## 4. Probe plan (read only; the owner runs it)

### Built: `story.txt` with `probe` (dev switch, off with no file)

- **What:** once a second, on the game's thread, in **every** world (the title too, through
  cutscenes and loads), it reads every task's id and its two states.
  - The first read of each graph is written whole to `story_tasks_N.csv`: the title's, a new
    game's, each load's.
  - Each later change is one line in `story_probe_N.log`, with the time, the world (title or
    world), Jin's place, the word, the id, the mission and `before -> after`.
  - More than 400 changes at once are written whole.
  - **Ctrl+F8** writes a snapshot.
- **Where:** `src/game/StoryProbe.h` (pure, `story_probe_selftest`) and `StoryProbeGame.cpp`. It
  reuses the systemic dump's pieces of the game's code (found first, logged; off if one is
  missing). It is off in safe mode and listed in the launcher's development switches. The
  uninstaller removes it and its files.
- **Naming the ids:** the files hold ids only. The package table names them, as section 1 did.

### The owner's run (flat window, a spare new-game slot; nothing is written to the game)

1. Put `story.txt` in the game folder with the word `probe`. Start from TsushimaVR.exe with
   `seamless_boot` off (the title must show).
2. At the title: wait 5 s. `story_tasks_1.csv` (the title's graph) appears.
3. **New Game** in a spare slot. The new game's graph is written whole.
4. **Play the prologue to the open world:** the beach, the ridge and village, the escape and the
   horse, Kaneda and the bridge, the shore, the wind, the pampas ride. The cutscene skip is fine
   (it fast-forwards; the tasks still change). Press **Ctrl+F8** at these moments:
   - on the shore after the fall, when control comes back;
   - in the pampas field;
   - with Jin's gear on screen (the inventory) before and after `m_gp_occupation`'s armoury.
5. Load the owner's mid-Act 1 save once (a load's graph). Quit.
6. Send `story_probe_*.log`, `story_tasks_*.csv` and `tsushimavr.log`.

**What it gives:**

- the stamp list (which tasks a played prologue completes, in order);
- **the shore's coordinates** (the `m_gp_storm` lines);
- which task gives the katana and armour;
- what is Available right after the prologue (the story's next step);
- the title's graph (what the seamless menu sees).

### Then one write test (throwaway slot, save folder backed up)

This is the stamp's first write: `story.txt stamp_test`, not built yet.

1. On a fresh new game, complete `m_gp_storm` alone.
2. Watch whether the game runs its rules: the horse given, the pampas warp, the locks.
3. Check whether it is still complete after a save and a load.

This settles "unknown 2" before the full stamp.

## 5. Build plan for the beta (Fri 12-18)

| Step | What | Days | Depends | Risk |
|---|---|---|---|---|
| 0 | **Done:** `story.txt probe` | - | - | None (read only) |
| 1 | The owner's probe run (above) and naming the ids offline | 0.5 + owner | 0 | None |
| 2 | The save: a new game into the mod's save. `feat/crunch-save` (`tsushimavr_saves\slot_<slot>.json`, the mod's state) plus the slot redirect on `feat/mod-save` (`TsushimaVR Save`; no commits yet). **Coordinate:** the stamp writes only into the mod's slot and marks it stamped in the mod's state | 1 | VR menu's New | Medium: Steam Cloud, the slot's name maker `+0x531060` |
| 3 | `stamp_test` (write test, one mission) | 0.5 + owner | 1 | Medium |
| 4 | **The stamp:** the prologue set complete, minus the gear tasks, the act 2+ story kept at 0, trainers complete, the give list; once per mod save | 1.5 | 1, 3 | **High:** soft-locks. Each step is logged; `story.txt` words turn parts off |
| 5 | Spawn at the shore (Jin's transform written under the black quad) and Sunshine | 1 | 1 (coordinates) | Medium |
| 6 | Friendly NPCs out: pool caps (systemic, read first), MaySpawn refusal of peds outside missions | 1.5 | systemic dump | Medium to high (rosters) |
| 7 | Enemy-held: `crunch_occupy` on the stamped save, `fortress reoccupy`, town garrisons by the spawn system | build agent | 4 | Medium (garrison respawn unproven) |
| 8 | Unarmed start (the katana hidden and locked), stash pickups | 1.5 | 4, gear slice | Medium: the katana's weapon object |

**The safe fallback (if 3 or 4 fails a live test):**

- A **plain new game in the mod's save**, with the cutscene skip (`cutscene_skip.txt`,
  fast-forward) and Intro Horde.
- The prologue plays as gameplay, and the open world opens the game's way.
- `crunch_occupy` and the fortress loop still run on it. Friendly NPCs stay.
- Nothing in the graph is written by the mod.

## From the 2026-12-09 flat run

**[live]**: the owner's flat probe run, bout 247, 2026-12-09 12:39 to 13:55 (`flat_mode.txt`, so
the mod was off and every cutscene played at full length). `story_probe_1.log` (1156 task
changes, each with the time and Jin's place), `story_tasks_1..22.csv` (22 whole graphs) and
`tsushimavr.log`. Names from the package table ("Method"); every id resolved. The run's second
0 is 12:39:45 (snapshot 1 at 37.6 s was written at 12:40:22). Places are world cm (x, y, z), z up.
Jin's place reads `(-75048, -688287, -163)` during every load: that is a holding spot, not a
place in the world.

### The spawn: the shore after the bridge

| When | Jin at | State |
|---|---|---|
| 3819.9 s (13:43:25) | `(57135, -255027, 4542)` | `t_fight_khan` complete, `t_polycut_broken` (the throw) starts |
| 3866.0 s | holding spot (load) | `m_gp_assault` Complete; `m_gp_funeral` (the flashback) Available |
| 4081.6 s (13:47:47) | holding spot (load) | `m_gp_funeral` Complete; **`m_gp_storm` Unavailable -> Active**: `t_start` complete, `t_hero_gear` and `t_polycut_5_washed_ashore` active. `m_am_suppress_systemics` Available (`t_intro` active) |
| 4089.6 s (snapshot 19) | **`(60431, -266588, -426)`** | the washed-ashore cutscene has put Jin on the shore |
| **4140.8 s (13:48:46)** | **`(60334, -266742, -453)`** | **Control returns.** `t_polycut_5_washed_ashore` complete; `t_cam_only_polycut_windicator` (4 s camera), `t_goto_near_deer` and `t_follow_wind_to_pos` active |
| 4146.8 s (snapshot 20) | `(60217, -266900, -451)` | Jin walking off; the wind leads up the slope to Yuna at `(48280, -279118, 1853)` |

- **The spawn point: `(60334, -266742, -453)`**, about 4.5 m below sea-level zero on the beach
  under Castle Kaneda: 120 m along the ground and 50 m below the spot where the Khan fight ended.
  The cutscene's own placement, `(60431, -266588, -426)`, is 1.8 m away. Either works. The ground
  ray settles Jin.
- **The facing is not logged.** The probe records only the place. Face him inland, toward the
  wind's first goal (`t_goto_near_deer`, reached at `(54338, -272755, 1119)`): that is roughly
  toward -x, -y [guess].
- **The task state at control:** `m_gp_storm` Active (graph state 3). Its rows are:
  - complete: `t_start`, `t_polycut_5_washed_ashore`;
  - active: `t_hero_gear` (it stays active until the mission completes), and the three wind
    tasks;
  - none: everything else.

  Every mission before it is Complete.

### The gear tasks (armour, katana, training)

| Gear | Task (mission, word) | Before | After | Time |
|---|---|---|---|---|
| Beach gear (temporary) | `t_give_temp_gear_nosave` (`m_gp_invasion` word 2554, `m_gp_invasion_2` word 6614) | none | active 417.5 s (after the knock-out), then none when each mission completes (838.1 s; 1135.4 s at the wake-up) | - |
| Start-of-game chest gear | `t_grant_chestintro_gear` (loose) | active from the new game | **none at the wake-up**, 1135.4 s | - |
| **Armour** | `t_lookat_armor` (6638) -> **`t_collect_armor` (6640)** -> **`t_fade_out_and_equip_armor` (6641)** | `t_collect_armor` none -> active 1424.4 s | `t_collect_armor` complete 1436.4 s; `t_fade_out_and_equip_armor` active 1436.4 s -> **complete 1501.5 s** (a 65 s fade). The owner's snapshot 4, "armour on", is 3 s later | 13:03:46 -> 13:04:46 |
| **Katana** | `t_inside_armory_check` (6707) -> **`t_inside_armory_collect_katana` (6708)** + **`t_polycut_sword_recovery` (6709)** | `t_inside_armory_collect_katana` none -> active at 2160.4 s, inside the armoury at `(-125750, -326144, 4123)`. Snapshot 5, "before the katana", 2170.4 s, has it active | **complete at 2247.5 s**, together with `t_polycut_sword_recovery` (none -> complete) and the whole of `m_gp_occupation`, during the load into the flashback. Nothing changed between 2162 s and 2247 s: the pickup and the 85 s sword-recovery cutscene are one step in the data | 13:15:45 -> 13:17:12 |
| Training (flashback) | `m_gp_omi_training` (6711..6728) | Available at 2247.5 s, Active at 2483.0 s | Complete at 2842.0 s. **No unlock task changed during it.** The loose `t_spear_train_complete` went active at 2842.0 s and complete at 2980.4 s | 13:21:08 -> 13:27:07 |
| Heal and standoff | `t_trainer_standoff` (6782, `m_gp_assault`) | none | complete 3474.9 s; at the same second **`huptask_heal_unlock`, `huptask_standoff`, `t_retrain_standoff` complete**, and `huptask_wounded_heal_unlock`, `huptask_standoff_streak_1` go active | 13:37:40 |
| Storm gear | `t_hero_gear` (6836, `m_gp_storm`) | none | active from 4081.6 s until the mission completes | - |
| Funeral clothes | `t_give_funeral_gear` (6821, `m_gp_funeral`) | none | active 3866.0 s -> none 4081.6 s | - |

So the armour is `t_fade_out_and_equip_armor` completing, and the katana is
`t_inside_armory_collect_katana` completing. Which game call moves the items is still unread:
the probe logs tasks only. For the unarmed start, the choice stands as in section 3 (leave these
two tasks out, or complete them and hide the katana).

### The prologue, in order (new game to the pampas field)

| # | Mission (slot, words) | Became Active | Completed | Wall time | Unlocks and notes |
|---|---|---|---|---|---|
| 0 | New game | - | graph at 69.7 s | - | At 70.7 s the new game sets its starting rows: **`huptask_stone_stance` complete**, the base upgrade rows (`guptask_*_upgrade_base` / `_1`, charms) complete or active, `huptask_stone_stab_combo_2` active. Already complete in a new game: `cosmetic_saddle_horse_default`, `cosmetic_armor_horse_default`, `t_game_story_izuhara_guidance` |
| 1 | `m_gp_invasion` (313, 2515..2577, 63 tasks) | from the new game | 838.1 s | 12.8 min | The Komoda beach battle. Loose `t_train_geo_political_conflict` complete at the end |
| 2 | `m_gp_invasion_2` (434, 6614..6624, 11) | 855.2 s | 1111.3 s | 5.0 min | All cutscenes, then a load |
| 3 | `m_gp_occupation` (435, 6625..6709, 85) | 1135.4 s, at the wake-up `(-103614, -340897, 5690)` | 2247.5 s | 18.5 min | Armour and katana (above). Loose `t_game_story_yuna` complete. **Also makes `m_am_ariake_temple` Available** (an ambient mission: temple life, criers, a storyteller; it stays Available in the owner's save) |
| 4 | `m_gp_omi_training` (436, 6711..6728, 18) | 2483.0 s | 2842.0 s | 9.9 min | Flashback at Omi `(-75000, 183000, 3734)`. No unlock |
| 5 | `m_gp_escape` (438, 6740..6774, 35) | 2842.0 s | 3335.4 s | 8.2 min | The armoury fight, the farmhouse, the stables, **the horse pick** (`t_pick_horse` -> one `t_picked_*_horse`, here black; the other four end Complete/none). `t_polycut_map` and `t_complete` were never seen active: they completed with the mission at the load |
| 6 | `m_gp_assault` (439, 6776..6813, 38) | 3335.4 s (straight to Active, no Available step) | 3866.0 s | 8.8 min | Castle Kaneda. **Heal, standoff** (above). Ends with `t_polycut_broken` |
| 7 | `m_gp_funeral` (440, 6820..6834, 15) | Available 3866.0 s, Active 3912.2 s | 3984.4 s (the cutscene and load run to 4081.6 s) | 3.6 min | The father's funeral, a flashback between the throw and the shore |
| 8 | `m_gp_storm` (441, 6835..6855, 21) | 4081.6 s | not in the run (it completes after the pampas ride) | 5.6 min to the pampas field | The shore, the wind, Yuna, the whistle (`t_train_player_whistle` complete 4308.2 s), `t_polycut_yuna_forming_plan`, then **`t_horse_common_mods`, `t_polycut_storm_release`, `t_warp_to_pampas_field` complete together at 4370.4 s** (Jin at `(-59441, -389203, 9438)`), `t_hero_script_ride_into_field` active. Snapshot 21 at `(-48145, -404623, 6671)` |
| 8b | `m_am_suppress_systemics` (442, 6856..6861, 6) | Available 4081.6 s, Active 4403.5 s (on the ride) | in the save: Complete | - | The game's own switch that holds the open world's systemic encounters back during the storm [guess, from its tasks: `t_intro`, `t_storm_is_done`, `t_player_has_died`, `t_timeout`, `t_player_leaves_area`, `t_systemics_are_go`] |

- **The probe saw one failure and retry:** at 3074.7 s in `m_gp_escape`, the farmhouse fight
  (`t_defeat_2nd_enc_help_baby`) went back to `t_synch_pre_first_encounter`. Jin was back at that
  checkpoint, `(-124559, -319992, 3140)`. The `t_synch_*` tasks are the mission's restart points.
- **The `t_heroscript_horse` in section 1's table is not the prologue's:** its complete row in
  the owner's save belongs to `m_am_dogar` (a Mongol commander's ambient mission). In this run it
  never changed. The horse comes from `m_gp_escape`'s pick and from `m_gp_storm`'s whistle.

### The stamp lists

**A. "Start fresh" -> spawn on the shore after the bridge** (the recommended start). Order: as
in the table above, each mission's tasks in word order. Request complete (2), then run the queue
once per mission.

| Do | What | Count |
|---|---|---|
| Complete | The 8 prologue missions, `m_gp_invasion` .. `m_gp_storm` (286 tasks). **Each mission goes to Complete. Its rows follow the save's pattern:** 254 rows complete and 32 left none. The 32 are unused branches and spawners, the four horses not picked, and the gear rows that end none: `t_give_temp_gear_nosave` (both), `t_give_funeral_gear`, `t_hero_gear`. Also `t_deer_run`, `t_main_street_spawns`, `t_investigate_ridge`, ... | 254 row completes + 8 missions |
| One horse | `t_picked_black_horse` (or any one of the five) complete; the other four none | in the 254 |
| Complete | `m_am_suppress_systemics`: the mission Complete, with `t_intro`, `t_storm_is_done`, `t_timeout` and `t_systemics_are_go` complete, as the save has it. `t_player_has_died` and `t_player_leaves_area` stay none. If it is left Available, the open world's systemics may stay held back [guess] | 4 + 1 |
| Complete (loose) | `t_open_world_start` (the loose one, word 6865: none at the pampas, complete in the save), `t_game_story_yuna`, `t_train_geo_political_conflict`, `t_retrain_standoff`, `huptask_heal_unlock`, `huptask_standoff` | 6 |
| Leave out (unarmed start) | `t_collect_armor`, `t_fade_out_and_equip_armor`, `t_inside_armory_collect_katana`. Or complete them and hide the katana (section 3, the safer variant) | -3 |
| Leave (never ask it back) | `m_am_ariake_temple` (made Available by the occupation's end; friendly temple people). Asking it back to Unavailable rolled the story back to the training flashback (bout 253, below) | - |
| Never available | every later `m_gp_*` (the next one is `m_gp_yuna_backstab`, slot 454, words 7066..7104), the act tasks, every other `m_am_*` (see "21 vs 22"), `m_sp_*`, `m_bp_*`, `t_gossip_*`, `t_crier_*` | - |
| Then | Jin's transform to **`(60334, -266742, -453)`** under the black quad; Sunshine's hour | - |

**Size: about 270 requests.** That is 251 to 254 row completes, 9 mission states, 6 loose
tasks and 1 mission sent back. Then the give list (section 3) on top. The played prologue itself
gives only these: stone stance (at the new game), heal and standoff (at Kaneda), the horse and
the whistle.

**B. "The first village with Yuna"** (the owner's campaign: start in the occupied village, which
the owner calls Komoda town, and fight up to Castle Kaneda). Its details are in
[OWN-STORY.md](OWN-STORY.md), "From the 2026-12-09 flat run". In short:

- complete `m_gp_invasion` and `m_gp_invasion_2` (74 tasks);
- in the game, `m_gp_occupation` then goes Active **with a load** that puts Jin on the ridge,
  `(-103614, -340897, 5690)`. Whether a stamped completion runs that load is unknown 1. If it
  doesn't, write Jin there.

### The unlocks: what the prologue gives and what the save has

| Item | New game | Pampas (21) | Owner's save (22) |
|---|---|---|---|
| Stone stance | complete | complete | complete |
| Water, wind stance | active (not yet earned) | active | complete |
| Moon stance | active | active | active |
| `huptask_heal_unlock`, `standoff` | none | **complete** | complete |
| `huptask_wounded_heal_unlock` | none | active | complete |
| `melee_reversal`, `roll`, `archery`, `assassination_unlock`, `focus_unlock` | active | active | complete |
| `dash_attack`, `sprint_attack`, `parry_arrow`, `melee_dodge`, `safe_fall`, `horse_dive`, `run_bash`, `branch_attack`, `concentration`, `perfect_parry_heal`, `parry_resolve` | none | none | complete |
| Gadgets: `t_unlock_ninja_tools`, `throwing_dagger`, `fire_bomb`, `smoke_bomb`, `sticky_bomb`, `windchime` unlocks | none | none | complete |
| Bow: `t_train_bow_acquired` | none | none | complete |
| Whistle: `t_train_player_whistle` | none | complete | complete |
| `t_open_world_start` | none | none | complete |
| Horse cosmetics (default saddle and armour) | complete | complete | complete |

An "active" row on a `huptask_*` means "not yet earned". The new game turns stone stance from
active to complete in its first second.

### The pampas snapshot (21) against the owner's save (22)

2217 of 14,207 rows differ. What matters for the stamp:

- **The prologue's rows are the same** in both, task for task (`m_gp_invasion` .. `m_gp_funeral`,
  including the black horse). Only `m_gp_storm` differs: Active in 21, Complete in 22 (with
  `t_complete`). So **the played prologue is a good template for the stamp**.
- **`m_am_*` (ambient: towns, refugee camps, shops):**
  - In 21, only `m_am_ariake_temple` is Available, plus the suppress switch.
  - In 22, 43 rows are Active and 87 Available: the refugee camps and their `_shops`, `m_am_komoda`,
    `m_am_komoda_camp_refugee_a_shops`, `m_am_tsutsu_*`, `m_am_hiyoshi_shops`,
    `m_am_kaneda_castle`, `m_am_izu_komoda_hamlet` and others.
  - **These are the friendly towns' people and shops, opened by Act 1's story.** The stamp never
    opens Act 1, so they stay Unavailable. That is the "friendly NPCs out" table's first row, and
    it costs nothing.
- **Camps:** in 21, every `m_rb_*`, `m_wc_*` and `m_li_*` row is Unavailable: the camps are
  fresh. In 22, `m_li_*` is 40 Active / 31 Available, `m_rb_*` is mostly Complete, and `m_wc_*`
  is Complete. So on a stamped save, `crunch_occupy`'s "request available" is what opens the
  camps; nothing else does.
- **Systemics (`m_sm_*`):** 159 Available and 5 Active in the new game, the pampas and the save
  alike. The roads' encounters do not depend on the story.
- **Act 1 in 22 and not in 21:** the act tasks (`t_act_2_start` .. `t_act_2_storm_kaneda`
  complete); 108 `t_train_*` rows (tutorial pop-ups); 41 `t_gossip_*` and 18 `t_crier_*` rows;
  `t_game_story_*` codex entries; `t_hero_maximum_health_01..03_alt`; the gear upgrade rows; and
  trophies (`t_trophy_bp_*`). **Do not copy the save's** trophies, `t_game_story_*`, gossip or
  criers. Copy the `t_train_*` completes: they silence the tutorials.
- **The title's graph (1) is the last save's graph**, not an empty one: 2662 rows change when the
  new game starts.

### Long scripted events (the stamp-out list)

Times are wall time in this flat run, with no skip. A cutscene's time is its `t_polycut_*` task
from active to complete. **The 8 missions took 72.5 minutes** (69.7 s to 4418.5 s), and **33
minutes of that were cutscenes** (1997 s over 41 `t_polycut_*`), not counting the scripted walks
and loads.

| Mission | Wall time | In cutscenes | The longest pieces |
|---|---|---|---|
| `m_gp_occupation` | 18.5 min | 6.0 min (+ the 85 s sword recovery) | `t_polycut_catching_up` **247 s** (it may hold a pause of the owner's); the ridge, `t_ridge_scene_village_below` 189 s (the player stands there); `t_polycut_meet_yuna` 84 s; `t_fade_out_and_equip_armor` 65 s; `t_polycut_wakeup` 31 s |
| `m_gp_invasion` | 12.8 min | 6.6 min | the Komoda ridge intro, 11 cutscenes back to back (`t_polycut_komoda_ridge_intro_a10` .. `invasion_komoda_ridge_d10`), **281 s**; the knock-out and `t_polycut_saved` 101 s; the injured walk (`t_canyon_injured_walk_part_one`) 81 s; the scripted charge 35 s |
| `m_gp_omi_training` | 9.9 min | 5.6 min | `t_polycut_omi_training_young_warrior_a10` **190 s**, `_b10` 45 s, `t_polycut_lessons` 85 s |
| `m_gp_assault` | 8.8 min | 2.5 min | `t_walk_talk_yuna_to_front_bridge` 95 s (a scripted walk); `t_polycut_3_confronting_khotun` 86 s; `t_polycut_broken` 46 s |
| `m_gp_escape` | 8.2 min | 2.1 min | `t_polycut_for_family` 99 s; the armoury fight `t_armory_defeat_mongols` 141 s (gameplay) |
| `m_gp_storm` (to the pampas) | 5.6 min | 3.2 min | `t_polycut_reunited` 71 s; `t_polycut_5_washed_ashore` 59 s; `t_polycut_yuna_forming_plan` 55 s; the pampas ride 45 s+ |
| `m_gp_invasion_2` | 5.0 min | 4.8 min | `t_polycut_invasion_death_of_a_samurai_a12` **126 s**; `t_polycut_invasion_komoda_beach_a16` 75 s |
| `m_gp_funeral` | 3.6 min | 2.4 min | `t_polycut_ward_to_shimura` + its load 97 s; `t_polycut_back_in_omi_estate` + load 46 s |

**Stamp A removes all of it:** the player is on the shore one load after "Start fresh". For
stamp B, the cutscene skip (fast-forward) covers the occupation's cutscenes that stay. The stamp
can complete the long scripted pieces that are not cutscenes: the ridge, the crawlspaces and
rooftops, and the walk to the bridge.

## Built: stamp A (`story.txt` word `stamp`, 2026-12-09, `feat/story-stamp`)

**Off by default** (`story.txt` is a developer switch: off with no file, and not in the mod's
shipped defaults, `src/core/ShippedDefaults.h`). Status at 0.2 (2026-12-09): the spirit start
was tried in headset bouts 253 to 262, and these fixes came from them (the dismount trigger, the
grown-Jin check, the game's held black let go, Iki kept shut, the dismount after a skip, the
tutorials under the black); the gifts are off unless `gifts` is written. Code: `src/game/StoryStamp.h` (the lists, the
guard, the plan, the read-back, the backup's name; `story_stamp_selftest`) and
`src/game/StoryStampGame.cpp` (the game's thread through the camera hook, the control thread for
the backup and the log). It reads the graph with the probe's pieces (`StoryProbeGame.h`) and
writes through the graph's own request (`OccupationGame.h RequestState` / `RunRequests`, the
same byte-checked `+0x6C2520` / `+0x6C5B80` as `crunch_occupy`).

### The words (`story.txt`, with the probe's)

| Word | What |
|---|---|
| `stamp` | Turn the stamp on |
| `dry` | Log the guard and the plan, write nothing (no backup, no request) |
| `nogifts` / `gifts` | Leave out / keep the give list (off by default for 0.2: their unlocks put up the flat game's cards) |
| `noshore` / `shore` | Leave Jin where he is / move him to the shore spawn after the read-back (on with `stamp`; [PLACE-JIN.md](PLACE-JIN.md)) |
| `at_grant` / `at_start` | When it stamps: at the beach ride's gear grant, inside a fade to black (the spirit start, below; **the default**) / as soon as the new game settled (the first version, no fade) |
| `off` | Everything in the file off |

### The guard (all must hold; each refusal is one log line)

1. **The save:** the mod's folder is in use (never the game's own folder). Since 2026-12-09 (the
   owner) any `save.txt` choice: a New game there is stamped whatever saves the folder holds. Not
   in safe mode, not flat (the stamp runs only from the VR camera hook).
2. **A new game, just started** (`Guard`): not the title world (its graph is the last save's);
   `m_gp_invasion` **Active** with at most 4 of its rows complete; the other 7 prologue missions,
   `m_am_suppress_systemics` and `m_am_ariake_temple` **Unavailable**; the loose
   `t_open_world_start` not done; `huptask_stone_stance` complete (the new game's starting rows,
   set 1 s after the graph). Every listed mission must have this build's row count (63, 11, 85,
   18, 35, 38, 15, 21, 6), else "another game build?" and no stamp.
3. Held for **3 s**, then read again after the backup (with `at_grant` the read-back after the
   backup only logs the guard: the grant itself may change the graph, bout 249's 5557 tasks; it
   still refuses the title's world). With `at_grant` the guard arms the spirit start; the grant
   may come later, while the beach is under way.

### What it does, in order

1. **Backup:** the player's folder (`TsushimaVR Save\<steam id>\`) is copied to
   **`TsushimaVR Save\backup-<yyyymmdd-hhmmss>\<steam id>\`** (one level down, so the menu's
   save list never takes it for a player). The log names the path. A failed backup means no
   stamp. **Rollback:** quit the game, empty `TsushimaVR Save\<steam id>\`, copy the backup's
   files back.
2. **Cutscenes fast-forwarded** (`cutsceneskip::ForceSkip`: the held-A skip's run, without A)
   from the backup until 45 s after the read-back.
3. **The requests**, one queue run per group: each prologue mission's rows complete (the save's
   pattern: 254 rows, the 32 that save left none stay none), then the mission complete; then
   `m_am_suppress_systemics` (4 rows + the mission); then the 7 loose tasks (`t_title_menu_mark`,
   `t_train_geo_political_conflict`, `t_game_story_yuna`, `huptask_heal_unlock`,
   `huptask_standoff`, `t_retrain_standoff`, `t_open_world_start`); then the 17 gifts (water,
   wind, moon stances; reversal, roll, dodge, dash and sprint attacks, arrow parry, wounded heal;
   assassination, focus; `t_unlock_ninja_tools` and the kunai, smoke, sticky and fire bombs). **273
   requests without the gifts, 290 with.** The gear rows stay in (the beta starts armed):
   `t_collect_armor`, `t_fade_out_and_equip_armor`, `t_inside_armory_collect_katana`; the tanto
   is the new game's own (`guptask_tanto_upgrade_base` complete at the start). The horse is the
   save's black one. Later story missions, the act tasks and the tales are never asked.
4. **1 s later, the second look:** the plan is made again on what the graph reads now; whatever
   it would still ask (a rule undid it) is asked once more (`the second look: ...`).
   `m_am_ariake_temple` is **left as the rules make it** (Available): until bout 253 it was asked
   back to Unavailable, and that rolled the story back to young Jin's training flashback
   ("Bout 253" below).
5. **1 s later, the read-back** (`Verify`): `read back: N of M requests took`, then one line per
   request that did not (`did NOT take: ...` with the state read), then **the rules line**: the
   rows and missions that changed with no request naming them (`unasked: ...`). Many unasked
   changes mean a queued change runs the missions' rules (unknown 1); none means it only sets
   the state, and the rewards would have to be given by the mod.
6. **Jin's place:** logged with its distance from the shore spawn, then **he is moved there**
   (`shore`, on with `stamp`; built 2026-12-09 on `feat/place-jin`, [PLACE-JIN.md](PLACE-JIN.md)):
   the game's own placing calls from its warp's `SetTransforms` step (`SetWorldMatrix`
   `+0x93F2E0`, no velocity, `CHero`'s reset after a warp), once he is in play, held there until
   the game's ground ray finds the ground. He keeps the way he faces.

### Spirit start (`at_grant`, the default with `stamp`; 2026-12-09, `feat/spirit-start`, `fix/spirit-start-adult`, `fix/spirit-start-finish`)

The owner's design: a New game plays the intro's beach ride in VR; when the archer shoots the
horse and Jin is thrown off it, right there the view fades to black (the black hides the
loading), the prologue is stamped (stamp A above), Jin is moved to the shore after the bridge
(PLACE-JIN.md), the mod checks he is the grown Jin, and the view fades back in. Code:
`src/game/SpiritStart.h` (the trigger's markers and the sequence; `spirit_start_selftest`),
driven from `StoryStampGame.cpp`; the fade is `fade::ToBlack` / `fade::FromBlack`
(`src/xr/Fade.h`, `fade_selftest`): the vignette pass's fade and, once fully black, the seamless
boot's black quad, held while a reason is (let go after 120 s whatever holds it).

1. **Armed** when the guard above held 3 s in this new game (`spirit start: armed`). From then
   until the spirit start is over, **other parts' graph requests wait**
   (`storystamp::HoldsWorldRequests`): overrun's camps (`overrun: the camps wait: ...`; they run
   at the next pass after it) and fortress re-occupation. Their queue run is what completed the
   prologue mid-ride in bout 253.
2. **The trigger** (`spirit start: the trigger: ...`, `FindTrigger`), m_gp_invasion still Active:
   **the dismount**: `t_player_dismounted_animation_event` (the archer's shot throws Jin off,
   2 s), or a later row of it (`t_player_knocked_out_black_fill`, the game's own 5 s black;
   `t_polycut_saved`; `t_cam_only_post_saved`) active or complete. These come after the ride's
   gameplay: the held-A skip of the ridge's cutscenes (bout 253: rows 2530..2544 complete at
   once) stops at the ride (2545) and cannot reach them. Fallbacks: a grant marker
   (`guptask_traveler_upgrade_00`, the bonus set) complete; or m_gp_invasion no longer Active
   (stamp now, said loudly). The prompt-stop fallback is gone (a tutorial card could fire it).
   **A held-A cutscene skip that ends at the ride** is a trigger too (`Trigger::Skip`, bouts 260
   and 261): within **10 s** of the skip (`kSkipLatchMs`), with **the ride begun**: one of
   m_gp_invasion's ride rows active or complete (`kRideMarkers`: word 2545
   `t_ride_through_cavalry_first_beachhead` `0xB0C0BF04FDD3D607`, then the beach charge's
   `t_REFORM_cavalry_on_beach`, `t_beach_charge_sequence`, `t_beachcharge_one_third_trigger`,
   `t_beachcharge_two_thirds_trigger`, `t_beachcharge_final_events`). In the four probe runs of
   2026-12-09 (story_probe_7, _12, _14, _16) word 2545 went active the moment the ride began, skipped
   or played; MissionFail's checkpoint put it back to none and the replayed ride set it again. The
   skips before the ride leave it none. (It replaced a row count, 29 then 25 complete, which
   varied per run: 28 in bout 261.) The skipped ride can fail with the game's MissionFail before
   any dismount, so without it no spirit start came; Jin, still riding, is taken off by step 4.
   (The skip itself ships off in 0.2 until the owner has tested this: `cutscene_skip.txt` `off`,
   [CUTSCENE-SKIP.md](CUTSCENE-SKIP.md).)
   **Getting off the horse during the ride** is a trigger too (`Trigger::OwnDismount`,
   `SaddleWatch`; the owner, 2026-12-11: players may jump off whenever they want in the beach
   charge): with the ride begun (a ride row active or complete, as above), Jin read in the saddle
   at least once and then on foot (`[Jin + 0xAE8]` zero) for **0.8 s** (`kOwnDismountSettleMs`;
   unread passes neither count nor break it). The ride's rows going back (a checkpoint) forgets
   the saddle. The game's own dismount still names itself first. Log: `spirit start: the ride
   began with Jin in the saddle ...`, then `the trigger: the player got off the horse during the
   ride (...)`; the same black, stamp and shore follow.
   With `dry`: the plan is logged, nothing fades or moves.
3. **Fade to black** (1 s); the save folder's backup starts with the fade (files only); once
   black + 0.3 s the cutscenes are fast-forwarded and the requests start: one queue run every
   0.15 s (groups with nothing to ask are passed over), the second look 1 s after, the read-back
   1 s after that (45 s at most).
   Right after the read-back, still under the black, **the tutorials pass runs**
   (`tutorials::PassNow`, bout 262, `tutorials.txt` off): the trainers are complete before any
   tutorial card can show. Before, a card came after the fade, `prompt_stop` lifted its pause, and
   the card's lock on Jin's moves stayed (no sword, no movement). (2026-12-11: that lock was most likely the
   warp's stray pause below, not the card: see "Stuck on the shore".)
   At the stamp's end the **game's own held black is let go** (bout 256, below): `spirit start:
   the game's own fade held the view black (...): its covering layers let go, as a warp's start
   does (...)`.
4. **Off the horse, then Jin to the shore.** If he still rides (`[Jin + 0xAE8]` set, as after a
   skip trigger; bout 260), the game's own dismount button (Y) is held 250 ms under the black,
   again every 1.5 s (4 presses at most), until he reads on foot for 1.2 s (`Step::Dismount`);
   he is then placed alone and the horse stays where it is. Still riding after 8 s: placed with
   the horse, loudly (the old way). On foot already (the archer's throw): placed at once.
   The place: `placejin::Request`, the ground found; 60 s at most. Not if the stamp took nothing
   or with `noshore` (PLACE-JIN.md).
   **Then he must stay there** (`Stay`, bout 256): within 15 m of the shore for 2.5 s
   (`Jin stayed on the shore (N m from it) for 2.5 s`); moved away, he is **placed again**
   (`the game moved Jin N m away from the shore: placing him again (1 of 3)`), 3 times at most,
   then on with `Jin is still NOT on the shore ...`; 10 s at most a watch.
5. **The grown Jin** (`Adult`): Jin's skeleton as last posed (`camera::HeroJoints`, from the pose
   hook; HeroRig.h) must be the grown Jin's **655 joints**, posed in the last second (young Jin
   in the training flashback has 634). Line: `... the grown Jin (655 joints): fading back in`.
   Not him: the black stays (`NOT the grown Jin (634 joints, not 655): black until he is`); after
   5 s **the stamp runs again** (what the plan would still ask, at once, no new backup) and Jin is
   **moved again**; still not him 20 s into the check: fade in anyway with
   `FAILED: Jin is still NOT the grown Jin ...`.
6. **The game's own view** (`GameView`): if the game's fade still holds the view black, it is
   let go again every 0.5 s (6 times at most); 4 s at most, then the view comes back anyway with
   `FAILED: the game's own fade still holds the view black ...`.
7. **Fade back in** (**3 s**, the owner after bout 256). The whole black is cut at 110 s. Any
   failure fades in at once with `spirit start: FAILED: ...`; after a stamp that took, the game's
   held black is let go during the fade-in too.
8. Each step's time as it ends: `spirit start: step "stamping" took 4.1 s (in all so far); now
   "moving Jin to the shore" (5.5 s in)`. The end: `spirit start: done in N s (fade out 1.3 s,
   stamp 4.1 s, place 1.1 s, stay 2.5 s, check 0.0 s, game black 0.5 s, fade in 3.0 s): stamp X
   of Y took, Jin at (x, y, z), M m from the shore, the grown Jin (655 joints)` (`, stamped
   twice`; `, placed again N times` / `(the game kept moving him: NOT on the shore)`; `, the
   game's own black let go N times` / `(STILL holding)`; `ENDED EARLY ... FAILED: <why>`).
9. **Iki stays shut** (bout 256): the stamp never asks Iki's gate (`IkiGate.h`), overrun and
   fortress never ask Iki's camps, and the gate is watched for 2 minutes after the read-back:
   `story stamp: after the stamp: Iki is shut (...)` or, loudly, `IKI MOVED (...): m_gp_iki_onboard
   Complete, t_iki_unlock complete, ...`.

### Stuck on the shore: the warp's stray pause (2026-12-11)

The release notes' known issue ("stuck on the shore after a new game: no walking, no sword:
restart the game"). `tsushimavr.log` 2026-12-11 15:19 (the owner's run, the game left running):

| Time | What |
|---|---|
| 15:25:55.216 | The trigger (the dismount), the mod's fade to black |
| 15:25:56.262 | `game menu: pauses 1 (reason 1: 0, reason 2: 0, options menus: 0)`: the game's pause count 0 -> 1 with **no reason**, 13 ms after the stamp's first queue run |
| 15:25:57.19 | Jin on the shore already (`air: ... root z=-448`): **the game's own warp** moved him (the mod's place came at 15:26:00.4) |
| 15:25:58.573 | `pace: ... stick in 61 (1.00 on average); the game 0 cm/s (61 standing)`: the stick reaches the game, Jin does not move. Every `pace:` line after it reads the same |
| 15:26:00.29 | The tutorial card's time stop (itembanner): 1.7 s **after** the lock, so not its cause |
| 15:26:07 .. 15:37 | `pauses 1 (reason ... 0)` whenever no menu is open; a live read at 15:40 (read only): count 2 with an options menu open (1 stray), **no warp object alive** (none with the warp's vtable `+0x1137A48`) |

**Why** [static, this build]: `Pause(game, reasons)` `+0x59B390` adds 1 to game `+0x80F24`, and the
first pause makes the input context at game `+0x80F28` that stops play's input; `Unpause`
`+0x59AE50` lets it go only when the count is back at 0. The warp pauses in its `LoadWorld`
state's entry (`+0x91A86F`, reasons `(warp[+0x218] >> 2) & 1`, here 0) and unpauses only in its
`Release` (`+0x916074`) and `Done` (`+0x914AF1`). The warp the stamp set off ended without either,
so its pause stood: no walking, no sword, the world running. A restart is a new game object
(count 0), which is why the workaround worked.

**The fix** (`src/game/GamePause.h`, `GamePauseGame.cpp`, `SpiritStart.h`): as the view fades back
in, and for 5 s after, a pause count with no reason count of the game's (1, 2, 4) and no menu
screen up is a stray; it is let go with the game's own `Unpause(game, 0)` (as the warp's Release
would), only after a stamp that took. Lines: `spirit start: the game's pauses at the fade in:
count N (...): STRAY ... / none: play's input free`, `spirit start: the game's pause count 1 (...)
stood with no reason of its own ...: let go ...: count 0 (...)`, and in the summary `the game's
stray pause let go (N pass...)`. `spirit_start_selftest` `TestStrayPause`. Still open: which warp
it was and why it ended early (`title_scene.txt` `probe` logs every warp's states).

### Bout 253: young Jin on the shore (2026-12-09, the first headset run)

`tsushimavr.bout253-spirit.log`, `story_probe.bout253.log` and the probe's `story_tasks_32..36.csv`
(saved under `tsushimavr-recordings\logs-bout252`). The run worked end to end (black, backup,
stamp, Jin on the shore, fade in, 33 s), but the player arrived as **young Jin**. What happened:

| Time | What |
|---|---|
| 15:37:41.4 | The ridge's cutscenes skipped (held A); the ride starts (gameplay) |
| 15:37:46.6 / 49.7 | Overrun's "load 1" (the first settled gameplay since the new game): 55 camps' liberation missions **requested Available, the queue run** |
| 15:37:50.2 | The probe: **5557 tasks changed at once** (`story_tasks_34`): the missions' rules completed the camps' prerequisites: the whole prologue Complete (the same graph in bouts 249 and 250: deterministic), with the gear grant's rows. **The old trigger (a grant marker complete) fired here, Jin still riding** (before the dismount). The stamp then read this graph: `253 already done`, a 38-request plan |
| 15:37:51.8 .. 57.4 | The stamp's 11 queue runs (Jin still riding under the black) |
| 15:37:59.437 | The stamp's step 4: `m_am_ariake_temple` **asked back to Unavailable** |
| 15:37:59.476 | The game's own fade starts (39 ms later) |
| 15:38:00.455 | The probe: 5318 tasks changed (`story_tasks_35`): **the story rolled back to m_gp_occupation's end** (its last 3 rows active again; m_gp_omi_training and every mission after it, m_am_suppress_systemics and the temple Unavailable) |
| 15:38:00.509 | **The game's own mission warp** (asked by `+0x8A20B8`): mission path `{m_gp_omi_training > t_polycut_omi_training_young_warrior_a10}`: the occupation's end starts the training flashback, as in the flat run |
| 15:38:09.1 | The warp done: `hero: Jin's skeleton has 634 joints` (young Jin) at Omi `(-74991, 183163, 3734)`; m_gp_omi_training Available, then Active |
| 15:38:09.1 | The read-back: **20 of 39 took, 19 did NOT**: all 19 were rolled back by step 15:38:00 |
| 15:38:21.3 | Young Jin placed on the shore; fade in |
| 15:38:28.5 | Overrun's "load 2": the camps again: the prologue Complete again by the rules (`story_tasks_36`) |

**The 19 that did not take** (all after m_gp_occupation, so all undone by the rollback):
`m_gp_escape` `t_pause_attacks`, `t_defeat_started_run_horses_off`, `t_picked_black_horse`;
`m_gp_assault` `t_hwacha_first_fire`, `t_hwacha_second_trigger`, `t_hwacha_second_fire`,
`t_trainer_enemyblocking`; `m_gp_funeral` `t_talkto_masako_adachi`, `t_talkto_ishikawa`,
`t_masako_adachi_idle`, `t_ishikawa_idle`; `m_gp_storm` `t_goto_near_deer`;
`m_am_suppress_systemics` `t_intro`, `t_storm_is_done`, `t_timeout`, `t_systemics_are_go` and the
mission; the gift `huptask_wounded_heal_unlock`; and the temple's "back" itself (the warp's start
of the flashback made it Available again).

**So:** (1) unknown 1 is answered: a queued change **does run the missions' rules**, forward
(completing prerequisites) and backward (the temple sent back un-completed the occupation's end,
and the missions after it); (2) the training flashback came from the stamp's own temple request,
not from the stamp's completions or the game advancing by itself (bout 249 had the same
rule-completed graph and no warp). **The fix** (`fix/spirit-start-adult`): the temple is never
asked back; the trigger is the dismount, with overrun's camps held until the spirit start is
over; a second look re-asks what a rule undid; and the grown Jin's 655 joints are checked
before the view comes back (a second stamp and move if not).

### Bout 256: the black that stayed, Jin moved back, Iki (2026-12-09, the second headset run)

`tsushimavr.log` and `story_probe_10.log` (saved under `tsushimavr-recordings\logs-bout256`),
the probe's `story_tasks_40..42.csv`. The mod's part worked (`read back: 254 of 254 requests
took`, the grown Jin, `done in 8 s`), but the player saw black to the end, Jin was 257 m from the
shore, and Jin's voice about Iki played.

| Time | What |
|---|---|
| 16:43:46.8 | The trigger: `t_player_dismounted_animation_event`; the mod's fade to black |
| 16:43:47.99 | **The game's full-screen fade alpha 1.000, world mode 0** (seamless P1's line): the dismount's own black fill holds a layer of the game's fade. It stays so to the end of the log (16:46:37): no further P1 line; `sync stereo: probe 10 s: N frame ends (N not in a 3D world)` every 10 s; the headset's `game: present ... shown=0` (no new VR image: the game drew only its UI, at 230 fps) |
| 16:43:47.8 .. 51.9 | The stamp; the cutscenes fast-forwarded; from 16:43:49.1 **Jin rides his horse** again (`animal hit: Jin rides ..., his own horse`, the saddle's camera) at the dismount (36727, -276644) |
| 16:43:52.95 | `place jin: placed at (60334, -266742, -451)`; he reads there |
| 16:43:54.48 | The summary: **Jin at (36729, -276641, 1969)**, back in the saddle where the horse stood (`reins: riding ... 0.0 cm from the horse's seat` at 53.09) |
| 16:43:54.48 | Overrun's camps (held until then): 40 asked Available, **4 of them Iki's roadblocks** (`m_rb_iki_monkey_rock_overlook`, `_NW_settlement`, `_island_center`, `_hunting_blockade`). `story_tasks_42`: 4337 tasks changed: the rules completed Acts 1 and 2 (`t_act_2_end`, `m_gp_exile`, `t_act_3_start`), and **Iki's start**: `t_iki_unlock`, `m_gp_iki_onboard` and `m_gp_iki_shipwrecked` Complete, `t_act_iki_start`, `m_gp_iki_eagle` Available with its open-world lines active, `t_iki_onboard_rumor`, the crier mission, `t_iki_intro_lock_fast_travel` and `t_iki_intro_disable_summon_hero_horse` active |
| 16:43:54.9 .. 16:44:07.3 | The game's `BlackScreen` menu screen shown (12 s), Jin's Iki voice line |

**What held the black** [static, the player's own exe]: the game's full-screen fade
(`+0x14AFF80`) has three layers (+0x20, 0x30 each: state, rate, step, delay, from-colour,
to-colour). The game's tick (`+0x4C4DF7` -> `+0x5A0DB0`) steps them (`+0x7286A0`), sets the
fade's byte +0x10 while a layer **holds** (state 2) an opaque colour, and **the world-mode byte
is 0, "no world", while that byte is set** (`+0x5A0E26`). A held layer lets go when its script
fades back, or when a warp starts (`+0x91BC97` calls `+0x7285E0`: layers 1 and 2 back to idle).
The dismount's black fill held one; its fade-back (the rescue scene, the warp to the beach) was
stamped complete and never ran. **The fix** (`src/game/GameFade.h`, `GameFadeGame.cpp`): at the
stamp's end, under the mod's black, the covering layers are let go the warp's way (the game's
own `+0x7285E0`; layer 0, which it skips, written the same way); checked again before the fade
in (`GameView`) and during it.

**Jin moved back:** he rode. Riding is not "attached" (PLACE-JIN.md's refusal did not fire), so
he was placed, and the saddle put him back on his horse. **The fix:** the horse he rides
(`[Jin + 0xAE8]`) is placed at the spot with him at the last place; the sequence then watches
him stay on the shore 2.5 s, placing him again (3 times at most) if the game moves him away.
(Since bout 260 he is first taken off the horse under the black and placed alone; the horse
goes with him only if the dismount fails: step 4 above.)

**Iki** (`src/game/IkiGate.h`): asking Iki's roadblocks Available made the rules complete what
they stand on, the Iki story's start. **The fix:** overrun (`CampWhy::Iki`) and fortress
(`ReWhy::Iki`) never ask Iki's camps (`camp left: Roadblock ...: an Iki camp: never`); the
stamp's plan never asks Iki's gate (missions `m_gp_iki_onboard`, `m_gp_iki_shipwrecked`,
`m_gp_iki_eagle`, `m_sm_road_iki_onboard_crier`; tasks `t_iki_unlock`, `t_act_iki_start`,
`t_iki_start`, `t_iki_onboard_rumor`, `t_crier_m_gp_iki_onboard`, the two `t_iki_intro_*`); and
the gate is watched after the stamp (`IKI MOVED` names what moved). Nothing is asked back to
Unavailable: a request back runs the rules backward too (bout 253's temple). A voice line
already queued is not stopped (no hook on the game's dialogue); keeping Iki shut keeps it from
being queued. **Still open:** the other camps' rules complete Acts 1 and 2 (Toyotama's and
Kamiagata's camps stand on them): the Act 2 story is marked done in a spirit-start game.

### Test it in one run (VR, the mod's save folder, the original saves untouched)

1. `save.txt`: any choice that uses the mod's folder (`fresh` or `carry`; not `original`).
2. `story.txt` = `probe stamp` (the probe logs every change too; `at_grant` is the default). For a
   first look without writing: `probe stamp dry`. The old trigger: `probe stamp at_start`.
3. Start from TsushimaVR.exe, **New Game** (the VR menu's or the game's). Within ~5 s of the
   beach's first frame `tsushimavr.log` shows `story stamp: the graph: a new game, just started`
   and `spirit start: armed`.
4. **Ride the beach to the archer.** `overrun: the camps wait: ...` once the ride settles. When he
   shoots the horse and Jin falls: `spirit start: the trigger: the dismount at the ride: ...`, the
   view fades to black, then the backup path, `the plan: ...` (about 290 requests), the queue
   runs, `the second look: ...`, `read back: ...` (no `m_gp_omi_training ... NOT Complete`), the
   `place jin:` lines (after a skip trigger, the dismount presses first if he still rode), `Jin stayed
   on the shore ...`, `the game's own fade held the view black (...): its covering layers let
   go`, `... the grown Jin (655 joints): fading back in`, the `step "..." took N s` lines and
   the summary `spirit start: done in N s (...)`. **The view must come back** (3 s fade) on the
   shore; overrun's `camp left: Roadblock ...: an Iki camp: never` (4 lines); no Iki voice;
   `story stamp: after the stamp: Iki is shut`. Note where Jin stands, that he is the grown Jin,
   and how long the black felt. (With `at_start` the stamp runs at step 3 with no fade, as before.)
5. Open the menu: the map, the gear (katana, tanto, armour), the techniques. Save, quit, load the
   save, and check the probe's new `story_tasks_N.csv` keeps the prologue Complete.
6. Send `tsushimavr.log`, `story_probe_*.log`, `story_tasks_*.csv`.

### Risks

- **The rules run** on a queued change (bout 253), backward too: a request that un-completes
  anything the story built on can roll the story back and make the game start a mission (with a
  warp). The stamp asks only completions now; the grown-Jin check catches a flashback.
- **The running intro** is under a mission that becomes Complete: what the game does with its
  script and its cutscene is unknown. The fast-forward hides it; the probe log shows the tasks.
- **The move to the shore** ran in bout 253 (4697 m, the ground found at once) under the black.
- **A partial stamp leaves the new game half-stamped.** If the beach mission took, the guard
  fails on later loads (nothing is asked twice); if nothing took, the next load of it from the
  title is stamped again (with a new backup). Either way, roll back from the backup to start
  clean.

## After the beach: no story mission, no exile (2026-12-18, `feat/story-stamp-beach`)

The owner: "finish stamping out the story mode so when a player is kicked out on the beach there
is no mission or exile status." Status: **built, untested in the headset.**

### What is still open after the beach [live, named through the package table]

No spirit-start run was logged after 2026-12-11 (`tsushimavr*.log` in the game folder, the bouts
in `captures/`, the D: archive). The evidence is bout 256's three graphs and the owner's save:

| Graph | When | Story missions open (Available / Active) | Other |
|---|---|---|---|
| `story_tasks_41` | 2026-12-09 16:43, right after the stamp, before overrun's camps | **`m_gp_yuna_backstab` Available** (`t_find_yuna_south_of_kechi` active), **`m_gp_ishikawa_intro` Available** (`t_talkto_inn_keeper`, `t_goto_dojo`, `t_goto_ishikawa_hut` active) | Act 1's tales (`m_sp_*` 9, `m_bp_*` 17) Available; `t_act_2_start`, `t_act_2_recruit_*` complete |
| `story_tasks_42` | 11 s later, after overrun asked 40 camps Available | **`m_gp_pass` Available** (`t_talkto_yuna_jogaku_temple` active); `m_gp_iki_eagle`, `m_gp_iki_horserescue` Available | 29 `m_gp_*` Complete up to **`m_gp_exile`**; `t_act_2_*`, `t_act_3_*` complete, **`t_act_4_start`** and `t_act_4_reunite_allies` complete; `m_am_akashima_lighthouse_fort` Active with **`t_after_exile`** active |
| `story_tasks_199` | 2026-12-18 07:58, the owner's save (that game, loaded) | the same as 42 | `tsushimavr.log` 2026-12-17: `the hero's story locks as the game holds them: ExileKamiagata HELD` |

**Why each survived (sure: high on the states, medium on the cause of each):**

- **`m_gp_yuna_backstab`, `m_gp_ishikawa_intro`:** completing `m_gp_storm` (the stamp's last
  prologue mission) runs its rules forward, which make Act 1's first missions Available
  (unknown 1's answer, bout 253). The stamp never asks them; nothing takes them back.
- **`m_gp_pass` and the exile:** overrun's camps (`overrun.txt camps`, shipped) are asked
  Available once the spirit start is over. The rules complete what a camp stands on: for the
  northern camps that is Acts 1 and 2 and the start of Kamiagata's act, so `m_gp_exile` (the
  escape north) is Complete, `t_act_4_start` complete and the next mission, `m_gp_pass`, Available.
  The hero's `ExileKamiagata` ability (FAST-TRAVEL-UNLOCK.md) is pushed by that state [guess:
  which task pushes it is unread]. Iki's part of bout 256 is fixed since (`IkiGate.h`); the rest
  of the chain is not ("Still open" in "Bout 256" above).
- **What the player sees** [static + guess]: the game follows a newly Available main tale by
  itself (`+0x6C9CE8`: after the tale's MissionStart banner, `SetFollowedMission`), so the HUD's
  objective line, the tale's marks and the guiding wind point at it; the journal lists it
  (`CanShowInJournal` `+0x6C3CC0`); the exile holds the island check and the map's island filter.

### How each is stamped out (built)

Neither direction of the graph is safe: completing `m_gp_pass` runs the story on toward its end
(and the ending, NG+ and trophies, section 1); asking a mission back to Unavailable runs the rules
backward (bout 253: the story rolled back and the game warped to a flashback). So the story stays
in the graph, and is **taken off the player's screens**, with the game's own switches:

| What | How | Saved? |
|---|---|---|
| Journal row, objective line, start / available / complete banners | Each story mission's node (all 51 `m_gp_*`, `StoryHide.h kStory`) gets the game's display flags `0x1F` (HideStartBanner, HideAvailableBanner, HideCompleteBanner, HideJournalEntry, HideObjectives) at node `+0x60`, the byte the journal (`+0x6C3CC0`) and "can follow" (`+0x6C3D00`) test. The game's byte is kept and put back when the hide ends | No: node data, rebuilt with each graph [guess, high] |
| The followed tale (objective line, its marks, the guiding wind) | `SetFollowedMission` `+0x6D68D0` (the only writer of graph `+0x108`) hooked: a story mission is refused; asked while a story mission is followed, that one is let go. A story mission found followed (from a save, or followed during the black) is let go with the game's own unfollow, the same call with no mission and `1, 1`, as a mission's end does (`+0x6C4DA9`) | **Yes** (the followed tale is player state): the save folder is backed up first |
| The exile (`ExileKamiagata` 0xFC) and the Iki intro (`IkiIntro` 0xFD) | Answered "not held" through the ability getter's hook (`FastTravelUnlockGame.cpp`, the same hook as `unlock_fast_travel.txt`, here for these two locks only). Fast travel, the map's island filter and the island check then act as if never exiled | No: a runtime answer |

**When:** `story.txt` `stamp` (shipped), in the mod's save folder (the stamp's gate), never in the
title's world or while the spirit start is armed or runs, and only past the prologue
(`m_gp_storm` Complete). So it covers the spirit start's shore and **every later load of a mod
save** past the prologue (the owner's present save included). Words: `keep_story` (leave the
story missions as the game shows them, and the exile with them), `keep_exile` (the exile only),
`keep_act` (the game's act texts, "The act on the map card" below);
`dry` writes nothing. **Backup:** the stamp's own backup of this launch counts; otherwise the
hide's own (`TsushimaVR Save\backup-<time>\<id>\`) before its first change; a failed backup
means no hide.

**Not done, on purpose:** no request to the graph (no mission completed, made unavailable or
started); Act 1's tales (`m_sp_*`, `m_bp_*`) and the ambient `m_am_*` (`t_after_exile`) are the
tales part's and overrun's (they are not `m_gp_*`).

### Logs (`story hide:`)

- At launch: `story hide: ON (story.txt stamp): after the beach, ...`, `SetFollowedMission
  (+0x6D68D0) hook in: ...`.
- Each graph: `the task graph's story missions: 51 of 51 found (N slots)`.
- Each save past the prologue: `ON for this save ...`, then `on this save the story missions open
  (Available or Active) are: m_gp_pass Available, ...`, `51 story missions' display flags set
  (...)`, `the followed tale was m_gp_pass: let go with the game's own unfollow ...`, `the hero's
  story locks as the game holds them: ExileKamiagata HELD, ... (the exile and the Iki intro
  answered not held)`, `the exile (ExileKamiagata) and the Iki intro (IkiIntro): answered not held
  for the hero from now ...`, and `fast travel: the story's lock ExileKamiagata (0xFC) is HELD by
  the game: answered not held ... for the story stamp`.
- The game re-opening something: `the game opened m_gp_x Available (its rules or a script): kept
  hidden ...`; `the game asked to follow m_gp_x ...: refused` (once a mission); flags the game put
  back: `... display flags set (...): the game had put them back (re-applied)`; a 60 s count of
  refused follows.
- Not on: `story hide: not on now: <why>`; off again: `ended (<why>): the game's own display flags
  put back on N story missions`.

### Risks

- **The map's tale marks of an open, unfollowed main tale** (the start mark at Jogaku temple):
  how the map draws them is not traced. HideObjectives may not cover them [unknown: the headset
  test shows it]. The next step, if one shows, is the map's mark for missions of a hidden node.
- **The flags are the game's data:** a script that reads them (`HideObjectives`) for a story
  mission's own logic is not known; the story missions never run in our world.
- **The tales part** (QuestBook / QuestsGame) may hook `SetFollowedMission` or the journal too:
  one hook each, coordinated (QuestsGame follows destinations through `+0x9665A0`, not this call).
- **The open world's progression gates:** nothing in the graph changes, so whatever Act 1's or
  Act 3's state gates (towns' shops, `m_am_*`) is as before the hide.
- **The camps' chain** (overrun) still marks Acts 1 and 2 done under the hood; it is hidden, not
  undone.

### The act on the map card (2026-12-18, `fix/act3-map-card`)

The owner: "We need the act 3 in the map card gone so we can completely stamp out their story and
make ours."

**How the game shows the act [data + static].** There is no act variable (see "What starts each
part"); the act is text. Every UI text is a text id (tbid) of the language package
(`lang_<language>_text`, `+0x4F1EF0`; docs/MAIN-MENU.md "The text"), laid out by
`CTextBox::Layout` `+0x97AA30` (the hook `+0x97AC41` that main_menu.txt already uses: `r8` the
UTF-8 text, `rdi` the box, the id at box `+0x1B8`). `lang_english_text` (in
`gapack_misc_l.psarc`, its `{id, offset}` table, text at `0x1E4 + offset`) has twelve act texts:

| Text id | English | Where the id is used [data: the decoded packages] |
|---|---|---|
| `0xC3145BF73283D6CE`, `...5CEE5A0BE717`, `...5DE58193F760`, `...5EDCA91C07A9` | Act I, Act II, Act III, Act IV | Act II in `m_am_akashima_lighthouse_fort.sprig`, Act III in `m_gp_exile.sprig` (the act's title card [guess]) |
| `0xCB67701161E28A2D` .. `...2A30` (four, in a row) | Act I..IV: the act's goal | `game.sprig` (the act tasks' names [guess]) |
| `0x384FAA51372AAAB2`, `0x384FAB485EB2BAFB`, `0x384FAC3F863ACB44` | Act 1..3: the act's goal | `game_missions_all.sprig`, `core_common.sprig` (twice, a three-row list) |
| `0xAFC0F74B6D2EEC8B` | Act 1, a newline, the act's goal | `core_common.sprig` |

None is in the exe. Which of them the map card shows was not seen in a log (no probe line names
one) [guess: the owner's "act 3" is `Act 3: ...` or `Act III`]. Every language package holds the
same ids, so the match by id holds in any language.

**What is done (built, untested).** With the hide (`story.txt` `stamp`, not `keep_story`), in the
mod's save folder, unless `keep_act`: each text box laid out with one of the twelve ids, or (for
an id not listed, English) a label with the words "Act N" in it, is laid out with our text
instead (`StoryHide.h ActTextFor`, `StoryHideGame.cpp ActCardText`, called first in
`MainMenuGame.cpp OnLayout`): the war's count from the territory book (camps, villages and
fortresses held, freed or raided, of all it knows), "Tsushima: 3 of 40 freed" for a bare act,
"Retake Tsushima: 3 of 40 freed" for an act and its goal (two lines for the two-line one); before
the book is filled, "Tsushima" / "Retake Tsushima". An act inside a longer label ("Kamiagata -
Act III") is taken out with its separator. **Display only:** the hook changes its own register
`r8` (our text, kept for good); no game memory, no save, no story state is written. The count is
taken twice a second on the control thread, not in the hook.

**Logs.** `story hide: the act on the map card: ON: the game's act texts (12 text ids, ...)`;
each change once (and again for a new count): `story hide: the act on the map card: "Act III"
(text id 0x..., matched by its id) laid out as "Tsushima: 3 of 40 freed" (display only; N act
texts changed this launch)`.

**If the act still shows:** no `the act on the map card: "..."` line while the map is open means
the card's text is not laid out by this text box (another draw path, or the number put into a
format string): the next step is a probe of the map screen's text boxes (GameMenu.h's probe,
`WorldMap` 36).

## Unknowns

1. ~~Whether a queued state change runs the mission's rules~~: **answered in bout 253: it does**,
   both ways (above, "Bout 253"). Which rewards and objects follow is still to read in the run.
2. ~~The shore's coordinates~~: **answered**, `(60334, -266742, -453)` at control ("From the
   2026-12-09 flat run"). The facing and the game's checkpoint for it are still unread.
3. ~~Which task gives the katana and the first armour~~: **answered**, `t_inside_armory_collect_katana`
   and `t_fade_out_and_equip_armor`. Which game call moves the items is still unread.
4. Whether Jin with no katana has the weapon object the punch's damage uses.
8. ~~How to place Jin~~: **built, not run**, the warp's own `SetTransforms` calls
   ([PLACE-JIN.md](PLACE-JIN.md), `place.txt` to test anywhere).
5. Whether a camp's garrison returns when its task goes back to available.
6. Whether hub shops' people are rosters a mission counts on.
7. Missions' `PREV_TASKS` links (not in the dump; the order above is from the data's word order
   and the cutscene names).

## Method

- **The dumps:** `systemic_tasks_1..28.csv` from the game folder, copied to a scratch folder,
  diffed, and grouped by mission.
- **The names:**
  - `game.sprig.xpps` (unpacked earlier into `C:\Apps\_tools\got_misc`) holds, from file offset
    `0x76170`, a table of 16-byte records: a 64-bit id, then a 64-bit pointer to its name. Add
    `0x278` to the pointer to get the file offset of a C string. That gives 11,222 records,
    starting `t_root_single_player`, `t_root_legends_mode`, ...
  - Every id in the dumps (10,059 tasks, 972 missions) is in it.
  - The same ids are found in `game_missions_tsu` (805), `game_missions_iki` (156) and
    `game_missions_all` (1,678), which tells Tsushima's tasks from Iki's.
- **What is not in the repo:** the scripts, the name list and the package. This doc cites only
  the names it needs.
- **The cutscene packages' file names** (`gp_<mission>_<scene>`) gave the order of the prologue's
  scenes.
- Nothing was run in the game, and nothing was written to the game folder or saves.
