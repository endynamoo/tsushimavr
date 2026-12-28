# Mod settings

<!-- Generated from src/launcher/LauncherCore.h Settings() by
     build/bin/launcher_selftest.exe --write-mod-settings docs/MOD-SETTINGS.md
     (launcher_selftest fails while this file is out of date). Do not edit by hand. -->

The mod's settings are small text files in the game folder, next to `GhostOfTsushima.exe`
(for Steam, usually `C:\Program Files (x86)\Steam\steamapps\common\Ghost of Tsushima DIRECTOR'S CUT`).
The mod owns them. The launcher (`TsushimaVR.exe`) never writes, removes or rewrites one;
its Developer box (on Help) lists them, read only, with buttons that open the folder or a file.

## How to change one

- **On/off switch** (kind `on`): the file being there turns it on, whatever it holds. Create an
  empty `<name>.txt` to turn it on; delete it (or rename it to `<name>.txt.off`) to turn it off.
- **Off switch** (kind `off`, the `no_...` files): the feature is on without the file; the file turns it off.
- **Numbers** (kind `numbers`): the file holds one or two numbers; no file is the default.
- **Choice** (kind `choice`): the file holds one of the lines listed; no file is the first choice.
  Many files also take more words; their docs say which.

Save the file and the mod picks it up: most are read again while you play; a few only when the
game starts, so restart the game if a change does not show. A file the mod does not understand
is the default, and the log (`tsushimavr.log`) says what it read.

## Defaults

The mod writes its shipped defaults (`src/core/ShippedDefaults.h`) once, the first time it meets
the folder or the switch, and lists them in `tsushimavr_shipped.txt`. A file you change or delete
stays as you left it. The **Shipped** column below gives the text the mod writes; `-` means it
ships no file (the default is the feature's own).

After an update, a file that is still exactly an older version's shipped text is replaced by
today's; one with only your values changed keeps them and gets today's new words at its end.
The old file is kept as `<name>.bak-<date>`, the log says so in one line, and
`tsushimavr_migrated.txt` records it. Any other text, a `.off` file and `save.txt` are left alone
(`src/core/SwitchMigrate.h`).

To undo every change: uninstall from the launcher (Help) and install again; the uninstaller
removes all of these files.

## Sword

| File | Kind | What it does | Shipped |
|---|---|---|---|
| `no_sword_draw.txt` | off | Draw, put away and drop the katana by hand | - |
| `realistic_grab.txt` | on | Realistic grab (within 45 cm) instead of force pull | - |
| `force_pull_speed.txt` | numbers | Force pull speed (cm/s) (20 to 1000; default 290) | - |
| `sword_weight.txt` | numbers | Blade weight (0 is off, 1 is normal) (0 to 2; default 1) | - |
| `no_ground_rays.txt` | off | Dropped items lie along the ground | - |
| `no_blade_stick.txt` | off | The katana can stick in the ground | - |
| `weapon_physics.txt` | choice | Weapon physics: a thrown or dropped katana, tanto or scabbard spins, bounces off walls and the ground by what they are, slides and settles, and sticks point first in earth and wood. No file: On; `bounce 1.6`: Lively (bouncier); `walls 0`: Without walls; `off`: Off (the old drop) | - |
| `physical_sword.txt` | on | The drawn katana stops at solid things | empty file |
| `blade_wipe.txt` | on | Clean the blade: flick it (the tip snapping down) to fling the blood off; the free hand's trigger, or the spine drawn along the other arm, wipes the blade and the hilt | empty file |
| `tanto.txt` | on | The tanto by hand: crouch and grip it at the waist, hold it to an unaware enemy's neck to assassinate | empty file |
| `no_sword_body.txt` | off | The drawn katana stops at your own body | - |
| `no_highlight.txt` | off | Highlight on the scabbard | - |
| `no_heavy_swing.txt` | off | A big, hard swing is the game's heavy attack (Y) | - |
| `no_sword_hold.txt` | off | Keep the sword in the moved hand | - |
| `no_sword_turn.txt` | off | Turn the sword and scabbard half way | - |
| `sword_curve.txt` | numbers | Blade curve: radius, and where it is level (cm) (-10000 to 10000, -50 to 100; default 600 16) | - |

## Combat

| File | Kind | What it does | Shipped |
|---|---|---|---|
| `no_arrow_assist.txt` | off | An arrow near an enemy is helped onto the target a little | - |
| `real_hits.txt` | on | Real swings of the katana hit enemies | empty file |
| `physical_blocks.txt` | on | Block and parry with the real blade: the blades meet by a magnet, a guard held in the attack's path blocks with a little damage through, parries by a swing into it (words: magnet_radius, magnet_strength, push_cm, hold_blocks, chip; the word guard brings plain blocks back) | empty file |
| `game_parry.txt` | on | The blade makes the game's own blocks and parries (it presses LB) | empty file |
| `damage_by_hit.txt` | on | Damage by how hard and where a swing hits | empty file |
| `finishers.txt` | on | About one enemy in three dies in one of the game's finishers; the others by your own cut, which opens the body for slicing (share: 0 none, 0.33, 1 every killing swing). A finisher you ask for always plays and counts toward the share: with both hands on the blade and the right trigger held, every strike is one, and on the head the beheading (words: share <0..1>, two_hand, two_hand_head, two_hand_reach <cm>, two_hand_behead quick\|full) | empty file |
| `combat_pace.txt` | on | Keep the game's own pace in a fight | empty file |
| `blood.txt` | choice | Blood: Normal (no file: a quarter more than the game's own), Max (the blood before the beta: two and a half times the game's own) or None (no blood anywhere, for streaming; hits, cuts and dismemberment still work). Read live. The Blood pick under Play writes it and keeps the file's other words (blood <x>, size, katana, self_most and more: game/Blood.h). No file: Normal; `max`: Max; `none`: None | - |
| `lunge.txt` | on | Attack lunge: each sword swing or punch pushes you a little toward the enemy you fight (never with the bow) | `on` |
| `animal_hits.txt` | on | Real cuts and stabs hit animals | empty file |
| `prop_hits.txt` | on | Real cuts break crates, pots and lanterns | empty file |
| `arrow_deflect.txt` | on | Swat arrows away with the blade | empty file |
| `no_block_effects.txt` | off | Sparks and a push when the blade blocks | - |
| `sparks.txt` | on | Sparks where the blade meets something solid. Words for their look: glow, bright, flash, embers, size | empty file |
| `recoil.txt` | on | Blocks push the blade and hand back by the enemy's weapon | empty file |
| `more_attackers.txt` | on | More enemies attack at once (up to 8 swinging together, melee budget 11, up to 6 archers; the archers shoot in the melee waves too) | `11 8 0 1 11 3 8 4; archers join` |
| `more_enemies.txt` | on | More enemies in the open world, groups tripled | `48 24 12 size 3 garrison 3` |
| `intro_horde.txt` | on | Story battles: more enemies, the allies fall | `10 14 1 72 3 2 8 20 100 1` |
| `vr_bow.txt` | on | VR archery: draw the bow with the hands, aim along them | empty file |
| `quiver_mesh.txt` | on | The quiver sits where the right grip takes arrows, and shows as many arrows as you have (none left: none taken) | empty file |
| `challenge.txt` | on | Challenge: hold the scabbard and rest the left thumb on the thumb rest (0.4 s sheathed, 1 s drawn) to call the enemies in front to you and gain one more Ki, filled, for the Iai Flash (a fast draw from the scabbard; each kill by it costs 1 Ki and slows the world, where every fast stroke flashes again). The extra Ki goes when that slow motion ends. A challenge in a fortified place calls its Oni and their leader; beat them to free it. A won challenge terrifies the enemies left near | empty file |
| `mushin.txt` | on | Mushin: a weapon in hand, the other hand a fist (or on the handle), both at the ribs, thumbs on the thumb rests, held a moment: the world slowed; the stance again or sheathing ends it | empty file |
| `raiken.txt` | on | Raiken: both fists at the ribs, thumbs on the thumb rests, held a moment: Mushin for the hands (the world slowed, every punch at an enemy dashes you into it, lightning on your body); the stance again ends it | empty file |
| `voice_slow.txt` | on | Slow voices: in Mushin and the parry's slow motion, the enemies' shouts slow down with the rest of the world | empty file |
| `shield_sounds.txt` | on | Shield sounds: a strike your shield stops, and your shield bash, sound like a shield, not like the katana | empty file |
| `ibuki.txt` | on | Ibuki: both fists at the ribs, thumbs OFF the thumb rests, nothing in either hand, held still a moment while Ki is not full: Ki fills at once, with a wind pulse from your body | empty file |
| `ikazuchi.txt` | on | 雷 Ikazuchi: after its sign, point a hand at an enemy (a thin line shows who) and pull a trigger: a bolt of lightning strikes them for two strikes' damage and stuns them and any enemy close by. Two hands: twice the damage | empty file |
| `kanashibari.txt` | on | ⛩ Shuradō: Kanashibari: a secret jutsu (preview). The onryō can take its enemies to the realm they sent it to. Find the sign | empty file |
| `urami.txt` | on | Urami: the jutsu's grudge on your blade. Every cut marks an enemy; the third mark bursts and stuns. Unticked: Chi-Homura's healing fire | empty file |
| `sumigakure.txt` | on | Sumigakure: the jutsu's ink smoke. For 8 seconds enemies hardly notice you, until you strike, sprint or cast again. Unticked: the smoke alone | empty file |
| `gofu.txt` | on | Gofu, a jutsu: paper talismans circle you, and each one takes a blow meant for you | empty file |
| `hitodama.txt` | on | Hitodama, a jutsu: soul flames flow into you and heal a quarter of your health | empty file |
| `onibi.txt` | on | Onibi: the jutsu's ball of ghost fire burns over your open palm until you throw it. Your own throw decides its way; it bends into an enemy near that line | empty file |
| `tsukumo.txt` | on | Tsukumo: the jutsu's spirit kunai circle you and strike one by one, at the enemy you look at, or the nearest one who fights you | empty file |
| `jutsu_loadout.txt` | on | Jutsu loadout: only the jutsu equipped on the VR menu's Jutsu page can be cast (6 slots, all you have equipped at first). Unticked: every jutsu casts | `on` |
| `skill_tree.txt` | on | Skill tree: kills, elites, challenges and freed camps earn Tama; spend it on the VR menu's Skills page on skills of four schools, and set each jutsu's signs there (Signs). The jutsu you have are yours from the start. Unticked: no tree, the page as before | `on` |
| `enemy_guards.txt` | on | Enemies guard for real: their raised guard stops the blade where it meets their weapon or shield (ai); a firm swing cuts through (cut: the power it needs, 1 = 2500 cm/s) | `ai` |
| `enemy_react.txt` | on | Enemy reactions: one answer to each swing and one outcome that matches what they play. The game's own guard when it is up; else the defence each class can show (guard, soft parry, sidestep), started as you swing. A fresh enemy takes the first blow, then defends; archers never guard or parry; nobody dodges a swing that cannot reach. An enemy may break off an attack to parry or guard, and strikes back at once after a parry or a dodge. A struck enemy reels the way the blow drove them, and the hit is heard (the game's own flesh sound when the game plays none) (words: reach, alert, defend, archer, dodge_gap, first, parry, repeat, most, chase, dodge_cm, safe, front, hurt_way, hurt_sound, flinch, break_off, counter) | empty file |
| `guard_stagger.txt` | on | Stagger: solid hits on an enemy's guard or shield make them react and wear the guard down until it breaks; then they are open, and can be finished | empty file |
| `hit_react.txt` | on | Hit reactions: an enemy's body gives where you hit it: the head snaps, a shoulder twists, the shield arm is knocked aside, a knee buckles; harder hits push further, brutes give less | `on` |
| `shield_stop.txt` | on | Solid shields: an enemy's shield stops your blade at any speed, whether they guard or not; a swing round it lands | empty file |
| `blade_body.txt` | on | Solid enemies: your blade bites into an enemy and stops there, a stab goes in and has to be drawn out, a slow blade rests on them; a killing cut goes through | empty file |
| `no_guard_cut.txt` | off | Real hits cut through enemies' guards | - |
| `infinite_arrows.txt` | on | Arrows and other ammunition are never used up (only with ki.txt 'gadgets ammo'; else gadgets cost Ki) | - |
| `fake_attack.txt` | on | Enemies react to VR swings as to the game's own attacks | empty file |
| `fake_guard.txt` | on | Enemies take VR swings in their paired reactions (guard, stagger) | empty file |
| `fake_events.txt` | on | Enemies answer the end of each VR swing (they may raise their guard) | empty file |
| `enemy_dodge.txt` | on | Enemies sidestep VR swings with their own dodge: chance, cooldown (ms), rule type, sidestep (1 or 0) | `1 900 0` |
| `window_sparks.txt` | on | Sparks in the game's window too (for recordings) | - |

## Hands

| File | Kind | What it does | Shipped |
|---|---|---|---|
| `anchors.txt` | on | Hands use the game's grips on the hilt and scabbard | empty file |
| `no_rein_anchors.txt` | off | Hands go onto the reins that a grip holds (with the reins) | - |
| `no_reins_follow_hands.txt` | off | The reins follow your hands (off: the hands go to the saddle) | - |
| `hand_touch.txt` | on | Hands stop at solid things | empty file |
| `self_touch.txt` | on | Empty hands stop at your body, each other and the sword | empty file |
| `open_hand.txt` | on | Empty hands are open | empty file |
| `fingers.txt` | on | Fingers get ready for surfaces | empty file |
| `thumb_rest.txt` | choice | Thumb rest: Yes (your controllers have one) or No (they don't: every thumb-rest gesture uses your thumb resting on the stick, touched, not pressed). The mod never switches by itself; the launcher warns under Play when your controllers report otherwise. The Controls page's Thumb rest pick writes it. No file: Yes; `no`: No (thumb on the stick) | - |
| `controller.txt` | choice | 🧪 Controller: Auto looks for PSVR2 Sense controllers; Sense (PSVR2) says they are. With Sense: a held sword's grip has a little margin, touch buzzes need a squeeze, and the right hand draws. Sense controllers have no thumb rest: set Controls, Thumb rest to No (the thumb on the stick); the launcher warns until you do. No file: Auto; `sense`: Sense (PSVR2) | - |
| `handedness.txt` | choice | 🧪 Handedness: the hand that draws the sword from its scabbard (Auto: whichever grips the hilt, or Right on PSVR2). No file: Auto; `right`: Right; `left`: Left | - |
| `no_sense_fixes.txt` | off | 🧪 PSVR2 Sense fixes (with Sense controllers only) | - |
| `no_controls_card.txt` | off | The first-run controls card opens by itself once (Settings in the VR menu has it) | - |
| `map_scroll.txt` | choice | Map scroll: grip the small scroll on your right side, above the smoke bomb, with the right hand to open the game's map, let go to close it (or on the right forearm, with the left hand; or the right thumb alone on its rest at the quiver). A free hand's grip at the right ear holds the focused hearing; the word focus_grip off in the file turns that off. No file: Off; `hip`: Scroll on the right side; `forearm`: Scroll on the right forearm; `quiver`: Thumb rest at the quiver | - |
| `torso_gadgets.txt` | on | Take the healing gourd, kunai, sticky and smoke bombs from your body with the grips | `kunai_assist 1; kunai_most 5; kunai_speed 0; kunai_range 25; kunai_cone 90` |
| `multi_hold.txt` | on | Hold more than one: grip a kunai on your forearm or an arrow at the quiver, then each trigger press adds one between your fingers; they throw or shoot together in a fan | empty file |
| `kunai_pose.txt` | on | Fingers close on the kunai: the hand opens to pinch at your forearm, then holds one, two or three between the fingers | empty file |
| `back_slot.txt` | choice | Back slot: let go of a taken enemy weapon behind your right shoulder to carry it on your back (a sword and a shield each have their own place; a shield also from behind your left shoulder); grip there to take it again. No file: On; `off`: Off | empty file |
| `no_gadget_meshes.txt` | off | Show the gourd, kunai and bombs on your body and in your hand | - |
| `no_touch_haptics.txt` | off | Controllers buzz when a hand touches something | - |
| `haptics.txt` | choice | Combat haptics: feel contact and impacts (the blade turning, blocks by how good the guard was, hits, damage). No file: On; `contact 0.5; impact 0.7; damage 0.7`: Gentle; `contact 1.5; impact 1.5; damage 1.5`: Strong; `off`: Off | - |
| `no_vr_menu.txt` | off | Motion controls guide in game: it opens by itself once, after the prologue (the prayer clap is now the seal stance's) | - |
| `no_prayer_pose.txt` | off | While the motion controls guide is open, the samurai's hands are held together in prayer | - |

## Body

| File | Kind | What it does | Shipped |
|---|---|---|---|
| `no_jin_arms.txt` | off | The samurai's arms follow yours | - |
| `no_body_follow.txt` | off | The samurai's chest and spine follow | - |
| `no_leg_follow.txt` | off | The samurai's legs follow | - |
| `no_body_turn.txt` | off | The samurai's body turns with you | - |
| `no_walk_turn.txt` | off | The samurai turns toward where you walk | - |
| `no_reach_buffer.txt` | off | The samurai's arms can stretch a little | - |
| `show_head.txt` | on | Show the samurai's head | - |
| `hide_hair.txt` | on | With the head shown: hide the hair from your view (the shadow keeps it) | - |
| `hide_mask.txt` | on | With the head shown: hide the mask from your view (the shadow keeps it) | - |
| `hide_helmet.txt` | on | With the head shown: hide the helmet or hat from your view (the shadow keeps it) | - |
| `eye_offset.txt` | numbers | Eyes from the head joint: forward, up (cm) (-50 to 50, -50 to 50; default 0 8) | - |
| `no_calibration_prompt.txt` | off | Calibrate on first start | - |
| `auto_calibrate.txt` | on | Auto calibration | - |
| `reach.txt` | numbers | Reach scale (0.75 to 1.3; default 1) | - |
| `hand_offset.txt` | numbers | Controller to wrist: length, depth (cm) (-30 to 30, -30 to 30; default 2 3) | - |
| `forearm_twist.txt` | on | Forearms turn with your wrists (no twisted wrist when you roll a hand) | empty file |
| `elbow_lift.txt` | numbers | Wrist bend that starts and ends the elbow lift (deg) (0 to 180, 0 to 180; default 25 80) | - |

## Movement

| File | Kind | What it does | Shipped |
|---|---|---|---|
| `room_scale.txt` | on | Room scale: the samurai follows your real steps | empty file |
| `no_room_steps.txt` | off | The samurai's legs step as the body follows | - |
| `no_saddle_lead.txt` | off | Room scale on the horse: your head stays in a box over the saddle | - |
| `no_mount_lead_zero.txt` | off | Room scale: getting on or off the horse starts from where you are (no slide) | - |
| `no_upright.txt` | off | Keep the samurai upright, with auto-centre | - |
| `no_riding_upright.txt` | off | Keep the samurai upright on the horse | - |
| `no_horse_back.txt` | off | Pull back on the horse to walk it backward | - |
| `reins.txt` | on | Hold the reins with your hands on the horse | empty file |
| `no_rein_mount.txt` | off | Grab the reins to get on the horse; Y gets off | - |
| `auto_mount.txt` | choice | Get on the horse by walking or jumping to it (right after getting off it takes a few seconds). No file: On; `probe`: Probe (logs only); `off`: Off | - |
| `arm_sprint.txt` | choice | Arm-swing sprint: swing both arms like running to move; past a run, the faster your arms the faster you run (firm swings 2.5x, all-out 3x; a quick burst is a dash). No file: On: swing your arms to run, harder to sprint (the stick's way if pushed, else ahead); `direction stick`: Only with the stick pushed (the arms add speed); `probe`: Probe (logs only); `off`: Off | - |
| `horse_sword.txt` | on | Draw the katana by hand in the saddle | empty file |
| `dismount_draw.txt` | on | Draw the katana by hand in the air (jumping off the horse) | empty file |
| `no_climb_release.txt` | off | The game has the samurai's arms while climbing | - |
| `no_roll_release.txt` | off | The game has the samurai's arms in a roll | - |
| `no_thatch_hop.txt` | off | Hop off low thatched roofs | - |
| `turn_mode.txt` | choice | Turning. No file: Smooth; `snap 30`: Snap 30°; `snap 45`: Snap 45°; `snap 60`: Snap 60°; `snap 90`: Snap 90° | - |
| `snap_fade.txt` | on | Snap fade | - |
| `comfort_vignette.txt` | choice | Vignette. No file: Off; `low`: Low; `medium`: Medium; `high`: High | - |
| `peripheral_cues.txt` | on | Edge cues: a soft glow at the view's edge toward an enemy noticing you (white to yellow as they notice), a red-orange pulse toward an attack or an arrow coming at you, blood from the side a hit came from, and a slow red beat at low health | empty file |
| `no_combat_fx.txt` | off | A fight's start: a quick dark-red pulse at the view's edges (0.3 s, the middle clear) | - |

## Picture

| File | Kind | What it does | Shipped |
|---|---|---|---|
| `camera_boom.txt` | on | Head anchor fallback: forward from the game camera (cm) | `300` |
| `camera_eye.txt` | on | Head anchor fallback: left (cm) | `70` |
| `camera_up.txt` | on | Head anchor fallback: up (cm) | `60` |
| `stereo_ipd.txt` | on | Stereo half spacing (cm) | `0.01` |
| `stereo_toe.txt` | on | Stereo toe-in (degrees) | `0.05` |
| `stereo_on.txt` | on | Stereo in matched pairs (needs twice the headset's rate) | empty file |
| `native_stereo.txt` | choice | 🧪 Experimental: native stereo, both eyes in each frame (the VR anti-aliasing's Automatic gives it the game's FSR per eye; SMAA or SMAA T2x stay selectable; DLSS and XeSS are coming). The Graphics page's Native stereo pick writes it. No file: Off; `on; own_streams=1; own_light=1; sky_query=1; eye_frustum=0; occlusion_own=1; present_key=frame; pace=pair; fog_history=1; fog_rays=1; own_proxy=1; history_eyes=1; lod_eye=right; noise_hold=1; occlusion_off=0; history_cut=none; fade_keep=1; tile_left=0; ss_shadows=0`: On (if it fails, the game says why and closes); `on fallback; own_streams=1; own_light=1; sky_query=1; eye_frustum=0; occlusion_own=1; present_key=frame; pace=pair; fog_history=1; fog_rays=1; own_proxy=1; history_eyes=1; lod_eye=right; noise_hold=1; occlusion_off=0; history_cut=none; fade_keep=1; tile_left=0; ss_shadows=0`: On, alternating eyes if it fails | - |
| `fsr_framegen.txt` | on | 🧪 Experimental: the mod's own FSR frame generation per eye, a made frame between the game's eye pairs from its own motion vectors (needs FSR per eye under native stereo; adds a little latency; the headset's rate is never lowered). Waits while the game's own frame generation runs per eye (game_fg.txt) | - |
| `game_fg.txt` | on | 🧪 Experimental: the game's own frame generation (Frame Generation in its Graphics menu, or the launcher's VR Frame gen box) per eye in VR: each eye's made frame between its own images (needs native stereo and FSR per eye; the headset's rate is never lowered). Without the file it is held in passthrough in VR. Words: debug=1 (AMD's tear lines), debug_view=1, shadow_hold=0 (the made frames as AMD makes them: your shadow may go back and forth), shadow_hold=foot (on foot only, not in the saddle), body_hold=0 (your body and the horse in the made frames as AMD makes them), far_hold=0 (the distance in the made frames as AMD makes it), overlay_hold=0 (the highlights, markers and effects drawn where the newer real image has them: half a step ahead on made frames) | empty file |
| `ui_window.txt` | on | 🧪 Experimental: the game's UI alone on a VR window of its own (menus on the floating screen's curve in front of you, the HUD a band low in view), exact edges; words in the file: scale=1\|2, menus=window\|screen, stub, hud_width, hud_drop (read at start for the capture) | - |
| `no_floating_ui.txt` | off | Menus, map and cutscenes on a big floating screen; the HUD floats in front of you | - |
| `no_fade_spinner.txt` | off | A loading circle turns over the mod's black waits (the spirit start, the boot), so a long black never looks frozen | - |
| `no_hud_split.txt` | off | The HUD shows only its own pixels (copied before the game's UI pass) | - |
| `no_clean_world.txt` | off | The world in your eyes without the game's HUD, subtitles and cutscene bars (they float on the HUD) | - |
| `game_hud.txt` | choice | The game's HUD in the headset (menus, map, cutscenes and the mod's own banners always show; the flat window keeps it; words: top_band_down <share> for the area's name, 0.22 lower with no word, top_right_in <factor> for the pick-ups, 3 times nearer the middle with no word). No file: Health only: the health bar, the heal/revive and standoff prompts and subtitles in front of you; no Resolve pips or stance corner; markers in the world; `on`: On: the game's whole HUD in front of you, as before; `minimal`: Minimal: only subtitles, the heal/revive prompt, cards and the prompts in the world; `off`: Off: none of the game's HUD (no subtitles, prompts or markers either) | - |
| `hud_hide.txt` | choice | The game's pop-ups: the stance and tool wheels, the stance symbol, the tool icons and the hit marker (words: screen names, none, hold_rt, hold_rb). No file: Hidden: the stance and tool wheels, the stance symbol, the tool icons and the hit marker never pop up; `off`: Shown: the game's own pop-ups and corner icons, as before | - |
| `hud_style.txt` | choice | The game's HUD Style and arrow warnings as its scripts see them (your save is not changed; a change may wait for a load). No file: The game's own HUD Style and arrow warnings (its Options); `arrow_indicator 0`: No arrow warnings (the game's Projectile Indicator), for the mod's own edge cues; `minimal`: Minimal: the game's Expert HUD (no detection meters, and no text on button prompts) | - |
| `flat_ui.txt` | choice | The game's flat screen in the headset while it waits for you (cards, tutorial prompts, confirm boxes). No file: Auto: when the game waits for you (a card, a prompt, a confirm box, a choice); `always`: Always: also whenever a card is on the game's HUD; `never`: Never: your own eyes stay, the cards only on the HUD | - |
| `vr_ui.txt` | on | The VR UI rework: the HUD and the mod's banners stay still in the world while you look around (they follow the body, not the head), the HUD on one flat quad sized from the headset (every edge within 35 degrees), a dashboard under the horizon that holds still in a fight, the banners 1.6 m away as ink-wash notices with a seal, a title and a brush rule, sliding and fading in, and the VR menus in the same ink look; a sharper HUD (the game's own size, with mipmaps); the controls guide 1.1 m away; the in-game menu glides round; the subtitles on their own, 15 degrees under the horizon; the game's prompt line on the HUD; words: follow body\|head, hud_turn, hud_settle, hud_fight_turn, hud_size, hud_up, banner_distance, banner_scale, banner_turn, style ink\|shared\|old, hud_texture sharp\|old, guide_distance, menu_glide, subtitles own\|row, subtitle_pitch, subtitle_turn, prompts game\|vr, hud_layout single\|parts, hud_distance, hud_width_deg, hud_height_deg, hud_tilt, hud_src, hud_compose auto\|whole, hud_gaps, hud_linger, hud_head_follow, hud_head_follow_fight, hud_head_max | `on; hud_texture old` |
| `hud.txt` | on | The HUD in front of you even with the floating UI off (numbers in the file) | - |
| `no_view_fill.txt` | off | Fill the headset's view | - |
| `no_cutscene_pov.txt` | off | Cutscenes through the samurai's eyes when the samurai is in them (else on the screen) | - |
| `cutscene_arms.txt` | numbers | Your arms in cutscenes through the samurai's eyes (share of its calm arms, 0 is off) (0 to 1; default 0.5) | - |
| `shadow_distance.txt` | numbers | Sun shadow distance (times the game's own) (0.5 to 4; default 2) | - |
| `grass_detail.txt` | numbers | Detailed grass distance (times the game's own) (1 to 4; default 4) | - |
| `upscale.txt` | choice | Sharpness: each eye's image sharpened (RCAS), or the game's FSR / FSR 4 checked in the log. No file: Off; `sharpen 0.3`: Sharpen, light; `sharpen 0.6`: Sharpen, medium; `sharpen 1`: Sharpen, strong; `fsr sharpen 0.3`: The game's FSR (FSR 4 on a Radeon RX 9000), checked in the log, sharpened lightly; `xess per_eye sharpen 0.3`: 🧪 The game's XeSS per eye under native stereo (Intel Arc; any card for a test), sharpened lightly; `dlss per_eye sharpen 0.3`: 🧪 The game's DLSS per eye under native stereo (NVIDIA RTX), sharpened lightly; `fsr per_eye sharpen 0.3`: The game's FSR per eye under native stereo (FSR 4 on a Radeon RX 9000), sharpened lightly: native stereo's default | `sharpen 0.6` |
| `vr_aa.txt` | choice | VR anti-aliasing and upscaler over the automatic choice (FSR, DLSS, XeSS or SMAA). No file: Automatic (recommended): per eye with native stereo, by the card: FSR 4 on a Radeon RX 9000, 🧪 DLSS on an RTX, 🧪 XeSS on an Arc; `smaa`: SMAA, no upscaler; `fsr`: FSR Quality upscaling (FSR 4, tested per eye): the most frame rate; `dlss`: 🧪 DLSS Quality per eye (NVIDIA RTX; untested); `dlaa`: 🧪 DLAA per eye, no upscaler (NVIDIA RTX; untested): automatic on an RTX card; `xess`: 🧪 XeSS Quality per eye (untested on Intel Arc); `fsr_native`: FSR native AA, no upscaler (FSR 4, tested per eye); `xess_native`: 🧪 XeAA per eye, no upscaler (XeSS; untested on Intel Arc): automatic on an Arc card | - |
| `resolution.txt` | choice | EXPERIMENTAL: the game drawn in the headset eye's shape, not 16:9 (the game runs in Window); the Graphics page's experimental Headset and Scale write it (Auto: eye or eye <pct>; a headset: size <w> <h>). No file: Off: the Resolution on the Graphics page; `match`: The headset's shape at the same cost (match); `eye`: The eye's own size (2880p on a Quest 3: 2688 x 2880, about 2.1x the cost); `scale 50`: The headset's shape, 50% of its pixels per side; `scale 60`: The headset's shape, 60% per side; `scale 70`: The headset's shape, 70% per side; `scale 85`: The headset's shape, 85% per side; `scale 100`: The headset's shape, 100% (very heavy) | - |
| `foliage.txt` | choice | Grass and flower distances in the headset. No file: Layered and aligned; `flowers 1; align off; centre off; blend 0`: Detailed grass only, as before 2026-12-07; `off`: The game's own distances | `flowers 6; far 1.5; battle 4; still 20` |
| `steady_render.txt` | on | Steady performance: gameplay graphics in the samurai's eyes during cutscenes | `1 2` |

## Debug

| File | Kind | What it does | Shipped |
|---|---|---|---|
| `hit_log.txt` | on | Every hit that reaches a person or Jin: its flags and amounts (snapshots in hit_snaps.bin) | - |
| `melee_tags.txt` | on | The reaction tags of the game's melee hits, the last foe's tags, and where each holds the other | - |
| `pair_trace.txt` | on | How an enemy's move makes its target guard: move states, plans and pair rows | - |
| `plan_probe.txt` | on | Every plan the game weighs for Jin (X, Y, abilities) with its rows: thousands of lines | - |
| `combat_trace.txt` | on | The combat arbiter's decisions, swing by swing (CombatArbiter) | - |
| `record_states.txt` | on | Jin and his last foe 20 times a second to state_snaps.bin; block points and moves in the log | - |
| `gadget_probe.txt` | on | Jin's quick-fire tool, his ammo counts, and every ammo launched near him | - |
| `death_probe.txt` | on | Enemies dying near Jin: the killing hit, life states, pose jobs and key joints (death_trace.csv), the dropped weapon's fall | - |
| `corpse_probe.txt` | on | Dead enemies: what the game reads to decide when to take them away, and what took each one (docs/CORPSE-LIFETIME.md) | - |
| `enemy_weapons.txt` | on | Dead enemies' weapons: type, box, place, the game's grip, drop group, how long they lie; with pull, what the force pull would take; with take, grip or force pull a dead swordsman's sword or a spearman's pole to fight with it (both hands steer a pole or a two-handed sword; nopoles: swords only; grip forward\|reverse\|auto: the grip a taken weapon comes in, forward by default); a taken shield guards, makes an attacker recoil when swung into his strike, and bashes with its face: a bump from shield_bash_hit 150 cm/s, sent flying from shield_bash_launch 200, the body's own run counted shield_bash_run 1 times (shield_bash_force 1, shield_bash_damage 0.1 of the katana's hit; noshield_bash: it guards only); its face toward an enemy's bash or kick blocks it, the player shoved back shield_brace_push 40 cm (noshield_brace: no brace) | `take; shield_pitch 90; shield_face 180; shield_long 15` |
| `standoff_probe.txt` | on | Standoff states, and Y and D-pad up as they go up (read when the game starts) | - |
| `wave_trace.txt` | on | The enemy directors' waves twice a second: each member's role and order (attack, wait, shoot) | - |
| `enemy_census.txt` | on | Every second: the enemies near Jin, their class, health, guard points, move and pair state, distance | - |
| `enemy_scan.txt` | on | One search of memory for characters near the view (used up; results in enemy_scan_<tick>.txt) | - |
| `headwear_probe.txt` | on | Jin's draws every 2 s: each part's key (face, hair, mask, helmet or other), its passes (the main view, shadows), what was hidden, and the views he is drawn in (docs/HEADWEAR.md) | - |
| `tanto_probe.txt` | on | Jin's carried things every 2 s: type, joint, place and box, to confirm which is the tanto | - |
| `movement_probe.txt` | on | One line per move of Jin's through the game's move solve to movement_probe_<date>.csv: who moved him, the time step, root motion, velocity, controller mode | - |
| `jin_states.txt` | on | Jin's move, pair, partner, action, health and horse as they change: who has his body | - |
| `pose_trace.txt` | on | 20 s of camera updates and presents to pose_trace.bin: the pose's latency (used up) | - |
| `rig_scan.txt` | on | Searches once a second for camera and rig objects near the head | - |
| `bone_parent_probe.txt` | on | The bone parents of each new pose job | - |
| `sync_marks.txt` | on | A 'mark: N' line every second, and one when a switch file comes or goes, to line a video up with the log | - |
| `miss_mark.txt` | on | L3 after a swing that should have hit: the last 1.5 s of the blade, the nearest enemy, and why no hit | - |
| `input_probe.txt` | on | The game's pad object: its bits per frame, the moves' presses, the sticks, the devices and main pad, the virtual pad's lag in frames, and who reads input directly (read at start) | - |
| `draw_trace.txt` | on | The draw calls of a few frames to draw_trace_<n>.log, when the file is saved again in the game (read at start) | - |
| `slice.txt` | on | Mesh slicing (read at start; off without the file). 'kill' (as shipped): an enemy killed by a blade is cut where each stroke goes through the body, until the game removes it; 'kill off' and on again while the game runs; words after it: 'bodies <1-4>' (how many take cuts at once; up to eight lie in pieces), 'thrown <0-1>' (the share of the death's throw kept when the killing stroke cuts), 'blood off', 'speed <m/s>' a stroke needs, and the rest of BodyPieces.h's tuning. The other words are for research. No word: a read-only probe of one enemy's draws, root signatures, vertex shader outputs and shadow matrices, in the log. 'on': also judges every kill (Mushin, or a hard two-handed swing across the torso) and builds his pipelines' cut variants as a link test; 'fixed': any kill, a level cut at his chest. 'visual on' draws the cut (the lower part only); off by default. 'halves [n]' (none of the above): the next enemy a blade kills is drawn as n pieces, 30 cm apart ('apart', 'height', 'cap off') | `kill` |
| `hud_trace.txt` | on | L3 writes the HUD split's passes from 3 s before to 5 s after the press to hud_trace_<n>.log (read at start) | - |
| `crash_dump.txt` | on | How much the crash handler's minidump holds: small, indirect (no file: the memory near every stack and register pointer) or full; to D:\TsushimaVR-recordings\crash_dumps when that folder is there (the last 10) | - |
| `dred.txt` | on | D3D12's breadcrumbs (DRED), to name the GPU's last commands in a GPU crash | - |
| `debug_overlay.txt` | on | The body's debug lines over the view in the headset | - |
| `debug_panel.txt` | on | A see-through panel lower left in the headset: the stereo (native pairs, alternating eyes, mono), frame generation, upscaling, the frame rates and a graph of frame times; words: on, off, hidden, left, right, low, high, alpha <0..1>, scale <x>, distance <m>; both stick clicks together (within 50 ms) show or hide it (xr/DebugPanelLayer.h) | `on` |
| `fps_cap.txt` | on | The game's frame-rate cap while the headset runs: on without the file, at the headset's rate (twice it with alternating eyes, 144 for 72 Hz); words: on, off, rate auto or <N> presents a second, backoff on\|off (off by default: lowering the frame rate in the headset makes people sick, xr/FpsCap.h) | - |
| `controller_profiles.txt` | on | OpenXR bindings for every controller the runtime supports (Index, Vive, WMR, HP Reverb G2, Pico 4, simple, Steam Frame), Touch first; the word touch suggests Touch only; 'xr controllers:' names the active one (xr/ControllerBindings.h, docs/STEAM-FRAME.md) | empty file |
| `headset_rate.txt` | on | The headset's refresh rate asked of the runtime (XR_FB_display_refresh_rate), never one below its own: empty asks for the rate its frame period names when its refresh is below it; words: max, keep, or a rate in Hz; an 'xr refresh: 10 s:' line names what holds the loop (xr/RefreshRate.h) | empty file |
| `audio_probe.txt` | on | The game's audio listener and the sounds around it, once a second (read when the game starts) | - |
| `sound_probe.txt` | on | The game's Wwise events, RTPCs and states around each slow motion (a perfect parry): the IDs for mushin_sound.txt and sound_block.txt, and each event the first time it plays (read when the game starts) | - |
| `combat_fx_probe.txt` | on | The picture around each fight's start and each L3, 1.5 s before to 2.5 s after, to combat_fx_probe_<n>.log: time scale, fight flag, census, fader, and the floats it finds rising with the fight (it looks through memory: a short bout only) | - |
| `camera_legacy.txt` | on | The old camera: the view placed as before the eye anchor (no crouch follow, the whole head hidden) | - |

## Shipped by the mod, not in the tables above

| File | Shipped |
|---|---|
| `head_view.txt` | `on` |
| `ridge_draw.txt` | `on` |
| `tanto_impale.txt` | empty file |
| `dual_wield.txt` | `left_roll -90; flip_spin 1.76` |
| `grab_system.txt` | empty file |
| `prayer_pose.txt` | `apart 0 tilt 0` |
| `hand_to_hand.txt` | `damage 0.65; wear 0.2` |
| `hand_signs.txt` | `probe; step 90; tolerance 29; hold 0.15; timeout 2.7; purity 47; menutap 1; settle 0.1; spell ghost_host R+90; spell guide L-90; spell genjutsu L+90R+90; spell kanashibari L+90R-90 out in; spell onibi L+90 R+90; spell ikazuchi L+90 L+90; spell tsukumo R-90 R+90; spell hitodama R-90 L-90; spell gofu R-90 L+90; spell urami L-90R-90 L+90R+90; spell sumigakure L-90R+90 R-90; spell kagefumi L-90R+90 R+90; spell reigan L-90R+90 L+90; spell nukegara L-90R+90 L-90; spell shijima L-90R+90 L-90R+90` |
| `ghost_host.txt` | empty file |
| `ki.txt` | empty file |
| `dismember.txt` | `power 0.8; head_push 0.6; head_push_most 1000; head_lift 450; fly_most 350; head_across 15; head_power 0.4` |
| `ragdoll.txt` | `on; live; hit 2; gravity 16` |
| `corpse_hits.txt` | empty file |
| `kage_kubi.txt` | empty file |
| `iai.txt` | empty file |
| `legends_enemies.txt` | `looks_probe; looks mongols_heavy_oni_mask; looks mongols_melee_oni_mask_01; looks mongols_ranged_oni_mask_01; looks mongols_melee_oni_mask_02` |
| `oni.txt` | `groups 1; size 3; every 900; near 40; far 150; masks` |
| `fortress.txt` | `probe reoccupy` |
| `raids.txt` | `on` |
| `jump.txt` | `on` |
| `walkup.txt` | `probe; text collect 988D64CD572740B8` |
| `hand_interact.txt` | empty file |
| `overrun.txt` | `camps towns no_friendlies` |
| `liberation.txt` | `on` |
| `fortress_react.txt` | `on` |
| `quests.txt` | `on no_banner pin tales_follow` |
| `battlefield.txt` | `dead_spacing 30; dead_cap 16` |
| `zones.txt` | `# Spawn zones (docs/SPAWN-ZONES.md). Ctrl+F7 or the war table's "Mark a zone here" adds a line.; auto on; live 3; near 60; far 150; dead_proxies on; # The open world (docs/WORLD-SPAWNS.md): nothing appears within 100 degrees of the gaze; Mongols on the; # roads; up to 3 animal groups; a third of the spacing between the Mongols' groups.; view 100; view_los on; view_near 10; roads 75; road_steer on; animals 3; mongols 3` |
| `gear.txt` | `on` |
| `equipment.txt` | `on` |
| `save.txt` | `carry` |
| `tutorials.txt` | `off` |
| `progression.txt` | `off` |
| `item_banner.txt` | `off` |
| `items.txt` | `grants block; notices stamp` |
| `cutscene_skip.txt` | `off` |
| `story.txt` | `stamp` |
| `spirit.txt` | `on; spawn_fx legends; sound legends; final_death on; hard off` |
| `vr_input.txt` | `vigem off; horse_call_direct on; heal_direct on; assassinate_direct on; mount_direct on; finisher_direct on; counter_direct on; dodge_counter_direct on; execution_direct on; end_suffering_direct on; mushin_x_direct on; heavy_direct on; block_direct on; crouch_direct on; gesture_guard on` |
| `game_depth.txt` | empty file |
| `stereo_profile.txt` | `grass 1; flowers 1; far 1; bushes 1.5; shadows 1; near 1; lod 3` |
| `sunshine.txt` | `hour 12; weather clear; probe` |
| `legends_world.txt` | `red; strength 0.7; saturation 0.75` |
| `sound_block.txt` | empty file |
| `main_menu.txt` | `vr on; yard on` |
| `menu_button.txt` | `vr; pause on; screen on` |
| `wartable.txt` | `on` |
| `inventory.txt` | `on` |
| `item_models.txt` | `on` |
| `perks.txt` | `on` |
| `classes.txt` | `on` |
| `spirit_creator.txt` | `on` |
| `creator.txt` | `on; classsounds on` |
| `appearance.txt` | `probe` |
| `auto_continue.txt` | empty file |
| `seamless_boot.txt` | `arrival probe` |
| `economy.txt` | `on` |
| `dialogue.txt` | `on; # The headman, recruiter, smith and trader of a freed village: walk up, look at them, right trigger; # (docs/DIALOGUE.md). Words: off; no_news (no banner for the headman); reach 3 (m); centre 8 (m, at the; # village's centre); facing 40 (degrees); stop 0.01 (the game's time while you talk)` |
| `villages.txt` | `# villages.txt: what each village makes and who stands there (docs/VILLAGES.md); # A village with no line keeps the mod's defaults. One village a line:; #   id  name  region  trade  roles  cap  on; # 0x0123456789ABCDEF  Example  izuhara  rice  headman,recruiter,smith  3h  on; # regions: izuhara toyotama kamiagata; # trades: rice bamboo weavers mine forge tannery silk mint timber; # roles: headman recruiter smith trader (or none); cap: 1h to 48h; on or off; # A vendor at a spot (the game's world in cm, facing in degrees), one a line, any number per; # village, several of a role too; tag= names one for the editor:; # vendor  0x0123456789ABCDEF  smith  x=0 y=0 z=0 yaw=90 look=smith tag=smith_1  on` |

## The launcher's own files

The only files the launcher writes in the game folder (besides the mod's binaries when it
installs or updates). None of them is a mod setting. One exception, by your own action: when
you hold the T-pose in the headset before the game starts (docs/AUTO-CALIBRATION.md), that
calibration writes your body's measurements (`camera_*.txt`, `reach.txt` and the like) the same
way the mod's calibration in the game does.

| File | Why |
|---|---|
| `tsushimavr_launcher.ini` | the launcher's own settings: graphics profiles, Skip launcher, Auto update, Developer |
| `flat_mode.txt` | Play flat or Play in VR: how the launcher starts the game (core/ModSwitches.h) |
| `xr_runtime.txt` | the headset software picked on the Graphics page (core/ModSwitches.h) |
| `launcher_run.txt` | safe mode's switches off for one start; the mod reads it and takes it away (core/RunOverride.h) |
| `safe_mode.txt` | this start is in safe mode; removed when the launcher opens again (core/LaunchProgress.h) |
| `calibrate_now.txt` | Calibrate (Help): a command, the T-pose panel once more; the mod takes it away |
| `native_stereo_failed.txt` | native stereo's failure seen (a record the mod writes; the launcher marks it seen) |
