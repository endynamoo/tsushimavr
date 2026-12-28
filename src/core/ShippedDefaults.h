#pragma once

// The mod's own defaults (2026-12-09, the owner: "the launcher doesn't overwrite the mod";
// "that's how it should ship, with everything toggled on"). Each switch below is written into
// the game folder by the mod itself, once, when the mod first meets the folder or the switch:
// a file that is already there is never touched, and a file the player removes stays removed
// (the names already offered are kept in kKnownFile). The texts are the owner's own folder of
// 2026-12-09 (bout 243), with more_enemies.txt at his "triple everything".
//
// Not shipped, and why:
// - logging only (probes and diagnostics, as the owner keeps them in his folder): block_records,
//   combat_records, corpse_probe, death_probe, enemy_census, eye_tag, gadget_probe, headwear_probe, hud_trace,
//   melee_tags, miss_mark, occupation_dump, recording, sound_probe, sync_marks, systemic_dump,
//   villages_capture (the village editor's, docs/VILLAGES.md),
//   rein_rope_probe, pose_latency, controller_overlay, window_sparks and xr_capture (recordings), and the
//   switches whose text is a probe and nothing else: parry_kick (probe),
//   title_scene (probe), chi_homura (test);
// - the player's own: reach (the body's calibration), turn_mode (comfort), launcher_dev;
// - controller and handedness (2026-12-14, game/SenseControls.h, docs/PSVR2.md): the player's picks,
//   Auto with no file; no_sense_fixes and no_controls_card: their absence is the default;
// - commands and records: pad_cmd, enemy_scan_*, scan_*, tsushimavr_progress, tsushimavr_state;
// - jin_buffs (empty: no buff asked) and training_mode (not read by the mod);
// - fsr_framegen (2026-12-14, render/FsrFrameGen.h): EXPERIMENTAL and opt-in until seen in the
//   headset; it needs FSR per eye (the launcher's Picture page lists it with a test tube);
// - ui_window (2026-12-14, render/UiCapture.h, vr-ui-capture): the UI captured alone for the VR
//   window; experimental until seen in the headset with the window layer (feat/vr-ui-layer,
//   xr/UiWindow.h; the launcher's Picture page lists it with a test tube).
// - ki_levels (2026-12-18, game/KiLevel.h, docs/KI-LEVELS.md): the gear's Ki as a level against each
//   enemy's, the delta's damage and Ki sense; a prototype the owner tunes in the headset first (the
//   launcher's development switches list it).
// - classes (2026-12-18, game/Classes.h, docs/CLASSES.md): the onryō's paths, a class per jutsu school
//   (the Samurai page's Class row, the school's costs and power, a passive, the class's look and voice);
//   tried in the headset by the owner and SHIPPED ON for v0.4.0 (2026-12-18: "Classes work").
// - reinforce (2026-12-18, game/Reinforce.h, docs/MACRO-LOOP.md 3, WP3): heat and the relief director
//   (organic waves at a contested place: no alarm, no relief); shipped once the owner has seen a stealth
//   clear and a loud assault in the headset (the launcher's development switches list it).
// - unlock_fast_travel (2026-12-15, FastTravelUnlock.h): a development switch for walk-past bouts, never
//   shipped: every fast-travel location shown discovered for the session.
// - map_scroll (2026-12-09, off until seen in the headset: its scroll is the mod's own shape,
//   the game's own scroll model not found yet; MapScroll.h).
// - game_hud (2026-12-11, xr/GameHud.h): `health` with no file since 2026-12-16 (the health bar,
//   the prompt lines and the subtitles; xr/HudHealth.h); `on`, `minimal` and `off` are the file's
//   words (the launcher's Picture page lists them). With no file the eyes also draw the area's name
//   a third of the view lower and the pick-ups three times nearer the middle (xr/HudMoves.h); the
//   words top_band_down and top_right_in change or stop that.
// - hud_hide (2026-12-16, game/HudHide.h): on with no file (the game's stance and tool wheels, the
//   stance symbol, the tool icons and the hit marker hidden; the mod's RT and RB held 150 ms at
//   most); the file holds the player's own list or `off`.
// - hud_style (2026-12-16, game/HudStyle.h): the game's own options with no file (no hook); its
//   words are A/B tests (`arrow_indicator 0` once the edge cues ship, `minimal`).
// No game or Windows code here, so it can be tested on its own (launcher_selftest).

#include <cstddef>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace tsv::shipped {

struct Default {
    const wchar_t* file;
    const char* text;
};

// In the game folder: the switches already offered, one name a line.
inline constexpr const wchar_t* kKnownFile = L"tsushimavr_shipped.txt";
// The launcher's own file: its `known=` line lists the settings it has offered (LauncherCore.h).
inline constexpr const wchar_t* kLauncherFile = L"tsushimavr_launcher.ini";

inline const std::vector<Default>& All() {
    static const std::vector<Default> all = {
        // Sword, hands and body
        {L"anchors.txt", ""},
        // His head out of the view only, his shadow keeping it (the same with no file;
        // Headwear.h HeadView, docs/HEAD-SHADOW-PLAN.md 6; the owner, 2026-12-09: the system now).
        {L"head_view.txt", "on\n"},
        {L"blade_wipe.txt", ""},
        // ridge-draw (2026-12-18, RidgeDraw.h): the katana stays in the hand on a roof's ridge, and
        // can be drawn there (the same with no file).
        {L"ridge_draw.txt", "on\n"},
        // forearm-twist (2026-12-14, ForearmTwist.h): the hand's roll spread along the forearm.
        {L"forearm_twist.txt", ""},
        {L"physical_sword.txt", ""},
        {L"tanto.txt", ""},
        {L"tanto_impale.txt", ""},
        {L"dual_wield.txt", "left_roll -90\nflip_spin 1.76\n"},
        {L"grab_system.txt", ""},
        {L"hand_touch.txt", ""},
        {L"self_touch.txt", ""},
        {L"open_hand.txt", ""},
        {L"fingers.txt", ""},
        {L"torso_gadgets.txt", "kunai_assist 1\nkunai_most 5\nkunai_speed 0\nkunai_range 25\nkunai_cone 90\n"},
        // Multi-hold (MultiHold.h; the owner 2026-12-16): the trigger adds more kunai or arrows to a
        // grip at their source, held between the fingers, thrown or shot in a fan. Empty: its
        // defaults (kunai_max 5, arrows_max 4, fan_deg 4).
        {L"multi_hold.txt", ""},
        // The hand on the kunai (KunaiHand.h; the owner 2026-12-17): the reach, one to three held, the
        // release. Empty: its fitted shapes.
        {L"kunai_pose.txt", ""},
        {L"quiver_mesh.txt", ""},
        {L"prayer_pose.txt", "apart 0 tilt 0\n"},
        {L"hand_to_hand.txt", "damage 0.65\nwear 0.2\n"},
        // The beta's spells (docs/JUTSU.md, docs/JUTSU-TREE.md 2.1: the onryō's arts, 2026-12-16;
        // HandSigns.h kBetaTable, the same text): x-axis signs, hold 0.15 s, the quick clap opens
        // the menu, the school's sign, the clasp (settle 0.1 s), the art's sign.
        {L"hand_signs.txt",
         "probe\nstep 90\ntolerance 29\nhold 0.15\ntimeout 2.7\npurity 47\nmenutap 1\nsettle 0.1\n"
         "spell ghost_host R+90\nspell guide L-90\nspell genjutsu L+90R+90\n"
         "spell kanashibari L+90R-90 out in\n"
         "spell onibi L+90 R+90\nspell ikazuchi L+90 L+90\n"
         "spell tsukumo R-90 R+90\nspell hitodama R-90 L-90\nspell gofu R-90 L+90\n"
         "spell urami L-90R-90 L+90R+90\n"
         "spell sumigakure L-90R+90 R-90\nspell kagefumi L-90R+90 R+90\nspell reigan L-90R+90 L+90\n"
         "spell nukegara L-90R+90 L-90\nspell shijima L-90R+90 L-90R+90\n"},
        // The secret jutsu Shuradō: Kanashibari (Kanashibari.h, 2026-12-14): its own file, empty
        // for the defaults (the realm's reach, ring, Ki per kill, the red sky).
        {L"kanashibari.txt", ""},
        // Urami and Sumigakure (Urami.h, Sumigakure.h, 2026-12-17): empty, the defaults; read live.
        {L"urami.txt", ""},
        {L"sumigakure.txt", ""},
        // The Spirit school's shield and heal (game/jutsu/Gofu.h, Hitodama.h; 2026-12-17): empty for
        // their defaults. Without its file an art is not cast.
        {L"gofu.txt", ""},
        {L"hitodama.txt", ""},
        // The onryō's thrown arts (Onibi.h, Tsukumo.h, 2026-12-17): empty, the defaults; read live.
        {L"onibi.txt", ""},
        {L"tsukumo.txt", ""},
        // 雷 Ikazuchi, the lightning jutsu (Ikazuchi.h, 2026-12-16): its own file, empty for the
        // defaults (range, cone, aim, strikes, splash, rank, where the bolt comes from).
        {L"ikazuchi.txt", ""},
        // 分身 Bunshin, the shadow double (jutsu/ShadowDouble.h, 2026-12-18: Ghost Host reworked): empty,
        // the defaults (3 echoes in 8 s, II 4 in 10 s, III staggers; within 6 m); read live.
        {L"ghost_host.txt", ""},
        // The jutsu loadout (JutsuLoadout.h, 2026-12-14): only the jutsu equipped on the VR menu's
        // Skills page cast; 6 slots, the first arts that can be cast equipped on the first run.
        {L"jutsu_loadout.txt", "on\n"},
        // The skill tree (SkillTree.h, the owner 2026-12-16 and 12-17): Tama from deeds, spent on the
        // VR menu's Skills page. Off (or no file): every art is the player's and the page is the
        // Jutsu page, as before the tree.
        {L"skill_tree.txt", "on\n"},
        // Ki, the mod's abilities' keys (Ki.h, the owner 2026-12-11: "a new like key system,
        // like KI key"): empty is the defaults (on); the file is there to be tuned.
        {L"ki.txt", ""},
        // Combat
        {L"real_hits.txt", ""},
        {L"physical_blocks.txt", ""},
        {L"game_parry.txt", ""},
        {L"damage_by_hit.txt", ""},
        {L"finishers.txt", ""},
        {L"combat_pace.txt", ""},
        // The attack lunge (Lunge.h, docs/ATTACK-LUNGE.md; the owner 2026-12-10, on): each melee
        // swing pushes Jin a little toward his target. Words in Lunge.h.
        {L"lunge.txt", "on\n"},
        {L"animal_hits.txt", ""},
        {L"prop_hits.txt", ""},
        {L"arrow_deflect.txt", ""},
        {L"sparks.txt", ""},
        {L"recoil.txt", ""},
        {L"fake_attack.txt", ""},
        {L"fake_guard.txt", ""},
        {L"fake_events.txt", ""},
        // The owner, 2026-12-15: "make enemies dodge/block you 33% more": the chance is already
        // 1 a swing, so each enemy's cooldown 1200 -> 900 ms (a third more dodges).
        {L"enemy_dodge.txt", "1 900 0\n"},
        // Enemy reactions (EnemyAIReact.h, docs/ENEMY-REACTIONS.md; the owner, 2026-12-18: "I hit enemies
        // and hear them guard but reaction is dodge, hurt, or disconnected guard"): one answer and one
        // outcome a swing, the enemies' soft parry, the chase, the sidestep's reach. Empty: the code's
        // defaults; its words are live.
        {L"enemy_react.txt", ""},
        // The guard rework (2026-12-15, the owner: ship it on): an enemy's raised guard (the
        // game's guard window) stops the blade where it meets his weapon or shield; no forced
        // pose; a firm swing (x1) cuts through (EnemyGuard.h, docs/ENEMY-DEFEND.md).
        {L"enemy_guards.txt", "ai\n"},
        // Guards wear, react and break (GuardStagger.h, docs/BRUTE-STAGGER.md; the owner,
        // 2026-12-17: "re-implement stagger and force animation reacts when we hit shields").
        // Empty: the code's defaults; its words are live.
        {L"guard_stagger.txt", ""},
        // An enemy's shield stops the drawn blade at any speed (ShieldStop.h; the owner, 2026-12-17, bout
        // 370: "You can slowly pass the katana through it"). Empty: the code's defaults; live words.
        {L"shield_stop.txt", ""},
        // And an enemy's body: a cut bites and stops, a stab goes in and is drawn out (BladeBody.h,
        // docs/BLADE-IN-BODY.md; the owner, 2026-12-17: "collision with weapons so stabs and slashes dont
        // go through"). Empty: the code's defaults; live words.
        {L"blade_body.txt", ""},
        // The enemy's struck bone goes with the blow (BoneGive.h, docs/HIT-REACTIONS.md; the owner, the same
        // bout: "The same hand displacement ... needs to be their hit reaction as well").
        {L"hit_react.txt", "on\n"},
        // The shield's turns: the owner's live tuning (2026-12-16, round shields in either hand; the left
        // hand's shield_long mirrors by itself).
        {L"enemy_weapons.txt", "take\nshield_pitch 90\nshield_face 180\nshield_long 15\n"},
        // The back slot for a taken enemy weapon (BackSlot.h, 2026-12-14). Empty: as it ships.
        {L"back_slot.txt", ""},
        // The owner's live tuning (bout 368, 2026-12-17): a lighter swing still takes a head, and it
        // flies at the pace the first headset looks settled on. No `row ... head`: that was an arm.
        {L"dismember.txt",
         "power 0.8\nhead_push 0.6\nhead_push_most 1000\nhead_lift 450\nfly_most 350\nhead_across 15\nhead_power 0.4\n"},
        // The owner's setup (2026-12-18): the ragdoll writes the corpse's pose, the head punch's live
        // moment, a harder blow and heavier falls; the dramatic death and the live corpse need no words
        // (RagdollAlive.h: impulse 1.35, lift 0.45, spin 1, push 1, corpse_cut 350, keep 15).
        {L"ragdoll.txt", "on\nlive\nhit 2\ngravity 16\n"},
        // A hit on a corpse heard and felt (CorpseHit.h; 2026-12-18, the owner: "I slashed at dead
        // enemys they are missing a slash sound and reaction"). Empty: on, with its defaults.
        {L"corpse_hits.txt", ""},
        // A man killed by the player's blade is cut where it goes through him, again and again until the
        // game frees him (SliceKill.h, docs/MESH-SLICING.md R2; 2026-12-22, the owner: "complete mesh
        // slicing ... triggers on kill"). Whatever it cannot do leaves today's death, with a line in the log.
        {L"slice.txt", "kill\n"},
        {L"mushin.txt", ""},
        // Raiken (Raiken.h, docs/RAIKEN.md; 2026-12-11, the owner): Mushin for the fists. Empty:
        // on, with its defaults.
        {L"raiken.txt", ""},
        // Ibuki (Ibuki.h, docs/IBUKI.md; 2026-12-11, the owner): the breath that fills Ki. Empty:
        // on, with its defaults.
        {L"ibuki.txt", ""},
        // Kage-Kubi (KageKubi.h; 2026-12-10, the owner tapped R3 among enemies and nothing came:
        // the log said "kage_kubi.txt not there ... off"). Empty: on, with its defaults.
        {L"kage_kubi.txt", ""},
        // The Iai Flash (Iai.h, docs/IAI-FLASH.md; 2026-12-15, fix/iai-flash). Empty: on, with its
        // defaults: a quick draw (out within 0.8 s, the hand at 35 cm/s or more) cuts the enemy
        // looked at, a tick on the hilt when one would.
        {L"iai.txt", ""},
        {L"vr_bow.txt", ""},
        // The owner, 2026-12-15: "attack you 33% more concurrently": at once 6 -> 8, the melee
        // budget and the crowd 8 -> 11. 2026-12-18 (docs/ENEMY-AI.md): `archers join`, the archers
        // shoot in the script's melee waves again; `archers apart` is the 12-03 to 12-17 behaviour.
        {L"more_attackers.txt", "11 8 0 1 11 3 8 4\narchers join\n"},
        // Spawns: the mod's own numbers (MoreEnemies.h, the same with an empty file).
        // The tested "triple everything" (MoreEnemies.h kShippedText): the war scale was rolled
        // back for 0.2 (fix/crash-2025) and its text is read as this one.
        // `person` on again (the owner, 2026-12-18, the macro loop's gate G0: "Yes"): the mod's added
        // members get bodies (relief waves need them; docs/MACRO-LOOP.md). Off since 2026-12-10 for crashes.
        {L"more_enemies.txt", "48 24 12 size 3 garrison 3\n"},
        // The challenge (docs/CHALLENGE.md): on in the launcher's tested settings, which wrote it
        // into a new folder until 2026-12-10; the mod ships it now that the launcher writes none.
        // Empty: the code's defaults, among them the start gesture's (2026-12-15: `rest 0.4`,
        // `grace 0.25`, a drawn katana allowed after 1 s; `sheathed` asks for the old rule), and
        // the overhaul's (2026-12-16, ChallengeOverhaul.h): the war horn, the Oni wave at a
        // fortified place and the terror after a win, each with its own word (`horn`, `oni`,
        // `terror`).
        {L"challenge.txt", ""},
        {L"intro_horde.txt", "10 14 1 72 3 2 8 20 100 1\n"},
        // The Mongols stay the game's (2026-12-09, the owner: "I still want Mongols"): no swaps
        // (no `chance`), the Oni looks for the mod's Oni members only (LegendsEnemies.h
        // kShippedText; the 2026-12-09 text is read as this one).
        {L"legends_enemies.txt",
         "looks_probe\nlooks mongols_heavy_oni_mask\nlooks mongols_melee_oni_mask_01\n"
         "looks mongols_ranged_oni_mask_01\nlooks mongols_melee_oni_mask_02\n"},
        // An additional spawn of Oni groups beside the Mongols (OniGroups.h).
        {L"oni.txt", "groups 1\nsize 3\nevery 900\nnear 40\nfar 150\nmasks\n"},  // v0.3.4: Oni are rare (owner)
        // A fortress's garrison logged, and the liberated fortress retaken (on: being built).
        {L"fortress.txt", "probe reoccupy\n"},
        // Raids on freed camps (Raids.h, docs/RAIDS.md; 0.2c, pre-beta: on, untested in the headset):
        // rare, telegraphed, a lost camp retaken on the map only into the mod's own save; the place
        // picked by threat (docs/MACRO-LOOP.md 2.2). 2026-12-11 shipped `no_alert` (no pop-ups);
        // 2026-12-18 (the owner, gate G0): raids are warned on the mod's ink banner, not a pop-up.
        {L"raids.txt", "on\n"},
        // The big jump (BigJump.h; the owner, 2026-12-10: "make Jin jump about 2.5 times higher,
        // and then let him double jump"): x2.5 height, one double jump on A in the air, and no
        // fall damage for now. `fall_damage on` brings the damage back; `off` the game's jump.
        {L"jump.txt", "on\n"},
        // Walk-up interactions (Walkup.h, docs/WALKUP-INTERACTIONS.md; the beta, 2026-12-15): the
        // bamboo strike by real cuts (the game's own reads answered), the text-id table, and the
        // probe the owner's walk-past bout fills that table from. 2026-12-16: the game's Collect
        // prompt (rewards, supplies, flowers, resources) taken by walking up to it; its id is in
        // the table itself (Walkup.h kCollectText: a player's own walkup.txt gets it too) and is
        // listed here so the file shows how a `text <row> <id>` line from the probe is added.
        {L"walkup.txt", "probe\ntext collect 988D64CD572740B8\n"},
        // The game's interacts by hand (HandInteract.h; 2026-12-15, the owner: walk-up behaviour
        // for every interaction): grab, push, pray, touch and a hand in the water start the
        // game's current prompt by its own SetState (no longer a probe).
        {L"hand_interact.txt", ""},
        // Everything overrun (Overrun.h, 2026-12-09, the owner: "make every single location enemy
        // territory; take all the friendly NPCs out"): each part a word; camps write only the mod's save.
        {L"overrun.txt", "camps towns no_friendlies\n"},
        // 0.2b liberation (Liberation.h, docs/LIBERATION.md; the pre-beta, 2026-12-10): the
        // territory book kept beside the saves, camps and fortresses freed by clearing them, a
        // region's village freed with its camps, its villagers let back. It writes nothing to the
        // game's task graph: on.
        {L"liberation.txt", "on\n"},
        // Fortress reactions (FortressReact.h, docs/FORTRESS-REACT-RESEARCH.md; the beta, 2026-12-14):
        // a failed attempt fortifies a place (more Mongols, smoke, alarm), a freed one is restored
        // (villagers, then shops). Its task-graph writes go to the mod's save only, backed up first.
        {L"fortress_react.txt", "on\n"},
        // The quest book (QuestBook.h, docs/QUEST-ACTS-RESEARCH.md; the beta, 2026-12-15): raids and
        // dug-in places as quests, our own war phase kept in the mod's save (never the game's), one
        // voice for their banners and a "Tales" view on the war table. `banner` (2026-12-15,
        // docs/QUESTS-GAME-UI-RESEARCH.md 1): quest alerts as the game's own banner with our text
        // (runtime only, nothing saved). `pin` (3a): the guiding wind at the quest picked on the war
        // table, through the map's own follow setter; let go when the quest ends, and a load lets go
        // of a saved one (the place is kept in tsushimavr_quests.ini first). No task-graph writes.
        // `tales` (2026-12-18, docs/TALES-BRIDGE.md) comes with `on`: the game's own tales read
        // (counted, their moves and the followed tale logged) and the player's track of a camp in
        // the game's journal taken as our pick; `hide_game_tales` comes with `on` too (the game's
        // main, side and mythic tales kept off its journal, display only). `tales_follow` (owner
        // 2026-12-18: shipped): the picked camp followed as the game's own tale. The dev words
        // `probe`, `banner_tale` and the second step's `hud` and `map` are left out.
        {L"quests.txt", "on no_banner pin tales_follow\n"},
        // Battlefield dead, step A (BattlefieldDead.h kShippedText, the same text): the game's own
        // pool of roadside dead opened up (spacing 30 m, 16 at once; overrun leaves it alone).
        {L"battlefield.txt", "dead_spacing 30\ndead_cap 16\n"},
        // Spawn zones (SpawnZones.h kShippedText, the same text; docs/SPAWN-ZONES.md; the beta,
        // 2026-12-14, the owner: "I want it to be overrun"): about 300 automatic zones from map
        // locations and roads, groups made by the game's own systemic spawn, at most 3 alive at
        // once, woken 60..150 m away out of view; every JapaneseDead proxy opened. Ctrl+F7 marks one.
        {L"zones.txt",
         "# Spawn zones (docs/SPAWN-ZONES.md). Ctrl+F7 or the war table's \"Mark a zone here\" adds a line.\n"
         "auto on\nlive 3\nnear 60\nfar 150\ndead_proxies on\n"
         // The open world (docs/WORLD-SPAWNS.md, 2026-12-18): never in view, Mongols on the roads,
         // up to 3 animal groups, a third of the spacing between the Mongols' groups.
         "# The open world (docs/WORLD-SPAWNS.md): nothing appears within 100 degrees of the gaze; Mongols on the\n"
         "# roads; up to 3 animal groups; a third of the spacing between the Mongols' groups.\n"
         "view 100\nview_los on\nview_near 10\nroads 75\nroad_steer on\nanimals 3\nmongols 3\n"},
        // Legends gear's drops, body slots and satchel (on: "ship everything on", 2026-12-09).
        {L"gear.txt", "on\n"},
        // What Jin had and where, recorded beside each game save and applied when it loads
        // (EquipmentGame.h, docs/EQUIPMENT-PERSISTENCE.md; the owner, 2026-12-09).
        {L"equipment.txt", "on\n"},
        // The game's saves in <game>\TsushimaVR Save\, the original ones carried over the first
        // time (game/ModSave.h, docs/MOD-SAVE.md; the owner, 2026-12-09). The same with no file;
        // the player's own choice afterwards (the launcher's Home writes it).
        {L"save.txt", "carry\n"},
        // The game's tutorial pop-ups off (Tutorials.h; the owner, 2026-12-09: "We don't need
        // them"). The same with no file; `on` brings the game's own back.
        {L"tutorials.txt", "off\n"},
        // The flat game's progression cards stamped out (Progression.h; the owner, 2026-12-09,
        // bout 266: "Stamp out experience, leveling up and the skill menu"; everything from the
        // flat game is rebuilt for VR). The same with no file; `on` the game's own cards. `off`
        // also stops the experience itself (ProgressionXp.h, 2026-12-10, untested): no Legend
        // level or technique point from play; `xp` lets it add up again.
        {L"progression.txt", "off\n"},
        // A new item without a stop (ItemBanner.h; the owner, 2026-12-10: no freeze, no pause, no
        // full-screen card): its time stop and card go at once, no A, and a banner at the lower left
        // says "Got: ...". No file is the old handling (A for the cards). Untested in the headset.
        {L"item_banner.txt", "off\n"},  // off for the release (2026-12-10): needs more testing
        // The game's own item grants blocked at the source (ItemGrants.h; the owner, 2026-12-11:
        // "maybe we completely block it and let's make our own"): the story's helmets, masks,
        // charms, armour and horse gear never reach the inventory; the game's item, unlock and
        // tutorial notices never reach the HUD (HudNotices.h, 2026-12-11). The same with no file.
        {L"items.txt", "grants block\nnotices stamp\n"},
        // The held-A cutscene skip OFF for 0.2 (the owner, 2026-12-09: ship it off; its spirit-start
        // path needs more testing). "on" or an empty file turns it back on.
        {L"cutscene_skip.txt", "off\n"},
        // The spirit start ON for 0.2 (StoryStamp.h; docs/STORY-STAMP.md): a New game plays the
        // intro ride, then fades, completes the prologue and wakes Jin on the shore. Only on a new
        // game in the mod's save folder; never on a carried or original save.
        {L"story.txt", "stamp\n"},
        // The vengeful spirit (Spirit.h, docs/SPIRIT-RESPAWN.md; the owner, 2026-12-10; untested in
        // the headset): after the spirit start, the Legends spawn-in effect at each spawn (the hero
        // script's own `fxp_spawn`; the game's smoke bomb when it cannot be started) with the
        // Legends spawn-in sound instead of the bomb's, death final (no revive); hard mode off.
        {L"spirit.txt", "on\nspawn_fx legends\nsound legends\nfinal_death on\nhard off\n"},
        // Movement and riding
        {L"room_scale.txt", ""},
        {L"reins.txt", ""},
        {L"horse_sword.txt", ""},
        {L"dismount_draw.txt", ""},
        // Input: the VR controllers into the game's own pad object, no driver (`vigem off`; `vigem`
        // alone or `vigem on` for the legacy ViGEmBus virtual pad, xr/InputPath.h); the horse
        // call, the heal, the assassination, the horse mount, the mod's own X and Y moves and the
        // game's guard (block and parry) asked of the game by key, the crouch asked of its own
        // toggle, the old button only if it says no (game/DirectAsk.h, game/DirectBlock.h; the
        // same with no file or no word). `gesture_guard` (2026-12-18, game/GestureGuard.h,
        // docs/GESTURES.md): the jutsu clap, the seals and both free fists hold off the horse call,
        // the map scroll, the focus grip and the belt gadgets; the same with no word.
        {L"vr_input.txt",
         "vigem off\nhorse_call_direct on\nheal_direct on\nassassinate_direct on\nmount_direct on\n"
         "finisher_direct on\ncounter_direct on\ndodge_counter_direct on\nexecution_direct on\n"
         "end_suffering_direct on\nmushin_x_direct on\nheavy_direct on\nblock_direct on\n"
         "crouch_direct on\ngesture_guard on\n"},
        // The peripheral cues (2026-12-16, xr/PeripheralCues.h, docs/HUD-PERIPHERAL-CUES.md; the
        // owner: "an FPS-style blur around your peripheral"): seen, targeted and hit at the view's
        // edge, and the low-health beat. Empty: every kind, at full strength; not headset-tested yet.
        {L"peripheral_cues.txt", ""},
        // Picture, world and menus
        {L"camera_boom.txt", "300\n"},
        {L"camera_eye.txt", "70\n"},
        {L"camera_up.txt", "60\n"},
        {L"stereo_ipd.txt", "0.01\n"},
        {L"stereo_toe.txt", "0.05\n"},
        {L"stereo_on.txt", ""},
        {L"game_depth.txt", ""},
        {L"steady_render.txt", "1 2\n"},
        {L"upscale.txt", "sharpen 0.6\n"},
        // game-fg (2026-12-14, render/GameFrameGen.h): the game's own frame generation per eye in VR,
        // when it is ON in the game's menu (or the launcher's VR Frame gen box); not headset-tested yet.
        {L"game_fg.txt", ""},
        // headset-rate (2026-12-15, xr/RefreshRate.h): asks the runtime for the rate its frame period
        // names when its refresh is below it (never lower); logs `xr refresh: 10 s:`.
        {L"headset_rate.txt", ""},
        // controller-profiles (2026-12-15, xr/ControllerBindings.h, docs/STEAM-FRAME.md): bindings
        // for every controller profile the runtime supports (Index, Vive, WMR, HP, Pico 4, simple,
        // Steam Frame), Touch first; "touch" suggests Touch only. Not headset-tested yet.
        {L"controller_profiles.txt", ""},
        {L"foliage.txt", "flowers 6\nfar 1.5\nbattle 4\nstill 20\n"},
        // Native stereo's own profile (StereoProfile.h, docs/NATIVE-STEREO.md B13-profile): used
        // only while native stereo's pairs run; alternate eyes keep foliage.txt's and
        // shadow_distance.txt's. The values are the defaults, written out to be edited live: one
        // set of distances (2026-12-16, docs/NATIVE-STEREO.md "One set of radii" and "The floor's
        // holes at lod 6"): the owner's live A/B at 13:35-13:42 found whole patches of ground
        // missing past ~15 m (worse on head turns, both eyes, real images too) at lod 6 and at
        // lod 6 on +0x688 alone, gone at lod 1, 2 and 4 at first, but lod 4 lost it again after a while (13:49); lod 1, the game's own,
        // stays whole and "looks the best" (the owner); then lod 3 tested whole (16:05) and shipped; grass 1 (the owner: "make grass 1"), the flat game's sun
        // cascades (near 1), shadows 1 (2x made the tree-top shadow shapes flicker, 2026-12-14).
        {L"stereo_profile.txt",
         "grass 1\nflowers 1\nfar 1\nbushes 1.5\nshadows 1\nnear 1\nlod 3\n"},
        {L"sunshine.txt", "hour 12\nweather clear\nprobe\n"},
        // The Legends red where live Oni are (LegendsWorld.h; 2026-12-09, the owner: "I like the
        // red effect ... place it when we run into Oni enemies", "lighten the red by 30%"); 2026-12-15:
        // "slightly less saturated ... the sun turning red and shining red" (the softer preset).
        {L"legends_world.txt", "red\nstrength 0.7\nsaturation 0.75\n"},
        {L"sound_block.txt", ""},
        // The enemy voices slowed with the world in the slow motion (VoiceSlowLogic.h,
        // docs/VOICE-SLOWDOWN-RESEARCH.md; the owner, 2026-12-14). Empty: the drop measured live.
        {L"voice_slow.txt", ""},
        // A held shield sounds like one, not like the katana (ShieldSound.h; the owner, 2026-12-17).
        {L"shield_sounds.txt", ""},
        // `vr on`: the VR main menu in the boot's realm (VrMainMenu.h; on with no line too).
        // `yard on`: the training yard, its in-game menu page (PracticeYard.h; a beta gate, 2026-12-14).
        {L"main_menu.txt", "vr on\nyard on\n"},
        // The menu button opens the mod's VR menu in play, never the game's START (InGameMenu.h;
        // the owner, 2026-12-09); `game` gives the old way.
        {L"menu_button.txt", "vr\npause on\nscreen on\n"},
        // The war table (Big Crunch 0.2d, WarUpgrades.h; pre-beta, on): its page in that menu, the
        // upgrades from freed villages and the loadouts. Nothing reaches Jin until a village is
        // held or a class is picked.
        {L"wartable.txt", "on\n"},
        // The VR inventory (GameInventory.h, docs/VR-INVENTORY-RESEARCH.md; the owner, 2026-12-14:
        // "override the single player inventory system for our VR menu inventory system"): the
        // Equipment page shows the game's counts and slots, wears, stashes and drops the mod's gear,
        // and the game's Gear tab is sent to it. It never writes the game's inventory or save.
        {L"inventory.txt", "on\n"},
        // Inventory v2 (ItemModelGame.h, docs/INVENTORY-3D.md; the owner, 2026-12-18: "inventory and
        // equipment v2 now with 3d models", "directly draw the model from the game model"): the
        // Equipment page shows each piece as its own game model, read from the player's install at
        // runtime and drawn in the menu's ink look, its icon where it has none. `off` keeps the words.
        {L"item_models.txt", "on\n"},
        // Equipment v2 (GearGame.h PerksOn, GearForge.h, docs/MACRO-LOOP.md 4; the owner, 2026-12-18: "a way
        // for a player to reroll requipment or upgrade it ... perk systems and stats"): drops roll 1 to 3 perks
        // by rarity, and the item pages offer the smith's work (upgrade, reroll, salvage), paid from the
        // mod's own stock of materials in the gear save. `off` keeps one perk a drop and no smith's work.
        {L"perks.txt", "on\n"},
        // The onryō's paths (Classes.h, docs/CLASSES.md): a class per jutsu school on the Samurai page's
        // Class row (the school's jutsu cheaper and stronger, a passive, the class's look and voice). The
        // owner, 2026-12-18: "Classes work"; shipped on with v0.4.0. `off` hides the row and its effects.
        {L"classes.txt", "on\n"},
        // "Create your samurai" at the spirit start (SpiritCreator.h, docs/SPIRIT-CREATOR.md): the
        // Samurai page opens once at a new game's spirit start, the world held, Rise to play. Seen
        // working in the headset 2026-12-18 (bouts 396-398; the owner: "That worked good"), shipped on.
        {L"spirit_creator.txt", "on\n"},
        // The samurai creator, its page "Samurai" (SamuraiCreator.h, docs/SAMURAI-CREATOR-RESEARCH.md; the owner,
        // 2026-12-14: "make a samurai character creator ... in the VR menu"): its page in that
        // menu (hair, beard, class look, mask, helmet, class sounds), the view out of the body
        // while it is shown, the look kept per save slot in tsushimavr_look.json. Never the
        // game's save.
        // `classsounds on` (the owner, 2026-12-18: "Class attack sounds goes on"): the class's own
        // efforts from the bank the mod builds from the install (ClassBank.h).
        {L"creator.txt", "on\nclasssounds on\n"},
        // Jin's appearance probe (Appearance.h), read only and logging only, shipped for the beta
        // (2026-12-14) so the testers' logs say whether the Legends heroine's model is loaded in
        // story and what the pawn's three group sets hold: the woman option's question.
        {L"appearance.txt", "probe\n"},
        {L"auto_continue.txt", ""},
        {L"seamless_boot.txt", "arrival probe\n"},
        // The debug panel in the headset, lower left (the owner, bout 245; on "for now").
        {L"debug_panel.txt", "on\n"},
        // The VR UI rework (xr/VrUi.h kShippedText, docs/VR-UI-REWORK.md; the beta, 2026-12-15): the
        // HUD and the banners body-locked (yaw only), the HUD held still in a fight, the banners
        // 1.1 m away in the menus' look.
        {L"vr_ui.txt", "on\nhud_texture old\n"},  // v0.3.4: the sharp HUD texture waits for the headset
        // The economy (EconomyGame.h, docs/MACRO-LOOP.md 5; the owner, 2026-12-21: villages make the game's
        // craft items): freed villages produce while you play, Collect on the War page, a raid held and a
        // camp's fall pay at once, all into the smith's purse. It writes nothing to the game's save.
        {L"economy.txt", "on\n"},
        // Talking to the people of a freed village (DialogueGame.h, docs/DIALOGUE.md; the owner, 2026-12-18:
        // "dialogue systems (traders, smiths, recruiters) to spend resources"): the headman takes and gives
        // stock and Food, the trader trades, the smith opens the gear. It writes nothing to the game's save.
        {L"dialogue.txt",
         "on\n"
         "# The headman, recruiter, smith and trader of a freed village: walk up, look at them, right trigger\n"
         "# (docs/DIALOGUE.md). Words: off; no_news (no banner for the headman); reach 3 (m); centre 8 (m, at the\n"
         "# village's centre); facing 40 (degrees); stop 0.01 (the game's time while you talk)\n"},
        // The village table (Villages.h, docs/VILLAGES.md; the owner, 2026-12-21: a player setting, hand-picked
        // trades shipped). Only the format for now: the owner picks each village's trade, roles and vendor
        // spots in the editor later, and until then every village keeps the built-in defaults.
        {L"villages.txt",
         "# villages.txt: what each village makes and who stands there (docs/VILLAGES.md)\n"
         "# A village with no line keeps the mod's defaults. One village a line:\n"
         "#   id  name  region  trade  roles  cap  on\n"
         "# 0x0123456789ABCDEF  Example  izuhara  rice  headman,recruiter,smith  3h  on\n"
         "# regions: izuhara toyotama kamiagata\n"
         "# trades: rice bamboo weavers mine forge tannery silk mint timber\n"
         "# roles: headman recruiter smith trader (or none); cap: 1h to 48h; on or off\n"
         "# A vendor at a spot (the game's world in cm, facing in degrees), one a line, any number per\n"
         "# village, several of a role too; tag= names one for the editor:\n"
         "# vendor  0x0123456789ABCDEF  smith  x=0 y=0 z=0 yaw=90 look=smith tag=smith_1  on\n"},
    };
    return all;
}

inline std::string Narrow(const wchar_t* text) {
    std::string out;
    for (const wchar_t* c = text; c && *c; ++c) out += static_cast<char>(*c < 128 ? *c : '?');
    return out;
}

// Whether `name` is a line of `known` (kKnownFile's text) or in a `known=` line's list
// (the launcher's file).
inline bool Listed(const std::string& known, const std::string& name) {
    size_t start = 0;
    while (start < known.size()) {
        size_t end = known.find_first_of(",\r\n", start);
        if (end == std::string::npos) end = known.size();
        std::string item = known.substr(start, end - start);
        if (item.rfind("known=", 0) == 0) item.erase(0, 6);
        while (!item.empty() && (item.back() == ' ' || item.back() == '\t')) item.pop_back();
        if (item == name) return true;
        start = end + 1;
    }
    return false;
}

// The launcher's `known=` line alone (the rest of its file is not names).
inline std::string LauncherKnown(const std::string& ini) {
    size_t start = 0;
    while (start < ini.size()) {
        size_t end = ini.find('\n', start);
        if (end == std::string::npos) end = ini.size();
        const std::string line = ini.substr(start, end - start);
        if (line.rfind("known=", 0) == 0) return line;
        start = end + 1;
    }
    return {};
}

// The shipped switches to write now: not offered before (by the mod, or by the launcher in a
// folder the mod has not met yet: what a player turned off there stays off) and missing.
// `exists(i)` says whether All()[i]'s file is there.
template <typename Exists>
std::vector<size_t> ToWrite(const std::string& known, const std::string& launcherKnown, Exists exists) {
    std::vector<size_t> out;
    const auto& all = All();
    for (size_t i = 0; i < all.size(); ++i) {
        const std::string name = Narrow(all[i].file);
        if (Listed(known, name) || Listed(launcherKnown, name) || exists(i)) continue;
        out.push_back(i);
    }
    return out;
}

// kKnownFile's text: every shipped name, and those it listed before.
inline std::string KnownText(const std::string& before) {
    std::string text = before;
    if (!text.empty() && text.back() != '\n') text += '\n';
    for (const Default& d : All()) {
        const std::string name = Narrow(d.file);
        if (!Listed(before, name)) text += name + "\n";
    }
    return text;
}

inline std::string ReadAll(const std::wstring& path, bool* exists = nullptr) {
    std::ifstream file(path, std::ios::binary);
    if (exists) *exists = static_cast<bool>(file);
    return file ? std::string(std::istreambuf_iterator<char>(file), {}) : std::string();
}

// A switch read before Apply has run (the hooks made before the device): its shipped text, when Apply will write it in
// this start; null when it was offered before (then no file means that the player took it away) or is not shipped.
inline const char* TextToCome(const std::string& known, const std::string& launcherKnown, const std::string& name) {
    for (const Default& d : All()) {
        if (Narrow(d.file) == name) return Listed(known, name) || Listed(launcherKnown, name) ? nullptr : d.text;
    }
    return nullptr;
}
inline const char* TextToCome(const std::wstring& dir, const wchar_t* file) {
    return TextToCome(ReadAll(dir + kKnownFile), LauncherKnown(ReadAll(dir + kLauncherFile)), Narrow(file));
}

// The mod's start: writes what ToWrite says into `dir` (ending in a slash) and records the
// names. Returns the names written (for the log); `failed` the ones that could not be.
inline std::vector<std::string> Apply(const std::wstring& dir, std::vector<std::string>* failed) {
    const std::string known = ReadAll(dir + kKnownFile);
    const std::string launcher = LauncherKnown(ReadAll(dir + kLauncherFile));
    const auto& all = All();
    const std::vector<size_t> fresh = ToWrite(known, launcher, [&](size_t i) {
        bool there = false;
        ReadAll(dir + all[i].file, &there);
        return there;
    });
    std::vector<std::string> written;
    for (size_t i : fresh) {
        std::ofstream out(dir + all[i].file, std::ios::binary);
        out << all[i].text;
        if (out) written.push_back(Narrow(all[i].file));
        else if (failed) failed->push_back(Narrow(all[i].file));
    }
    const std::string next = KnownText(known);
    if (next != known) {
        std::ofstream out(dir + kKnownFile, std::ios::binary);
        out << next;
    }
    return written;
}

}  // namespace tsv::shipped
