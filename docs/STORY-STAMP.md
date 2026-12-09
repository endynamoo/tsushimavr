# The story stamp: a new game in our world (research and design, 2026-12-09)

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
| Horse | `t_heroscript_horse`, `cosmetic_*_horse_default` complete. The horse pick is in `m_gp_escape` (`t_pick_horse`, `t_picked_*_horse`) |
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
| The horse | `m_gp_escape`'s pick (`t_pick_horse` with one `t_picked_*_horse`), `t_heroscript_horse`, `cosmetic_saddle_horse_default`, `cosmetic_armor_horse_default`; whistle `t_train_player_whistle` | The pick sets which horse; choose one, complete only it |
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

## Unknowns

1. Whether a queued state change runs the mission's rules (rewards, objects, locks). The write
   test settles it.
2. The shore's coordinates and the checkpoint (the probe).
3. Which task gives the katana and the first armour (the probe, step 4).
4. Whether Jin with no katana has the weapon object the punch's damage uses.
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
