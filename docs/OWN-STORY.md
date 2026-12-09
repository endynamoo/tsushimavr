# Our own story from Yuna's bed: the first village (research and design, 2026-12-09)

Branch `research/own-story`, from `test/rolling-25` (57e743a). Target: the beta, Fri 2026-12-18.
Part of the Big Crunch ([BIG-CRUNCH-0.2.md](BIG-CRUNCH-0.2.md)); it builds on
[STORY-STAMP.md](STORY-STAMP.md) (the task graph and how to stamp it), [NO-KATANA.md](NO-KATANA.md)
(the "build around" unarmed mode), [GAME-SOUND.md](GAME-SOUND.md) and the armour research
(`docs/ARMOUR.md` on `research/armour`).

**The owner's design (2026-12-09, mid flat run, after waking in Yuna's bed in the prologue):**
"Can we start building our own story from here? This is the first camp we liberate, and Yuna is
one of the first samurai we recruit. Use her ambient voice lines, disconnect the cutscene stuff and
her scripted dialogue, chop it up so it's like 'yes, I helped you, now let's take back this
village', then you and her fight through the village. Instead of the armoury, the armour and sword
are STOLEN: you go out with your bare hands and make it happen." Added the same day: **Yuna wears
the Legends Hunter (archer) look.**

Lore (STORY-STAMP): the player is the spirit of Jin; Jin died on the bridge; Tsushima is overrun.

Tags:

- **[live]**: the owner's flat run today, `story_probe_1.log` and `story_tasks_1..3.csv` (title,
  new game, the beach, the wake-up in the village; the log stops at 1357 s, on the ridge).
- **[static]**: read from the player's own exe, read only.
- **[data]**: read from the player's own install, read only: the unpacked packages in
  `C:\Apps\_tools` (the task name table, as STORY-STAMP's "Method") and the **file list** of
  `lang_english_audio.psarc` (its manifest only: no audio was read or copied).
- **[guess]**: inferred.

No game data is in this repo. Task, mission and voice-line names are cited as identifiers, as the
other notes cite task names.

## Short answer

| Piece | Feasible for the beta? | Why |
|---|---|---|
| 1. The village as our first liberation | **Yes, riding the game's own two missions** (`m_gp_occupation` holds the village, `m_gp_escape` starts with a fight in it with Yuna) and replacing their stealth path, cutscenes and armoury with our beats. **Not** as a game "camp": the village has no occupation mission | The garrison is staged by the mission's tasks, not a standing camp [live + data] |
| 2. Yuna as a companion | **Beta: the game's own buddy Yuna of `m_gp_escape`** (she follows and fights in that mission). **Our own recruitable Yuna: after the beta** | The game has a full buddy system (`CHeroBuddyManager`, `FOLLOW_HERO_JOB`, `COMPANION_COMPONENT`, buddy barks per character) [static + data]; making her ourselves needs her roster entry, which only her missions load |
| 3. Her voice | **Yes, with one new probe (built here, `story.txt voices`)** | She has 1477 English voice files; ~230 are **systemic** lines (buddy, combat, calls, exertion) that the game plays for any buddy, and ~130 are the two missions' own barks [data]. The game loads every line by name through one function, `+0x5B60D0` [static], which the probe watches and a later filter can gate |
| 4. Our own story framework | **Yes (small)** | Beats driven by things the mod already reads: Jin's place, `spawnsys::DeathsSince` / `AliveCount`, the task graph (the story probe), JinArms events, gear pickups; saved in our own file |
| 5. Bare hands, then the stolen katana and armour | **Yes for a short fight, with one condition**: the game's katana object must exist (hidden) to lend the punches' hits | At this point of the story Jin has **no katana**: the game gives it at `t_inside_armory_collect_katana`. Complete that task early, hide the katana (`no_katana` mode), give it back at the end through a gear pickup |
| 6. Yuna in the Legends Hunter look | **Not for the beta; low to medium after** | The display call `+0x590520` works on an actor with a gear instance (Jin's); Yuna is a story NPC prefab. The Hunter class's look is `ChestArcher` on Jin's rig and `heroine_jpf_hunter_*` on the Legends heroine's. The heroine rig also carries a story woman's body (`heroine_masako_body_*`), so a same-skeleton mesh swap is a lead, not a plan |

**Recommended beta slice** (section 6): "The first village", built on the game's own
`m_gp_occupation` + `m_gp_escape`, with:
- the cutscenes fast-forwarded (the existing skip) and the stealth chain stamped;
- the katana task completed early and the katana hidden (bare hands);
- Yuna's scripted story lines dropped and her systemic barks kept (a voice filter at `+0x5B60D0`,
  after the probe shows it is safe);
- the armoury fight as "take back the village", with our objective, counted by the death feed;
- the katana and armour as a guaranteed gear drop at the end;
- the rest of `m_gp_escape` stamped complete.

**What the owner's probe data still needs:** one more flat run with `story.txt` set to
`probe voices`, from Yuna's bed to the horse (section 7).

## 1. The village after Yuna's bed

### Where it is [live]

- The run's wake-up: `m_gp_occupation` becomes Active at **(-103614, -340897, 5690)** (world cm),
  1135 s into the run, right after `m_gp_invasion_2` completes. Jin stands on the ridge above the
  village at 1167 s (`t_player_wake_on_vista_ridge`, (-103812, -341066, 5690)) and walks off it at
  1357 s (`t_leave_vista_through_squeeze`, (-103954, -340771, 5706)).
- **No game camp is there.** In the owner's occupation dump (`occupation_dump_51.csv`), the
  nearest location with an occupation mission is a bamboo stand 161 m away (`m_bb_komoda`); the
  nearest camp kinds (Farmstead 3, Roadblock 4, Warcamp 5) are 590 m and more away
  (`m_rb_izu_komoda_hamlet`). So the village is not one of the 55 camps that `crunch_occupy`,
  `fortress` and `overrun camps` can flip.
- The village itself (its main street, the armoury) is further down; its centre is not in the
  data we read. The next probe run gives it: each of the mission's `t_goto_*` tasks below
  completes where Jin stands.

### The mission's structure, in the data's order [live: story_tasks_3.csv, names from the table]

`m_gp_occupation` (85 tasks, words 6625..6709), grouped:

| Group | Tasks |
|---|---|
| Wake-up and ridge | `t_start`, `t_polycut_wakeup`, `t_player_wake_on_vista_ridge`, `t_ridge_scene_village_below`, `t_investigate_ridge`, `t_village_scene`, `t_investigate_ridge_complete_conv`, `t_leave_vista_through_squeeze`, `t_move_down_ridge`, `t_goto_stream_bank` |
| Yuna's house, the armour | `t_cross_stream_hide_to_use_door`, `t_enter_yuna_house`, **`t_lookat_armor`**, `t_investigate_yuna_house`, **`t_collect_armor`**, **`t_fade_out_and_equip_armor`**, `t_house_search_complete`, `t_exit_yuna_house_front`, **`t_polycut_meet_yuna`**, `t_yuna_house_*` |
| Stealth tutorial | `t_trainer_crouch`, `t_tutorial_timer_convo`, `t_tutorial_stealth`, `t_check_position`, `t_tutorial_stealth_complete`, `t_convo_callout`, `t_tutorial_stealth_guard_pause` |
| Through the village (scripted) | `t_goto_nearWall`, **`t_kill_scene`**, `t_goto_afterStreet_kill`, crawlspaces (`t_pause_unlock_first_crawlspace`, `t_goto_crawl_shed_tutorial`, `t_player_shedinteract`, `t_wait_MongolEvents`, `t_player_underneath`, `t_events_while_undercrawlspace`, ...), **`t_polycut_catching_up`**, `t_finished_convo_auto_move_yuna`, `t_player_trigger_past_yuna`, `t_pigpen_event`, `t_cross_4way_crossing`, `t_goto_mainstreet`, **`t_main_street_spawns`**, `t_player_near_reiko_cover`, `t_reiko_sees_cart`, `t_wait_forBlockingCart`, `t_sneak_across_square`, **`t_event_surrounded`**, `t_convo_up_help_lines`, rooftops (`t_climbUp_house_roof` .. `t_house3_exterior`) |
| The armoury | `t_goto_armory_window`, `t_arrived_at_armory_window`, `t_timer_to_switch_mission_goal`, `t_armory_window_enter`, `t_armory_window_convo`, `t_inside_armory_check`, **`t_inside_armory_collect_katana`**, **`t_polycut_sword_recovery`** |

Then `m_gp_omi_training` (a flashback training with Shimura: `t_basic_attacks` .. `t_fight_shimura`,
`t_polycut_lessons`, `t_polycut_sword_recovery_b10`), and **`m_gp_escape`**:

| Group | Tasks |
|---|---|
| **The fight in the village, with Yuna** | `t_start_init`, **`t_armory_defeat_mongols`**, `t_pause_attacks`, `t_wait_at_crawlspace_exit`, `t_yuna_exit_armory`, `t_riders_down_road`, `t_player_exited_armory`, `t_trig_upper_armory_exit_ridge`, `t_goto_ridge_with_Yuna` |
| Out of the village | `t_warparty_past_player`, `t_follow_yuna_across_road`, `t_polycut_escapewithouthonor`, `t_train_targeting`, **`t_defeat_first_encounter`**, `t_lead_goto_burning_farmhouse`, **`t_defeat_2nd_enc_help_baby`**, `t_polycut_for_family`, `t_follow_goto_stables`, **`t_defeat_mongols_at_stables`** |
| The horse, the map | `t_pick_horse_conv`, `t_pick_horse`, `t_picked_{dapple,black,ngp,white,deluxe}_horse`, `t_polycut_get_on_horse`, **`t_polycut_map`**, `t_complete` |

Other gear tasks seen [live]: `t_grant_chestintro_gear` (a loose task, active -> none at the
wake-up), `t_give_temp_gear_nosave` (the beach's temporary gear, dropped at the wake-up). So at
the wake-up **Jin owns nothing**: the armour comes at `t_fade_out_and_equip_armor`, the katana at
`t_inside_armory_collect_katana` [guess from the names and the order; the probe run shows it].

### What this means for "a hostile camp we liberate"

- **The garrison is staged, not standing** [guess, strong]: the Mongols come with the tasks
  (`t_main_street_spawns`, `t_wait_MongolEvents`, `t_event_surrounded`, `t_kill_scene`; the
  escape's `t_armory_defeat_mongols`, `t_riders_down_road`, the war party). A mission's
  `ADD_OBJECT_ON_*` rules add them as its tasks go (STORY-STAMP 1). Stamping tasks out of order
  can leave a stage's Mongols unmade.
- **There is no "liberation state" for this place.** It is ours to define: "every hostile within
  R of the village centre is dead", counted by the death feed (section 4).
- Two ways to have a garrison:
  1. **The game's own** (beta): let the mission make its stage. The best stage is
     `m_gp_escape`'s `t_armory_defeat_mongols`: a fight in the village, with Yuna, made for it.
  2. **Ours** (after the beta, or as a top-up): the spawn system's town garrison (`overrun.txt
     towns`: Mongols and Oni made in a hostile roster near a place, `Caller::Overrun`), pointed
     at the village centre instead of a town. Nothing is saved by the game; our file keeps "taken".

### What to stamp or skip (the beta's list)

Each is a request through the tester loadout's path (`+0x6C2520(graph, runtime task, 2, 1, 0)`,
then `+0x6C5B80`), on the game's thread, logged, and switched by `story.txt` words. Unknown 1 of
STORY-STAMP (whether a queued change runs the task's rules) applies to each.

| Do | Tasks | Why |
|---|---|---|
| Fast-forward (no stamp) | every `t_polycut_*` (wakeup, meet_yuna, catching_up, sword_recovery, escapewithouthonor, for_family, get_on_horse, map) | The cutscene skip already fast-forwards them; the task still completes the game's way |
| Complete early (stamp) | the stealth tutorial and the scripted village chain, from `t_trainer_crouch` to `t_armory_window_convo` | We fight, not sneak. The scripted events (`t_kill_scene`, `t_pigpen_event`, `t_event_surrounded`) are the ones that hold the player |
| Complete early (stamp), its result hidden | **`t_inside_armory_collect_katana`** (and the armour pair `t_collect_armor` / `t_fade_out_and_equip_armor`) | The katana object must exist for the punches (section 5). The mod hides it (`no_katana` mode) and the armour's look (retract) until the stash is found |
| Complete (stamp) | `m_gp_omi_training` whole | A flashback training, out of our story |
| Let run | `m_gp_escape`'s first group (`t_armory_defeat_mongols` .. `t_goto_ridge_with_Yuna`) | The fight with Yuna, the game's own |
| Complete (stamp) after our "village taken" | the rest of `m_gp_escape`, with one `t_picked_*_horse` | The horse and the map, as STORY-STAMP's give list |

**Fail states** [unknown]: whether being seen in the village fails `m_gp_occupation` (the game's
stealth prologue may restart at a checkpoint). The escape has its own fail barks
(`m_gp_escape_failbark_a..e`). The probe run checks it: get seen once on purpose.

## 2. Yuna as a companion

### What the game has [static + data]

- **A buddy system.** Exe names: `CHeroBuddyManager` / `HERO_BUDDY_MANAGER(_DATA)`,
  `FOLLOW_HERO_JOB(_DATA)`, `FOLLOW_NPC_COMPONENT`, `COMPANION_COMPONENT(S)`, `ADD_BUDDY_PROFILE`,
  `IS_HERO_BUDDY`, `SET_HERO_BUDDY_SCORING`, `BUDDY_FAIL_ON_DEATH_LIST` / `FAIL_ON_DEATH_IF_BUDDY`,
  `ALLOW_COMPANION_SPAWN`, `SUSPEND_COMPANION_CONV` / `RESUME_COMPANION_CONV`,
  `SHOULD_WARN_ABOUT_FAST_TRAVEL_AWAY_FROM_COMPANION`, relationship words `Buddy`,
  `BuddyIndependent`, `AbandonedBuddy`, `AllowBuddy`.
- **Every story ally speaks the same buddy bark set** (the `b_buddy_*` lines, section 3): Yuna
  71, Ryuzo 55, Shimura 42, Ishikawa 40, Tenzo 16, Masako 16, Yuriko 12 [data]. So following,
  helping, reviving and looting are one systemic behaviour with a voice per character, not
  per-mission scripts.
- **Where Yuna is a buddy:** `m_gp_escape` (`t_follow_yuna_across_road`, `t_follow_goto_stables`,
  three fights with her), and many later story and side missions (`t_lead_yuna_*`,
  `t_follow_yuna_*`, her tales `SilverYuna`) [live names].

### Ways to have her with us

| Way | How | Beta? | Risk |
|---|---|---|---|
| **A. The game's own buddy in `m_gp_escape`** | Let the escape's first group run; Yuna follows and fights with the game's AI. Our beats ride on top | **Yes** | Her conversations are scripted: with the story lines filtered (section 3) a conversation may wait for a line that never comes [guess]. The probe shows what she waits on |
| B. Keep her after the escape | Stamp the escape complete but keep Yuna: the mission's `REMOVE_OBJECT_ON_COMPLETE` likely takes her away [guess] | No | Story scripts own her; the add hook must not free her (bout 241) |
| C. Spawn her ourselves as an ally | The spawn system's ally path (Ghost Host's clones, the Spirit Dog: `Faction::Ally`, faction Japanese, hero relationship Buddy, `+0x69F4B0`, led by RoomMove's move commit) needs a roster **entry** of her kind. Only her missions' rosters hold one, resident only while they are | After | Medium-high: the entry is resident only in her missions; her buddy profile (`ADD_BUDDY_PROFILE`) and follow job are not ours yet |
| D. An ally stand-in | A Japanese or Ronin systemic ally (encounter kinds Japanese / RoninX, side 1) turned to Jin, Yuna's voice played on her by our director | After (fallback) | Not Yuna's look |

**Risk of story scripts owning her:** high in A and B. Mitigation: we never free or take out her
person (retire through the game, as the spawn system does); we stamp her mission only after our
beat "village taken"; the voice filter is off until the probe proves it safe.

## 3. Her voice

### What the game has [data: the file list of `lang_english_audio.psarc`]

- The archive lists **29,380 voice files** named **`<line>~<speaker>[+<take>].wem`**. Speakers:
  `hero` 7557, **`yuna` 1477**, `shimura` 967, `gyozen` 867, `ishikawa` 859, `masako` 682,
  `ryuzo` 478, the generic Mongol voices `gv_mongol01..06` (~350 each), villagers `gv_male*`,
  `gv_female*`, `ped_*`, ...
- **Yuna's lines by kind** (prefix of the line name):

| Kind | Lines (Yuna) | Examples (names only) | Generic? |
|---|---|---|---|
| Buddy barks `b_buddy_*` | 71 | `b_buddy_help` (7), `b_buddy_enemy_proximity` (5), `b_buddy_lead_suspend` (5), `b_buddy_standoff_ready` (5), `b_buddy_throw_knives` (5), `b_buddy_distract_lure` (5), `b_buddy_revive` (3), `b_buddy_loot_corpse` (3), `b_buddy_loot_chest` (3), `b_buddy_pet_horse` (5), `b_buddy_resume` (1), gather lines (arrows, kunai, bombs, chi, ...) | **Yes**: the systemic buddy set |
| Legends buddy barks `b_buddy_legends_*` | 69 | `b_buddy_legends_lets_go` (4), `_kill_last_enemy` (8), `_chat_thanks` (4), `_chat_help` (4), `_chat_on_my_way` (4), `_chat_defend` (3), `_difficult_kill` (3), `_enemy_oni` (4), `_defense_overrun` (3), `_defense_threatened` (3), `_ping_enemy` (3) | **Yes**: short, mission-free ("let's go", "that's the last of them" [guess from names]) |
| Combat `b_combat_taunt` | 15 | | Yes |
| Exertion `b_exert_*` | 31 | breathe, injured, tired, lift | Yes |
| Calls `c_nag_call_hero*`, `c_nag_search_*`, `c_interrupt_*` | 45 | calling Jin near, far, whispered; interrupt / resume | Yes |
| `m_gp_occupation_*` | 82 | `_bark_yuna_clear_a/b`, `_bark_yuna_move`, `_bark_yuna_quiet_a/b`, `_bark_yuna_still`, `_hint_down_*`, `_hint_roof_*`, `_loot_intro`, `_loot_exit_*`, `_raidparty*`, `_road_*`, `_yuna_house-02/04/05`, `_yuna_down*`, `_wat_sword-01/03`, `_catching_up_*` | Mixed: the `bark_yuna_*` and `hint_*` are short mission barks; the `catching_up` and `yuna_house` ones are the scripted conversation |
| `m_gp_escape_*` | 47 | `_mongols_a/b`, **`_mongolskilled`**, `_trouble*`, `_followbark_a..c`, `_stealthbark_a..h`, `_failbark_a..e`, `_littlefurther`, **`_gearup_complete`**, `_gearup_generic`, `_find_armor`, `_findsamurai`, `_findhorses`, `_findstables*`, `_tanto*` | Mostly short barks of that fight; reusable at our beats |
| Other story, tales, trainings | ~1100 | `m_sp_otsuna_*`, `m_gp_yarikawa_*`, `m_tr_backstab_*`, ... | No |

The words of each line are not in the file list. **Picking the lines for a beat needs a listen**
(the owner, in the game: the probe's log names each line as she says it).

### How the game plays a line [static]

- **The voice-file loader:** `+0x5B60D0(out, name, request)` appends `.wem` (the string
  at `+0x1139048`) to `name` and asks the streamer (`+0x78D6C0`). Its callers are the line
  players: **`+0xB63450`** (it first resolves the line through **`+0xAC8290`**, whose failure
  logs `line %s~%s not found`: a line is looked up by **line and speaker**), `+0x724C40` and
  `+0xABD72A`.
- The audio interface's PostEvent wrapper `+0xAC8CB0` passes Wwise external sources (count and
  array) through to `AK::SoundEngine::PostEvent` `+0xF20830`: the loaded file is very likely
  played as an **external source** of a generic voice event [guess].
- Script natives of the same system (names; their functions are not paired yet, the registrar's
  shift by one applies): `ADD_BARK`, `REQUEST_WARNING_BARK`, `IS_BARKING_ENABLED`,
  `SHUFFLE_BARKS`, `PLAY_CONVERSATION`, `PLAY_CONVERSATION_WITH_ACTORS`, `ADD_CONVERSATION`,
  `ADD_LINE`, `VOICE_LINE`, `VOICE_LINE_DATABASE`, `CONVERSATION_ACTORS`, `SPEAKER_SITE`,
  `CAN_INTERRUPT_CONVERSATION`; classes `CBarker`, `CBark`, `CConversation`,
  `CConversationBlackboard`, `CSpeakerSite`.
- The game's Wwise has `DynamicDialogue::ResolveDialogueEvent` linked too; whether it is used is
  not known.

### Built now: `story.txt voices` (read only)

- A mid hook at the loader's first instruction (`+0x5B60D0`, its 13 bytes checked first, else
  off with one log line). It reads the name (rdx) and the caller (the return address) and hands
  them to the control thread. **Nothing is changed.**
- Each name's **first** time is one line in `story_probe_N.log`:
  `  123.4 s voice b_buddy_help~yuna+03 | bark, speaker yuna, take 3 | from +0xB636CB`.
  Later times only count. 4096 names at most a session.
- Pure part in `StoryProbe.h` (`ParseVoiceLine`, `KindOfLine`, `VoiceTally`, `VoiceLogLine`),
  tested in `story_probe_selftest`. With `probe` and `voices`, both logs go to the same file, so
  each line sits between the task changes it came with.
- Off in safe mode; `off` turns both words off; the file was already in the launcher's
  development switches and the uninstaller.

### The director (after the probe; design)

1. **Filter** (beta, if the probe shows it is safe): at the same loader, while our story owns
   the village, refuse the loads of Yuna's **story** lines (`m_gp_occupation_*`, `m_gp_escape_*`
   minus a keep list), and let her systemic lines through. A refused load must leave the line
   player's "not found" path, not a wait: the probe's run shows whether a conversation stalls.
2. **Play** (after the beta): play a chosen line on her through the game's own line player,
   `+0xB63450`'s class (or the native behind `REQUEST_WARNING_BARK` / `PLAY_CONVERSATION`). Needs
   that function's arguments (a speaker object, the line key that `+0xAC8290` resolves). The probe
   gives the caller per line; one static pass on `+0xB63450` then gives the call.
3. **Beats** ("yes, I helped you, now let's take back this village", assembled from her lines;
   the owner picks the takes by ear):
   - wake-up: one of `m_gp_occupation_yuna_house-*` (her house lines) [candidate];
   - "let's go": `b_buddy_legends_lets_go+01..04`, `m_gp_escape_gearup_generic-01`;
   - fight start: `m_gp_escape_mongols_a/b-01`, `b_combat_taunt+*`;
   - during: `b_buddy_enemy_proximity+*`, `b_buddy_help+*`, `b_buddy_revive+*`;
   - village taken: `b_buddy_legends_kill_last_enemy+*`, `m_gp_escape_mongolskilled-01`;
   - the stash found: `m_gp_escape_gearup_complete-01`, `b_buddy_legends_chat_thanks+*`.
   No new recordings, no synthesis, no audio shipped: the mod asks the game to play its own lines.

## 4. Our own story framework

A small mod-side quest system, pure where it can be (tested), the game side thin.

- **A story** = an id, a start condition, beats in order, a completion and rewards.
- **A beat** = trigger(s) and action(s):
  - Triggers: Jin within R of a place (the story probe's `Where`, any position read); a task's
    state (the story probe's pass: `m_gp_escape` Active, `t_armory_defeat_mongols` complete);
    hostiles dead (`spawnsys::DeathsSince` within R of the village centre: "N killed") and none
    alive (`spawnsys::AliveCount` plus the census within R); a gear pickup taken (`GearGame`);
    a JinArms event (`Owned` katana); a timer.
  - Actions: play a line (director); stamp a task (the stamp's request); spawn a wave
    (`spawnsys`, `Caller::Overrun` style, with a cap); drop a guaranteed gear item
    (`GearGame AddGround`, katana / armour kinds exist in `Gear.h`); set the kit (JinArms: the
    katana owned or not); show the objective (the VR menu / floating text panel).
- **Saved in our own file**, per mod save slot, next to the gear file: `tsushimavr_story.json`
  (or a section of the mod save `slot_<slot>.json` on `feat/crunch-save`): the story's id, the
  beat reached, "village taken", "stash taken", the kit. Read at load, written at each beat
  (atomic). The game's save is never edited by it; the stamps it asked for are the game's own
  progress (STORY-STAMP).
- **The game's task graph** is stamped so its own story does not compete (section 1's list);
  every stamp logged and undoable by word.
- **The first story, "The first village":**
  1. Wake (the wake-up task Active, Jin at the bed): kit = no katana, no armour; line: her house.
  2. Out of the house: the stealth chain stamped; objective "Take back the village"; line: "let's go".
  3. The fight: `m_gp_escape` running, the village's Mongols (the game's stage, topped up by ours
     if fewer than N); barks from the director or the game's own buddy barks.
  4. Village taken: no hostile alive within R, at least N dead since step 2; line: "that's all of
     them"; the stash pickups appear (katana, armour) at the armoury.
  5. Stash taken: kit = katana owned (JinArms `Owned`), armour look on; line: thanks.
  6. Leave: the rest of `m_gp_escape` stamped; the open world (STORY-STAMP's give list).

## 5. Bare hands in this village

- **The mode exists:** `no_katana.txt` (feat/no-katana, in `test/rolling-25`): no draw from the
  hip, the katana and scabbard hidden (joint 592 collapsed), no game katana moves, LB never to the
  game, punches and taken enemy weapons only; **the hidden katana object lends the hits**
  (`arms::ChooseLender`). Not yet tested in the headset (NO-KATANA "To test").
- **The catch in this village:** the build-around assumes the katana object exists. Here Jin has
  none until `t_inside_armory_collect_katana` [guess, strong; the probe's gear lines confirm].
  With no lender, **no punch lands** (NO-KATANA "What breaks" 1). So the story completes that
  task early (stamped), keeps the katana hidden by the kit, and "gives it back" at the stash. The
  tanto: none at this point of the story either [guess]; the kit says none.
- **Is a short fight feasible?** Yes, if kept short:
  - Every enemy hit lands unless the arm guards or a held blade meet it (no game block without a
    katana). So: 3 to 5 Mongols, staged in twos, with Yuna drawing some of them.
  - First kill by fists, then the dropped sword (`enemy_weapons.txt take`: katanas, sabres, elite
    swords).
  - Mushin, Iai, the challenge and Chi-Homura are gated off with no katana (NO-KATANA); fine for
    an opening.
- **The stolen katana and armour:** a guaranteed drop at the armoury (`AddGround`), each a
  gear item; taking the katana flips the kit (katana owned: the belt shows it, LB and the draw
  come back); the armour goes on through the display path (`+0x590520`, ArmorChest; ARMOUR.md 4).
  The game's own inventory already holds both (from the early stamp), so nothing is lost if the
  mod is removed.
- **Risk:** `t_inside_armory_collect_katana` completed early may run its own rules (the katana
  drawn in a cutscene, `t_polycut_sword_recovery` started). The cutscene skip covers the cutscene;
  the kit hides the katana from the next image.

## 6. Yuna in the Legends Hunter look (the owner's addition)

What the armour research found (`docs/ARMOUR.md` on `research/armour`) [static + data]:

- The Legends **Hunter** skins are `LEGSKINK 271..` (`Hunter01..17`, `HunterRaid01..03`,
  `HunterNature01..03`, `HunterDamaged01..03`, `HunterAloy`), drawn by
  `SET_DISPLAYED_LEGENDS_SKIN_IN_SLOT` (Body = skin slot 2; its handler not yet found).
- The Hunter class's base look is **`ChestArcher` (GEARK 273, Tadayori's Armor)**, a story gear
  on **Jin's** rig (`hero_archer_horizon_*` in `hero.xpps`). The Legends heroine's Hunter meshes
  are `heroine_jpf_hunter_*` (hair, headbands, blindfold) and `heroine_archer_hat_*` in
  `heroine.xpps`.
- The display-only look call **`+0x590520(actor, slot, kind, cosmetic, tier)`** sets an actor's
  displayed gear record. Its actor needs a gear instance (the hero's gear manager); it is
  overwritten at the actor's own refreshes.

Feasibility:

| Way | How | Feasible? | Risks |
|---|---|---|---|
| a. `+0x590520` on Yuna | Call it with Yuna's actor, ArmorChest, `ChestArcher` | **Low** [guess]: Yuna is a story NPC prefab; no sign she has a hero gear instance. A probe answers it safely (read her actor's gear pointer; call only in the yard save) | A call on an actor with no gear record may crash; the story's refresh overwrites it |
| b. A Legends skin on Yuna | `SET_DISPLAYED_LEGENDS_SKIN_IN_SLOT` | Low: the skins are made for the Legends heroine's body | Same as a; the handler is not found yet |
| c. A mesh swap on a shared skeleton | **Lead:** `heroine.xpps` holds `heroine_masako_body_*` and `heroine_ped_female_body_*`, so story women are built on the heroine rig [data]. If Yuna is too, the Hunter meshes fit her skeleton; the mod would show them on her through her prefab's own options (`ApplyFlavors +0x590A40` adds only options her prefab carries: LEGENDS-LOOKS) | Medium, after the beta | Her prefab does not carry Hunter options: needs a model-level swap (the asset pipeline), and the meshes are the game's (fine at runtime, never in the repo) |
| d. A Legends heroine as the companion body | Spawn the Legends heroine prefab as an ally, in a Hunter skin, with Yuna's voice | **Low** | Legends heroes are player prefabs with no ally AI (Legends has no bots [guess]); not resident in story |
| e. Keep Yuna's look; the Hunter look as a reward for Jin | `ChestArcher` on Jin through the display path (ARMOUR.md 4) | **Yes** (Jin's rig) | None new |

**Recommendation:** beta: Yuna as she is. After the beta: one read-only probe of Yuna's actor
(her prefab's name, whether it has a gear record, her skeleton) when she is present (the escape),
then decide between c and a stand-in.

## 7. Step plan

| # | Step | When | Days | Depends | Risk |
|---|---|---|---|---|---|
| 0 | **Done:** `story.txt voices` (this branch) | - | - | - | None (read only) |
| 1 | **The owner's probe run #2** (below) | now | owner 0.7 h | 0 | None |
| 2 | Read the run: the village centre and stages, the gear tasks, Yuna's lines and their callers, whether seen = fail | beta | 0.5 | 1 | None |
| 3 | Story words in `story.txt`: `first_village` stamps (stealth chain, the katana early, the training); the cutscene skip on; each stamp logged | beta | 1 | 2, STORY-STAMP's `stamp_test` | **High**: unknown 1 (rules on queued changes), soft-locks |
| 4 | Kit from the story (no katana, no armour) instead of a file; the stash pickups; the kit flips on pickup | beta | 1 | JinArms, GearGame | Medium (the no-katana mode untested in the headset) |
| 5 | The beat runner and our save file; "village taken" by the death feed; the objective text | beta | 1.5 | spawnsys, mod save | Medium |
| 6 | The voice filter (story lines out, barks in), switched by a word, default off | beta (if 2 says safe) | 0.5 | 2 | Medium (a stalled conversation) |
| 7 | The director plays chosen lines (`+0xB63450`'s call) | after | 2 | 2 | Medium-high |
| 8 | Our own garrison at the village (overrun towns at a custom place) | after (or beta top-up) | 0.5 | overrun | Low-medium |
| 9 | Yuna kept or spawned as our ally after the escape; recruitable | after | 3+ | 2, spawnsys ally | High |
| 10 | Yuna's look (probe, then c or a stand-in) | after | 2+ | 9 | High |

**The beta's safe fallback:** the prologue as the game has it, the cutscene skip on, `no_katana`
off; only the voice probe and our objective text on top. Nothing is stamped.

### The owner's probe run #2 (flat window, a spare slot, about 40 minutes)

1. `story.txt` in the game folder with the words `probe voices`. Start from TsushimaVR.exe,
   `seamless_boot` off. The cutscene skip may stay on.
2. Load the save at Yuna's bed (or a new game in a spare slot and play to it).
3. Play `m_gp_occupation` as the game wants, to the armoury; **once, get seen on purpose** in the
   village, and note what happens (fight, restart, fail).
4. **Ctrl+F8** before and after the armoury (the katana), and once in the house (the armour).
5. Play `m_gp_escape`: the armoury fight with Yuna, out of the village, the two fights, the
   stables, the horse. Stay near her in each fight (her barks).
6. Send `story_probe_*.log`, `story_tasks_*.csv`, `tsushimavr.log`.

It gives: the village's centre and layout (the `t_goto_*` positions), the stages' timing, which
task gives the katana and armour, every line Yuna says with its kind and its caller, and whether
being seen fails the mission.

## From the 2026-12-09 flat run

**[live]**: the owner's full flat run, bout 247, 12:39 to 13:55. It used `story.txt` = `probe`
(no `voices`, so no voice data) with the mod off, so every cutscene ran at full length.
STORY-STAMP has the whole prologue, its gear tasks and stamp list A (the shore). This section is
stamp list B: **the first village with Yuna, then the fight up to Castle Kaneda** (the owner's
campaign: start in the occupied village, which the owner calls Komoda town, and fight up to
Kaneda castle). The village's own name is not in the data. Its nearest named places are
Komoda's (`m_bb_komoda`, `m_rb_izu_komoda_hamlet`), and the beach before it is Komoda beach.

### The village's layout [live: Jin's place as each task changed]

| Place | Jin at (world cm) | Task |
|---|---|---|
| Wake-up on the ridge | `(-103614, -340897, 5690)` | `m_gp_occupation` Active, `t_polycut_wakeup` |
| Yuna's house: the armour | `(-108816, -337817, 5004)` | `t_collect_armor` -> `t_fade_out_and_equip_armor` |
| Yuna met outside | `(-108882, -337359, 5008)` | `t_polycut_meet_yuna` |
| The first kill (scripted) | `(-110593, -337343, 4912)` | `t_kill_scene` |
| The crawlspace shed | `(-114839, -337612, 4768)` | `t_player_shedinteract` |
| The pigpen | `(-119436, -336443, 4243)` | `t_pigpen_event` |
| Main street (Mongols placed) | `(-120817, -333020, 4193)` | `t_main_street_spawns` |
| **Main square** | `(-118940, -329176, 4203)` | `t_sneak_across_square`, then `t_event_surrounded` at `(-118886, -328831, 4222)` |
| Rooftops, house 3 | `(-119740, -327930, 4824)` .. `(-123751, -325366, 4203)` | `t_cross_rooftop_house1` .. `t_house3_exterior` |
| **The armoury** (window, inside) | `(-125397, -326044, 4077)`, `(-125750, -326144, 4123)` | `t_arrived_at_armory_window`, `t_inside_armory_collect_katana` |
| The armoury fight with Yuna | `(-126880, -326247, 4101)` .. `(-126306, -326562, 4101)` | `m_gp_escape`'s `t_armory_defeat_mongols` (141 s) |
| Ridge above the road | `(-126861, -322706, 3711)` | `t_goto_ridge_with_Yuna` |
| First fight on the road | `(-124298, -319568, 3109)` | `t_defeat_first_encounter` |
| The burning farmhouse | `(-124504, -314753, 3330)` | `t_defeat_2nd_enc_help_baby` |
| The stables fight | `(-125709, -313038, 3313)` .. `(-125304, -311998, 3101)` | `t_defeat_mongols_at_stables` (32 s) |
| The horse pick | `(-125987, -309297, 3115)` | `t_pick_horse`, `t_picked_black_horse` |

- **The village spans** about 180 m (x -108800 .. -126900) by 120 m (y -337800 .. -325600).
  It runs from Yuna's house in the east to the armoury in the west.
- **Its centre for "village taken"** is the main square, **`(-119000, -329500, 4200)`**. A
  radius of 100 m covers the street, the square, the rooftops and the armoury.
- **Fail states:** the owner was not seen in the occupation, so being seen is still untested
  (unknown 2). The run did show one failure in `m_gp_escape`. At 3074.7 s, during the farmhouse
  fight, the mission went back to its checkpoint `t_synch_pre_first_encounter`. Jin was put back
  at `(-124559, -319992, 3140)`, and the two fights ran again. So a death restarts at the last
  `t_synch_*` task, and the escape's tasks roll back with it.

### Gear: which task, and when [live]

- **Armour:** `t_fade_out_and_equip_armor` (word 6641) completes at 1501.5 s, 65 s after
  `t_collect_armor` (6640).
- **Katana:** `t_inside_armory_collect_katana` (6708) is active from 2160.4 s. It completes with
  `t_polycut_sword_recovery` (6709) and the whole mission at 2247.5 s, in the load to the Omi
  flashback.
- **At the wake-up** `t_grant_chestintro_gear` and `t_give_temp_gear_nosave` go to none: Jin owns
  nothing then (confirmed).
- **The training gives nothing.** No unlock task changes in `m_gp_omi_training`. Heal and the
  standoff come at Kaneda's `t_trainer_standoff`.

### Stamp list B: the first village, then the fight up to Kaneda

Requests as STORY-STAMP section 1 describes; words from the run's graphs (the same in the new game
and the owner's save). **K** keeps the game's own gameplay. **S** stamps a task complete. **F**
lets the cutscene skip fast-forward it (the task still completes the game's way).

| # | Piece | Words | Do | Time saved in this run |
|---|---|---|---|---|
| 1 | `m_gp_invasion`, `m_gp_invasion_2` (the beach) | 2515..2577, 6614..6624 | S, all | 17.8 min |
| 2 | Wake-up, ridge, down to the stream | 6625..6634 | S (`t_polycut_wakeup` F) | 4.0 min |
| 3 | Yuna's house | 6636..6648 | S. The armour pair 6640/6641 is **stolen**: complete it and hide the look, or leave it out (section 5) | 4.6 min |
| 4 | The stealth chain, the crawlspaces, the square, the rooftops | 6635, 6649..6704 | S, except the stages that place Mongols if we want them: `t_main_street_spawns` (6682), `t_event_surrounded` (6689). `t_polycut_catching_up` (6663, 247 s) F or S | 8.4 min |
| 5 | The armoury, the katana | 6705..6709 | `t_inside_armory_collect_katana` S early and hidden (`no_katana`); `t_polycut_sword_recovery` F | 1.5 min |
| 6 | `m_gp_omi_training` | 6711..6728 | S, all | 9.9 min |
| 7 | **The armoury fight with Yuna** | 6740..6748 | **K**: our "take back the village" | - |
| 8 | Out of the village: the road fight, the farmhouse, the stables | 6749..6763 | **K** for the three fights (6756, 6758, 6762); S for `t_follow_yuna_across_road` (6752) and the war party (6749, 6750); `t_polycut_escapewithouthonor` (6753) and `t_polycut_for_family` (6759, 99 s) F | 2 min |
| 9 | The horse and the map | 6764..6774 | S, with one `t_picked_*_horse` | 1 min |
| 10 | `m_gp_assault`: the ride in, the walk with Yuna | 6776..6781 | S (`t_walk_talk_yuna_to_front_bridge` is 95 s) | 2 min |
| 11 | **The castle fights** | 6782..6809 | **K**: the standoff (6782, 6783; it unlocks heal and standoff), the main gate (6784), tier 1 and the hwacha (6789..6797), the shieldman (6799), the courtyard (6801..6803), the bridge gate (6806) and **the fight across the bridge** (6808). S for `t_polycut_separate_ways` (6798) | - |
| 12 | The Khan | 6810..6813 | `t_polycut_3_confronting_khotun` (86 s) F; **`t_fight_khan` K** (26 s); `t_polycut_broken` F | 2 min |
| 13 | Then | - | STORY-STAMP's list A from `m_gp_funeral` on: the funeral S, `m_gp_storm` S, Jin at the shore `(60334, -266742, -453)`. **Campaign B ends where list A starts** | 9 min |

- **Played this way,** from the village to the shore is about 11 minutes of play: the escape and
  the assault took 17 minutes in the run, 6 of them cutscenes and scripted walks. The flat run took
  50 minutes from the wake-up to the shore (1135 s to 4141 s), with the occupation's stealth, the
  training and every cutscene.
- **Mongols in the village:** the occupation's guards come with its stages (`t_main_street_spawns`
  was active 245 s; `t_wait_MongolEvents`, `t_kill_scene`). Stamping rows 2 to 4 removes them
  [guess, strong]. The village fight is then `m_gp_escape`'s armoury wave plus our own garrison
  (section 1, "Two ways").
- **The entry point:** stamping step 1 alone may not start `m_gp_occupation`. In the game it went
  Unavailable -> Active straight after a load, with Jin on the ridge (1111.3 s complete, 1135.4 s
  active). If the stamp doesn't run that load (unknown 1), request it Active and write Jin to
  the ridge or to Yuna's house.
- **Friendly people:** the occupation's end makes `m_am_ariake_temple` Available (temple life,
  criers). For an enemy-held world, request it back to 0.

## Unknowns

1. Whether a queued task change runs its rules (STORY-STAMP unknown 1).
2. Whether being seen fails `m_gp_occupation`.
3. ~~Which task gives the katana and the armour~~: answered, `t_inside_armory_collect_katana`
   and `t_fade_out_and_equip_armor` ("From the 2026-12-09 flat run").
4. Whether a refused voice load stalls a conversation.
5. The line player's call (`+0xB63450`'s arguments) and the meaning of each line (a listen).
6. Yuna's prefab, skeleton and gear record.
7. Whether `t_inside_armory_collect_katana` completed early starts its cutscene or a draw.

## Method

- **Tasks:** `story_probe_1.log` and `story_tasks_3.csv` from the game folder, named with the
  package table of `game.sprig.xpps` (STORY-STAMP "Method"), grouped by mission. The occupation
  dump `occupation_dump_51.csv` for the places near the wake-up.
- **Voice lines:** `lang_english_audio.psarc` is a DirectStorage archive (`DSAR`, LZ4 blocks)
  around a PSARC (zlib) whose first entry is the file list. Only the header, the table of
  contents and that list were decompressed (a scratch script, not committed); no audio entry was
  read. The names were counted by speaker and prefix.
- **Static:** the exe's strings (the buddy, bark and conversation names); xrefs of
  `line %s~%s not found` (`+0x1232E30`, used at `+0xAC882F` in `+0xAC8290`) and `.wem`
  (`+0x1139048`, used in `+0x5B60D0`); direct callers of `+0xAC8290` (`+0x5B4DED`,
  `+0x5B4FA0`, `+0x988EB0`, `+0xB63450`, `+0xB6B59C`) and of `+0x5B60D0` (`+0x724C40`,
  `+0xABD72A`, `+0xB63450`); the PostEvent wrapper `+0xAC8CB0`.
- **Clean room:** no other game's or mod's code or assets; nothing of the game's data in the repo.
- Nothing was run in the game, and nothing was written to the game folder or saves.
