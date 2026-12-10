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

**Where it stands at 0.2 (2026-12-09 evening):** this page is still a beta design; nothing of it
is built except the read-only `story.txt voices` log (3). What 0.2 has instead is the **spirit
start** (STORY-STAMP.md, `story.txt` `stamp`): at the beach ride's dismount the whole prologue,
Yuna's village (`m_gp_occupation`) included, is stamped Complete under the black, and the grown
Jin wakes on the shore after the bridge. A story from Yuna's bed would need stamp list B (1, "From
the 2026-12-09 flat run") in place of that.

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

## Voice run 2026-12-09

**[live]**: the owner's voice probe, bout 248, flat, `story.txt` = `probe voices`. It ran from
Yuna's bed through the village, the armoury and the armoury fight, to the farmhouse.
`story_probe_2.log` has 224 first loads (each name once) and the task changes.

- **Times** are seconds since the probe started (about 14:11:34). The log's last line is at
  **1000.9 s** (about 14:28): `t_follow_goto_stables` (6760) had just gone active. **The stables
  fight and the horse are not in the log.** The next start (14:31:35) reported that the last start
  "did NOT close normally". That start overwrote `tsushimavr.log`, so it holds nothing of the run.
- **Two passes of the wake-up.** At 71.2 s the game went to the title, and at 103.3 s a save
  from before the wake-up loaded (all of `m_gp_occupation` went back to Unavailable). The
  wake-up then ran again from 151.5 s. This was a reload, not a failure.
- **A load is not proof of a play.** At 39 to 42 s and 415 to 419 s, a dozen villager and Mongol
  lines from other missions load within 2 s. That looks like a crowd being given its lines when it
  spawns. Yuna's lines load one at a time, each within a second of the task that calls for it, so
  for her a load is very likely the moment she speaks [guess, strong].
- **Every line has the same caller.** All 212 `line~speaker` loads come from **`+0xB636CB`**,
  the return from the loader inside the line player `+0xB63450`. That includes barks, calls,
  story lines, Yuna, Jin and the Mongols. The other callers (`+0x724C71/+0x724C8A`,
  `+0xABD8DE/+0xABD94B`) load only the polycut and movie audio (`s_gp_*`, `v_gp_*`, `splash_pc`).
  **So the caller cannot tell a story line from a bark. The filter has to go by name and speaker.**

### 1. Every Yuna line heard (38 different lines)

- **Systemic or companion barks: none.** Yuna did not say a single `b_buddy_*`, `b_combat_*`,
  `b_exert_*` or `c_nag_*` line. That held in the armoury fight too, with the owner fighting next
  to her. **In the prologue the game does not run her buddy barks.** If our companion is to have
  them, we must play them ourselves (the director's Play step).
- **Story lines: all 38.** Each one is `m_gp_*`, which the probe labels as kind `story`, take -1,
  from `+0xB636CB`. Thirty belong to `m_gp_occupation` and eight to `m_gp_escape`. The task in the
  table is the newest active task of the mission when the line loaded (word in brackets).

| s | Line (`~yuna`) | Task active | Class |
|---|---|---|---|
| 315.2 | `m_gp_occupation_yuna_house-05` | `t_yuna_house_goto_window` (6646) | plot |
| 329.4 | `m_gp_occupation_no_talk-02` | `t_yuna_house_goto_woodpile` (6648) | plot |
| 346.4 | `m_gp_occupation_yuna_down-01`, `-02` | `t_yuna_house_goto_woodpile` (6648) | plot |
| 385.7, 387.1 | `m_gp_occupation_yuna_down_outro-01`, `-03` | `t_check_position` (6651), `t_goto_yuna_house_to_front_fence` (6655) | plot |
| 392.3 | `m_gp_occupation_bush-01` | `t_goto_nearWall` (6657) | stealth hint |
| 395.9 | `m_gp_occupation_killped_alt-02` | `t_pause_guard_moves_from_kill` (6659) | plot |
| 408.0 | `m_gp_occupation_save_jito-02` | `t_goto_crawl_shed_tutorial` (6662) | plot |
| 430.7 | `m_gp_occupation_nextcrawl-01` | `t_wait_MongolEvents` (6668) | stealth hint |
| 438.3 | `m_gp_occupation_murderped-02` | `t_events_while_undercrawlspace` (6670) | plot |
| 442.2 | `m_gp_occupation_no_help-01` | `t_timer_unlock_crawlspace_exit` (6671) | plot |
| 450.5 | `m_gp_occupation_raidparty_intro-01` | `t_goto_middle_vista` (6673) | plot |
| 457.3 | `m_gp_occupation_squeezethrough-01` | `t_goto_beginning_pigpen` (6677) | stealth hint |
| 488.4, 493.9 | `m_gp_occupation_road_blocked-01`, `road_blocked_alt-01` | `t_player_near_reiko_cover` (6684), `t_wait_forBlockingCart` (6686) | plot |
| 499.2 | `m_gp_occupation_road_yunago_alt-01` | `t_wait_forBlockingCart` (6686) | stealth hint |
| 505.0 | `m_gp_occupation_mainroad_delay-01` | `t_sneak_across_square` (6688) | stealth hint |
| 512.7 | `m_gp_occupation_roof_guards-02` | `t_event_surrounded` (6689) | stealth hint |
| 522.0 | `m_gp_occupation_wat_roof-03` | `t_cross_rooftop_house1` (6692) | stealth hint |
| 525.1, 528.0 | `m_gp_occupation_wat_roof_alt_b-01`, `-03` | `t_goto_between_house1and2` (6693) | stealth hint |
| 539.1 .. 542.2 | `m_gp_occupation_loot_intro-01`, `-02`, `-04` | `t_goto_jumpInto_house3` (6695), `t_goto_house3_bottomStairs` (6697) | loot hint |
| 555.4 | `m_gp_occupation_loot_exit_house-01` | `t_pause_unlock_house3_crawlspace` (6699) | loot hint |
| 560.6 | `m_gp_occupation_wat_sword-01` | `t_house3_usecrawlspace_to_exterior` (6700) | plot (the sword) |
| 567.8, 568.4 | `m_gp_occupation_buyer_callout-01`, `buyer_dead-01`, `-02` | `t_goto_armory_window` (6702), `t_armory_window_enter` (6705) | plot |
| 892.9, 901.2 | `m_gp_escape_findstables-01`, `-06` | `t_wait_at_crawlspace_exit` (6743), after the armoury fight | escape |
| 956.3 .. 959.8 | `m_gp_escape_stagingcamp-04`, `-06`, `-07` | `t_goto_ridge_with_Yuna` (6748), `t_warparty_past_player` (6749), `t_follow_yuna_across_road` (6752) | escape |
| 982.2, 986.0 | `m_gp_escape_trouble-04`, `trouble_wat-03` | `t_lead_goto_burning_farmhouse` (6757) | escape |
| 1000.9 | `m_gp_escape_littlefurther-01` | `t_follow_goto_stables` (6760) | escape |

Jin (`hero`) has 31 lines in the same scenes (`m_gp_occupation_on_wakeup`, `_komoda_fallen`,
`_post_squeeze`, `_search_armor`, `_armor_on`, `_search_whetstone`, `_sword_search_e`, and the
other half of each conversation above). Their caller is the same.

### 2. Keep or block, for our companion in our story

Stamp list B stamps rows 2 to 5, which is the whole occupation, and keeps the escape's fights.

- **Keep: 8, all of `m_gp_escape_*`.** They play in the scene we keep (the armoury fight, the ridge,
  the road, the farmhouse, the way to the stables), and they fit it: find the stables, the war
  party, trouble at the farmhouse, "a little further". `stagingcamp-*` belongs to tasks we stamp
  (6749, 6752), so it will probably not fire at all. If it does, it fits.
- **Block: 30, all of `m_gp_occupation_*`.** They belong to the stealth chain and its story (the
  house, the hiding, Jito, the murdered villager, the buyer, the sword). In list B their tasks are
  stamped, so they should not fire. The filter is the safety net for when a stage runs anyway: a
  task we leave active, the fallback, or a stage the stamp missed.
  - **17 are plot lines and should never play:** `yuna_house-05`, `no_talk-02`, `yuna_down-01/02`,
    `yuna_down_outro-01/03`, `killped_alt-02`, `save_jito-02`, `murderped-02`, `no_help-01`,
    `raidparty_intro-01`, `road_blocked-01`, `road_blocked_alt-01`, `wat_sword-01`,
    `buyer_callout-01`, `buyer_dead-01/02`.
  - **13 are stealth or loot hints, candidates for the director's Play step** (a listen
    decides). The village is the same, so some could still fit: `bush-01`, `nextcrawl-01`,
    `squeezethrough-01`, `road_yunago_alt-01`, `mainroad_delay-01`, `roof_guards-02`,
    `wat_roof-03`, `wat_roof_alt_b-01/03`, `loot_intro-01/02/04`, `loot_exit_house-01`.
    The filter only stops the game from playing them by itself.
- **Do the callers separate them?** No: every line comes from `+0xB636CB`. The probe's kind is
  `story` for all 38 as well. What does separate them, cleanly, is the **name prefix plus the
  speaker**. In this run, `m_gp_occupation_*` with speaker `yuna` or `hero` is exactly the set to
  block. The village's crowd and Mongols use other missions' line names (`m_gp_clear_komatsu_*`,
  `m_sp_masako_*`, ...) and would not be touched. Only two Mongol lines and one villager line carry
  the `m_gp_occupation_` prefix: `mongol_shout_a`, `murderped-01/03/04`.

### 3. Did being spotted fail the mission?

**It does not fail the mission: it restarts the stealth stage at its checkpoint.**

- **The fail.** At 352.4 to 355.4 s, Mongols noticed Jin (`b_awareness_react_start_allies_relaxed`,
  `b_awareness_combat_start_jobmates`, `c_investigate_identify_hero`). This was in the stealth
  tutorial, with `t_check_position` (6651) and `t_tutorial_stealth_complete` (6652) active.
  At **365.6 s**, about 10 s after "identify hero", Jin was gone (a load screen), and the stage
  rolled back:
  - `t_yuna_house_goto_woodpile` (6648): complete -> active.
  - `t_tutorial_timer_convo`, `t_tutorial_stealth`, `t_check_position` and
    `t_tutorial_stealth_complete` (6649..6652) -> none.
  At 376.8 s the woodpile completed again, and the tutorial ran a second time. **Being seen
  means a reload to the stage's checkpoint, the woodpile, and nothing worse.** No `t_synch_*`
  task and no fail task is involved, and the mission stayed Active.
- **Seen without a fail.** At 326.5 to 329.4 s, during `t_yuna_house_outside_house` (6647) and
  before the tutorial began, the same three kinds of bark were heard. Yuna's `no_talk-02` came at
  the same moment, and nothing rolled back. At 428.8 s a lone `react_start` (a suspicion only)
  came during `t_goto_near_shedFront`, again with no rollback. **The fail rule is part of the
  tutorial's stages, not something the game does everywhere** [guess, from these two cases].
- **The escape.** In the armoury fight, `t_armory_defeat_mongols` (6741) went complete -> active
  twice, at 902.4 and 924.5 s. Each time it followed new Mongols spotting Jin (893.9 s and
  916.8 s), and each time Jin was at exactly `(-126959, -326228, 4101)`. That is either a new
  wave or a death retry to a fixed spot [guess]. Either way, no `t_synch_*` rollback happened,
  and the road fight's `t_synch_pre_first_encounter` (6754) ran straight through (968.6 ->
  973.6 s). The run 247 death rollback described above did not come back.
- **For our village:** stamp list B stamps the tutorial, so its fail rule is gone with it. Getting
  seen in our village then means an ordinary fight [guess, strong].

### 4. Other speakers worth reusing (our overrun garrisons)

- **The Mongols' systemic barks** come from `gv_mongol01..06` by themselves, for any Mongol in
  any group, and we need to do nothing for them:
  - `b_awareness_react_start_allies_relaxed_01`, `_react_start_allies_vigilant_01`: a suspicion;
  - `c_investigate_identify_hero-01`: "it's him";
  - `b_awareness_combat_start_jobmates_01`, `b_awareness_combat_allies_vigilant_01`: the fight starts;
  - `b_awareness_react_explosion_allies_01`, `b_combat_taunt`, `b_combat_issue_command`,
    `b_combat_ally_killed`: in the fight;
  - `c_chatter_route_allies_relaxed_01`: patrol chatter.
  
  An overrun garrison made from the game's own groups gets all of these for free.
- **The crowd's scene lines.** The occupied village's ambient Mongols (`mongol01/02/04`,
  `moncap01`) and villagers (`ped_male*`, `ped_female*`) use lines named after other missions:
  - Mongols: `m_sp_masako_e3_mongol_execution-01..04`, `m_sp_masako_e3_monk_intimidation-04/06`,
    `m_sp_family_bridge_archer_banter-01/03/04`, `m_gp_storm_mongol_chatter-05`,
    `m_gp_storm_mongol_shout-01`, `m_gp_assault_on_kaneda_mongol_threat-01`,
    `m_gp_clear_komatsu_warlord_fight-02`, `m_tr_focus_dfa_rough_up_b/e`;
  - villagers: `m_gp_clear_komatsu_panic_*`, `m_gp_yarikawa_defend_fallen_cries_*`,
    `_fleeing_*`, `m_gp_occupation_peasant_flee_*`, `_ped_beg-*`, `_fire_scream_a`.
  
  **This is the pool for an overrun village's life:** executions, intimidation, archers' banter,
  panic, begging. We get it by placing the game's ambient scenes, not by playing lines. The
  filter must not touch these speakers.
- The escape adds `kiheiji` (`m_gp_escape_trouble-02`, the farmhouse). It is a named character,
  so we don't reuse it.

### 5. The filter, ready to build

- **Switch:** the `story.txt` word **`hush`**. It is off by default; the beta's default stays
  the game's own voice. Two ways to turn it on: `hush` blocks `yuna` and `hero`, and
  `hush all` blocks every speaker of a blocked line. `off` and safe mode turn it off as they do
  for the other words.
- **Rule (pure, `StoryProbe.h` or a new `VoiceFilter.h`, tested in `story_probe_selftest`):**
  `ShouldBlockVoice(name)`:
  - parse `line~speaker+take` with the existing `ParseVoiceLine`;
  - block if the line starts with **`m_gp_occupation_`** and the speaker is `yuna` or `hero`
    (with `hush all`, any speaker);
  - never block names without a `~`, and never block `m_gp_escape_*`;
  - a keep list of exact line names, which starts empty, lets a hint through once the owner
    has listened.
  
  Self-tests: the 30 Yuna occupation lines block; the 8 escape lines pass; `b_combat_taunt~gv_mongol06+03`,
  `m_gp_clear_komatsu_panic_male_a-01~ped_male` and `m_gp_occupation_murderped-03~mongol01` pass
  (the last one blocks only with `all`).
- **Hook: after the resolve, not at the loader.** It is a mid hook at **`+0xB6368A`**, the
  instruction after `call +0xAC8290`. That instruction is `mov rcx, [rsp+0x38]` (bytes
  `48 8B 4C 24 38`; check them first, else off with one log line). No branch lands in
  `+0xB6368A..+0xB6368F`.
  - **How to read the name:** `p = *(char**)(ctx.rsp+0x38)` points to a counted string, and the
    name `line~speaker+take` is at `p+4`. That is the same string the loader gets as `rdx`.
  - **If it is blocked:**
    1. set `ctx.rcx = p`;
    2. write `*(uint64_t*)(ctx.rbp+0x50) = 0`;
    3. set `ctx.rip = base + 0xB636E8`.
    
    That is exactly the path the game takes when the resolve gives back an empty name: at
    `+0xB63697`, `cmp byte [rcx+4], 0` / `je +0xB636E8`. The loader is skipped, the handle at
    `[rbp+0x50]` stays 0, and the line player carries on with its own "no audio" case. Nothing
    is invented: the mod chooses an existing branch.
  - Log each blocked name once in `story_probe_N.log` (`hush m_gp_occupation_bush-01~yuna`).
- **Gate:** only while our story owns the village, meaning `stamp` is active or `hush` is
  given explicitly. Our own future Play calls bypass the hook, for example with a thread-local
  "ours" flag around the call.
- **Risk: does a blocked line stall a conversation?**
  - **For the mainline, the run says no.** It moves on the player's triggers, not on a line's
    end. The conversation tasks are side branches that the next trigger cancels:
    - `t_armory_window_convo` (6706): active at 568.4 s, **none** at 569.4 s when Jin went in;
    - `t_convo_up_help_lines` (6690): active at 515.3 s, none at 518.3 s when he climbed;
    - `t_finished_convo_auto_move_yuna` (6674): active at 451.1 s, none at 452.1 s when he passed
      her;
    - `t_investigate_ridge_complete_conv` and `t_convo_callout` never went active.
  - **The one candidate wait** is `t_tutorial_timer_convo` (6649). It completed after 5.0 s
    the first time and after 8.1 s on the retry. That may be a wait on her `yuna_down` lines or
    on the player [unknown]. It sits in the stamped tutorial.
  - **The skipped branch is the game's own case for a line with no audio,** so a conversation
    should treat a blocked line as one that is over at once, or after a time it estimates
    [guess, strong]. **The subtitle may still show**, because the line player still runs with
    handle 0 [unknown].
  - **The test:** one flat run with `probe voices hush` through the woodpile and the tutorial.
    It passes if `t_check_position` (6651) follows `t_tutorial_timer_convo` as before, and the
    probe log shows `hush` lines but no new `m_gp_occupation_*~yuna` loads.
  - **The fallback if it stalls:** do not skip the branch. Redirect the line to a near-silent
    take of the same speaker (a breath, `b_exert_breathe`), so the line still has audio.

## Unknowns

1. Whether a queued task change runs its rules (STORY-STAMP unknown 1).
2. ~~Whether being seen fails `m_gp_occupation`~~: in the stealth tutorial it reloads the stage
   at the woodpile; the mission does not fail ("Voice run 2026-12-09", 3).
3. ~~Which task gives the katana and the armour~~: answered, `t_inside_armory_collect_katana`
   and `t_fade_out_and_equip_armor` ("From the 2026-12-09 flat run").
4. Whether a refused voice load stalls a conversation: the mainline does not wait on lines ("Voice
   run 2026-12-09", 5); `t_tutorial_timer_convo` is the one to test.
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
- **Voice run:** `story_probe_2.log` read with the task ids named from the `game.sprig.xpps` table
  (a scratch script, not committed); the line player `+0xB63450` read around `+0xB63685..+0xB636E8`
  (capstone over the exe's image) for the filter's branch.
- **Clean room:** no other game's or mod's code or assets; nothing of the game's data in the repo.
- Nothing was run in the game, and nothing was written to the game folder or saves.
