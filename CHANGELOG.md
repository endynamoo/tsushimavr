# Changelog

All notable changes to this project are documented here. The format follows
Keep a Changelog, and the project aims to follow Semantic Versioning once it
has releases.

## [Unreleased]

### v0.4.1: Tameshigiri 試し斬り, the mesh slicing update (2026-12-22)

[Release notes](docs/release-notes/v0.4.1.md).

- ✅ **Mesh slicing:** an enemy killed by the player's blade is cut by every stroke after it, piece by piece
  ([MESH-SLICING.md](docs/MESH-SLICING.md), `slice.txt` `kill`).
- ✅ **Gear follows the save that is loaded:** the record is found by the save's own length, not the game's whole buffer.
- 🧪 Eight new deaths chosen from the blow, village production and Collect, the campaign line, food and morale, the war
  horn's gesture and sound, the start-up hang's fix, combat states, held camp alarms, relief waves, jutsu effects with
  real depth, the woman samurai in one change, and the village editor.

### v0.4.0: Kuji 九字, the beta (2026-12-18)

[Release notes](docs/release-notes/v0.4.0.md).

### v0.3.6: Stairway to Beta, Day 4 (2026-12-17)

[Release notes](docs/release-notes/v0.3.6.md).

- 🧪 **Gadgets cost Ki instead of ammunition,** so there is always one to use: an arrow, a smoke bomb, any other bomb
  or a drink from the gourd 1 Ki, a kunai 0.2. The counts (and the heal's Resolve) stay as they are; with too little Ki
  nothing leaves the hand. `ki.txt`: `cost arrow|kunai|smoke|bomb|gourd <Ki>`, `gadgets ammo` for the old ammunition
  ([TORSO-GADGETS.md 11a](docs/TORSO-GADGETS.md)). Kemuri costs 1 Ki and takes no smoke bomb.
- 🧪 **Five kunai in the fan** (it was three): the 4th beside the index finger, the 5th beside the little one.

### v0.3.5 Togi (研ぎ, "The Sharpening"): Stairway to Beta, Day 3 (2026-12-16)

A QA and polish day: the crash after a save or load fixed, the ground whole again, weather that holds through menus,
a health-only HUD with peripheral cues, ink banners and menus, magnetic blocking, three kunai at once, multi-nock,
Kanashibari's frozen realm, and the body's gear where you reach for it. Release notes: [docs/release-notes/v0.3.5.md](docs/release-notes/v0.3.5.md).

### v0.3.4: Stairway to Beta, Day 2 (2026-12-15)

Controls straight from OpenXR (no gamepad driver), the game's own frame generation per eye at 90 Hz, natural enemy guards,
our own tales, and much more. Release notes: [docs/release-notes/v0.3.4.md](docs/release-notes/v0.3.4.md).

### v0.3.3: Ryōgan (両眼, "Both Eyes"), Stairway to Beta, Day 1 (2026-12-14)

Native stereo with both eyes right, and FSR 4 per eye as its default. Release notes:
[docs/release-notes/v0.3.3.md](docs/release-notes/v0.3.3.md).

#### ✅ Confirmed in the headset
- **Native stereo, both eyes right, no flicker:** one detail radius for both eyes (`lod_eye=right`), the right eye's
  far shadows refreshed, the right eye's own histories (fog, FSR, SSAO) kept from our cut, and the stereo profile at
  `near game`, `shadows 1`, `flowers 2`. `shadow_maps=left` is refused (a crash root-caused from minidumps), with a
  session-wide hang guard that falls back to alternating eyes. The tested word set is baked into the launcher.
- **FSR 4 per eye** (`upscale.txt` `fsr per_eye sharpen 0.3`): native stereo's default anti-aliasing; SMAA stays an
  option.
- **The intro:** getting off the horse during the beach charge starts the spirit start.
- **Enemy voices slowed in Mushin** (`voice_slow.txt`).
- **The training yard** (a beta gate), with a two-row coach strip.
- **The thumb rest is Yes or No** (no Auto, no switching by itself), with a warning under Play on a mismatch; the
  horse call works again.

#### 🧪 New and experimental
- Fortress reactions (`fortress_react.txt`): won → restored; lost → fortified levels 1–3; levels on the War table.
- Legends Oni with their Oni masks (`oni.txt` `masks`).
- ⛩ Shuradō: Kanashibari (preview, `kanashibari.txt`).
- Spawn zones (`zones.txt`, Ctrl+F7): about 300 automatic zones, all 5 groups of the dead, quiet freed areas.
- The VR menu: the jutsu loadout, Make your samurai v1, the VR inventory v1, the War table map north up.
- The collision layer class (every weapon, real shield and mace shapes), the back slot (`back_slot.txt`) and the
  gadget belt at the real belt line (`torso_gadgets.txt` `belt_up`).
- A truly flying head over a clean stump, arms that drop free, and Mushin dismembering every kill (`dismember.txt`
  `mushin always`).
- The forearm twist (`forearm_twist.txt`), Mushin jumps on the onryō's own clock, and the crouch rebuilt as one
  decision, sized by calibration.ini (seated play).
- The gadgets at the game's depth under FSR upscaling, lit by the game's sun; a loading circle during the mod's
  fades; a performance meter; `jobs_help`.
- The VR UI window (`ui_window.txt`, experimental).
- The launcher's Graphics page: Headset and Scale first, "Recommended: FSR 4 (tested)", a VR upscaling pick, no V-Sync
  in VR.
- PSVR2 polish: a first-steps card, a Sense grip grace, Handedness, no touch-only buzz, clearer D-pad text.

#### Fixed
- The VR UI window's stuck slot after a failed image copy (it froze the hand-off and the menus); now self-recovering.
- The overrun and fortress pool caps silently off with `more_enemies`.

#### Known issues
- The crouch is still unreliable (being fixed).
- VR frame generation is not offered yet: the launcher hides the box in VR and the game's frame generation stays off.
- The VR UI window is experimental.
- Equipment and loot v2 is coming (in testing).
- DLSS and XeSS per eye are coming.

### v0.3.x: the Shura update, the pre-beta (2026-12-11)

The pre-beta, on top of the Onryō update (the version number is set at release). Release notes:
[docs/release-notes/pre-beta-draft.md](docs/release-notes/pre-beta-draft.md). Marks as in the README.

#### ✅ Confirmed in the headset (2026-12-11)
- **The spawner crash's root fix:** a roster's per-member array is grown after each member the mod adds, so nothing
  is written past its end. The spawner ran with no rosters destroyed.
- **Perfect parries counted by the game:** a mod-judged perfect gets the game's own perfect window, with the guard
  held until the strike (four seen in the headset).
- **The "New Ghost Weapon" card removed at its source:** the game's reminder message is switched off where it is
  queued (the log confirms it), with the old widget hide and pixel rule kept as safety nets.
- **Iai Flash** works, but triggers too rarely; a fix is in progress.

#### Fixed, not yet confirmed
- **A crash at Jin's death:** a guard keeps an enemy roster from being destroyed before the game has ended it.

#### 🧪 New and experimental
- **Decapitation** (`dismember.txt`: `head_across`, `head_power`, `head_gap`): a killing cut across the neck takes the
  head off, by the mod's own head or the game's; brutes, bosses, duelists and animals keep theirs. Mushin's strikes and
  Kage-Kubi's kills go through the same path.
- **Hit reactions, stage 1** (`hit_react.txt`, probe by default): a landed head punch turns the enemy's head with the
  fist and springs it back in under half a second.
- **Weapons P0:** one table of the game's 80 weapon types (`WeaponTypes.h`), so daggers, fire lances and torches are
  known; `enemy_weapons.txt probe` logs poles and shields. What Jin can take is unchanged.
- **The Legends spawn-in effect** for the spirit (`spirit.txt spawn_fx legends|smoke|off`), untested in the headset.
- **Mesh slicing, stage 0:** a read-only probe (`slice.txt`, off without the file) that changes nothing on screen.

#### Carried from the 0.2.35/0.2.36 builds
- The game's frame-rate cap at twice the headset's refresh rate with alternate eyes, never lowered (`fps_cap.txt`).
- `vr_aa.txt fsr_native`: the game's FSR as anti-aliasing at native resolution, no upscaler.

#### Known issues
- Abilities are free for now while their Resolve costs are replaced by a new Ki system.

### v0.2.36: the Onryō update (2026-12-10)

[Release page](https://github.com/endynamoo/tsushimavr/releases/tag/v0.2.36). A full release on top of 0.2, the
Samurai update: the 2026-12-10 playtest build (PR #127, about 120 changes), then README updates (#102 to #128). The
extra-enemies spawner and the small item banner ship **off** in this release while they are fixed. Marks as in the
README: ✅ confirmed in the headset, 🟡 built and on but not confirmed, 🧪 experimental, 🔜 coming.

#### ✅ Confirmed in the headset
- **Run by swinging your arms:** past a sprint, faster arms take Jin up to twice his sprint speed, with a dash burst.
- **Ikken Nitō** (one fist, two blades): hold the katana and pinch the tanto with the trigger. Also a sword in one
  hand and a fist in the other, bare hands, and enemies' swords taken with a force pull and held with both grips.
- **The lethal tanto:** hold the trigger with the tanto out and a neck or head stab is the game's own assassination,
  from either hand; without it the stab still kills. One stab takes down a camp leader.
- **Mushin:** Jin moves at normal speed in the slowed world and runs at twice his sprint; Resolve drains while it
  runs, played through the game's own setter, with Resolve pips.
- **Head follow:** Jin's head turns with the headset, so his shadow nods and turns with you.
- **The attack lunge** (`lunge.txt`): a small push toward the target with every melee swing or punch.
- **Downed is not dead,** and every held weapon flies from Jin's hands when he dies.
- **Direct asks:** the horse call, healing and assassinations ask the game directly, with no pretend button press.
- **The VR main menu** and room scale in the saddle.

#### 🧪 New and experimental
- **Onryō's Leap** (`jump.txt`): jumps about 2.5 times higher, one more leap in mid-air that turns to your gaze, and no
  fall damage. The run's speed carries into the jump.
- **Chi-Homura's fire:** the mod's own black and red fire on the blade and round Jin, running up the blade as it lights
  and dying back down (`fx color` presets).
- **Kage-Kubi** (`kage_kubi.txt`): with the tanto in hand, a right stick click blinks Jin to the nearest enemy in
  front, kills him and drops smoke for a chain of assassinations.
- **Iai Flash:** a dash in to enemies beyond the near cut, and every miss logs the nearest enemy.
- **Rescue:** enemies keep attacking, and rush in, during Jin's finishers and assassinations; a hit can break the kill.
- **Perfect parries and dodges:** the parry window x1.2 and the dodge window x1.15 (`dodge_counter.txt`), and the mod's
  perfect made the game's (some still count as a plain block: see the known issues).
- **Punches:** a hard punch to the head launches a normal enemy, judged from his neck joint.
- **Dismemberment** of the head by his neck joints, riding the game's finisher.
- **The blade cleaning system:** a flick of the wrist throws blood off; a wipe along the other arm (spine to the arm)
  or the trigger pinch cleans the blade and the hilt. The tanto's blood and cleaning work the same as the katana's.
- **The weapon system** grew: enemy weapons are a table of weapon definitions with their own grab anchors and last
  grip; the tanto sits between the fingers in a pinch; a more magnetic tanto sheathe; the left hand draws the katana
  by its hilt when the right is busy; held blades stop at Jin's armour; the koiguchi (thumb push of the hilt) is its
  own system. Force pull: a pressing hand always beats an idle one.
- **The interaction system:** the right trigger does whatever is in range (mount, loot, doors, prompts), or walking in
  does it for you.
- **The vengeful spirit** (`spirit.txt`): Jin arrives in the Legends spawn smoke and sound after a load, a death or a
  fast travel; death is final (the game's revive is not offered), and in hard mode dropped weapons stay where they
  fell.
- **One spawn system** for every enemy and ally the mod adds, with Oni groups of their own made by the game. It ships
  off (`person 0`) after several crashes; see below.
- **The Big Crunch's first parts:** the territory book, clear-and-free for camps, fortresses and a region's village,
  raids on freed camps, and the war table page in the VR menu (upgrades and four loadouts).
- **More of the dead** along the roads (up to 16, 30 m apart), and the Legends red that follows live Oni.
- **Steady frames:** a game frame-rate cap on the present path that follows the headset's rate (`fps_cap.txt`; it
  never lowers the headset's rate), xrEndFrame timing by layers, and a stall guard (off by default).
- **The feature base:** every feature as a row in one table (start, stop, switch reads, per-image work), and one gate
  for every write to the game's story task graph.
- **The HUD:** the hit's red flash kept off the see-through panels, a notice that never goes out is taken down after
  8 s, and the prompt line no longer flaps while Jin is down.
- **Sparks with bloom,** a riding pop-in tune, and `vr_aa.txt fsr_native` (the game's FSR anti-aliasing with no
  upscaler).
- **Experience is stopped** at its one writer (`progression.txt`), so no Legend level comes from play.

#### Changed
- **The launcher no longer touches the mod's settings.** It never writes, removes or renames a switch file on Save,
  Play, install or update; its Developer box lists them read only. The mod owns its defaults.
- `deploy.sh` installs the launcher too.
- README: picture settings recommend your card's upscaler (FSR 4, DLSS or XeSS); many features marked experimental.

#### Fixed
- A run of spawner crashes traced through the game's roster and encounter bookkeeping: members only of a roster's own
  kinds, no defeat of a member that never appeared, encounter lists kept null-free, no references held on rosters.
- The view stays steady after many reloads (stale palettes forgotten, Jin's rig filtered).
- Held weapons are kept through the VR menu.
- The spirit start triggers from a skipped ride by the ride's own tasks.

#### 🛠️ Known issues
- **Turned off in this release:** the extra-enemies spawner and the small item banner.
- **Frame generation is broken in VR:** leave it off.
- **Perfect parries:** some the mod sees as perfect still count as a plain block.
- **The "New Ghost Weapon" card** can get stuck on screen.

### v0.2.0: the Samurai update (2026-12-09)

The first release numbered 0.2, covering the work since v0.1.430 (2026-12-07 evening to 2026-12-09,
about 250 commits). **Start a New game in VR:** the intro ride plays in the headset, and when the
horse goes down you wake on the shore as the spirit of Jin, with your gear. Much of it is new and
untested; most features have an off switch.

#### ✅ Confirmed in the headset
- **Jin's head is hidden only in your view** (`head_view.txt`, on): his shadow keeps its head and
  helmet. The hide radius is now 52 cm, so the helmet's crest stays hidden.
- **No tutorial pop-ups** (`tutorials.txt` off); the game's pop-ups and its banner are smaller and
  closer to the middle, each on its own panel.
- **The VR main menu hands the headset to the game** as soon as the game has a picture after
  New game, Continue or Load.
- **The spirit start** (see below) ran end to end in the release candidate's bouts.

#### 🧪 New in this build (built and self-tested, not all tried in the headset)
- **Rendering:** 0.2 renders with **alternate eye rendering** (one eye per game frame). The
  launcher's "Both eyes in each frame" mode is an early same-frame test, **not true native
  stereo**: its second render refits the sun's shadows, so leaf shadows flicker. It is off by
  default, and when it fails it now says why and closes the game instead of silently falling
  back. True native stereo is planned for the next update (docs/NATIVE-STEREO.md).
- **The spirit start** (`story.txt` `stamp`; docs/STORY-STAMP.md): at the dismount of the beach
  ride (or a held-A skip that ends at it), the screen goes black; the mod checks it is the grown
  Jin, takes him off the horse, stamps the prologue's tasks as done, completes the tutorials
  under the black, places Jin on the shore with the game's own warp, lets go of the game's held
  fade, and keeps Iki Island's opening shut. Gifts (stances, techniques, tools) are off by
  default in 0.2. The held-A skip trigger needs 25 task rows, with a 10 s latch.
- **The cutscene skip ships off** (`cutscene_skip.txt` `off`): it broke the new start. Turn it
  back on in the launcher or the file.
- **The flat game's progression stamped out:** new tool, new item and level-up cards are closed
  for you (`progression.txt` off), and a new item no longer pauses the game (`prompt_stop.txt`).
  The level-up card that shows anyway is held on a small quad of its own, with no flicker.
- **Menus:** the controller's menu button opens the mod's VR menu (Resume, Game menu, Map,
  Equipment, Settings, Quit), never the game's START (`menu_button.txt`). A game menu is decided
  by the game's own screens, and shows on the floating screen.
- **Equipment persistence** (`equipment.txt`, on): what Jin carries is recorded with each save and
  put back when it loads; a tanto left in the world stays where it lay.
- **The mod's saves** in `<game>\TsushimaVR Save` (`save.txt`: carry, fresh, original).
- **The map scroll** (`map_scroll.txt`, not shipped yet): grab a scroll on Jin's right forearm to
  open the map.
- **Head follow:** Jin's head turns with your headset, so his shadow nods with you.
- **The challenge:** the first flash dashes in when the enemy is past 2 m; the chain-slash's
  window is 2.0 s (was 1.2) and a slash counts from 200 cm/s; enemies spot Jin for 8 s when a
  challenge starts. Chain-slash: slash again after a kill to dash to the next enemy, no slow motion.
- **Hits to kill x1.25:** normal 5, brute 6, Oni 8, Oni brute 9, elite 8, boss 6 (`damage.txt`).
- **War scale:** `more_enemies.txt` ships `96 48 24 size 9 garrison 9 animals 3` (groups x9,
  hostile animals x3), and `oni.txt` four Oni groups of six beside the Mongols. Overrun: camps
  occupied, towns garrisoned, friendlies out (`overrun.txt`). More dead along the roads
  (`battlefield.txt`: up to 16, 30 m apart).
- **The world look gate:** the Legends red and Eternal Sunshine stay off in the prologue,
  cutscenes and loads; the red follows live Oni, at 0.7.
- **Arm sprint:** past a sprint, faster arms take Jin up to twice his sprint speed.
- **Also:** jutsu spells (Ghost Host, Chi-Homura, Kemuri, Guide, Hachiman's Fury, Spirit Dog),
  Legends gear and armour as loot, the VR main menu and practice yard, the debug panel (L3+R3),
  headset-shaped resolution (experimental), the headset on its own GPU queue, FSR per eye (with
  the same-frame test only), knock-downs, free reins, weapon pulls for enemies' swords, the
  game's moves asked by key, and the mod shipping its own defaults (it writes each switch once,
  never over yours).
- **Fixes:** a rare crash at start (a hook made while the game ran that code could return to
  address 0; the vendored safetyhook is patched, docs/RE-NOTES.md), the shadow frame of the
  same-frame test, and the sun held still by Eternal Sunshine.

#### 🛠️ Known issues
- Getting back out of a game menu sometimes needs A held or B pressed.
- If Jin can't move on the shore, restart the game.
- Soft-shadow flicker and pop-in are still being looked at; the eyes are one game frame apart
  until native stereo.

### The new name: Genkō: Fallen Tsushima (2026-12-09)

The project is now called **Genkō: Fallen Tsushima** (formerly TsushimaVR). The launcher, its dialogs, the VR main menu and the docs show the new name. The repository, `TsushimaVR.exe`, the mod's files, the `TsushimaVR Save` folder and the update check stay as they were: nothing to reinstall, and saves carry on.

### v0.1.430: Bloody Bug Fixing, part 2 (2026-12-07)

The second release today. It fixes most of the known issues from this morning's update. **One or two more releases are coming today.**

#### ✅ Done (confirmed in the headset)
Unchanged since v0.1.429: fundamental combat, weapon physics, the L3 hilt slide-up, parry, defence, crouch, the scabbard sheathe, real hits and blocks, and the kunai.

#### 🧪 New in this build (built and self-tested, not yet tried in the headset)
- **Spearmen:**
  - Blocks against spears and poles no longer leak damage. This was behind several deaths this morning.
  - A still blade held across a spear's path is now a parry, and a small flick into the shaft is a perfect parry.
  - Spears are met earlier and further out.
- **Dismemberment:** a killing cut across the neck or a limb now takes the part off instead of turning into the game's finisher. Other kills still get finishers.
- **Blood:** enemy faces keep normal blood. The katana itself now gets much bloodier, matching Jin.
- **Perfect dodge:** a fast swing toward an enemy within about 5 m after a perfect dodge now plays the dive strike again.
- **Standoffs:**
  - Rest your right hand on the hilt and draw fast to strike. You get a buzz when the enemy makes his move.
  - The view turns to your opponent on the walk-up, then holds still.
- **Grass and flowers in VR:** we found why flower fields popped. The game's grass and flower distances only line up on a flat screen, and in the headset they split into bands. They're now aligned for VR, every detail change blends over 3 seconds, and both eyes always match. You can tune it in the launcher's Picture page.
- **HUD:** the low-health red no longer bleeds into the floating HUD panels. The hit flash still shows in the world.
- **Weapons:**
  - They now collide with each other, even your own two when dual-wielding, with a clash, sparks, recoil and haptics.
  - Every weapon stops at Jin's body and at walls, the same way the katana already did.
- **Hand-to-hand (off by default, experimental):** fists hit enemies, and your forearms block and parry attacks. Parrying with an empty hand never draws the katana. Turn it on with `hand_to_hand.txt` (it needs real hits and physical blocks on).
- **Dropped-weapon finder:** every dropped katana, tanto or scabbard gets a small orange marker above it, visible through tall grass. It pulses when it's within force-pull reach, and the highlight stays lit anywhere in the loaded area.
- **Seamless boot (off by default, experimental):** with a save, it goes from calibration to black, then fades straight into Jin, with no title, menu or loading screen. Turn it on with `seamless_boot.txt`. The old auto-opening pause menu is gone for good.
- **Tanto sheath:** it is now held like the katana's scabbard, up close by the mouth.

#### 🛠️ Known issues (being worked on now)
- The reins don't attach to your hands yet, and the riding controls need work.
- Chi-Homura's fire effect still needs to be picked in the headset.
- Iai Flash's new counter slash still needs a headset test.

#### 🔜 Coming next
The charged launch punch: hold both triggers at your hip until the controllers buzz at full power, then punch. A random arrival activity for the seamless boot, such as calling your horse. Realistic ragdoll deaths.

Most new features have an off switch in the launcher if something feels wrong.


### v0.1.429: The Bloody Bug Fixing Update (2026-12-07)

A full morning of headset testing, with many fixes and new systems built alongside it. **Expect 2 to 3 more releases today** as the rest of the fixes land.

This changelog comes straight from our running test sheet, in three parts: what's confirmed in the headset, what's in this build but still waiting for a headset test, and the known issues we're working on.

#### ✅ Done (confirmed in the headset)
- **Fundamental combat is complete.** Enemies block, sidestep and parry you, and defend after real hits. Damage follows how hard you swing.
- **Weapon physics is complete.** Thrown and dropped weapons bounce off stone and thud into dirt, stick in trees, and roll down slopes. A throw carries your hand's force and spin.
- **The L3 katana hilt slide-up** works. It now belongs to the katana itself, so new skills can't break it.
- **Still confirmed from earlier:**
  - Parry (one or two hands, more forgiving), defence and crouch.
  - The scabbard sheathe and Mushin's left-grip start.
  - Real hits, blocks, sparks, the clash, and the sword draw, drop and force pull.
  - The kunai.

#### 🧪 New in this build (built and self-tested, not yet tried in the headset)
- **A new weapon system.** Every weapon now shares one set of rules:
  - **Force pull** aims where your fingers point, for every weapon and both hands. The left hand can now pull the katana, and the tanto no longer takes every pull first.
  - **Grips** follow one rule for both hands. A force-pulled weapon comes back in the grip you last used.
  - **Two-handing** works for any weapon your hands fit on, the tanto included, whichever hand grabbed first.
  - **Sheathing** the katana works while it's in your hand, with or without the grip pressed.
  - **Tossing** a weapon between hands uses your hand's real speed and spin, and a catch keeps its momentum. No more floating.
  - **The tanto** no longer sheathes itself when you block or parry with it.
- **Mushin:**
  - Movement grips the ground. No more ice skating: you stop within about half a metre and turn without drift.
  - Resting your hand on the hilt while running never draws the sword.
  - The first dash reaches up to 20 m. After each strike you get about a second to settle, then the next dash goes to the enemy you're looking at. Groups are handled.
  - Mushin and standoff kills now dismember, gash and bleed.
  - The wind is toned down a little.
- **Iai Flash, reworked:** a fast draw now triggers the game's own perfect-parry counter slash at normal speed. The old dash is gone.
- **Chi-Homura:**
  - It starts with the katana sheathed: hand on the scabbard and the hilt, then R3. A floating scabbard is fine.
  - It no longer ends early.
  - It has a tool to find the right fire effect.
- **"Entered combat" effect:** a quick 300 ms dark-red edge pulse when a fight starts, made for VR.
- **Horse:**
  - Room scale in the saddle: your head's lead stays in a saddle-sized box, and it resets when you mount or dismount. This stops Jin sliding after you get off.
  - A rein probe, the first step to putting the reins in your hands.
- **Legends enemies in single player (off by default, experimental):** some normal enemies become their Oni versions. Turn it on with `legends_enemies.txt`.

#### 🛠️ Known issues (being worked on now)
- Blocks against spearmen can still leak damage, and parrying spears is too hard.
- Dismemberment rarely triggers, because a killing swing usually becomes the game's finisher.
- The red hit flash bleeds into the HUD a moment later.
- Flowers and grass pop in while you run through fields.
- Extra blood looks wrong on enemies' faces, and the sword doesn't show the extra blood yet.
- The perfect dodge's dive slash or stab doesn't fire, because the enemy is often just out of reach.
- Standoffs: the release should be fully yours, and the camera keeps correcting during the standoff.
- The reins don't attach to your hands yet, and the riding controls need work.

#### 🔜 Coming next
Hand-to-hand combat with arm-guard blocks and a charged launch punch, weapons colliding with each other (even when dual-wielding), the tanto scabbard grip, a marker for dropped weapons, a seamless boot straight into the game, and real Legends Oni.

As always, this is a rolling alpha. If something feels wrong, most new features have an off switch in the launcher.


### The session of 2026-12-06 (bouts 200 to 217), in short

Newest first below. What the headset has shown so far:

- **Verified in the headset:** the bow (merged as PR #48); straight to the title (the splash
  skip), gadgets following their counts, the title menu's passes 3 to 5 and 43% more bow aim help
  (merged as PR #49); Mushin as a toggle (bouts 209 to 213); its wind's layer keeping real time
  (bout 209); the occupation dump (638 map locations, 308 of them with occupation missions).
- **Tried, and changed after:** enemy defend's first fix was inert (bout 206: the second fix
  is built); Jin's travel at real speed went too fast (bout 211) and then too slow (bout 213):
  each step is now judged; Kage-Kubi was janky (bout 213: reworked); Mushin's dive strike was
  refused by the game, and the strike falls back to X.
- **Built, not tested in the headset yet:** the quiver mesh with the arrow count; downed is
  not dead and the death sword fling; the HUD (the red hit flash, the banners, the low-health
  prompt line); enemy defend's second fix; Mushin's per-step judgement, momentum, smooth chain,
  1.3 s hand-back and the dash's ground lift; the sword's auto-sheathe fixes (bout 208); infinite
  Resolve; the reworked Kage-Kubi; the title in the Legends red; `crunch_occupy`.
- **In progress:** the real Legends scene behind the title (branch `feat/title-legends-scene`).
- **Defaults until finished** (the owner, after these entries were written): Kage-Kubi is off
  without `kage_kubi.txt` (the file turns it on, `off` in it off), and the title is the game's
  own unless `title_background.txt` says `legends` (no file or an empty one: the game's).
- **Research (static, docs only):** dynamic events while travelling (the game's systemic
  manager, the road network, Jin buffs; `docs/DYNAMIC-EVENTS-RESEARCH.md` on
  `research/dynamic-events`), Jin's head, mask and helmet (`docs/HEAD-MASK-HELMET-RESEARCH.md`
  on `research/head-mask-helmet`), occupation and liberation
  (docs/CRUNCH-OCCUPATION-RESEARCH.md), enemy defend (docs/ENEMY-DEFEND.md).
- **Recordings:** the bout recordings now capture the sound of every audio device (the
  session's recording setup; `tools/record_game_audio.py` still records one).

### Foliage layers: the grass system's distances in line in the headset (not tested in the headset yet)

- **Why** (the owner, bout 227): in the flower fields, popping in the distance and a band. The
  research (`build/housekeeping/captures/FOLIAGE-LOD-RESEARCH-2026-12-07.md`, docs/FOLIAGE-LOD.md)
  found four grass distances made to agree at a 51.6 degree FOV: the detail ring and the far end
  (CPU, times the view's LOD scale) and two shader ranges (divided by tanV * 2.0702). In the
  headset they no longer agree, and the mod's 4x moved only two of them, so the field shows
  bands whose edges pop as tiles switch. The steady governor's battle cap also snapped the grass
  and the shadows in one frame (it explains at most one of the nine marks).
- **What it does** (`foliage.txt`, `src/game/FoliageLayers.h`): a scale for each layer (`grass`,
  `flowers`, `far`, `bushes`), the shader's ranges aligned with the CPU's rules (`align`), every
  change ramped over `blend` s (3) for the grass layers and the shadows, the battle cap lifted only
  5 s after a battle, the scales latched once per stereo pair, and both eyes' ring measured from
  the pair's centre (`centre`). `off` is the game's own; `grass_detail.txt` keeps its meaning.
  The launcher's Picture page has three choices. A probe logs the view's LOD rules and each
  range's end in metres. 82 new self-test checks.

### More blood, x2.5 through the game's own blood scale (not tested in the headset yet)

- **What it does** (`blood.txt`, on without it; `src/game/Blood.h`): the owner asked for all
  blood effects up by about 150%. The game has one blood scale (the blood manager `+0x14ACE68`,
  1.0), read through one getter (`+0x637570`) that gives 0 when the player's Blood option is
  off. The mod scales each place that uses it, not the scale itself: the blood a hit, a blood
  shot or a weapon puts on a body or a blade (x2.5, and its limits by the game's own rule:
  x1.75), a blood spot's radius (x1.58: its area x2.5), `SET_BLOOD_LEVEL` (x2.5, shown at most
  1), the particles' expressions and the GPU particles' constant (x2.5). The materials' constant
  is left at x1 (`shader <x>` to try it). The mod's own katana blood (the wipe) is x2.5 too: a
  stroke takes 0.24 instead of 0.6. Mud taking blood off is left alone, and with the Blood
  option off nothing changes.
- **Settings**: `blood <x>` (0.1 to 10, default 2.5), `off`, and each part alone: `body`,
  `level`, `size`, `particles`, `shader`, `blade` (0 to 10), `probe` (logs up to 200 scaled
  requests). Each of the six places is byte-checked, or found by its signature and checked by its
  call of the getter and its lea of the manager, and logged as found or NOT found; one not found
  keeps the game's amount. Research and the gash plan:
  `build/housekeeping/captures/BLOOD-GASH-RESEARCH-2026-12-06.md`.
### Weapon physics: a thrown or dropped weapon is a rigid body (not tested in the headset yet)

- **Why:** the owner (2026-12-06): "better gravity simulation" for thrown and dropped weapons.
  The research (`PHYSICS-RAGDOLL-RESEARCH-2026-12-06.md`, part A) found the old drop's gravity
  right (981 cm/s^2) but no spin, drag, bounce or walls: it fell until the hilt reached the
  floor, then swung flat in 0.25 s. Its path 1, our own rigid body, is built
  (`src/game/WeaponPhysics.h`, used by `NativeDrop.h`'s `Fallen`).
- **What it does** (`weapon_physics.txt`, on without it; `off` is the old drop): the katana
  (1.2 kg, its centre 12 cm past the guard), the tanto and the scabbard leave the hand with
  its velocity and its spin (the blade's turn over the last 40 ms), so a throw tumbles end
  over end; gravity, light air drag, fixed 1/240 s steps at any frame rate. It touches the
  world at its pommel, guard, two edge and back pairs and its tip, against planes found by 4
  rays down and 7 along its points' paths (through people, as the drawn blade's rays), cast
  each image: walls stop it now. Bounce and friction by surface (stone clatters, dirt thuds,
  water takes it); on the ground it rolls onto the flat of its blade and sleeps. Point first
  (within 45 degrees, at 150 cm/s or more, the point moving along itself) it sticks in what
  could take it before, and in wooden walls and trees (`stick_walls 0` turns that off). On
  Jin's death the sword also tumbles at 4 to 8 rad/s. Words: `bounce`, `friction`, `drag`,
  `spin 0|1`, `walls 0|1`, `stick_walls 0|1`; the launcher's Sword tab: On, Lively, Without
  walls, Off.
- **Logged:** `physics: the katana thrown 14.2 m/s, spin 9.1 rad/s (8.7 end over end)`, each
  `BOUNCED off Stone at 340 cm/s (its tip, a wall)`, and `bounced 2x ..., slid 34 cm, came to
  rest 1.80 s after the hand, on Dirt` or `STUCK in Grass at 63 deg, 7.9 cm in at 520 cm/s`.
  The old `drop:` lines stay.
- **Tests:** `weapon_physics_selftest` (1,923 checks): free fall, drag, spin and L kept,
  energy never gained, landings on five surfaces at three frame rates, bounce counts, point-down
  sticks and does not sink, wood and stone walls, no tunnelling at 30 m/s, a 30 degree slope,
  a ledge over it, a plant, no rays, a death's turn, and 900 random throws.
- No game address is new: the rays are GroundRay.cpp's, the ones along a path its CastSolid
  with the ground filter's flags (`0x1 | 0x4`).

### Damage by power and body part, from the game's MeleeDamage (not tested in the headset yet)

- **What a real hit does** (`damage_power.txt`, on without it; `src/game/DamagePower.h`): the
  base is now the game's own melee damage, Jin's stat MeleeDamage (0x77, the float at hero
  `+0x4584`), so real hits grow with his sword upgrades as X does. A firm body cut does half
  of it (real swings come more often than X: the owner's earlier tuning). The blade's speed
  where it met: a soft cut or poke 0.4 (never the whole), a firm one (25 m/s; thrusts 6 m/s)
  all of it, a hard one (50 m/s; thrusts 10 m/s) 1.5. Both hands on the hilt add 15% (to 1.75
  at most); Jin's heavy swing 1.25 to 2. The head (160 cm above his feet and up) twice, the
  neck (145 to 160 cm) 1.6 times, the legs (under 85 cm) 0.7. Power times part is at most 3.
- **Each hit logs** its power, part, factor, damage and the game's MeleeDamage (and
  MeleeDamageScale), so the first session shows the real number. Its words tune it:
  `strength`, `soft`, `most`, `heavy`, `head`, `neck`, `legs`, `cap`; `off` turns it off
  (the weapon's own 25 by how hard and where, as before). `damage_by_hit.txt` has to be on.
- **Found statically** (build 1110.1020): the stat getter `+0x8EB220` is a check whose
  answer it drops and the read of `+0x43A8 + 4 * id`; the stat names at `.data +0x17C57A0` name
  0x77 MeleeDamage and 0x78 MeleeDamageScale. The getter's 30 bytes are checked at the start;
  if they differ, or the number is not between 1 and 2000, the weapon's own amount is the base.
  Nothing is hooked or written. The hit pool global (`+0x34D8208`) is not on the mod's path:
  its requests are its own, submitted through `+0x85AA40`.
### Kage-Kubi's smoke: the game's smoke bomb made where it goes off (not tested in the game yet)

- **Why:** the headset logged `the game did NOT take the smoke bomb in 400 ms (its tool 0)`: asking
  the quick-fire tool for the smoke bomb and pressing RB did not take, so there was no smoke and
  no chain.
- **Now** (`src/game/SmokeAtPoint.h`, `SmokeAtPointGame.cpp`; RE-NOTES "The smoke bomb made at a
  point"): the game's own ammo spawn (`+0xBABA70`) makes the smoke bomb (19) on the dead enemy
  with no throw, and the game's own PRIME (`+0xBB0460`, reached through its native `+0xCE6880`)
  fuses it to go off at once, so the game's smoke rises there. Any quick-fire ammo can be made the
  same way (the kunai 18, the sticky bomb 20). Found at the start by its bytes, else its
  signature, and logged; not found, its call faulting, or the game making nothing, Kage-Kubi
  throws it the old way. The log follows each made bomb (started, set off, or not) for 2 s.
- **Switches** (`kage_kubi.txt`): `smoke at target|start|both` (target: on the body; start: where
  Jin leaves as the blink begins), `smoke way spawn|throw`, `smoke fuse <s>`. `smoke cost 0` (the
  default) keeps it free and logs Jin's count; `smoke cost 1` takes one of his.
- **Tests:** `smoke_at_point_selftest` (the bytes followed on this build and a moved copy, the
  pinned exe's three patterns found once at their offsets, the words, the fuse's time, the log's
  verdicts); five new rows in the signature table.

### The title menu in the Legends red, in the headset (not tested in the game yet)

- **Where the backgrounds come from** (docs/MAIN-MENU.md, "The Legends background"): the
  Ghost title is the world `ghost_title`, named by one global (`+0x1CF5280`) and warped to by
  WarpForTitleWorld with its package and flags only; its time of day, weather and camera shot
  are the world's own data. Legends' red menu is not a title world: it is the island (`tsu`)
  with the missions `m_lm_menu` and `t_menu` (`+0x864B30`), reached through the Legends
  session. There is no Legends background movie or UI layer (`movies/uifullscreen` has five
  gadget tutorials).
- **Why not warp the title there:** it would load the whole island and start Legends' own
  menu, without the Ghost title's script and rows. Its grade is data that comes only with that
  mission, and the mod ships no game files.
- **What the mod does:** while the title world is loaded and the title is on the floating
  screen, the game's image in the headset is drawn again through a red-and-black grade of the
  mod's own (`shaders/title_grade.hlsl`): dark to ink, the middle to deep red, the light to the
  Legends red, white text kept near white. The monitor's window keeps the game's image. Nothing
  in the game is hooked or written; the world's hash is read once a frame, after byte checks of
  IsTitleWorld (`+0x50FD50`) and its caller (`+0x659EF9`). If they differ, the title is the
  game's.
- **Off by default** (changed later the same day, until the real Legends scene is in):
  `legends` in `title_background.txt` (a development switch, in the launcher's dev list and the
  uninstall script) turns the red on; no file, an empty one or `game` keeps the katana in the
  grass. Safe mode keeps it too. The pipeline (`title_grade`) is made right after the blit and can be left out with
  `no_title_grade_pipeline.txt`, as the other overlays.
- `src/game/TitleBackground.h` (pure), `src/game/TitleBackgroundGame.cpp`,
  `src/render/TitleGrade.cpp`. `title_background_selftest` (57 checks): the file, the hashes
  behind the research (`m_lm_menu`, `t_menu`, `ghost_title`), the grade, when it is drawn,
  and the grade drawn on the software device (DXIL and DXBC) against the CPU's.
  `launcher_selftest` checks the switch and the pipeline's off file.
- **Next, in progress:** the real Legends scene behind the title (branch
  `feat/title-legends-scene`), not in the test build yet.

### Kage-Kubi: the tanto stays in the hand and the enemy always dies (bout 213; not tested in the headset yet)

- **Bout 213** (the owner: "Really janky", "Getting tanto smacked into holster"): both times the
  cut's X was a game move, so the game took the tanto back to its sheath at once
  (`tanto: one of the game's moves has Jin's body`); the X did not land; and the run said
  "not killed" in the very image of the mod's late hit, a moment before the game's script
  killed him (the census had him dead 0.1 s later). So no smoke and no head rows followed.
  Resolve was spent with `infinite_resolve.txt` on.
- **The cut is the tanto's stab now** (`pair stab`, the default): no game move. On arrival a tick
  in the right hand; the player's own stab on him within 0.4 s is the cut, else the mod's
  killing hit through RealHit's hit path (through his guard, the game's own hit-death).
- **He always dies**: his death is waited for (up to 1.5 s), and while he lives the killing hit
  is made again every 0.3 s (up to three times). Then the head rows, the smoke and the chain.
- **Nothing spent with `infinite_resolve.txt`**, as Mushin.
- `pair assassinate` tries the game's tanto assassination on him (the tanto's button aimed at
  him). An aware enemy needs Jin in status 18 Vanish for it, which the mod cannot set yet (the
  status list at person `+0x1DE0` has no adder found). `pair finisher`/`pair heavy` keep the
  first build's X/Y to compare.
- `kage_kubi_selftest`: 140 checks (the stab's window, the death wait and its retries, the
  pairs). docs/KAGE-KUBI.md "Bout 213 and the rework".

### More animation control in Mushin's strikes (bout 215; not tested in the headset yet)

- The owner after bout 215: "give animation more control". The game's moves now hand Jin's body
  back over 1.3 s (it was 0.9), and a strike takes him from the player in 0.1 s (it was 0.15)
  (`GameMove.h` `kTakeBackTime`, `kPairLetGoTime`; `native_climb_selftest` follows).

### Mushin: Jin's steps judged dilated or slowed; the strike dash follows the ground (not tested in the headset yet)

- **Two paths** (bouts 211 to 213): with the same x10 dilation the game's steps for Jin were
  already at real speed in bout 211 (the 1/scale stretch sent him 17-22 m/s) and slowed in bout
  213 ("speed completely gone"). Each step is now judged in the move's hook by its speed in the
  game's own time (a slowed one is his natural speed, never over 900 cm/s; a dilated one 1/scale
  times it) and the game's velocity: dilated is left, slowed is made 1/scale times longer, the
  momentum on top either way. It errs to the safe side (no stretch within 0.05 s of a dilated
  sign; a stretch only after 0.3 s of slowed walking). Logged as it changes and each second.
- **The strike dash** (the owner: "keep Jin a little bit above the ground so it looks more like
  he's running", "he shouldn't look like he's leaping"): while Mushin's strike dash pulls him,
  his height follows the ground under him (two ground rays, at him and 25 cm ahead, the higher)
  plus 5 cm, eased in and out over 0.1 s; no arc. Back to the game's height once the pull is
  done. `dash lift <cm>` in `mushin_layers.txt`, `dash lift 0` off. Logged per dash.
- `mushin_layers_selftest`: both paths with bouts 211, 212 and 213's speeds, the hysteresis, a
  start from standing, every-other-frame steps; the dash's words, ease, steady clearance (no
  arc) and a slope never dipped into.

### Mushin's dive strike, and a chain that flows from enemy to enemy (after bouts 210 and 212; in the headset the game refused the dive, and X went)

The owner: "I recommend dive strike", "Give it a bit more animation control too", "Swinging at
those guards should've been much smoother" (docs/MUSHIN.md, "The dive strike and a smooth
chain").

- **The dive.** Mushin's strike is now the game's own gap-closer, the perfect dodge's dash
  strike: the mod asks its ability (`C35806AF2D079700`, reason 117) of Jin's katana with a target
  spec at the enemy, the call the game makes itself (`+0x873320`), and Jin's move
  `9D0BD26E2ABECFEF` should start at him. No X. If the game starts nothing in 300 ms, X goes as
  before. `strike x` in `mushin.txt` brings X back; `dive key <hex>` tries another ability.
- **A landed strike counts.** The game's own hit by Jin on the target is the move landing,
  whatever it does to his health; the mod's late hit is only the fallback, at once when Jin's own
  move has ended with nothing landed.
- **No pauses in the chain.** Mushin's strikes end as Jin's move ends after the hit (bout 212
  held his body 2.4 s after each kill), X's miss waits 1.2 s, not 2, and the strike re-arms as
  soon as its move and late hit are over (at least 0.4 s), not on a fixed 1.5 s.
- **The next target is alive.** A strike meant to kill puts the enemy on the focus's struck
  list, each candidate is read again (health above 0, life state 0), and the dash refuses a dead
  or dying one (bout 212 dashed to one).
- **More of the game's animation.** The game takes Jin's arms and body in 0.15 s as a strike
  starts, and gives them back over the finisher's glide (0.9 s, 1.3 s since bout 215, above).
- **Mushin's sound through the strike.** The focus no longer goes stale while the game has Jin's
  arms, so its slowed sound is popped only as Mushin ends (bout 210 popped it 0.45 s into each
  strike).
- **In the headset** the game did not start the dive: the ask was refused, and each strike
  fell back to X, as designed. Why the game refused it is open (the research expected it
  outside a perfect dodge with medium confidence; docs/MUSHIN.md, "The dive strike and a
  smooth chain").

### Mushin's momentum: only running straight builds it (bout 212; not tested in the headset yet)

- **Any turn bleeds it.** Turning faster than 15 degrees a second drains the momentum, and 90
  degrees a second loses all of it in one second; only running within 15 degrees of straight
  raises it (`MushinLayers.h` `Momentum`, `TestTurnBleeds`).
- **More ground at full momentum.** The momentum stretches Jin's steps too, not only his
  animation (bout 212: too little ground covered at full momentum).

### The sword no longer puts itself away, and the scabbard does not fall with the bow (bout 208; not tested in the headset yet)

The owner, after bout 208: "bunch of auto sheathes and weapons disappearing." Every event of
the log against the recording is in docs/JANK-LIST.md ("Bout 208"); four causes, one fix each:

- **L3 only raises the hilt.** The thumb push (and Mushin's kick, also when Mushin is
  refused) used to start a draw: the game drew, the hilt waited 8 cm up with the game's
  put-away timer held off, and a right hand that came for the chest took it, pushed it back in
  and let go (four "auto sheathes", the game's sword left drawn). Now the koiguchi asks the
  game for nothing, as in a standoff: only the right hand's own pull past it draws, and a push
  back down leaves the sword put away (`NativeDraw.h` Step). The draw escape (both hands, 1 s)
  waits for a still blade, so a push-down is not taken for being stuck.
- **A hand on the raised hilt takes the hilt, not the sticky bomb.** The grab choice counted
  the katana only when put away: on a sliding hilt four presses in a fight took the bomb and
  put it back (`NativeDraw.h` `HiltFree`).
- **One left press takes the bow or the scabbard, never both.** Both took it 17 ms apart, and
  letting go of the bow then dropped the scabbard, with the sword in it, 45 cm from the hip
  (`NativeDraw.h` `GripClaim`).
- **No put-away escape in a fight.** Holding the sword low beside a held scabbard's mouth for
  a second put it away mid-fight (bouts 174, 183 and 208). It now waits while the game's fight
  flag is set or an enemy attacked or was hit within 8 s and 15 m (`roommove::InFight`); the
  mouth and the pad's gesture still put it away (docs/NEVER-STUCK.md).
- Tests: `native_draw_selftest` `TestKoiguchi`, `TestHiltFree`, `TestGripClaim`, the fight
  cases of `TestSheatheEscape`, and the thumb, push-down, click-out and standoff tests for the
  koiguchi that is no draw (23165 checks).
- Left: Mushin was locked mid-game by a fight with four allies taken for the intro battle (7
  kicks refused); see docs/JANK-LIST.md. Since fixed: Mushin has no new-game lock any more
  ("Mushin is a toggle you can rely on", below).

### Mushin: Jin travels at real speed, with momentum (bout 209; too fast in bout 211, too slow in bout 213: each step is now judged, above)

- **Why** (bout 209): the wind's layer worked, but "Jin needs to be in the same layer as the
  wind, he's being slowed down". The game's dilation on him sped his animation, not his steps
  through the world: the entity move (`+0x93FA80`) steps his place by the slowed dt.
- **His travel** now has the jin layer too: in the move's hook (`+0x93FBE5`, RoomMove.cpp) the
  game's own step is made 1/scale times longer in Mushin's focus, on foot, held to 30 m/s.
  Not in the game's pairs, finishers, the Mushin strike's pull or the standoff's dash chain (the
  game's alignment or the mod's real-time pulls: the X move and the dash are not doubled), and
  the combat pace waits meanwhile. Logged once a second: the game's steps and what he went.
- **Momentum** (the owner: "make it so the longer you keep advancing the faster you get"):
  advancing the same way, his speed (steps and animation) rises smoothly from his real speed to
  x1.8 over 3 s, and drops back within 0.3 s when he stops or turns hard. `momentum <cap>
  <seconds>` in `mushin_layers.txt`, `momentum 0` off. `mushin_layers_selftest` checks the
  words, the ramp (up, full, held, a bend, a hard turn, a stop, every-other-frame steps, a
  pause) and the step's stretch.
- **Bout 211:** Jin went 17 to 22 m/s: the game's dilation already moved him at real speed (173
  cm/s of real time at a walk), so the 1/scale stretch was taken out and only the momentum rode
  on the dilation; bout 213 then had him slowed ("speed completely gone"), hence the two paths.

### Mushin is a toggle you can rely on (bouts 208 to 210; used in the headset from bout 209)

- **A toggle:** a kick turns the focus on, the next kick turns it off; no timer (`timer` in
  `mushin.txt` brings the timed focus back).
- **No new-game lock:** bout 208 had Mushin locked mid-game by a fight with four allies taken
  for the intro battle (7 kicks refused). The lock is off.
- **L3 with the sword drawn** toggles it too, not only with the scabbard held.
- **Both sticks clicked** (the jank mark) never kick it.
- **Sheathing ends it** (it did not for a while; back after bout 210).
- **The chain:** toggled on, the strike re-arms after it lands, so the next draw-cut dashes to
  the next enemy (1.5 s at first; since the dive build, as soon as the strike is over).

### Infinite Resolve, and where the game keeps Resolve (on in bout 213; not confirmed in the game yet)

- **Jin's Resolve is found** (static, build v1053.9.1110.1020; docs/RE-NOTES.md "Jin's
  Resolve"). The game calls it the "ultimate": a float on Jin at `+0x43A4`, in Resolve units;
  his most is 3 plus his stat 167 (`+0x4644`). One setter, `+0x8FB680`, makes every change:
  the spends (the heal, the revive, the Ghost weapons and techniques, all from the game's
  scripts through `ADJUST_ULTIMATE_CHARGES`, the adjust `+0x8E28E0`), the gains (kills,
  parries, a safe fall) and the load from the save. The revive's offer needs 1, 2 or 3 by the
  difficulty (`+0x8E6E60`): the "SPEND 3 RESOLVE TO REVIVE" prompt. The mod's old Resolve probe
  only compared Jin's first 0x4000 bytes, which is why it could not find it.
- **`infinite_resolve.txt`** (a development switch, off without the file, in the uninstall
  script): Jin's Resolve stays at its maximum. A hook on the setter's store (`+0x8FB6AD`)
  raises Jin's new value to his most, so nothing spends it and any change fills it; twice a
  second the control thread also writes the most when it finds less (after a load, or when the
  switch just turned on; the HUD may show the old count until the game's next change). The hook
  goes in only if the setter's bytes, the maximum's getter and its 3.0 match; it logs Jin's
  Resolve changes with or without the file (`resolve: Jin's Resolve a -> b of most`).
- **Mushin costs Resolve now** (the owner's design): `resolve` (1) outside standoffs, read and
  spent at Jin `+0x43A4` when the game's code matched at the start, free while
  `infinite_resolve.txt` is on. `resolve at <hex>` in `mushin.txt` still overrides the place;
  `resolve 0` makes it free. Its spend is written straight to Jin, so the HUD follows at the
  game's next change. The Resolve probe now compares 0x4800 bytes.
- Six new signatures (`ResolveSet`, `ResolveSetStore`, `ResolveAdjust`, `ResolveCurrent`,
  `ResolveMax`, `ReviveCost`). `src/game/InfiniteResolve.h` (pure, `infinite_resolve_selftest`:
  37 checks) and `src/game/InfiniteResolveGame.cpp`; `mushin_selftest` checks the new default.
- Bout 213: Kage-Kubi still spent Resolve with the file on (its own spend, fixed in its rework
  above).

### Kage-Kubi (影首): the tanto's blink and cut, then smoke for an assassination chain (tried in bout 213: janky, reworked above)

- **The owner's design**: "holding the Tanto and clicking RS ... blinks you to the closest enemy
  and cuts their head off", and "drop smoke on the decapitated enemy so it can start an
  assassination chain". With the tanto in the right hand, a tap of the right stick click is
  Kage-Kubi's (the game gets no R3 for it). The nearest enemy in front within 8 m (Mushin's pick
  over every enemy near, aware or not) is the target.
- **The blink**: the headset goes black for about 0.4 s (the comfort vignette's full-view fade,
  as `snap_fade`), and meanwhile Jin is pulled to him at the dash's speed (`roommove::SetDash`,
  the standoff chain's and Mushin's mover), stopping 1.1 m in front of him.
- **The cut**: the game's own killing move on him: X aimed at him (`+0x530`) with his health
  lowered so that it kills, the finisher's pair with his death reaction (`GameMove.h
  Kind::KageKubi`); if it misses, the player's killing hit. `pair heavy` uses Y. The static
  search (docs/KAGE-KUBI.md "The animation") found no head-cut move Jin can play: the elite's
  beheading is the enemies' hostage execution, and the Heavenly Strike is data only. It found
  the game's own dismemberment natives (`+0x6A1010`, `+0x68F3D0`, byte-checked): at the kill his
  fragment rows are logged, and `head key <hex>` / `head row <n>` cut that piece off, flung.
  Which row is the head is learned in the first bout (off until then).
- **The smoke**: once he is dead, the game's own smoke bomb (the quick-fire tool and RB, as the
  torso gadgets throw it) is lobbed onto his body through the ammo's launch hook. Free by default
  (`smoke cost 0`: the throw's spend is kept, one given if none). For 10 s within 4 m of it, the
  next Kage-Kubi waits 1.5 s instead of 8, and the tanto assassinates enemies in the smoke even
  when they are aware of Jin.
- **Refused** (a light buzz, a log line) with no enemy, in a cutscene or menu, on the horse,
  downed or dead, while a standoff, Mushin or a game move has Jin, while cooling down, or without
  the Resolve it costs (once Resolve can be read; free until then).
- `kage_kubi.txt`, a development switch, **off without the file** (the file turns it on; it was
  on with no file until later the same day, when the owner turned it off until it has its
  animation): `off`, `range`, `cooldown`, `cost`,
  `fade`, `pair`, `smoke`, `smoke cost`, `smoke time`, `smoke radius`, `chain`. In the uninstall
  script. Every game write behind byte checks that fail safe; a watchdog ends any run.
- `src/game/KageKubi.h` (pure, `kage_kubi_selftest`: 119 checks: the trigger, the refusals, the head row, the
  target, the fade, the blink, the smoke drop and its count, the chain's timing),
  `src/game/KageKubiGame.cpp`, `RealHit.cpp` `KageStep`. docs/KAGE-KUBI.md has the headset steps.

### Mushin's layers: the wind, Jin and his cloth keep real time; the wind swirls round Jin (the wind's layer worked in bout 209; the swirl not tested yet)

- **Why** (bout 206): the gust ran and Jin was at real speed, but the owner did not see the
  wind: the focus's slow motion slowed the wind's own clock too, so the gust played in slow
  motion. The owner: "we need layers of exclusion or inclusion and we need to separate the wind
  and Jin from everything."
- **`mushin_layers.txt`** (a development switch; the defaults without it): one line per layer,
  `<layer> slow|real`, for `jin`, `wind`, `leaves`, `particles`, `cloth`, `weather`, `audio`,
  `enemies` and `projectiles`. Defaults: Jin, the wind and the leaves real, the rest slowed.
  In the launcher's development list and removed by `tools/uninstall.ps1`.
- **Found statically** how the slowed time reaches each system (docs/MUSHIN.md "Layers"), and
  split where its time step is one read: **the wind** (`+0x65C2E2`, `+0x65C3BE`: the wind's
  time, the vegetation's sway, the gusts and the gust maps' travel, all on the clock's channel
  E), **the cloth** (`+0x57E100`; Jin's own cloth follows the jin layer, as his dilation does
  not reach it), **the time of day** (`+0x65A762`) and **the sound's clock-speed RTPCs**
  (`+0x5BA8E5`, `+0x5BA925`, `global_clock_speed` and `cutscene_clock_speed`). A mid hook
  multiplies that dt (or scale) by Jin's factor, 1/scale, only in Mushin's focus and only while
  the game's thread renews it; 16 bytes are checked at each site, and a layer whose site differs
  stays slowed. Leaves, other particles, enemies, projectiles, the clouds and the scripted
  weather are logged as "not separable yet", each with its reason and the way to do it.
- **The swirl** (bout 207: "more magic, maybe spin leaves and the environment around us like a
  tornado"): during the gust the world's wind turns round Jin, one turn every 1.5 real seconds
  (`swirl` in `mushin_wind.txt`). **The leaves' ring**: three of the game's effects every 0.15 s
  in a ring 3 m round Jin that turns with the swirl (`leaves <hex>`, `leaves every`, `radius`,
  `ring`); off until a leaf effect's ID is known (none is in the code). **The gust's hold lasts
  while the focus is on** (a toggled Mushin keeps its wind; `hold fixed` for the old 4 s). The
  gust's timing is real time (GetTickCount64): checked.
- **`mushin_layers_selftest`** (new): the table's lines, comments and other words, `off`, bad
  lines, the defaults, the factor and the sane dt, each layer's decision, the cloth's rule and
  each site's bytes (a load of a clock channel's dt into the register the hook scales).
  **`mushin_wind_selftest`**: the swirl, the ring and the hold that waits for the focus.

### Enemies defend after real hits, the second fix (after bout 206; not tested in the headset yet)

Bout 206 showed the first fix (below) inert. The melee classes (Halberdman, Elite Swordsman,
Pikeman) never heard a real hit: a melee node registers for event 0x24 only if its class has a
response of context 1 or 2 (`+0xA843CC` to `+0xA84421`), and the katana's light opener and heavy
attack rows hold no hit tag (`+0x68`). docs/ENEMY-DEFEND.md "Bout 206".

- **The tag:** a hook at `+0x871433` sees the tag the game's own melee hits of Jin's katana carry,
  used when the row has none (`ChooseTag`).
- **Context 0:** responses to Jin's attack ending on him (event 0x99) are raised like those to
  being hit, within 2.5 s of a real hit.
- **The fallback:** after `most` real hits and 700 ms with no response fired, his class's own react
  mode (`+0xA81770`, `+0xA85000`), taken back after 4 s. Guard breaks, block points and the guard
  cut are untouched.
- **A route per enemy:** each struck enemy's log line says which route made him defend; a watcher
  logs each class's responses by context once.
- `enemy_defend_selftest`: 102 checks.

### Enemies defend after one or two real hits (inert in the headset, bout 206; see the second fix above)

- The game decides "defend now" in the enemy's melee node: its response picker `+0xA7DD30` counts
  each hit whose tags meet a response to being hit. Real hits reached it (event 0x24, `+0x85ABE0`)
  with only the blade's tags, without the attack's tag the game's own hit adds (`+0x871442`), so
  they never counted (bouts 156 to 183: 23 of 35 enemies who took 2 or more real hits never
  guarded).
- Real hits carry the light opener's or heavy attack's hit tag (`+0x8594A0`), and a mid hook at
  `+0xA7DD5B` raises a met response to being hit so it fires after at most 2 real hits (the
  game's chance still rolls).
- `enemy_defend.txt` (on by default): `off`, `game`, or 1 to 9. docs/ENEMY-DEFEND.md.

### Downed is not dead; on his death the sword flies out of his hand (bouts 202, 203, 207; not tested in the headset yet)

- **Downed is not dead** (bout 202: Jin lay 10 s at 0 health, then got up with 1): Jin is dead
  only when the game's life state says so (3); his health alone is used only when the life state
  cannot be read. Downed, his sword stays in his hand (`GameMove.h` `JinDead`).
- **Downed, the game has him** (bout 207): no swings and no real hits, and the game's downed and
  revive animation has his body and arms (`RealHit` `JinIsDowned`).
- **On his death the sword flies out** (the owner, bout 203: "I still held my katana when I died,
  it should fly out"): flung away from his body, up and out, on top of the hand's own speed;
  then the usual roll decides whether it sticks in the ground.

### The quiver where the grip takes arrows, its arrows the count (not tested in the headset yet)

The owner: "wire the quiver mesh to align with where we grab in our lower back so we can see
the arrows and arrow count". `quiver_mesh.txt`, on by default (`src/game/QuiverMesh.h`,
`docs/RE-NOTES.md` "The quiver on Jin").

- **The game's own quiver is moved onto the grab spot.** It is Jin's carried thing of type 13,
  hung on joint 5; the mod writes only its local position (`+0x120`, the turn stays the game's)
  every frame, so that its mouth, 17 cm up its own Z from its origin, is on the hip quiver's
  grab spot (`BowGrips.h` `kHipQuiver`, a child of the belt, where the owner pressed in bout
  121). The 17 cm is measured: in 269 pairs from bouts 152-156 the spot lay a median 17 cm up
  the quiver's Z, 6.7 cm off its line; that 6.7 cm (the spot on the belt, the quiver on the
  spine) is what the move takes away. The grab spot is not moved, so the reaches of bouts
  200-203 (7 to 16 cm from it) still take. The game's own place is kept and put back when the
  file goes, `move 0`, the shoulder quiver or the grips off; a move of more than 40 cm is not
  made. Still the game's mesh, lit and shadowed by the game; nothing of the game is shipped.
- **Its arrows are the count.** The game's quiver mesh has no count of its own (none of the
  count getter's 14 callers reaches a mesh), so the mod draws its own arrows (a bamboo shaft,
  three vanes and a nock: `render/GadgetMeshData.h` `kArrowShaft`) in the quiver's mouth, as
  many as Jin has of the kind the half bow is set to, at most 6 (`arrows N`, 0 to 12), none at
  0. The kind is the half bow's equipped ammo, read from the inventory where the game's
  `EQUIPPED_AMMO` setter saves it (`+0x52C780`: gear kind 307 `Mediumbow`); its count is the
  HUD's (the count getter). Not readable: all of them drawn, and the quiver always gives.
  They are drawn with the gadgets' meshes (`no_gadget_meshes.txt` hides them too).
- **None left: the quiver gives nothing.** A right grip at the quiver with no arrows of that
  kind takes none and gets the gadgets' short empty buzz, once (`BowGrips.h` `Refusal::Empty`;
  a hand that closed short of it and arrives too). With the bow held RB still stays from the
  game.
- **The file**: `off 1`, `move 0`, `mouth <cm>` (-40 to 60), `arrows <n>`, `lift <cm>` (raises
  the drawn arrows along the quiver). In the launcher's Combat tab and `tools/uninstall.ps1`.
- **Logs:** `quiver: quiver_mesh.txt ON: ...`; `quiver: the half bow's arrow kind found through
  the equipped-ammo setter +0x52C780 (at its place) ...`; `quiver: the game's quiver <ptr> on
  joint 5, its own local place (x, y, z) cm; the game's 'Hide bow and quiver' option (+0x1CF5301)
  is off`; `quiver: the game's quiver MOVED: its mouth (17 cm up its Z) on the grab spot (...),
  its local place (...), N cm from the game's own` (then every 10 s); `quiver: the half bow is
  set to normal arrows (craft item 0): N left ...; M drawn in the quiver` on each change; `bow:
  RG at the quiver (...): no arrows left of the kind the bow is set to, nothing taken`.
- `quiver_mesh_selftest` (new, 86 checks): the file, the setter on this build's bytes and a
  moved copy (every kept byte checked), the arrows drawn for a count, none left, the local
  place solved through a turned and scaled joint, the 40 cm limit, the game's own kept and put
  back, the arrows round the spot, the shape, and the grips (none left, closed short then
  arriving). `EquipAmmoSet` and `HideBowQuiverPref` added to `docs/SIGNATURES.md`. The
  launcher's tested settings are 42.

### Mushin's wind: the focus's start blows the world's wind along Jin's gaze (the gust ran in bout 206, slowed with the world until the layers)

- **The owner's request** (2026-12-06): "an effect that blows wind out your mouth and all the
  wind around you starts blowing the trees once you engage it." As Mushin begins, **the game's
  own wind** turns to blow along Jin's level gaze and grows (its speed x4 and at least 6, its
  gusts x2), rises in 0.5 s, holds 4 s and eases back to the game's wind in 3 s, smoothly at
  each edge (`src/game/MushinWind.h`, `Mushin.cpp ApplyWind`). The grass, the trees and the
  leaves read that wind. The haptic burst stays; `wind` in `mushin.txt` scales both.
- **Found statically** (build 1110.1020, docs/RE-NOTES.md "The world's wind and the particle
  spawn"): the world's wind is three of the environment's 353 blended values, `WIND_DIRECTION`
  (108, `+0x33A9440`), `WIND_SPEED` (109) and `GUST_AMPLITUDE` (111), read each frame into the
  world's wind state (`+0x65A5C0` → `+0x14AD970`) and by the vegetation's wind constants
  (`+0x5678B0`). The mod writes them right after the blend copies the set, in the steady hook
  that is already there (`CameraProbe.cpp OnSteadyBlend`), only while a gust runs, after
  checking each entry's number and type; the game's values are read fresh each time, so
  nothing has to be restored. The guiding wind (`+0x968460`) only turns its own sounds and
  leaves, so it is not used.
- **The breath out of the mouth** uses the game's one-shot particle spawn (`+0x5B5C70`
  TriggerAt, its bytes checked, SEH-guarded, on the game's thread) at the eyes plus 12 cm along
  the gaze and 9 cm down. **No breath effect's ID is known yet**, so it plays nothing until
  `breath <hex>` in `mushin_wind.txt` names one (docs/MUSHIN.md "The wind" has the probe to find
  it).
- **`mushin_wind.txt`** (a development switch, on without it): `off`, `speed`, `least`, `gust`,
  `rise`, `hold`, `ease`, `breath <hex>`, `mouth <forward> <down>`. In the launcher's development
  list and removed by `tools/uninstall.ps1`; `launcher_selftest` checks both.
- **`mushin_wind_selftest`**: the words, the gust's time (continuous, soft at the edges, over
  exactly at its length), the wind it makes (the way along the shorter arc, the length and z
  kept, never calmer, back to the game's at the end), the mouth's place and the set's entries.

### The VR HUD after bout 202: no red cards when Jin is hit, the bow's names whole, the heal and revive prompts in a fight (not tested in the headset yet)

The owner, after the fight of bout 202: "We gotta fix the hud though." The recording and the
log, frame by frame (docs/FLOATING-UI.md, "Jin hit, the bow's names, the prompt line"):

- **Jin hit: no red on the HUD's quads.** Each hit washes the game's whole image red for about
  half a second (bout 202 at 71.98, 73.70, 75.23 and 79.12 s, each the moment Jin's health
  dropped), stronger at the top and the sides, the middle clearing first. Drawn in the UI pass,
  the HUD's mask took it for HUD: red cards on the quads, or empty quads. The layer model of
  2026-12-04 (one gain and offset, told by 16 points around the middle) could not follow a red
  that is stronger at the edges, and did not see it once the middle had cleared. Now a layer is
  what the UI pass's blend can draw, one colour at a strength that changes over the image (`post
  = pre + a(u, v) * (c - pre)`), found at 36 probes where the HUD is not (the middle, and rows at
  the top, bottom and side edges): its colour where the probes' lines meet, each probe's
  strength, and each pixel's own strength within 0.25 of theirs (`src/xr/HudLayout.h FitWash`,
  `PixelStrength`, `MaskPixelWash`; `shaders/hud.hlsl`, the probes now read once in the vertex
  shader). The white text, the resolve's dots and the health bar stay; a layer that is no wash
  still empties the quads. `full_layer = 0` in `hud.txt` turns it off, as before.
- **"HALF BOW" and "ARROW" whole.** Their banners are at 67 to 72 % of the image's height and
  the bottom corners started at 70 %: now at 66 %. What was in the corners stays where it was.
- **"LOW HEALTH! PRESS (+) TO HEAL." and "PRESS (+) TO SPEND 3 RESOLVE TO REVIVE." in a fight.**
  In a fight the eyes are clean (no glints), so these were nowhere: Jin lay downed for 10 s in
  bout 202. They are now on a quad of their own, 20.7 degrees below the view (where the game
  puts the line, above the subtitles), only in a fight and only while Jin is low on health (30 %
  of the most seen) or downed (`HudLayout.h PromptPart`, `src/xr/WorldUi.h PromptLine`,
  `PromptShare`; Jin's health and life state from `src/game/JinState.h`). Log: `hud: Jin needs
  the game's prompt line ...`, `hud: the prompt line on its quad ...`.
- Tests: `hud_layout_selftest` (the wash: a veil, a fade, the hit's red stronger at the edges,
  its tail, the top alone, an even scene, a picture; the shader's probes and numbers; 393
  checks), `world_ui_selftest` (the prompt line and its part; 62 checks), `highlight_selftest`
  (the HUD shader's pipeline with 12 numbers, DXIL and DXBC).
- Left: the guiding wind's "PIN" and the objective's marker are still only in the eyes out of a
  fight, and the game's fight flag stayed up through all of bout 202 from the moment the bow was
  drawn. The map was logged as `cutscene or dialogue` for its 34 minutes (shown right; the
  log's word only).

### Big Crunch 0.2b: the occupation dump and `crunch_occupy` (the dump run; `crunch_occupy` not yet)

- **`occupation_dump.txt`** (read only, a development switch, off without the file): once per
  load (and on Ctrl+F9 or L3+R3 held 1 s), every `CHeroDestination`, `CNavPainting` and `CRoster`
  is written to `occupation_dump_N.log` and `occupation_dump_N.csv` in the game folder;
  `tools/occupation_diff.py` diffs two of them. **Run:** 638 map locations, 308 of them with
  occupation missions.
- **`crunch_occupy.txt`** (a development switch, off without the file): on each load, every
  location's Occupied-kind mission that is Unavailable or Locked is requested Available through
  the graph's own request (`+0x6C2520`, then `+0x6C5B80`), each change logged and checked 2 s
  later. Never the NotOccupied or replay slot, never a task in play, never a completed one unless
  `all` (risky); `skip`, `only`, `kinds`, `dry`, `delay`. Not run in the game yet.
- 19 byte checks before anything runs; every read and call under SEH. `occupation_selftest`
  (67 checks). docs/CRUNCH-OCCUPATION-RESEARCH.md "Built".

### Research for 0.2 and the beta (static RE, docs only)

- **Occupation and liberation** (docs/CRUNCH-OCCUPATION-RESEARCH.md): a location's occupation is
  derived from the task graph: `CHeroDestination` holds its occupation missions, and
  `OCCUPIED_STATE` (`+0x962080`) reads their state. Also the registrar descriptor shift (which
  corrects some CRUNCH-START native names), roster ownership, shop locks.
- **Dynamic events while travelling** (`docs/DYNAMIC-EVENTS-RESEARCH.md`, branch
  `research/dynamic-events`): the game already has a weighted, rule-driven encounter scheduler,
  the systemic manager (pools, site kinds, entries gated by time, tasks and prefecture), scores
  spots itself ("ahead, out of view" included), and has a road network and spawn sites the mod can
  read. Proposed: an event director on top of it. Jin buffs: one multiply in the damage function
  (`+0x694180`), Resolve's gain (`+0x8E28E0`), the stat getter (`+0x8EB220`).
- **Jin's head, hair, mask and helmet in first person** (`docs/HEAD-MASK-HELMET-RESEARCH.md`,
  branch `research/head-mask-helmet`): what hides the head today and why his shadow has none, how
  the head, hair and gear are built, and a plan in steps (a probe first, then the head posed to
  the headset, the gear toggles, the mask by hand).
- **Enemy defend** (docs/ENEMY-DEFEND.md): how the melee node decides to defend, and why real hits
  did not count.

### Bow: 43% more aim help (merged in PR #49, tested in the headset)

- The arrow's assist cone is 8.6 degrees (it was 6.0) and it may turn the arrow up to 5.7 degrees
  (it was 4.0): 30% and then 10% more. The arrow assist tests follow.

### The title menu, passes 3 to 5 (bouts 190 to 198; merged in PR #49, verified in the headset)

- **Pass 3:** the hidden rows are taken out (the kept rows moved up, no gaps), the cursor skips
  past blanked rows, Options sits in the bottom-right corner, and `auto_continue.txt` queues the
  newest save's load through the game's own load (`+0xD091C0`, `+0x525BB0`).
- **Pass 4** (bout 193): the cursor skip waits for the player's stick to be let go, checks each
  press moved the highlight, and clears runs of blanked rows.
- **The mod's own presses make no sound** (bout 197: the game's sound events are dropped for the
  press and 250 ms).
- **Pass 5** (bout 195, every skip press verified): Up and Down visit only Start, Load Game and
  Quit Game; Right goes to Options in the corner, Left back. Back from Options always goes to
  Start, never Quit Game (bout 198).
- `main_menu_selftest` (213 checks). docs/MAIN-MENU.md.

### Straight to the title menu: the boot movie is skipped (merged in PR #49, verified in the game)

- **Everything before the title was one 24 s movie**, `movies/cutscene/splash_pc.webm`:
  "Sony Interactive Entertainment presents", the blue PlayStation montage, the PlayStation
  Studios logo, Sucker Punch and Nixxes. There is no health or epilepsy notice on PC, no intro
  or attract video, and no launch argument or config key for it (docs/MAIN-MENU.md, "Straight
  to the title").
- **The mod now skips it in the boot.** The game's boot state machine (`SetState` at
  `+0x5A2230`) is sent from BeginSound to WaitAllSound instead of SplashMovie, so the movie
  is never made. The sound, trophies and KickStarter waits and the title warp run as the game
  has them. No game file is touched. The hook goes in only if the bytes match: SetState, its
  jump table, the movie's entry, BeginSound's call and the state names. If they differ, the
  splash plays.
- **On with no file.** `off` in `skip_splash.txt` (a development switch, in the uninstall
  script) plays the splash again. Safe mode plays it too.
- **Every boot is logged** with its states and the seconds since the launch
  (`splash: boot state Finalize at N s ...`). Measured with the splash: the title at 32 s
  after the ASI is in. Expected now: about 8 to 12 s.
- `src/game/SplashSkip.h` (pure, `splash_skip_selftest`: 54 checks) and
  `src/game/SplashSkipGame.cpp`. `launcher_selftest` checks the switch is a development
  switch, is read by the mod and is removed by the uninstall.

### Gadget counts are read again (merged in PR #49, verified in the headset)

- **A kunai, sticky bomb or smoke bomb Jin has none of is hidden and cannot be taken, now for
  real.** Bout 202's log said `gadgets: Jin's gadget counts NOT found (other bytes)`, so every
  gadget was shown. The address was right; the check was not: it compared the count setter's
  bytes at `+0x52C9C9`, and the mod's own arrow count hook (`+0x52C9D1`, always installed for
  `infinite_arrows.txt`) had already put its jump inside them, so it could never pass.
- **The counts' path now comes from the game's own count getter** (`CRAFT_ITEM_COUNT_CUR`,
  `+0x8E3B80`, the one the HUD's gadget counter reads through): the inventory, the bank getter
  (`+0x523B70`), the save-slot byte and the count's place are followed from its code, at its
  place or else by its signature (`src/game/GadgetCounts.h`). The mod does not hook any of it.
  Same dword as before: `[+0x1CF52B0 + bank + 8 + kind*4]`, kunai 15, smoke 16, sticky 17.
- **Unknown means shown** stays: a path not found or a count that cannot be read is -1, shown.
- **Logs:** `gadgets: Jin's gadget counts found through the game's count getter +0x8E3B80 (at
  its place): ...` at the start; `gadgets: counts (first read|on load|changed): kunai N, sticky
  bomb N, smoke bomb N (the save-slot byte B, the bank +0x...)` on the first read, each load
  and each change.
- **`gadget_probe.txt`**: when it goes on and at each load, a table of every candidate for
  craft items 0 to 18: all three banks, the getter's (the HUD's), the horse's share and Jin's
  most (0: not his yet). One session settles where a count lives.
- **Bout 202's kunai**: all three banks read 0, and the game would not select the kunai. Its
  choice looks at the tool's ability, not the count, so this fits a Jin who has not learned the
  kunai yet; the probe's "his most" will tell.
- `gadget_counts_selftest` (new, 47 checks): the path on this build's bytes and a moved copy,
  other bytes anywhere along it, the signature, unknown means shown, and when the counts are
  logged. `CraftCountGet` and `CraftBankGet` added to `docs/SIGNATURES.md`.

### The VR bow is done (PR #48)

The bow entries below were merged as PR #48, "The VR bow is done: quick notch, archer's hand,
release on the grip", after bouts 197 to 201. With them:

- **The arrow notches in its place at once** in the string's radius (the lock-in 0.04 s, bout
  200).

### The bow: the game's own shot ends the draw, grabs meant for the sword stay the sword's, the first nock is laid at once (PR #48)

- **The game shoots a drawn arrow by itself about 4.1 s after RT goes down** (bout 193 at
  22:27:38.42, the mod still holding RT, the right grip still closed). It is the game's own
  hold limit, the same every time: bouts 106, 108, 122, 193, 197 (twice), 198 and 199 launched
  the arrow 4087 to 4106 ms after the mod pressed RT, whatever the draw did (bout 193's was
  back to 21 cm, tension 0). The mod then held RT for 19.5 s and took the next draw for one
  with an arrow. The limit is the game's and is not removed; now **the shot is seen** (the
  arrow-launch hook, every launch of Jin's, aimed by the mod or not) and **ends the mod's draw
  at once**: RT up, the arrow out of the hand, and the right grip still closed holds nothing
  until it is let go and takes a new arrow at the quiver, so the next arrow only leaves when
  the player lets go (`src/game/BowGrips.h`, `Event::GameShot`; the triggers' draw too,
  `src/game/VrBow.h`). Logged as `bow: the GAME shot the arrow by itself, RT held N ms ...`.
  In the last 0.9 s before the limit **the draw hand trembles**, harder to the end, so the
  player looses first (`bow: drawn N ms: the game shoots by itself at about 4090 ...`). Without
  the launch hook (other game bytes), 4.24 s of RT is taken as the shot.
- **Grabs meant for the sword are no longer refused bow grabs.** Bouts 100-199 have ~725
  `REFUSED` lines (and 112 "not measured"); 518 of those presses have their place logged (the
  `gadget spot` lines), measured here against what each press did: 419 were in front of him,
  the right hand at the sheathed sword's hilt or the belly (+13 to +25 cm forward of the hips,
  33 to 60 cm from the hip quiver's spot) and the left hand at the scabbard, the hilt or the
  guard (+10 to +50 cm forward of the chest); 90 more were at the scabbard, the hilt or the
  gourd; 8 were high or far (the smoke bomb over the shoulder); and one was a reach 30 cm from
  the quiver, taken 6 ms later as the hand arrived. Each refusal near the thing buzzed twice
  on top of the sword's own buzz. The natural reaches already worked: every arrow taken
  with the bow out was pressed 9 to 29 cm from the quiver's spot, -32 to -0.4 cm forward of
  the hips, and every bow over the shoulder -4 to +8.5 cm forward of the chest (the anchors
  are right: the arrows' mean is 5 cm from the spot). But the spheres also reached the front:
  six presses at the hilt took an arrow as well, and one in front of the chest took the bow.
  Now the bow and the quiver are **reached behind him**: a grip more than 15 cm in front of
  the chest (the bow) or 4 cm in front of the hips (the quiver) is not theirs, and the right
  hand in reach of the sheathed hilt and nearer it than the quiver goes to the sword (as the
  left one at the scabbard already did). Those, the scabbard's, the gourd's and the sword-out
  guard's take nothing from the bow, without a buzz or a `REFUSED` (`bow: ... left to the
  other thing (...)`, at most every 3 s), and a gadget in front of him in the bow's sphere
  (the sticky bomb on the chest for the left hand) is no longer held back for the bow
  (`gadgets: ... the hand is at the bow or the quiver`). Natural reaches behind him are
  unchanged (45 and 30 cm), and a grip closed short of the quiver still takes the arrow on
  arrival.
- **The first nock of a session is laid on its line at once** (the owner, bout 201: "one
  instance where it was late to attach the arrow head"). The arrow's and the bow's lines and
  the arrow's reach were learned from the game's first draw, so the first nock, before it,
  pivoted freely and was not laid. Every session has learned the same (12 sessions: both
  lines along their joints' +X, the reach 72.4 to 72.8 cm), so those are now the defaults
  until the game's draw confirms them (`arrownock::kArrowAxis`, `kBowAxis`, `kArrowReach`).
- Selftests: `bow_grips_selftest` (the game's shot, the player's own shot, a launch while
  nocked, a watched hold of 8 s, the unwatched limit; the hilt, the gourd and in-front
  refusals; the logged presses of bouts 100-199 on Jin at rest), `vr_bow_selftest` (the game's
  shot with the triggers), `arrow_nock_selftest` (a first nock with nothing learned).

### An archer's draw hand: the arrow pinched, then the string hooked (PR #48)

- **What was wrong** (the owner after bout 200: "The hand pose for the grabbed arrow could be
  much better"). With the bow out, the right hand kept the game's own fingers and the arrow
  (joint 637) the game's own place in that hand. Up close in bouts 199 and 200, from the
  quiver to the nock: the index finger straight along the shaft, the other fingers half open,
  the thumb under the hand, and the shaft running through the glove instead of being held.
  While drawing nothing was hooked on the string: the nock was the right index knuckle (the
  base of the finger), with the wrist bent however the controller was held.
- **A free arrow is pinched** (from the quiver to the nock): the shaft between the thumb and
  the side of the index finger's middle bone, its nock 2 cm behind the pinch, the other
  fingers loosely curled, more toward the little finger. The arrow is moved into the pinch,
  its line kept as the game's grip has it (`src/game/ArrowHand.h`, `PinchPoint`, `Seat`).
- **Nocked and drawing, the string is hooked**: the index and middle fingers hooked round the
  nock (their first joints nearly straight, so the back of the hand is flat and the knuckles
  lie along the arrow; the middle joints bent, the last ones holding the string), the ring
  and little fingers curled out of the way, the thumb relaxed. **The nock is the hook**:
  halfway between those two fingers' last joints (`HookPoint`). It is the nock that the solve
  lays the arrow from (`SolveArrow`), that the string's middle goes to, and that the aim
  starts at, so the arrow's nock sits exactly between the hooked fingers through the whole
  lock-in and draw. A Japanese draw (the thumb under the string) would need the right
  thumb's base, which stays the game's.
- **The wrist is straight**: while the string is hooked, the player's share of the draw hand
  is turned, its roll kept, to point along the arrow at the rest (`Straighten`). The game's
  share of the arms (`bow_nock.txt` `anim`, 50%) is still the game's; the fingers are all
  ours.
- **Smooth**: each change (the arrow taken, nocked, loosed or let down) blends in 0.1 s,
  eased at both ends; the pinch and the hook cross-fade, so the game's fingers never show
  through between them (`Blend`).
- The finger curls are a table per pose and finger (`FingerPose.h`, `kRightArrow` and
  `kRightDraw`; not measured: the game has neither grip).
- Logs: `fingers: the right hand PINCHES the arrow ...` and `... HOOKS the string ...`;
  `bow: the free arrow is pinched N% (... moved N cm from the game's grip ...)` once a second;
  the `bow: arrow:` lines end with `the nock in the hook of the index and middle fingers N%`.
- `arrow_hand_selftest` (new, 89 checks): the pose for each stage, the 0.1 s blend and its
  cross-fade, the tables, the pinch and the hook on a posed hand, the arrow seated, its nock in
  the hook through the solve and the lock-in, and the straight wrist. `finger_pose_selftest`
  4864 (the two new grips).

### The arrow keeps its anchor on the bow; half the arms are yours while drawing (PR #48)

- **The arrow's front stays on the arrow rest** (the owner after bout 198: "the front of the
  arrow lost its anchor"). Since bout 197 the nocked arrow was laid on the hands' line only by
  the player's share of the arms (25% with `anim 0.75`; bout 198's `bow: arrow:` lines say
  "laid 25%"), and the other 75% stayed where the right hand holds the game's own arrow: off
  the line, so its front left the bow hand. Now **the arrow is solved from its two anchors
  every image, after the arms are posed**, whatever share the game's animation has: its nock
  at the draw hand (the right index knuckle, where the string is held), its front on the
  arrow rest between the bow hand's index and middle fingers, its length on the line between
  (`src/game/ArrowNock.h`, `SolveArrow`, from `NockArrow`). Only the arms are mixed with the
  game's animation; the arrow is mixed with the hand's grip only by the 0.25 s lock-in at the
  nock, as before bout 197. The arrow is the game's own arrow mesh (joint 637), so there is no
  second arrow to hide: it is the one laid.
- **A hand drawn back further than the arrow reaches** (the game's arms pull the draw longer:
  bout 198 logged 70 to 113 cm from the nock to the rest) slides the arrow forward along its
  line until its front is on the rest, so it never falls off the bow. How far the arrow
  reaches ahead of its joint is learned from the game's own draw (`Reach`: the furthest the
  bow's grip is along the game's arrow, at least 35 cm, 10 images), logged once as `bow:
  learned from the game's own draw (N images): the arrow's front reaches at least N cm ahead
  of its joint ...`.
- **The game's share of the arms while an arrow is on the string is 50%** (it was 75%; the
  owner: "increase our control during the draw to 50%; the animation takes too much
  control", tried live in bout 198 with `anim 0.5`). `bow_nock.txt` `anim 0.75` is bout
  197's.
- The `bow: arrow:` lines now say `laid N% with the arms N% the game's; its front on the rest
  (reaches N cm), slid forward N cm`.
- `arrow_nock_selftest` (144 checks): the arrow solved from its anchors (the rest and the nock
  on its line, the same line from any grip, a quarter laid as in bout 198 missing the rest),
  the slide when overdrawn, and the reach learned. `bow_anim_selftest` (81): the default
  `anim` 0.5; the player's-share lay is gone.

### The game's own bow animation, a wider nock and a shorter draw (PR #48)

- **The game animates the bow more** (the owner after bout 197: "to give more control to the
  animation", and asked what that means: "let the game animate more: blend more of the game's
  own draw and aim animation in (arms, string, arrow), with my hands steering less
  exactly"). Until now Jin's arms were all the player's while the bow was out, and the nocked
  arrow was laid on the line between the posed hands. Now, while an arrow is on the string
  (nocked, drawing or full) and through the game's release after a shot (0.45 s), **Jin's
  arms are 75% the game's own aim and draw** (`src/game/BowAnim.h`, `BowAnimArms`):
  - the game's two hands, as its animation poses them, are turned together about the middle
    of his shoulders until the game's line from the right wrist to the left lies along the
    player's (the controllers'); then each hand goes 75% of the way from the player's to
    that turned game hand. So the draw's length, the grip and the elbows are the game's, and
    the line, so the aim, points where the player's hands point;
  - the nocked arrow is laid on the hands' line only by the player's share (25%): the
    game's own arrow in the right hand shows the rest. The string is the game's own, as
    since bout 107 (`bow_bend.txt` poses it by the hand);
  - the share comes in over 0.25 s at the nock, with the lock-in, and goes in 0.3 s after a
    let-down or after the release;
  - **the hands still decide what the game is told**: the nock at the string, the draw from
    the pull (RT past the start), the release (the right grip), and the aim (the arrow is
    launched along the posed arrow's line, as before).
  - `bow_nock.txt` `anim <0 to 1>`: the game's share (0.75 by default); **`anim 0` is the old
    arms**, all the player's, and the arrow laid fully.
- **A little easier to attach an arrow** (the owner: "the bow needs a bigger radius from the
  bowstring", tried live in bout 197 with `string 20`, `span 30`; then "a little easier to
  attach an arrow"): the arrow hand nocks **within 25 cm** of the string (it was 14), **35
  cm** up or down it from the nocking point (it was 20), and `string` may now go to 35. It
  must still be behind the bow: a hand in front never nocks.
- **The full draw is 30% shorter** (the owner: "30% less range to be fully drawn"): RT (the
  game's draw) past **20 cm** from the rest (it was 28), **full at 36** (52), and a far nock
  draws **4 cm** past the nearest after it (6). The tension runs from the start to the full
  draw, so it scales with them, and a full draw eased off by 10% of it draws again (it was
  5 cm). All three are in `bow_nock.txt`: `start <cm>` (5 to 60), `full <cm>` (10 to 90, at
  least 4 past the start), `margin <cm>` (0 to 20); `start 28 full 52 margin 6` is the old
  draw. The file is read live (ten times a second).
- Logs: at the start and on each change, `bow: draw: ... RT past N cm, or N cm past the
  nearest after the nock; full at N cm; the game's own aim and draw have N% of the arms ...
  (bow_nock.txt start N, full N, margin N, anim N)`; once a second while the bow is out,
  `bow: anim: the game's share of the arms N (bow_nock.txt anim N, N% in); <stage>, drawn N
  cm (RT from N, full at N), tension N; the game's line turned N deg onto the hands'`. The
  `bow: arrow:` lines give the share laid.
- `bow_anim_selftest` (86 checks): when the game's share is wanted, its ramp, the game's
  hands read from their joints, the short turn, the game's hands turned onto the player's
  line (the draw length and the grip kept), the mix, the posed line pointing where the
  player's does at every share, the arrow laid by the player's share, `bow_nock.txt`'s new
  words and defaults, and the grips with the shorter draw. `bow_nock_selftest`,
  `bow_grips_selftest` and `vr_bow_selftest` keep their checks on bout 193's numbers, set
  in the tests.

### The nock at the string (PR #48)

- **The arrow nocks at the bowstring, not near the bow hand** (the owner after bout 193: "I
  want it to start hooking when I'm within a decent radius of the bowstring"). In bout 193
  the easy nock below took an arrow 31 cm from the arrow rest, beside the bow and about 20
  cm from the string; the arrow then sat unlaid in the hand for 10 s (marks 1 to 3), and
  after the game shot it, the next one was shown backward through the bow ("drawn -21 cm
  along its line, the hand's line 177.9 deg off the bow's") while the hand, 17 to 52 cm in
  front of the bow, counted as a full draw (marks 4 to 8). Now (`src/game/BowNock.h`):
  - **the string** is found from the bow hand's grip: the stave along the grip's -Z, the
    string 20 cm behind the arrow rest along the grip's +Y (every logged draw of bouts 103
    to 193 is on that side; the bow's own skeleton has its string 22.7 cm behind its grip
    and its tips 73 cm up and down);
  - **the zone** is a capsule round the string: the arrow hand within **14 cm** of the
    string's line, up to 20 cm up or down it from the nocking point (the string level with
    the rest), and **behind the bow**: a hand in front of the bow never nocks;
  - **kept**: the snap, the tick in both hands, the 65 degree angle off square to the stave
    (the stave checked against the bouts: the drawing hand is 14 to 47 degrees off square
    behind it), RT past 28 cm and full at 52, and the draw 6 cm past the nearest after the
    nock;
  - **the draw is behind the bow only**: from the rest back to the hand, the distance within
    60 degrees of square behind the bow, falling to 0 as the hand comes round beside it, 0
    in front (`DrawLength`). A hand in front of the bow no longer draws, and the shown arrow
    is never drawn backward: its nock stays on the rest until the hand is behind the bow
    again (`ArrowNock.h`, `Line::front`).
- `bow_nock.txt` (optional): `string <cm>` (5 to 20, the radius), `brace <cm>` (10 to 35,
  the string behind the rest), `span <cm>` (0 to 70, up and down the string), `angle <deg>`
  and `snap 0|1` as before. PR #44's `zone` is no longer read (said in the log).
- Logs: `bow: nocked at the string: the arrow hand N cm from the string ..., N from the
  nocking point, N cm behind the bow, N deg off square ...`; `bow: NOCK MISSED: ...` with
  the nearest it came to the string and whether behind or IN FRONT OF the bow; the draw
  lines give the draw and the hands apart; `bow: arrow: ...; the hand is in front of the
  bow: drawn 0`.
- `bow_nock_selftest` (86 checks): the string, the capsule, in front of the bow, the draw
  round the bow, bout 193's own hand poses (held at the string: nocks; the full draw: 52
  cm; mark 8, in front: drawn 0), and the grips with them. `arrow_nock_selftest`: the arrow
  in front of the bow is drawn 0, never negative.

### The easy nock (PR #48)

- **The bow is easier to nock** (the owner: "I want the bow to be easier to nock"). From the
  bow lines of bouts 103 to 191: all 12 nocks came at 19 or 20 cm, the edge of the old 20 cm
  between the wrists, so the hand always came from further out; the hands were held 22 to 29
  cm apart with an arrow, unnocked, in 6 of 18 one-a-second samples; and it took 0.4 to 3.4 s
  (median 1.2) from bow and arrow in hand to the nock. Now (`src/game/BowNock.h`):
  - **a zone of 32 cm** round the arrow rest (the top of the left fist, 4 cm up the grip);
  - **any reasonable angle**: the arrow's line may be up to 65 degrees off square to the
    bow's stave (the left grip's axis); only a hand along the stave, straight above or below
    the fist, is refused;
  - **snap**: inside the zone the arrow snaps onto the string at once (the lock-in swing
    carries it there), with **a clear tick in both hands** (0.7 right, 0.6 left, 25 ms; it
    was 0.35 and 0.2 for 15 ms);
  - **the draw is as it was**: RT past 28 cm, full at 52. An arrow nocked further out draws 6
    cm past the nearest the hands came after the nock, so a nock at 32 cm does not draw by
    itself.
- `bow_nock.txt` (optional): `zone <cm>` (10 to 40), `angle <deg>` (0 to 90; 90 is any),
  `snap 0|1` (0 is the old nock: the wrists within 20 cm, no angle). On with the defaults
  without the file.
- Logs: `bow: nock: ...` at the start; `bow: nocked, ... the arrow N cm from the rest ..., N
  deg off square ...; the draw starts at N cm` on each nock; `bow: NOCK MISSED: ...` when the
  hand comes into the zone along the stave, and when an arrow is let go unnocked with the bow
  held, with the nearest it came and its angle.
- `bow_nock_selftest` (new, 47 checks): the file, the stave from the grip's turn, the rest,
  the zone, the angle, snap 0, and the grips' nock, draw and misses with them.

## [0.1.263] (the open alpha, 2026-12-05)

The Alpha. For players: [docs/RELEASE-NOTES-v0.1.263.md](docs/RELEASE-NOTES-v0.1.263.md).
What the release still waits for: [docs/ALPHA-CRITERIA.md](docs/ALPHA-CRITERIA.md) ("What
blocks the release").

### Since the last candidate (v0.1.0-alpha-rc.20261204.2152)

None of these has been seen in the headset yet, unless it says so.

- **Controls page and VR guide** (e998e61): every card has the recordings' controller
  overlay, both hands, the used parts lit. New rows: Draw tanto, Skip cutscene.
- **The scabbard and the tanto's sheath are solid** (9c9c47d): the katana stops at them and
  at the other blade where it lies. The left grip takes the tanto's sheath. A held scabbard
  blocks, and hits people for blunt damage (never a finisher).
- **Cutscene skip** (f267b31): A always reaches the game, so a scene that waits for A goes
  on. Holding A for 2 s still skips.
- **Cutscenes in Jin's eyes keep near things** (6c5ffe2, 142c86f, 1141a17): the mod's views
  have their own near plane, now 16.5 cm, and the shots' depth of field is off in his eyes.
  `view_near.txt` and `cutscene_dof.txt` are development switches.
- **Mushin is locked on a new game until the first standoff** (8460954). A loaded save has
  it from the start.
- **The first mission's flashback** (5be342c): the view is in young Jin's eyes; the game's
  buttons play the sparring.
- **A tutorial that stops time no longer hangs** (5be342c, 261ad3a): while the game's time
  is stopped, X, Y, LB and LT reach the game as on a pad, a swing presses X, and each swing
  with the stick let go aims the next eighth of the compass, so a few swings find a target
  the game asks for.
- **Prompts and markers in your eyes out of a fight** (5cdace4): quest markers and the
  interact symbols show again; in a fight the view stays clean. `hud.txt` keys: `prompts`,
  `fight_clean`, `fight_radius`, `prompts_ease`.
- **Easier sneaking** (5cdace4): the mod's crouch line is fixed (82 cm), and your own
  crouch crouches Jin with B. `sneak.txt` is a development switch.
- **Tools** (7927a0a): `tools/record_game_audio.py` records the game's sound for clips.
- **Release checks** (this release): `launcher_selftest` checks that the new development
  switches never ship and that the frozen tutorial's buttons have no switch file. The
  uninstaller removes the mod's preview image in `%TEMP%\tsushimavr` too.

### In detail (newest first; the first entry is since the last candidate too)

### The first mission's flashback in young Jin's eyes, and no stuck tutorial (not tried in the headset yet)

- **Young Jin** (the flashback's sparring with Lord Shimura, bout 174): his skeleton is not
  the grown Jin's 655 joints, so the mod left his pose alone and the view hung on the game's
  chase camera. Now, if his joint 18 is where a head is (`src/game/HeroRig.h`), the view is
  in his eyes (12 cm forward, his head is not hidden), and none of the mod's body is used:
  the game's buttons play the sparring. Cutscenes stay on the floating screen there.
  `hero: Jin's skeleton has N joints` logs the rig.
- **A tutorial that stops the game's time** ("Point L to target enemies with your sword
  attacks" on the beach waited for an attack, and the mod's swing could not give one):
  while the time is stopped in play, X, Y, LB and LT are the game's as on a pad, and a
  swing of the right hand presses X (`src/xr/FreezePrompt.h`). docs/FLASHBACK.md.

### The focus sounds like the game's slow motion (not tried in the headset yet)

- **`gamesound::PlayFocusStart()` and `PlayFocusEnd()`** for Mushin: the game's own audio
  state for the slow motion after a perfect parry (Wwise state group `0xEA23CE0F` =
  `0x52379F18`, found in the code that starts that slow motion) is pushed on the game's own
  state stack on the game's thread, so every sound, enemies' too, gets the slowed mix, and
  popped at the end. Events and RTPCs to add come from `mushin_sound.txt`, read live. Only
  the game's own sounds are used; nothing is shipped. Every function called is byte-checked.
- **`sound_probe.txt`** (a dev switch on the Debug tab): every Wwise event, RTPC and state
  within 0.5 s of each slow motion, and a summary line, to name the parry's whoosh in one
  bout. docs/GAME-SOUND.md.

### The reins follow the hands, and loose steering (not tried in the headset yet)

- **The reins follow the hands** (the owner after bout 131: "the reins anchor to the
  hands"). Jin's hand on the reins stays with the player's, kept within 28 to 42 cm of its
  rest place, and the horse's rein ends go to his fist. One hand alone holds both.
  `no_reins_follow_hands.txt` (a new launcher setting, on by default) brings back the hands
  on the saddle.
- **Looser, simpler steering by the reins** ("as easy as possible"): only the hands' move
  to a side steers, with a 4 cm dead zone and a full turn at 15 cm on a smooth curve. It is
  smoothed over 0.35 s, and the neutral recentres slowly inside the dead zone. One hand
  pulled back no longer turns. Both hands pulled back slow and stop the horse. Both pushed
  forward 12 cm click L3 for the gallop. The left stick to a side always wins. `reins.txt`
  takes a 13th (recentre s) and 14th (gallop push cm) number.
- `rein_hands_selftest` (36 checks); `reins_selftest` updated (87). docs/REINS-STATUS.md
  has the 3-minute headset test.

### Standoffs in VR (not tried in the headset yet)

- **`standoffs.txt`** (on in the tested settings): while the game's standoff waits (its
  CStandoffHelper's phase, after -1), the right hand held still on the sheathed hilt, or a
  still drawn blade, holds Y for the player. A real fast draw-cut (300 cm/s, 15 cm in 150 ms)
  or a fast swing of the drawn blade (1200 cm/s at the tip) lets Y go. The game judges the
  timing, as it does for the thumb, so feints still test the player's nerve. The strike then
  has Jin's body, as a finisher does, for 1.2 to 2.4 s. No draw by hand happens in a standoff.
  The game draws for its strike, and the katana is in his hand at once. `phases 2 3` in the
  file narrows the wait once the probe shows which phases it is.
- **A VR quick-time event** (the owner, 2026-12-03 night). The thumb push on the held
  scabbard (left stick click), facing enemies who allow it, is the game's standoff start
  (D-pad up) and not a draw; elsewhere it draws as before. The thumb holds the hilt up during
  the wait. The standoff's cameras stay in Jin's eyes, so neither a flat screen nor the
  floating UI takes over (`screen` keeps the old screen). The controllers tick at each of its
  steps and pulse hard when the enemy attacks. `any` starts on every push and lets the game
  decide.
- `standoff_input_selftest` (99 checks), and 6 standoff cases in `native_draw_selftest`.
  docs/STANDOFF-STATUS.md has what is done, what is not, and the test bout.
### The drawn katana stops at Jin's own body

- **The blade no longer goes through Jin** (the owner after the 2026-12-03 headset test:
  "katana doesn't collide with Jin but needs to"). His torso (two tubes, hips to chest,
  12.5 cm with armour), thighs, shins, both upper arms, and the left forearm and palm when
  that hand is not on the hilt are capsules in his model space; the blade from the guard to
  the tip is held at them with BladeTouch.h's planes and solve, turning round the hand and
  moving it as at a wall (`SwordBody.h`). A fast swing cannot pass a thin limb in one image;
  a limb that moves onto the blade pushes it out the near way. Not in the game's own moves
  (finishers, pairs, the combat arbiter's), not at the scabbard's mouth or near its path,
  and a blade that starts inside him (just drawn) passes until it is out. Pushed 40 cm or
  69 degrees through him, it lets the body through. On by default; `no_sword_body.txt`
  turns it off. `swordbody:` log lines. `sword_body_selftest` (35 checks).
  docs/SWORD-BODY.md has the headset test.
### The NVIDIA driver's compiler threads get a bigger stack (PR #31, by phoennx)

- **Every VR start crashed on an RTX 5070 Ti with driver 617.42**: a stack overflow
  (0xC00000FD) in `nvgpucomp64.dll`, even in safe mode. The minidump showed two of the
  driver's own threads overflowing at once, in its disk-cache shader compiles, with neither
  the game's nor the mod's code on their stacks. The driver starts some of its threads with
  a 64 KB stack (`nvwgf2umx.dll+0x719BF1`: `_beginthreadex` with `0x10000` and
  `STACK_SIZE_PARAM_IS_A_RESERVATION`), and the compiler overflowed one after ~53 KB.
- The mod now hooks kernel32's `CreateThread` (the driver's import) and gives a thread that
  `nvwgf2umx*.dll` or `nvgpucomp*.dll` starts with a reservation under 1 MB a 1 MB one (the
  game exe's default). It only reserves address space. The log says `driverstack: ...` for
  the first eight, and whether a test thread went through the hook at start.
  `no_driver_stack_fix.txt` turns it off. `driver_stack_selftest` checks the rule, and
  `driver_stack_hook_selftest` the hook end to end, with a fake `nvwgf2umx_fake.dll`.
- The first try hooked KERNELBASE's `CreateThread`, and the game still crashed: on Windows
  11 (26300) kernel32's `CreateThread` calls `CreateRemoteThreadEx` directly, so the hook
  never saw the driver's threads.

### The smoke bomb where it is thrown (after bout 103)

- **The smoke at Jin's feet was the game's own throw.** The game puts a bomb's smoke where
  the bomb sets off (RE-NOTES "Where a bomb sets off"), so the smoke bomb turned along the
  hand already takes its smoke with it. The smoke at Jin came from nine more smoke bombs
  the game dropped at his feet: each right grip that took nothing reached the game as RB,
  and the mod had left the smoke bomb as the game's quick-fire choice. Now
  `torso_gadgets.txt` puts the player's own choice back after each throw (300 ms after its
  launch is found, or 2.5 s after its RB), unless it was changed on the wheel meanwhile.
- **Where each thrown bomb sets off is logged**: where it should first come down on its line,
  its trigger settings (on impact, when stuck or stopped, on damage, a fuse), then where it
  was when it set off. Not yet tried in the headset.
- `torso_gadgets_selftest` 219 checks (was 191). TORSO-GADGETS "After bout 103".
### The arrow locks in between the fingers

- **The nocked arrow locks onto its line** (the owner after bout 103: "lock it in and pull it
  through motion controls ... Tip of the arrow should sit between top 2 fingers on the
  opposite hand. Arrow straight with some pivot. Aim from arrow head so pivot counts as
  well"). At the nock the arrow leaves the game's grip in the right hand and swings in 0.25
  s, eased, onto a straight line from the right index knuckle (the nock) through the rest
  between the left index and middle fingers, halfway along their first bones. It may pivot
  there at most 12 degrees off the bow's own line, the last quarter eased; further out it
  stays at the limit and the nock is shown where the hand is along that line.
- **The draw plays as far as the hand pulls**: the string's middle eases onto the nock and
  follows it, and the bow's own skeleton goes from its pose at rest to its pose at the
  game's full draw as far as the string is pulled (the game's draw itself is only RT, held
  past 28 cm as before). After a shot the string goes back in 40 ms, after a let-down in
  150 ms.
- **The aim is the arrow's line**, so the draw hand counts as well as the bow hand, and the
  arrow is launched from the rest along it.
- Which way the arrow (joint 637) and the bow's line (joint 639) point in their joints is
  learned from the game's own pose during the first draw of a session (the arrow lies from
  the right hand to the bow then); until then the arrow is not laid and the pivot is free.
- `vr_bow.txt`'s 7th number 3 is all this, and the new default (2 is the old knuckles'
  line); `bow_grips.txt`'s 9th number is the pivot in degrees (0 keeps the arrow on the
  bow's line, 90 lets it go anywhere). Not yet tried in the headset.
- `arrow_nock_selftest` (new, 115 checks): the rest, the pivot, the aim, the arrow laid, the
  lock-in, the draw's range with no jump at the nock or the loose, the learned axes and the
  bow's bend. `vr_bow_selftest` 94, `bow_grips_selftest` 113.

### Archers one after another

- **An arrow wave's archers loosed a volley** (bout 90: "they attack at the same time"):
  the wave's update tells every archer who has not shot to shoot in the same update, with
  no cap and no gap (the melee wave has both). `more_attackers.txt`'s ninth number (default
  0.75 s, 0 is the game's volley, up to 5) puts the mod's function in the arrow wave's "not
  before" slot (vtable `+0x12A78D0` `+0x60`, the game's is `+0x999890`): an archer is told
  only when no other told archer is still to begin drawing, that many seconds after the
  last one was told or began, and, while others draw, not in the wave's last 2 s (its end
  would drop his draw). Checked byte for byte before it is written; the game's pointer is
  put back when the number is 0 or the file goes. Not yet tried in the headset.
- `more_attackers_selftest` 155 checks (was 118). RE-NOTES "Archers one after another".

### Several melee enemies attack at once

- **The game let one melee attacker swing at a time**, on every difficulty: the melee
  wave's update tells a role-0 enemy to attack only while fewer than its record's "at once"
  (1 in all 24 records) are attacking. `more_attackers.txt`'s seventh number sets it
  (default 3, 1 to 8; 1 is the game's), and two more close in. The eighth (default 1, up to
  4) shortens each enemy's own wait between attacks and the wave's gap.
- **Archers with melee (third number) is now off by default**: the mixed wave is an arrow
  wave, and an arrow wave tells every non-archer to wait, so its melee attackers never
  attacked (bouts 79 and 81).
- `wave_trace.txt` shows what the wave tells each member (`i3` attack, `i4` attacking) and a
  melee wave's attackers at once. RE-NOTES "Attackers at once".

### Dependencies checked before Play

- **No Visual C++ runtime needed**: `tsushimavr.asi` (with ViGEmClient and the OpenXR loader)
  links the static C runtime, as the launcher did. On a PC without it the mod failed to load
  with no message. The ASI grows from 2.2 to 2.6 MB.
- **The launcher checks what VR needs**: ViGEmBus installed and running, and an OpenXR
  runtime whose `.json` and `.dll` are there (both block Play in VR, with "fix it first" or
  "play anyway"); the game version, the ASI loader, a writable game folder and other D3D
  hooks warn. The System tab lists them, with **Get ViGEmBus...** (opens its official
  release page; no driver is installed by the launcher) and **Set up OpenXR...**.
- The mod's log says plainly when ViGEmBus is missing, too old or cannot be opened.

### NVIDIA crash at launch (first alpha report)

- **OpenXR and the mod's draws get a DIRECT queue.** The mod took the first queue the game
  made, of any type, and gave it to OpenXR and its own DIRECT command lists. On AMD that
  queue is DIRECT; with NVIDIA Streamline (DLSS, Reflex) or async compute, a COMPUTE or COPY
  queue can come first, which crashes or loses the device. Now the swapchain's present
  queue (or the first DIRECT one) and that queue's own device are used; a Streamline proxy
  queue is swapped for the native one.
- The headset preview copy uses a 256-byte aligned row pitch; the world-space panel's PSO no
  longer fails (`0x80070057`: its pixel shader read a register the root signature gave only
  to the vertex shader).
- **Crash handler**: a crash is logged with its code, module+offset, registers and stack,
  and `tsushimavr_crash.dmp` (a small minidump) is written; a lost GPU device is logged with
  its reason and, after a failed start, D3D12's breadcrumbs (DRED; `dred.txt` forces them).
- **Launch progress and safe mode**: `tsushimavr_progress.txt` says how far a start got. If
  the last one never showed the headset a frame, Play offers safe mode: the extras are set
  aside for one start (`safe_mode.txt`), and come back when the launcher opens again.
- **Launcher System tab**: GPU, driver (NVIDIA's own number too), VRAM, Windows, the OpenXR
  runtime, programs that clash (RivaTuner, MSI Afterburner and other overlays; Play warns),
  other D3D hooks in the game folder, and **Copy report** (a zip on the desktop for Discord).
- On NVIDIA, the VR graphics settings also turn Reflex off (frame generation was already).

### After bout 32

- **The horse call only at the mouth, and never with a grip held**: the hand must be within
  10 cm of the mouth (was 15; calls at the 15 cm edge came in fights, the meant ones were
  8 to 9 cm), and no call while either grip is held.
- Enemy guard hunt: `melee_tags.txt` logs the reaction tags of the game's melee hits and
  the last foe's behaviour tags as they change; `hit_tag.txt` takes any tag in hex.
  Neither tag tried so far made an enemy guard (bouts 29 and 32; RE-NOTES.md).
- **A strong two-hand swing into an enemy's guard staggers him**: at 2500 cm/s or more with
  both hands, the swing his guard stops is also a hit with no damage and the game's
  blocked-hit tag, which plays his staggering hit (bout 34). Other stopped swings only wear
  his block points, as before. `guard_react.txt` with 0 turns the stagger off.
- **Horse turning a little less sticky**: small pushes past the 10 degree band turn with the
  power 1.25 of the push (was 1.5); full pushes are unchanged (bout 28: "good" but "too
  sticky").
- **Ending an enemy's suffering is easier**: any swing into a downed enemy starts it (not
  only a stab), and X is held 900 ms, as the game wants X held for it (bout 36: three of
  four taps started it and lost it).
- Bout 33: spearmen do raise the game's own guard; bout 34: the blocked hit on every stopped
  swing made enemies more passive, so it is kept for strong swings only.

### After bout 28

- **The gallop no longer stops the horse**: clicking the left stick for the gallop tilts a
  Touch stick, and in bout 28 one click 24 degrees off straight back was taken for "pull
  back to stop", so the stick was cut and the horse stood still. A click, and half a
  second after it, is never a pull now, and the next pull needs the stick let go first.
- Bout 28 confirmed: the finisher view is clean with the arms hidden near the eye; the
  horse call on D-pad left works; no slowdown.

### After bout 27

- **The view during the game's moves**: in finishers and counters on foot, the parts of
  Jin's upper body within 28 cm of the eye are hidden, now the arms as well (his sleeves
  filled the view); the hands, and so the sword, stay. In the saddle the arms stay, as
  before.
- **The horse call is D-pad left** (seen in bout 27), and turning sits between bouts 26 and
  27: a 10 degree straight band, 100 deg/s, the power 1.5 of the push.
- The `enemy_infinite_block.txt` experiment is removed: `person + 0xB8` is not his AI
  object (its "flags" read `0F0F0F0F`), and it changed nothing.

### After bout 26

- **The horse call**: a thumb on either controller's thumb rest, with that hand within 15 cm
  of the mouth, whistles: the game's call is pressed (D-pad down, a guess until seen;
  `horse_call.txt` "<cm> <button 0 up / 1 down / 2 left / 3 right>" changes it, 0 turns it
  off). A buzz in that hand, and at most one call every 1.5 s.
- **No X or hit during the game's move**: a second killing swing 400 ms into a finisher
  pressed X again (bout 26). While the game plays a move, swings neither hit nor press X,
  and with LB let go first the pull waits for the X.
- Bout 26: no crash in five finishers (two after guard breaks).

### After bout 25: the real cause of the crashes after finishers

- **Fixed: the game crashed after finishers** (bouts 23 and 25, the same fault in both
  crash dumps): the log line that sums up the view after each of the game's moves had
  its arguments out of order, so printf read a number as a string. It was in the C
  runtime's printf, called from the mod, about 0.3 to 2 s after the finisher. The change
  after bout 23 (no hit of the player's into a started move) was a wrong guess and
  stays only as a safer hand-back.
- `Log` now marks its format for MSVC's analysis, and `tools/check_formats.ps1` checks
  every log line's arguments (it finds the old bug; none are left).

### After bout 24

- **Finishers from a guard**: in bout 24 every killing swing after a guard break came
  while LB was down (a guard held 0.7 to 2 s), and X does nothing then, so all four were
  plain hits. Now the mod lets go of LB for 1.4 s, presses X 160 ms later, and times the
  move from that X.
- **Gadgets win their own press**: in bout 24 the hands reached the gourd and the kunai
  dozens of times, but every press was "in the sword's reach" (the hilt and the scabbard
  are close by), so nothing was taken. Now a grip pressed within a gadget's reach is the
  gadget's until it is let go, and the sword ignores it; only a hand that already holds
  the scabbard or the handle is the sword's.
- Bout 24 confirmed: no crash after two guard breaks; no bow taken by a guard; sparks
  tiny, one per hit, none when resting or scraping and none on the ground.

### After bout 23: a crash after a guard break

- **No hit of the player's into the game's own move**: in bout 23 a shield bearer's guard
  broke, a killing cut pressed X, and the game started a paired move with him (Jin's
  action changed 16 ms after X), which had not landed by 450 ms. The mod handed back and
  made the player's own hit in the middle of it; the game crashed as the pair ended. A
  move whose X started something now has 1.6 s to land, and if it still does not, it is
  handed back with no hit of the player's.
- **The bow is no longer taken by a guard**: with the sword out, the left grip is also the
  guard, and a guard near the left shoulder took the bow by mistake. With the sword out
  the left hand must now be within 15 cm of the bow; a press farther off is logged, with
  no buzz. With the sword away the reach is now 45 cm, not 30: four reaches over the
  shoulder 44 to 59 cm from it were refused in bout 23.
- **The sword drops for the bow**: the bow taken with the sword still in the right hand no
  longer has the game put the sword away. LT waits; letting go of RG drops the sword, as
  anywhere away from the scabbard, and then LT brings the bow out ("bow: the sword left
  the right hand: LT held"). (In a left-hand mode, later, the grips swap.)
- **Sparks: tiny, one per hit, tree, wall and rock only**: a swing or thrust that comes
  into the world at 150 cm/s or more makes one small burst (half the streak width and
  reach, no flash); resting on it, scraping along it, or sliding to another spot makes
  none until the blade has left. Not the ground, and no more from armour or people;
  parries and clashes keep their own sparks.

### Gadgets and healing on the body (first slice, not tested in the headset)

Off unless `torso_gadgets.txt` is in the game folder. Can be added or removed while playing.
The design, with the whole body map, is in `docs/TORSO-GADGETS.md`.

- **The healing gourd**, on the belt right of the buckle: a grip within 12 cm of it takes it
  (a light tick when a hand comes near, a firmer pulse on taking). Held within 14 cm of the
  mouth for 0.5 s, with gulps felt in the hand, it presses the game's heal (D-pad up, 150
  ms), once per gourd and at most every 2 s.
- **Kunai**, on the chest strap left of the breastbone: taken the same way with either hand,
  and thrown by letting go while the hand moves at 1.8 m/s or more (the fastest in the last
  0.12 s): the mod presses RB, the game's throw of the tool it has selected, so the kunai
  must be chosen on the game's wheel for now. Let go slower, it is put back.
- The sword's reach and the bow come first: a hand in the sword's reach takes the hilt or the
  scabbard, while the bow is held nothing is taken, and the left hand at the bow and the right
  hand at the quiver take those. A grip that took a gadget does not reach the game (LB, RB)
  until it is let go; elsewhere the grips are LB and RB as before.
- `torso_gadgets.txt` (optional numbers): "<reach cm> <throw m/s> <drink s> <heal 0 D-pad up /
  1 down / 2 left / 3 right> <mouth cm>". The logic is in `TorsoGadgets.h`, and
  `torso_gadgets_selftest` checks it (86 checks).
- Logs for every step (`gadgets: RG took the gourd`, `gadgets: drank: heal pressed`,
  `gadgets: kunai thrown at N m/s ...`), the places once, the distances once a second while a
  hand is near, and what came of each press: Jin's health 1.5 s after a heal, his things 0.3 s
  after a throw (does the game put a kunai in his hand?) and the kunai count in each of the
  inventory's three banks.
- **Not known yet:** whether D-pad up heals and RB throws when the mod sends them; how the
  game's wheel picks the kunai; whether the places are where the player reaches; what is
  seen in the hand (nothing is drawn yet). Steps in `docs/TORSO-GADGETS.md` §8.

### Finishers that did not happen (after bout 22, not tested in the headset)

- **No X for the game's finisher while LB is down** (`GameMove.h` `GuardStopsX`): the game
  keeps Jin in his guard then, and X does nothing. In bouts 13 to 22 the finisher's X
  landed 14 times (always 250 to 266 ms after X) and missed 15 times. In 14 of the misses
  the mod's own LB for a block, held 1.6 s, was still down as X went in; in none of the
  landings was it. The health left, Jin's speed and the swing did not tell them apart. The
  enemies with 50 health at most all took the finisher, but those with 70 both took it and
  were missed, and LB tells those apart too. Each miss gave the game Jin's body for 450 ms, pulled him toward the
  enemy and played nothing: the mangled animations. Now a swing that would kill while LB is
  down, or let go less than 0.15 s ago, is the player's own hit at once. The same goes for
  a stab into a broken guard (the execution). Counters and dash strikes are left as they
  were.
- **An X that starts nothing is handed back after 0.15 s, not 0.45 s**: Jin's action
  (`+0x16D0`, read from the state records of bouts 13 to 22) changed within 68 ms of X in
  all 14 landings, and in none of the 15 misses within 119 ms. A finisher whose X has not
  changed it by 150 ms ends there with the player's own hit. One that changed it and still
  does not land waits the 450 ms as before. If his action cannot be read, only the 450 ms
  counts.
- **A weapon held near the blade no longer keeps X away** (the 60 cm, 0.5 s rule from bout
  17). The X it came from, bout 17's swing 245, went in while the mod's LB for a block was
  down, so it did nothing, and the sparks were the enemy's next attack meeting Jin's guard.
  The rule would also have kept X from bout 17's swing 45, which the game finished (the
  katana 26 cm from the blade). A guard that stops a swing still keeps X away for 1.5 s,
  and an X that missed still keeps it away for 4 s.
- The `finisher:` lines say whether LB was down or how long it had been up when X was chosen
  or not, when Jin's action changed after X, and why a move was handed back ("X started
  nothing in 150 ms", or "did not land in 450 ms").

### After bout 21: the world is solid, and sparks (not tested in the headset)

- **The drawn sword never lets go into the world** (`physical_sword.txt`, `BladeTouch.h`):
  in bout 21 it went into a tree 4 times in 9 s. A fast swing went on more than 60 cm past
  where the sword stopped, and the sword let go and went through. Now everything it stops at
  is the world (people, animals and what anybody carries are left out by its rays), and it
  only lets go when the player's sword is out in the open again. Held where the arm could
  not reach (100 cm from the shoulder) or turned more than 138 degrees, it starts again from
  the shoulder, on the near side.
- **Its line between the points stays out too**: at the tree, a ray along the blade found
  the trunk up to 180 times a second where the sweep of the points did not (it was already
  in it, or the thing has one side). The surface that the ray met now keeps the blade out,
  and if its line is still in something, it stays where it was free. The `swordtouch` line
  counts both, and the images it was kept in the world.
- **Sparks where the blade meets anything solid** (`sparks.txt`, on while it is there,
  `ContactSparks.h`): where the drawn sword touches the world, one burst as it comes in at
  40 cm/s or more, and a stream (about 12 a second) as it slides along, with a small tick in
  the right controller. Stone, metal, rock and tile spark most, wood less, the ground least.
  Nothing from water, bodies, cloth, leather, leaves or what has no surface type.
  Unspecified surfaces do spark, for now. Two bursts show at once, so a stream does not
  flicker. The world's sparks need `physical_sword.txt`.
- **Armour sparks, flesh does not**: when a swing meets a person, the surface type of the
  part it met decides (stone, metal, rock, tile: sparks; Body: none), once in 0.1 s each.
  Enemies' weapons and shields already spark as guards. Which surface types people's
  armour has is not known yet: the `sparks:` line, once a second, counts what the blade met
  by surface type for the world and for people, and how many of them sparked.
- **Metal stops the hands** (`hand_touch.txt`), and the sword: a second ray looks for what
  the first one goes through, things without the flag 0x2 (nor grass's 0x200 or water's
  0x4, nor people, horses or what anybody carries), and stops only at a hard material
  (stone, metal, ice, bamboo, wood, tile, rock). Not grass, cloth or unspecified surfaces.
  `touch:` and `swordtouch:` lines once a second say what it met, with its flags.
- New offline checks: `contact_sparks_selftest`, two bursts at once in `sparks_selftest`, and
  in `blade_touch_selftest` a fast swing 92 degrees into a wall, a push far into one, and a
  thing with one side.

### The bow after bouts 21 and 22 (not tested in the headset)

- **The grips take the bow with the sword out** (bout 22: the owner had the katana drawn,
  and every press of the left grip at the bow was dropped without a word). The left grip at
  the bow now takes it anyway and holds LT, and the game puts the sword away for the bow, as
  it does for its own LT. The mod's sword logic takes that as put away (stored), not as a
  sword to draw again: before, it pressed LB to draw it back for 0.8 s while the bow came
  up. The right grip at the quiver takes an arrow with the sword out too; the sword goes away
  when the left grip takes the bow. `bow_grips.txt`'s 8th number 0 brings back the old way.
- **No grip press is dropped silently**: a press within twice the reach that takes nothing is
  logged with its reason (out of reach, the scabbard first, the hand not tracked, nothing
  measured, the sword out) and buzzes twice in that hand.
- **The player's own LT no longer brings the bow out in the grips mode** while Jin's arms
  are posed (in menus and cutscenes it still passes): only the left grip at the bow does.
  `bow_grips.txt`'s 7th number 1 lets it through.
- The once-a-second `bow: reach:` line also gives the sword's state and the bow's draw.
- **The arrow's line runs along the index knuckles** (bout 21: "the bow shoots from a
  different ray; it should be lined up with the index knuckle"). The arrows were launched
  from the bow object (joint 639) along the line between the controllers' grip centres,
  smoothed, which came out 9 to 16 degrees from where Jin's drawn hands pointed the arrow.
  Now the line runs from Jin's drawn right index knuckle (joint 565, the nock) through his
  left one (joint 517, the arrow rest), as posed each image, and the arrow is moved on the
  image after its launch to start on that line at the left knuckle. `vr_bow.txt`'s 7th
  number: 0 the controllers (as before), 1 the knuckles, 2 that and the start (the default).
  Each shot logs both lines and the angle between them, and where the arrow really is and
  flies (`+0x120`, `+0x630`, `+0x640`, `+0x370`) on the next image and 120 ms later.
- **The bow's aiming reticle is hidden** while the bow is out (`vr_bow.txt`'s 8th number:
  0 shown, 1 the bow's, 2 also the general one, the default). It is the game's HUD map 17
  ("ReticleBow"; 16 is "Reticle"), closed with the game's own hide (`+0x6F9120`) whenever
  it is open; RE-NOTES.md "The HUD maps". Five signature targets added; all but the name
  function have a unique pattern (131 of 140 offsets now).
- `bow_grips_selftest` has 76 checks, `vr_bow_selftest` 93, and `native_draw_selftest` one
  more for the put-away.

### After bout 21: parries that slip

The player: a one-hand parry "can slip out still". In bouts 13 to 21, 23 attacks were left
to the game's guard (LB on the virtual pad) and 19 of them hit Jin anyway: 11 of 15 with
one hand, 8 of 8 with both. Not one was the sword leaving the hand: the 4 drops were a
menu, a death, a let-go picked up at once and the end of a bout.

- **A block is never cut short by another press** (`PadHold.h`, `ViGEmGamepad.cpp`): a new
  hold of LB replaced the old one, so a 150 ms parry press let go of a block held for
  another attacker, and a block that became a soft parry was let go 190 ms after the new
  press (3 of 3 such soft parries, in bouts 15, 17 and 21, lost health 587 to 1154 ms
  later). A shorter hold now never ends a longer one, and a soft parry made from a block
  goes on as the block. A perfect one still lets go, for the game's counter.
- **A hit is left to the game only while its LB can still guard it** (`BladeBlock.h`
  `PressCounts`, `BlockHit.cpp`): a block only while LB is down, a parry's short press for
  0.4 s after it. Otherwise the mod meets the hit itself, as before `game_parry.txt`. In
  bout 14 a block pressed 4095 ms before, its LB long let go, was left to the game and Jin
  lost 30. A press that is never used is now also cleared during a dodge or slow motion.
- **A "parry slip:" line in the log**, once for each guard, when Jin loses health or the
  sword leaves his hand within 1 s of the blade being set against an attack: the guard,
  one or both hands, LB for the game or met by the mod, the last hit that was not met
  and whether it was the same attacker, LB down or up and how long the mod still holds
  it, the attack's press and hit window, the last B, slow motion, the blade and recoil.
- **Not fixed: attacks the game will not let a block stop.** In bout 21 (13:01:59 and
  13:10:14, both one hand, LB held 829 to 1263 ms) the spearmen's weapons showed the
  game's blue glint just before the hit went through the held block. The mod cannot see
  the glint yet, so a one-hand guard (always a block) cannot stop those; the new line will
  show them as "LB down" slips.
- `block_selftest` checks the holds, `PressCounts` and the slip rule (36 of 36 pass).

### The view in the game's moves (after bout 21, not tested in the headset)

- **In the game's own moves the view stays on Jin's head** (`MoveView.h`): in finishers,
  counters, dash strikes and executions the eye is his newest root plus his head's place
  in his latest pose, each image, with the player's headset pose on top as always. Until
  now the head's place was smoothed over 0.25 s there too, as it is for walking, so the
  view trailed his head as the game threw his body about: in moves the `centre:` lines of
  bouts 19 to 21 had his drawn head 10 to 18 cm from the view and left there (outside
  moves auto-centre moves his body under the view instead), and in bout 19 the view
  drifted toward a stone lantern as he lunged about 3.4 m. It slides onto his head in 0.06 s at the start of a move and back to the
  smoothing in 0.35 s after its end, which goes on from where the view is, so nothing
  jumps. The view still turns only with the player. Both eyes of a stereo pair keep one
  view and one pose of Jin, as before.
- One `view:` line a move: how far the view was from his head at most, how far the old
  smoothing alone would have been, how far his newest root was from his pose's, and the
  images without Jin.
- `no_move_view.txt` smooths the view in moves as before. Outside moves nothing changes.

### The bow with the grips (first version, not tested in the headset)

- **The bow is taken and drawn with the grips, as the sword is** (the new default of
  `vr_bow.txt`; a 6th number of 0 brings back the triggers). The left grip where Jin carries
  the bow (the game's bow on his back, joint 5, or a spot behind the left shoulder, within
  30 cm of the wrist) takes it into the left hand: the mod holds LT, the game's way to bring
  it out, for as long as the grip is held. Letting go of the left grip anywhere puts it away.
  The right grip at the quiver (the game's quiver, type 13 in Jin's things, at his right hip,
  or a spot there, within 25 cm) takes an arrow; brought within 20 cm of the bow hand it is
  nocked, with a tick in the right hand; past 28 cm the mod holds RT (the game's draw), and
  60 cm is full. Letting go of the right grip shoots; before 28 cm it lets the arrow down,
  and no shot is made. The aim is the hands' line, through the arrow's launch, as before.
- While the bow is held neither grip reaches the game (LB, RB), nor does the player's right
  trigger, so nothing else can shoot. A grip pressed elsewhere is the game's, as before. The
  left grip near the scabbard is still the sword's. (After bout 22 the bow can also be
  taken with the sword in the right hand: see above.)
- **The arrow waits in the quiver**: until the right grip takes one, the arrow that the game
  gives the right hand while the bow is out (joint 637) is shown at the quiver.
- **The string follows the right hand**: the bow has its own skeleton, which is found as the
  skeleton job whose world matrix is on the bow, and its joints are logged once. The joint
  that the game's own draw moves the most is taken as the string's middle (from the first
  draw on), and while the right hand has a nocked arrow it is moved to the hand, at most
  70 cm from where it rests.
- `bow_grips.txt` (optional): "<quiver 0 hip / 1 shoulder / 2 none> <bow reach cm> <quiver
  reach cm> <string joint -1 off / 0 found / N> <max draw cm> <arrow in the quiver 0/1>".
  With no quiver, the right grip at the string nocks an arrow at once. The logic is in
  `BowGrips.h`, and `bow_grips_selftest` checks it (66 checks).
- **Not known yet:** whether the game's bow on joint 5 and its type 13 (taken for the
  quiver) are where the player reaches; whether the bow's skeleton job is found, and which of
  its joints is the string; whether a joint written there moves the string on screen; how
  the arrow looks in the quiver. Each has a log line (COMBAT-DESIGN.md §4).


### After bout 20

- **Arrows are swatted, not stopped by a blade in the way**: in bout 20 arrows were
  deflected by a blade moving only 270 to 316 cm/s ("too easy"). The blade must now swat
  the arrow, its tip at 900 cm/s or more where it meets its path (the fastest in the last
  0.3 s counts, as a ball meets the racket mid swing); 1500 cm/s or more is a perfect
  deflect. A blade only held in the way does nothing. `arrow_deflect.txt` takes the two
  bars as its 4th and 5th numbers. A missed arrow's log line gives the swat's speed.
- **Arrows no longer curve back to the cursor**: the launch along the hands worked (5
  arrows, 13 to 37 degrees from the game's aim), but the game steers an aimed arrow each
  frame toward its target until an arrival time it is given at launch. The launch now
  gives it an arrival already past, so it flies by its velocity, with its aim point moved
  onto the hands' line. The `ARROW` log line says "freed".
### Animals can be hit (first version, not tested in the headset)

Off unless `animal_hits.txt` is in the game folder, with `real_hits.txt`. Can be added or
removed while playing.

- **Real cuts and stabs hit animals as they hit enemies** (`AnimalKind.h`, `RealHit.cpp`):
  deer, boars, bears, wolves, dogs, foxes, monkeys, serows, oxen, horses that are not Jin's,
  and the other animals the game has. The game has no class for animals: they are
  characters like people, told apart by their archetype (+0x3E84) and the game's own flags
  for it (+0x180CE10, 0x2 for animals). The mod checks those flags at start, and uses
  animals only if they are as expected (RE-NOTES.md "Animals").
- The same swing rules as for enemies (a cut must be meant and long enough, the speed bars
  of `Swing.h`, nothing just after a guard), through the game's own hit, with damage by how
  hard the blade lands (as `Damage.h`, the same for every place: 15 at 10 m/s, 25 at 25 m/s
  and 37.5 at 50 m/s with the katana). No guard, finisher or execution for an animal.
- **Never Jin's own horse:** not the one he rides (+0xAE8), not the last one he rode, and
  not one that the game marks as the hero's (IS_HERO_HORSE, +0x41B0 of a horse).
- **While riding,** only the swing itself counts against an animal: the horse's speed does
  not make a blade that is held still a hit, and the run does not shorten the cut.
- Without `animal_hits.txt`, the blade now leaves animals alone; before, deer and wolves
  were probably hit as people.
- Log lines: `animal hit: ready`, `hit: animal Wolf (hostile) swing ...`, then `hit:
  animal Wolf ... went from 60.00 to 39.00 health`, and `real hit: none, Jin's own horse`.
  With `physical_blocks.txt`, a hit on Jin that comes from no weapon is logged (`animal
  attack: a Wolf ... hits Jin with no weapon`), to find out how the blade could meet bites.
  `animal_selftest` checks the logic (102 checks).
- **Not known yet:** whether the game takes health from horses; how animals' attacks reach
  Jin, so whether they can be blocked yet; birds are not characters and are not hit.

### Infinite arrows, for bow tests

Off unless `infinite_arrows.txt` is in the game folder. Not tried in the game yet.

- **Jin's arrows are not used up** while the file is there, and are spent again once it is
  removed (it can be added or removed while playing). All six kinds: the plain, fire, heavy,
  piercing, explosive and spirit arrows, so the half bow's and the longbow's. With `all` in
  the file, darts, kunai and bombs are not used up either. Pickups still add to them.
- The game keeps them with Jin's other craft items, and every change of a count goes
  through one of two setters, one for what Jin carries and one for what spilled over to his
  horse on Iki (RE-NOTES.md "Arrows, darts and bombs in the inventory"). The mod hooks both
  where the old count is read, and while the file is there a lower count of an arrow is not
  written. The horse's arrows going back to Jin are still let through. Where the shot
  itself spends the arrow was not found in the exe (most likely the game's scripts), so the
  first test shows whether it goes through them.
- The log has `bow: infinite arrows ON (...)` and `off`, and once a second at most a
  `bow: infinite arrows: kept ArrowNormal at 20 (the game set 19, reason ...)` line. The
  logic is in `InfiniteArrows.h` and `infinite_arrows_selftest` checks it (25 checks).

### The sword stops at solid things (first version, not tested in the headset)

- **The drawn katana stops at walls, rocks, trees and other solid things, as the hands do**
  (`physical_sword.txt` turns it on, and can be added or removed while playing). Six points
  along it (the pommel, the hand, the guard, two on the blade and the tip) each go from
  where they were last free to where the player has them, and a ray along the blade, and
  one half way through a fast move, find what is between them, such as a post. The sword
  moves as one piece and slides along what it meets. It turns round the hand as well as
  moving it: a touch near the tip mostly turns it, and a thrust into a wall holds the hand
  back. The right hand, and the left one on the hilt, are drawn where the stopped sword is
  held, the controller buzzes as for the hands, and the blade does not trail while it is
  held out of something.
- **What it goes through:** people, horses and other animals (cuts and stabs still land),
  what anybody carries (shields and weapons guard as before, `EnemyGuard.h`), grass and
  water, and anything without the flag that the hands use (0x2, which the one invisible
  wall that was measured did not have). It is off in the game's finishers and counters,
  climbs and rolls, while the sword is pulled to the hand, near the scabbard's mouth, and
  once Jin is dead.
- It lets go, and glides to the player's sword, when it is more than 60 cm or 69 degrees
  from it, or when the player's sword is round what stopped it. Let go inside something,
  it goes on through until the player's sword is out again.
- `physical_sword.txt` may hold `<turn length> <flags>` (default `30 0x2`): how readily it
  turns rather than moves (0 only moves it), and the flags of what stops it. The log has a
  `swordtouch:` line once a second while it touches: how far it is held off, why it let
  go, the rays and time it took, and the surfaces it met. The logic is in `BladeTouch.h`
  and `blade_touch_selftest` checks it (91 checks); the ray is `groundray::CastSolid`.
- **Not known yet:** whether the ground has flag 0x2 (if the log never shows a ground
  surface, try `30 0x3`), and how it looks without `anchors.txt`, when the game keeps its
  own grip of the sword.

### Arrow deflection

Off unless `arrow_deflect.txt` is in the game folder. Not tried in the game yet.

- **The real blade deflects arrows** (`ArrowDeflect.cpp`, `ArrowPath.h`). Arrows were not
  followed before, so deflecting one needed the game's own LB timing, which a real sword
  cannot hit. Now every arrow in flight is found in the game's update list, with its
  target, its arrival and its velocity (RE-NOTES.md "Arrows in flight": `CAmmo` and the
  four classes made from it). Nothing is hooked; the mod only reads them. One that the
  game steers at Jin lands when the game says. Any other counts if it flies at 15 m/s or
  more and passes within 1.2 m of his chest within 4 s.
- When the blade is within 30 cm of its path (from where it is to his chest), or the swing
  reaches the path within 0.2 s, or crossed it in the last 0.3 s, or the blade is held up
  across the line within 45 cm, in front of him, LB goes down on the virtual pad 0.2 s
  before it lands and stays down through the landing, and the game deflects it with its
  Deflect technique. A swing at it (the tip at 12 m/s or more, Jin's own move left out)
  presses 0.1 s before instead, for a perfect deflect, which sends it back; if LB was
  already down for a plain deflect, it lets go for 40 ms and presses again. Not in the
  game's slow motion, nor within 0.7 s of a dodge.
- The right controller ticks when LB goes down, and clashes 0.05 s after the arrow was to
  land, unless Jin lost health.
- `arrow_deflect.txt` can hold `<radius cm> <lead s> <perfect lead s>` (30, 0.2 and 0.1;
  10 to 80 cm, and 0 to 1 s).
- The log: `arrows: ready`, the first arrow of each class, `arrow: a CMissile at Jin from
  18.2 m, ... lands in 0.45 s (steered at him, ...)`, `parry: LB for an arrow ...`, then
  `parry: arrow from 18.2 m deflected` (`and sent back`) or `HIT Jin`, and for an arrow
  with no LB, how near the blade came. `arrow_selftest` (55 checks). 17 more offsets in
  `signature_targets.txt` (114 of 121 with a pattern).

### VR archery

Off unless `vr_bow.txt` is in the game folder.

- **Bout 17 (2026-12-02), the first test**: the draw worked (nocked at 14 cm, RT down at
  29 cm, full at 61 cm, loosed after 4.1 s), and the right stick turned the game's camera
  onto the hands' line (from 91 degrees off to 0.6 in 2.2 s, 38 degrees a second at full
  stick), which turned Jin's upper body. But the arrow went to the game's crosshair, the
  middle of the view the mod gives the game, where the head looks. And the bow showed where
  the game's own left hand was, although joint 639, which the bow hangs on while it is out
  (type 10 in his things; joint 5, his back, when put away), stayed 9 cm from his drawn hand.
- **Bout 19 (2026-12-02)**: the arrows still followed the head, the view shook while drawn,
  and the bow was not in the hand. The log showed why. The view was never turned: the image
  is shown on another thread (18080) than the one that poses the camera (33168), so the
  between-images idea is gone (`AimView`, `LookAlong` and `TurnRows` are removed). The
  stick did bring the game's camera onto the line (53 degrees off to 4), and is the likely
  cause of the shaking. The bow's object sat exactly on joint 639 (0.0 cm), but 639 was 25
  to 68 cm from the left hand.
- **The bow is in the left hand.** 639 was far from the hand because the sword's code put
  it where the scabbard is (`PlaceSword`, and `PullItems`), as it does when the game moves
  the scabbard to 639 for a draw. While the bow is out (Jin's thing of type 10 on joint
  639, read on each pose), 639 is the bow and 637 the arrow in the right hand (type 25), so
  that code now leaves both alone and `HoldProps` keeps them in the hands as the game holds
  them. Only the scabbard is still placed. vr_bow.txt's 5th number, 0, turns this off.
- **The arrows leave along the hands**, the Cyberpunk 2077 VR port's way: it finds the one
  place where the game makes a shot's ray from the camera and gives it the muzzle's. Here
  that is the arrow's launch, `+0x873070`, found from the arrow's class (constructor
  `+0xBA8780`, its speed and target setters `+0xBAC150` and `+0xBAC130`). For the player it
  reads the main view's final pose (`+0x140` forward, `+0x170` place) to turn the new arrow
  toward the view's middle, then asks the aim (`+0x8726F0`) for its velocity. Two mid
  hooks, installed only where the bytes are this build's: at `+0x873209` the turn gets the
  bow's line from the arrow itself, and at `+0x873335` the velocity gets the bow's line at
  the game's own speed (`LaunchVelocity`), so the arrow drops as a real one does. Only
  Jin's arrows, and only within 0.4 s of a drawn image (the game launches a few images after
  RT is let go). `bow: ARROW ... launched along the hands` gives both aims, the speed, where
  it left from and how far that is from the bow hand. Both offsets are in the signature
  table (102 of 107 unique).
- **The stick no longer turns the game's camera by default.** Modes: 0 the draw only, 1 the
  launch along the hands (the default), 2 that and the stick (Jin's upper body follows the
  aim, but the view may shake), 3 the stick only. `vr_bow_selftest`: 88 checks.
- **Earlier the same day**: the view's pose was turned onto the arrow's line between images
  (bout 19 showed that this never ran), the first number became a mode, and `bow: object`
  lines were added.

- **The hands draw the game's own bow** (`VrBow.h`). The left trigger raises it, as before
  (the game's LT). Then the right trigger, pressed with the right hand within 20 cm of the
  left, nocks; pulling back past 28 cm holds the game's RT, which draws; at 60 cm both hands
  click; letting go of the right trigger lets go of RT, and the game shoots. RT stays down
  for at least 0.18 s, so a quick shot still reaches the game. While the bow is up, the
  right trigger never reaches the game by itself, and a press far from the bow does nothing.
  Lowering the bow (LT) lets go of RT at once. The string's tension is felt in both
  controllers, and the release as a snap.
- **Aim along the hands, not the head**, the way VR mods aim in flat games (UEVR's
  two-handed aim, the Cyberpunk 2077 VR port's muzzle ray): the arrow is the line from the
  right hand through the left. While drawn, the right stick turns the game's camera until
  its middle looks through the point on that line 20 m ahead of the bow (the camera is
  behind Jin, so looking along the line itself would miss by its offset). The VR view does
  not follow the game's camera unless the player turns, so nothing moves for the player.
  The aim is smoothed as UEVR does (15 a second: 63% in 67 ms). The stick's push grows from
  0.22 (past the game's dead zone) to full at 12 degrees off, and stops within 0.4 degrees.
  If the camera turns the wrong way for 3 degrees (the game's invert setting), that axis
  stops until the next draw and the log says so. The player's own push on the right stick
  always wins.
- **Logged for the first test** (answered in bout 17, above): whether the game aims its
  arrows along its own camera or along the view the mod gives it. Four `bow:` lines a
  second while drawn give the arrow's line, the camera's aim, how far off it is, the stick,
  the view, the way Jin faces and the game's FOV; the turn speed of a full stick is logged
  after each shot. When the bow comes up and 1.5 s later, the log lists what Jin carries
  (type, joint, place), to find the bow's object and joint, so that it can be put in the
  left hand as the sword is put in the right. Until then, the arms follow the hands.
- `vr_bow.txt`: `<mode 0-3> <aim distance m> <full stick degrees> <invert pitch 0/1>
  <bow in hand 0/1>`, all optional (1, 20, 12, 0, 1; the mode is above; the distance and
  the stick numbers are for the stick). With it, the old draw-and-release scaffold
  (`bow: release ...`) is off.

### Riding camera and steering

- **One thing moves the view on the horse, as on foot.** The headset and the right stick
  turn it (`ViewHeading`), and Jin's head places it (`HeadAnchor`). The horse no longer
  turns it: the view turning with the horse (`ViewFollow`, `RideTarget`, tried in the
  last build) is gone. In the headset the view, the horse's steering and that follow
  pulled against each other, and the log showed the gap swinging from -81 to +135
  degrees, with the follow turning at its 90-degree limit just after getting on.
- **The left stick alone steers the horse** (`RideSteer.h`). The game reads the stick
  against the view, so looking around turned the horse. While riding, the stick is now
  turned by the gap between the drawn horse and the view first: forward is the horse's
  forward and a push to the side turns it, whichever way the player looks. Riding off
  after backing up aims from the heading the horse had when the push began.
  `horse_gaze_steer.txt` brings back steering by the view; reins are planned for the
  beta.
- **The horse goes straight when the stick does** (`RideAim` in `RideSteer.h`). In the
  headset a push straight ahead curved the horse round. The stick was turned by the
  horse's own heading, so its angle was a goal that moved with the horse: a push 15
  degrees off straight stayed 15 degrees ahead of it, and it turned on and on. The log
  showed a thumb that meant straight ahead held 10 to 19 degrees to the left for ten
  seconds, with the horse going round at about 80 degrees a second. Now:
  - A push holds a heading in the world: where the horse faced when the push began. The
    stick is sent toward that heading, so looking around and the horse's own turning
    do not move it, and drift is steered back (in a simulation with 10 degrees a second
    of drift, the horse stayed within 2 degrees).
  - Within 20 degrees of straight ahead the heading stays put. Past that it turns, in
    proportion to how far the push is to the side: none at 20 degrees, 32 degrees a
    second at 45, and 90 at a push fully to the side. It never runs more than 30 degrees
    ahead of the horse, and when the push comes back to straight it holds where the
    horse is then (within 5 degrees), so a turn does not overshoot.
  - Letting go for less than 0.3 s keeps the heading. Backing up (`HorseBack`) and a
    pull further back than 110 degrees steer from the horse as before.
  - `ride_steer.txt`: `<straight band> <turn rate> <lead>` (default `20 90 30`; a rate
    of `0` steers from the horse's own heading, as before). The log has a `ride: stick
    (x,y) sent as (x,y), horse heading, camera yaw` line once a second while riding,
    with the held heading and whether it is holding straight or turning.
- **Slopes and the gait** (`RideHeight` in `CameraMath.h`): the eye's height follows the
  horse's own root, which follows the ground, so hills come through at once. Only what
  the gait adds on top is smoothed, by a critically damped spring (0.2 s, no overshoot).
  In a simulated 25% slope at 10 m/s with a 5 cm bounce at 2.5 Hz, the eye stayed within
  2 cm of the height without the bounce. The horizon was already level: the game's
  pitch and roll never reach the view.
- **Jin's upper body follows that height** (`SeatLift` in `NativePosture.h`): joints
  7-590 are lifted or lowered by up to 6 cm, so the gait does not bounce his collar and
  shoulders up into the smoothed view. The hips and legs stay on the horse.
- **Armour near the eye is hidden in the saddle** (`NearCull.h`). Which joints carry the
  collar and shoulder armour is not known, so it goes by distance: any upper-body joint
  within 18 cm of the eye is shrunk where it is, and shows again past 21 cm. The chest,
  the arm bones and the hands never are; the head was already hidden. The log lists the
  hidden joints once a second, to find the armour's joints.
- `ride_camera.txt`: `<height time> <cull radius>` (default `0.2 18`; `0` turns either
  off). The log has a `ride: eye height smoothed by ...` line once a second.
- **Standing, Jin's body turns to the view sooner:** from 40 degrees away, not 50, still
  after half a second. `auto_center.txt`: `<foot start> <foot wait>` (default `40 0.5`).

### More enemies

Not tested in the game yet: both are off unless their file is in the game folder.

- **Crowds: up to 6 melee enemies attack at once** (fifth number of `more_attackers.txt`,
  6 without it, at most 16, 0 or 1 to only log). Bouts 17 to 19 had one attacker in every
  melee wave, and in bout 19 one enemy attacked for 14 s while the rest circled. A melee
  wave lets only its list attack and makes every other member wait, and the script's lists
  were one enemy long. Now a melee wave against Jin with fewer attackers gets the nearest
  others that the game's own chooser would pick from (its candidate search: melee kinds
  only, within about 10 m of the nearest), and so do the melee attackers of the script's
  arrow waves. The log has "melee wave N (the script's): A attack at once, G given and M
  added" for each, with the director, so the next bout shows how many directors fight.
- **Melee waves last longer** (sixth number, 2 without it, 1 to 5): a wave ends after a
  most number of attacks by all its attackers together, 3 to 12 by difficulty, which one
  attacker reached in about 3 s, and everyone then waited for the next. That most is
  multiplied, in the game's table, given back when the file is removed.
- `more_attackers_selftest` 96 checks (was 74), 3 new signature targets, and "The melee
  wave, and why surrounded enemies wait" in `docs/RE-NOTES.md`.
- **Archers no longer take the melee attack slots** (fourth number of
  `more_attackers.txt`, on unless it is 0). The game chooses the next melee attackers by
  a rule that depends on the wave now running: after a melee wave it prefers groups of 4
  and new faces, after an arrow wave one attacker, often the same one again. The mixed
  waves are arrow waves, so bout 13 ("20 4 1") had one melee attacker in every wave, and a
  big budget made that worse, not better (every group is then equally far from it, and the
  size alone decides). Now an arrow wave counts as a melee wave for that choice (one byte
  of the game's rule table, given back when the file is removed), and the script's own
  arrow waves without melee attackers get the ones the game's melee chooser picks, so the
  rest no longer stand and wait while the archers shoot. The log has "archers not counted"
  at start and "archer wave N: A archer(s) shoot and M melee attack too" for each.
- **Twice as many enemies again in the open world** (`more_enemies.txt`, now
  "<how often> <how many> <groups>", 8, 4 and 2 without them): pools wait an eighth as
  long, but at least half a second (was a quarter and a second), the pawn counts at which
  spawning stops are four times the game's (was twice), and each pool may keep twice as
  many groups alive at once. The bouts showed the pawn count stuck at 42 to 46 with full
  pools ("2 of 2 live") while the thresholds were 60 and 80: the pools' own counts were the
  likely cap. That count is raised as the game makes a pool, before it makes the pool's
  slots for it, so only pools made while the file is there are bigger (`MoreEnemies.h`).
- `more_attackers_selftest` 74 checks (was 50), 5 new signature targets, and "Archers in
  the melee slots" and the systemic manager's states in `docs/RE-NOTES.md`.

- **More enemies attack at once (`more_attackers.txt`)**: "<melee> <archers> <together>",
  each optional, 3, 2 and 1 without them. The game's melee budget against the player is
  raised by the first number (5 to 9 becomes 8 to 12, so three or four swordsmen attack
  together), the most archers that shoot at once by the second (1.5 to 5 becomes 3.5 to 7,
  still no more than the archers in range), and the rule that lets only one archer shoot at
  the player with a settings option is skipped. With the third number not 0, the script's
  melee waves become the game's own arrow wave with the same melee attackers, so archers
  shoot while they attack (`MoreAttackers.h`). The tables are written with `VirtualProtect`
  and given back when the file is removed. Nothing is changed where the game's code or
  tables are not exactly as expected.
- **More enemies in the open world (`more_enemies.txt`)**: "<how often> <how many>", 4 and
  2 without them. The systemic manager's pools (wandering groups and ambushes) wait a
  quarter as long before they spawn again, and the pawn counts at which it stops spawning
  and starts taking idle groups away are doubled. Both are changed in registers as the game
  uses them, so there is nothing to give back (`MoreEnemies.h`).
- `more_attackers_selftest` (50 checks), 14 new signature targets (12 with a unique
  pattern), and "Enemies who attack" and "Open-world spawns" in `docs/RE-NOTES.md`.

### Guards and parries

- **Enemies' shields and drawn weapons stop the player's swings** (`EnemyGuard.h`).
- **The game's own block, soft parry and perfect parry, from the real blade**
  (`game_parry.txt`). When the blade is set to meet an attack, the mod presses LB on the
  virtual pad, and the game does the rest: the enemy's reaction, slow motion, sounds and
  its count of blocks. The game judges a parry by when LB goes down, so a block presses
  about 1.2 s ahead and holds it, and a parry lets go for 40 ms and presses again at the
  parry's moment (`parry_timing.txt`).
- What the blade makes of an attack: held still, a block; a two-handed swing up into it
  (the tip round the hilt at 12 m/s, `parry_swing.txt`), a soft parry; a hard one (24 m/s)
  that turns the wrist 45 degrees, at most 35 degrees from a right angle, a perfect parry.
  Pushing or thrusting the blade does not count as a swing, one hand is always a block, and
  both hands means the real left hand on the hilt (within 12 cm), not only its grip.
- After any guard, Jin's blade does not hit for 0.6 s, so a parry does not also cut the
  enemy down.
- **Stabs land**: 15 cm of reach with the hand moving 11 cm and 7 cm of blade in. The
  reach no longer starts again when the hand wobbles for one image.
- Sparks are white with an almost white glow, and about 15% bigger.
- With the game's parry, the left grip no longer presses LB while the sword is drawn, so
  one hand cannot get the game's parry.
- A spear or halberd guards only within 80 cm of where it is held, not its whole length.
- The 0.6 s without hits starts only when a guard lands (a parry, a met attack, or a block
  whose hit comes), not when the block is pressed ahead.
- **Counters after a perfect parry (a framework, `finishers.txt`)**: in the slow motion
  after a perfect parry that the blade made, a swing at the enemy presses X, and the game
  does its own dash strike. The game has Jin's body, eased in and out, until the strike is
  over (`NativeFinisher.h`), and the view stays in his head. If it has not landed within
  0.3 s, the swing's own hit is made. Other swings hit as before; killing swings no longer
  slow motion can be read. A swing also presses X for the game's finisher when the
  game's own attack, with the weapon's plain damage, would kill: the game plays its
  finisher only then. If that has not landed within 0.9 s (0.8 s for the counter), the
  swing's own hit is made and the player has Jin back.
  While the game has Jin for its finisher or counter, the blade presses no LB: a guard
  then turned the game's attack into a block. In the counter's slow motion, the enemy's
  weapon and shield do not stop the swing.
  In a finisher or counter the hands go where the game's move takes them, but keep half
  of the player's wrist turn, and the blade follows the hand (`FinisherGate::turn`).
- **The game's own slow motion decides counters (`SlowMotion.h`)**: the game's time scale
  (`+0x1489E00`) is 0.1 for about 1 s after a real perfect parry or perfect dodge. A swing
  in it, if it began within 0.4 s of an LB or B press, presses X for the game's counter or
  dash strike, once; enemies' weapons and shields do not stop swings in any slow motion.
  A killing swing elsewhere still presses X for the game's finisher, and its own hit is
  made if that has not landed in 0.45 s. The mod's own grade of a parry is no longer
  trusted for this. The log shows the time scale as it changes.
- **Spears in parries**: an enemy weapon meets the blade along its whole length, from its
  box, not only the first 100 cm, so a spear's point is seen coming.
- **No finisher X on an enemy who guards**: in bout 16 only the first finisher and counter
  played; 7 of 9 X presses for a kill hit nothing in 450 ms, and the recording showed why
  for one: a shield bearer at 1.5 health blocked X twice with sparks, and the hit made
  after each, while Jin swung at him. A kill is the player's own hit if the enemy's guard
  stopped a swing in the last 1.5 s, or X missed him in the last 4 s. Also if his weapon was
  held across the blade within 60 cm in the last 0.5 s: in bout 17 a katana 37 cm from
  the blade blocked X with sparks.
- **Shorter cuts while running**: a cut needs its tip to sweep 120 cm against Jin's body,
  6 cm less for each 100 cm/s he runs, down to 80: in bout 18 a cut while sprinting at
  550 cm/s swept 111 cm and was taken for a flick.
- **Cuts while running**: a hit is judged by how fast the blade goes through the world,
  with Jin's own run, when that is more than the swing alone: at a sprint a 500 cm/s
  swing meets the enemy at about 1,100 cm/s, but was no hit.
- **Easier veering on the horse**: a push 10 degrees off straight turns it (was 20), and
  a push fully to the side turns 120 degrees a second (was 90).
- **The game's finishers and counters play to their end**: Jin was handed back 0.4 s
  after the kill, in the middle of the game's animation. The finisher now holds 1.6 s
  after it lands, the counter 1.2 s and the dash strike 1.0 s, and the game has 90% of
  the turn of the hands and blade.
- **No hit in the middle of a parry**: a cut within 0.7 s of a guard (LB or B) is no hit,
  unless it is the game's counter: a parry and a cut at once killed enemies mid-parry.
  Otherwise a cut lands from 550 cm/s.
- **Stronger recoil**: 30 degrees and 12 cm for a sword's block with one hand (was 18 and
  6), up to 45 degrees and 25 cm; both hands take a quarter of it; back in 0.4 s.
- **The dodge's dash strike plays out**: it lands about 0.85 s after X, but the mod
  gave the game only 0.8 s, then took Jin back and made the player's own hit as he
  struck. The game's own moves are now one class (GameMove.h: finisher, counter, dash
  strike, and a standoff strike for later), each with its own timing; the dash gets
  1.3 s to land and no pull, as it moves Jin by itself. No LB is pressed for the player
  within 0.7 s of their B, or in the game's slow motion.
- **Spear and naginata thrusts are guarded in time**: a thrust comes along its own line,
  so the distance between that line and the blade hardly changes: the mod never saw it
  coming, and pressed LB only once the game's hit window was open, or 0.9 s early for a
  block let go before it landed. A pole's attack is now timed by how fast its point nears
  the player's blade, for blocks, soft and perfect parries alike.
- **A stab into a broken guard is the game's execution (`finishers.txt`)**: an enemy whose
  block points the game has taken to 0 (person `+0x1980`, of `+0x197C`, `Broken.h`) is
  broken. A real thrust into him presses X and hands Jin to the game, with the finisher's
  blend, pull and 30% of the hands' turn, whatever his health (GameMove.h: `Execution`).
  It gets 0.55 s to land, against the 250 to 262 ms that every logged finisher took, and
  0.7 s after; if it has not landed, the stab's own hit is made. A broken enemy's weapon
  and shield no longer stop swings. The log says "a stab into a broken enemy" with his
  block points, and each landing now gives the health left. Real swings do no block damage
  yet, so for now only the game's own heavy attacks break a guard; one break was recorded
  (`03C00141`, -62.5 of 50).
- `record_states.txt` logs each change of the last enemy's block points, and when his
  guard is broken and no longer broken; `hit_log.txt` lines end with the target's block
  points.
- **Swings wear a guard down and break it (`guard_break.txt`)**: in bout 17 no guard ever
  broke, as real hits do no block damage and the player cannot press the game's heavy
  attack. Now a swing that an enemy's own shield or weapon stops makes the game's hit
  with no health damage and block damage (hit `+0x98`, set with `+0x858F70` on the
  request, as the game's own callers do), as the game's blocked attacks do: 10 at
  1,000 cm/s or slower, up to 35 at 4,000 cm/s, 1.5 times for a stab and 1.25 times with
  both hands (`Broken.h`). Two hard cuts break a 37.5 guard, four a 100 one. A touch
  that would not have been a meant hit wears nothing. When the block damage reaches what
  is left, the game's damage step takes its own guard-break branch (`+0x8549C7`), so
  his stagger should be the game's; once broken, his guard stops nothing and a stab is
  the execution. The log says "guard: swing N at X: D block damage", then "wore his
  guard from A to B of M" and "his guard is BROKEN", or that the game took none.
  `HitBlockAmount` is in the signatures.
- **A stab ends a downed enemy's suffering** (`finishers.txt`): an enemy who lies with no
  health but is not dead yet (his life state `+0x3DFC` is 2) took no real hits ("no
  health", bout 21). A stab into him now presses X for the game's own end-suffering move,
  as the execution does, and holds the game's animation to its end; it has landed when he
  is dead (state 3). A cut does nothing to him. The log says `finisher: swing N a stab into
  a suffering enemy: X for the game's end-suffering on ...`, then `landed` and `END`.
- **Every guard breaks in about three hard cuts** (`guard_break.txt`): wear is now a share
  of the most block points he has (14% for a slow blow to 35% for a hard one, a stab or
  both hands 1.25 times each), and less than a tenth left breaks it. Guards on Hard are 50,
  75 and 175 (bout 20). With `hit_log.txt` the log now shows a hit's status entries
  (`status N of M: type T until E`) and its pair move, to tell the mod's guard break from
  the game's.
- **A worn guard no longer plays a hit reaction** (`guard_break.txt`, bout 19: a 0-health
  hit with 35 block damage made a shield bearer flinch as if hit). A swing his guard stops
  now sets his block points through the game's own setter (`+0x69DF00`, `SetBlockPoints` in
  the signatures), with no hit. Only the swing that leaves less than 5 is a hit, with block
  damage of at least what is left, for the game's own guard-break branch. Wear is now 10 to
  25 (a stab 1.25 times), so two hard cuts break a 37.5 guard and four a 100 one.
  `record_states.txt` also logs his active weapon's move and his pair move as they change,
  to find his guard.
- **A guard stops only what comes from in front of him**: an enemy's shield or weapon
  stops a swing, and counts as guarding against the finisher's X, only when the blade's
  hilt is within 100 degrees of where he faces (the first row of his matrix, `+0x150`,
  which faced Jin within 30 degrees in 76% of 4,762 recorded moments). The log says when
  one does not. The game's own "he guards" state was looked for and not found: no byte or
  number in his first 0x2000 bytes told 20 X presses the game blocked from 248 moments it
  did not (his attacks on Jin, and finishers that landed). So `record_states.txt` now
  records 0x4000 bytes of him (the header's size says so), and logs when his drawn
  weapon's attack starts and ends.
- **More of the game's move in its finishers and counters**: the player keeps 30% of the
  turn of the hands and blade, not 50%.
- **Hits the player did not mean**: a cut needs 850 cm/s where it meets, and 1,500 cm/s
  within 0.5 s of a guard (not in a counter); thrusts keep the old 250. Slow hits had come
  from a long swing slowing through a second enemy and from raising the blade to guard.
- **Damage by how hard and where (`damage_by_hit.txt`)**: Jin does a weapon's own damage
  with real swings, 0.6 to 1.5 times it by the blade's speed (10 to 50 m/s), twice to
  the head and three quarters to the legs (`Damage.h`). Each landed hit is kept
  (`realhit::LastHits`) for a later dismemberment system.
- **His pace in a fight (`combat_pace.txt`)**: the game's combat stance walks Jin at
  about 1.5 m/s. While its combat flag (Jin `+0x5AC` bit `0x20`) is set and he is on foot,
  his own slow steps are made longer, up to 4.5 m/s with the stick all the way, eased in
  and out. Runs, dodges and lunges are left alone (`CombatPace.h`).
  In two of the six logged sessions with fights, it never took hold (130 to 210 cm/s with
  the stick all the way, and no stretch over 1.25), and in the others it kept dropping
  back to nothing: the game's speed was judged from one frame, and single frames of 0 to
  19 or 305 to 471 cm/s each set the stretch back to 1. The speed is now judged over about
  0.1 s; a single step that is much longer than his speed so far (a dodge's start) is
  only left as it is, and a second update in one frame counts as part of that frame.
  An enemy within 15 m who attacked, or whom Jin hit, in the last 8 s also counts as a
  fight where the game's flag is not set. The log has a `pace:` line once a second while
  he is walked on foot: updates (and second ones in a frame), the flag's byte, the enemy
  fallback, the stick, the game's own speed, how much of it was stretched, and the result.
- **Finishers pull the two together**: in a finisher, Jin and the enemy float toward each
  other until they are 110 cm apart, through the hook that moves Jin (`RoomMove.cpp`). If
  the enemy does not go through that hook, Jin goes all the way. `first_person_cameras.txt`
  keeps other camera owners in his head too.
- `hit_log.txt`: a diagnostic that logs every hit with its flags and amounts.
  `record_states.txt` records Jin and the last enemy he fought 20 times a second.
- **Recoil by the weapon (`recoil.txt`, `Recoil.h`)**: when the blade blocks or parries,
  it and the right hand are pushed the way the enemy's weapon moved where they met, and
  come back to the player's hand on a critically damped spring: the most at about 0.05 s,
  back within 5% in 0.3 s. A sword's block with one hand turns the blade 18 degrees, as
  before, and moves the hand 6 cm. A pole pushes 1.25 times as hard, a shield 1.35 times
  and a brute's mace or axe 1.7 times; an attack at 800 cm/s counts as 1, from 0.75 to 1.5
  times by its speed. A soft parry is two thirds of a block and a perfect parry 5/18, and
  they come back in 0.85 and 0.6 of the time; both hands take 40% of it. Met near the tip
  the blade turns more and the hand moves less, near the hilt the other way. Never more
  than 25 degrees and 12 cm, however many pushes come together. The left hand holds the
  blade, so it goes along. `recoil.txt` can hold `<strength> <return seconds>` (1 and 0.3,
  from 0 to 3 and 0.15 to 0.6 s).
  It comes from the mod's own blocks, from an enemy's weapon or shield that stops a swing,
  and from the game's guards with LB (`game_parry.txt`): a block when the game makes its
  blocked hit on Jin (flags `03800000`, no damage, now watched without `hit_log.txt`), a
  parry when the blades touch (20 cm) or 0.05 s after they were to meet, unless Jin lost
  health. Not while the game has his arms, nor in a finisher or counter. The clash in the
  controllers is as strong as the weapon (up to 1.6 times, `Clash.h Scaled`), and for the
  game's guards it comes when they land, not when LB goes down. Without the file, only the
  blade turns, as before. `recoil_selftest` (99 checks).

### Signatures and pointer chains

- **A byte signature for 82 of the 85 game offsets the mod uses or names**
  (`src/core/Signatures.h`, `docs/SIGNATURES.md`), made from the exe by
  `tools/make_signatures.py`. They find the same code and data again after a game update
  moves it. The mod still uses its fixed offsets: nothing changes in the game yet. The
  three without one are tables of names that no code reaches directly.
- `src/core/SigScan.h`: a scanner for them that the mod can use later, and
  `signatures_selftest` (29 self-tests): every signature matches exactly once in the
  pinned exe and gives back its offset (628 checks). It also checks that each offset is
  still written in the file that uses it. Four deliberate mistakes were all caught.
- `docs/POINTER-CHAINS.md`: from the main view to Jin, his horse, what he carries, the
  camera, enemies and the globals, with how each is known.
- **The camera's owners:** only 11 places in the game call `View::SetPose`, and 7 call
  `View::SetFov`. Four owners were known; the cutscene camera is probably one of six
  unknown ones near the cutscene FOV code. All seven GoTFix patterns (including the
  cutscene FOV, letterbox and movie player) match exactly once on this build.
- **Fix:** `EnemyScan.cpp` listed three pawn vtables 0x10 past the ones their
  constructors store, so those types could never match. Untested on live actors.

### README controls

- A **Controls** section after the timeline: the controller table (also in
  `docs/STATUS.md`).

### Launcher, uninstaller and dev releases

- **The launcher, `TsushimaVR.exe`.** It finds the game through Steam, and shows whether
  the game version is supported and whether the mod, the ASI loader, ViGEmBus, the Visual
  C++ runtime and an OpenXR runtime are there. It chooses VR or flat, the headset's
  OpenXR runtime, and the game's graphics settings for each: display mode, resolution,
  upscaling (DLSS, FSR or XeSS), anti-aliasing, quality, V-Sync and frame generation. In
  VR, dynamic resolution, frame generation and V-Sync are always off. It changes every
  setting of the mod that has a file, with advanced ones hidden, and has **Use the tested
  settings** and **Defaults**. It then starts the game through Steam. It keeps the
  player's own graphics settings the first time it changes them, and can put them back.
- **Flat mode** (`flat_mode.txt`): the mod does nothing at all, and the game is played
  flat. Checked in the game: the log ends after the mod is loaded.
- **A choice of OpenXR runtime** (`xr_runtime.txt`): the mod uses that runtime instead of
  Windows' active one. Checked in the game: with SteamVR's, SteamVR started, although
  Virtual Desktop is Windows' active runtime. A file with no runtime that exists is
  ignored.
- **An uninstaller** (`TsushimaVR-uninstall.bat` and `.ps1`, and **Uninstall...** in the
  launcher). It puts back the player's own graphics settings, removes only the mod's
  files, and removes the ASI loader unless another `.asi` mod is left. Tested with a
  copy of the game folder's files and of the graphics settings.
- **The dev release pipeline** (`tools/dev_release.ps1`, see `docs/RELEASE.md`): after a
  merge into `main`, it builds it from a clean copy, runs every self-test, and packages
  the zip that a player gets, with the pinned ASI loader and the tested settings. It can
  install that zip as a new player would, and put the development setup back.
- **Off on other game versions:** on a game that is not the supported build, the mod
  does nothing at all, as in flat mode. Before, VR, the controllers and the scan for
  enemies still started there. `unsupported_build.txt` brings back the old behaviour, for
  developers who check a new build.
- **Install steps for players** (`docs/INSTALL.md`, in the zip as `TsushimaVR-INSTALL.md`).
- `launcher_selftest`: 28 self-tests now. It also checks that the mod reads every
  setting that the launcher writes, and that the uninstall script removes it.

### README

- **Condensed to the clips and a timeline to the open alpha** (520 lines to 99). All five
  GIFs stay, with shorter captions. What works, the known limits, the controls, the
  settings, the roadmap, the requirements and the vision moved word for word to
  `docs/STATUS.md`; installing for development, the scripts and the repository's layout to
  `CONTRIBUTING.md`.
- **The night of 2026-12-01:** 41 working hours, and the launcher, the uninstaller and dev
  releases in the progress table.
- **Up to date with the code at the end of 2026-12-01:** what was there when the day's goal
  started, what is there now, and 40 working hours in all. The combat clips' captions, the
  status, the known limits and the roadmap now include physical combat.
- **New alpha criteria** for Friday, 2026-12-04, in place of those of 2026-11-21. The training guide says
  that it cannot be completed without the old sword prototype.
- **Clips of physical combat** (`assets/combat.gif`), of blocks with sparks
  (`assets/sparks.gif`), and of Jin dropping the katana when he dies (`assets/death.gif`).
- **Steadier GIFs,** made again from their original recordings. The window shows the left
  and the right eye in turn. Some frames were from the wrong eye, and some were picked at
  the wrong time. In the same measurement, near things in the sword GIF shake sideways by
  1.35 px, and no longer by 6.31.
- **The first gameplay GIF is gone.** Its recording had too few frames to fix it.
- **A GIF of the latest work** (`assets/progress.gif`): a two-handed draw, both hands on the
  hilt, putting the sword away, real steps, a hand on a wall, and riding. The newest GIF
  now comes first. The README also has the time of the next update, and the total
  working hours.

### Grab anchors

- **The right hand on the hilt** (`anchors.txt` turns it on, and can be added or removed
  while playing): when the player grabs the hilt in the scabbard, Jin's drawn hand glides
  into the game's own grip, with its place and angle. The grip comes from a recording of the
  game's pose before any edit.
  - The hand can be anywhere from the game's place down to the bottom of the hilt, and
    stays there once the sword is drawn. A pick up within 45 cm keeps its place along the
    hilt too, and a longer force pull uses the game's.
  - The logic is in `HiltAnchor.h`, and `hilt_anchor_selftest` checks it.
- **A steadier sword:** with the anchor on, the sword always has the same grip in the drawn
  hand. The game moves it in the hand as part of its animations, and the mod used to copy
  that. The weight turns the blade where the fingers hold it.
- **The sword stays in the hand in a draw:** the drawn hand stays on the hilt until the blade
  is out, and then they go to the player's hand together.
- **Steady two-handed draws** (with `anchors.txt`): a held scabbard turns toward the right
  hand in a draw, up to 35 degrees, as on the hip. Its line came only from the left hand's
  angle: in a simulation, turning that 10 degrees each way moved the drawn right hand
  18.8 cm, and now 0.2 cm.
- **A sword that is partly put back can be pulled out again,** 15 cm or more, once it is as far
  out as a draw needs. It used to need 94 cm, and only along the scabbard.
- **No put-away by the game's timer:** it stays held off for as long as the sword is put
  back by hand. The game still has it drawn then, and would put it away again, with its
  sound. Giving the timer back after 3 s only made that later.
- **The left hand on the hilt, for two hands** (with `anchors.txt`): with the sword in the
  right hand, LG within 20 cm of its place on the hilt takes it. The drawn left hand glides
  into the game's own grip, below the right hand, or above it when that is far enough down.
  - The grip is for the hilt or the scabbard, whichever is nearer. The drawn hand lets go
    with LG, without the sword, or when the player's hand is more than 40 cm away.
  - Only the right hand moves the sword. The left arm is posed after the sword's last
    change, so the hand goes with its weight as well.
  - Its grip turns around the hilt with the player's hand, and keeps its tilt. From one
    side only, the wrist had to bend too far.
  - LG still makes the game block there. `kPhysicalBlocks` turns that off, and is off
    itself until there are physical blocks and parries.
- **A lighter blade:** 30% less weight, and 40% less again with both hands on the hilt. A
  weight setting of 1 is the new normal.
- **The left hand on the scabbard** (with `anchors.txt`): the drawn hand glides into the
  game's own grip, and goes with the scabbard as that turns in a draw. Both then glide to
  the player's hand, wherever the scabbard was grabbed, with the sword in it or not.
  - They wait while the right hand holds the hilt. In a simulation, gliding then took a
    pull from 20 cm to 49, and 52 frees the blade.
  - The glide alone cannot take the scabbard far enough from the hip to drop it.
  - A scabbard that is picked up is always in that grip, and not in one from before.
- **Some weight for a held scabbard** (with `anchors.txt`), and more with the sword in it.
  There is none in a draw or near the mouth. It eases toward the hand and cannot swing
  past it, as that looked like a spring.
- **A death or a load gives dropped things back,** as a fast travel does. Before, the sword
  could be shown in a scabbard that was far away. Harder difficulties may make the player
  find them later.
- **The scabbard is centred in the palm:** it is 2.4 cm deeper than in the game's grip. It
  crosses the hand as far along the fingers as the sword does in the same hand.
- **The fingers close on the hilt and the scabbard,** but only through these anchors. They
  have the bends that were recorded in the game, and change over 0.15 s. The left thumb's
  base is turned too, as bends alone left its tip up to 3.5 cm off.
- **The left thumb on the scabbard** is wrapped round it, ready when the player's thumb rests
  on the left stick, and flat as it pushes the guard up with a click. It goes with the
  guard. Its poses were searched for, so that none of them is in the scabbard.
- **A raised hilt can be pushed back down** with the right hand, after the first 2 cm. All the
  way in, the thumb lets go, and the shorter pull is over.
- **A stick click only raises a sword that is in the scabbard.** One with the sword out used
  to stop it 8 cm before it was in again, also without `anchors.txt`.
- **Known problem:** on the development setup, the ready pose does not appear, as it is only for
  a touch of the left stick, and that is never reported there. The right stick's is. It is
  the same in SteamVR's controller test, without the mod.

### Open hands

- **Jin's empty hands are open and relaxed** (`open_hand.txt` turns it on, and can be added
  or removed while playing), whatever the game's animation does. Each joint has its own
  bend, which changes over 0.15 s. How far the fingers are spread stays the game's.
- Without `anchors.txt`, a hand that holds the hilt or the scabbard keeps the game's pose.
  Both do on the horse, with the bow, and while the game has his arms. The player wants the
  horse to wait for rein physics.
- **The fingers of open, empty hands react** to surfaces, the other hand, the hilt and the
  scabbard (`fingers.txt`, with `open_hand.txt`). They keep to one direction. Only 3 cm
  round each place that a ray hits counts, and not an endless plane. Each finger also looks
  ahead of its tip. They no longer close on things: only the anchors do that.
  - From 10 cm before the hand would stop at a surface, they go to the shape that they need
    there. At the other hand, the hilt and the scabbard, they start 2 cm away.
  - They can bend back past straight, by up to 30 degrees at the knuckle and 12 at the tip.
    The last joint is ahead of the rest, and starts from 20 cm.

### Palm and body collisions

- **Empty hands stop at Jin himself** (`self_touch.txt` turns it on, and can be added or
  removed while playing): his torso, head and legs, his other arm and palm, the hilt and the
  scabbard. The game's rays leave these out, so the mod uses simple capsules. Their sizes
  are estimates. A hand goes toward the player's in steps of 0.8 cm at most, so it slides
  round things. It is let go only after 35 cm. It was also let go once the player's hand was
  free for 0.25 s, which let it through anything thin in about 0.3 s.
- Grabbing still uses the player's own hands. A hand on its way to an anchor is not stopped,
  and nor are hands on the horse or with the bow.
- **Palms have a width** at walls and other surfaces (`hand_touch.txt`): both edges stop too.
- **Touches have haptic feedback** (`no_touch_haptics.txt` turns it off). It starts gently
  near something, and gets stronger up to the touch and then with the push. Other pulses,
  such as the sword's, go first.
- **Fingers react sooner and further:** whole fingers get ready from 20 cm away and not 10,
  and the knuckles bend back up to 60 degrees and not 30.
- `self_touch_selftest` checks the hands and how strong the buzz is.
- The buzz starts from 2 cm away and not 5. It is 0.1 at the touch, and needs 40 cm of push to
  be as strong as it gets (0.8).
- **Swings do not press attack any more.** An old prototype did that when the controller
  crossed a fixed place in front of the player, with no enemy there. The game's buttons
  still attack.
- **The dot in the middle of the view is gone.** It was drawn while the debug overlay was off.

### Real hits with the katana

- **Real swings of the katana damage enemies** (`real_hits.txt` turns it on, and can be added
  or removed while playing). The mod casts rays where the drawn blade moved, and asks the
  game's own damage system for a hit. The game works out the damage, and it can kill.
- A swing starts at 300 cm/s at the tip and ends below 120, and the blade has to move at
  250 where it hits, so that a light touch does nothing. These are in Jin's own space, so running into someone is not a swing. Each
  swing can hit each enemy once. A hit gives the right controller a strong pulse.
- For hits, the blade reaches 90 cm past its tip and 20 cm to each side. The drawn one
  stays the same. Nothing but people may be between the hilt and the hit.
- The mod finds Jin's katana in the list of his things, so no button attack is needed, also
  after a death. If it is not there, it uses the weapon of his last button attack. It only
  hits people on foot who
  are alive, only if the game allows it, and not during a button attack. It checks the bytes
  of all 16 game functions first. If a call fails, it stays off until a restart.
- In the first headset test, all 11 hits worked. The 9 with a health reading before and after did 25 or
  35 damage, and one enemy was killed with real swings only.
- `swing_selftest` checks what counts as a swing. No self-test covers the calls into the game.
- The speed that the game gets is 1287 cm/s at most, as in its own hits that were recorded.
  The stagger felt good with it, but it is not proven to be the reason.
- When Jin has no health left, his swings hit nobody, and his right hand lets go of the
  katana (confirmed in the headset).
- A move within 45 degrees of the blade's line is a thrust. It needs 90 cm forward, and 45 cm
  of the drawn blade past the hit. Pulling it out never counts.
- A cut needs 120 cm of movement at the tip and 30 cm at the hand, in a straight line. A turn
  of more than 90 degrees starts a new stroke, and the same enemy cannot be hit again for
  0.4 s. So shaking does not add up. A blade that meets an attack does not hit
  the attacker for 0.4 s, or during the attack while the blades are near each other.
- In the headset, pokes and shaking do not hit any more, and real swings do ("Swings are
  right").
- **Known problems:** hits go through shields, and the blade goes through the
  surroundings. How fast a swing is does not change the damage. See below for blocks.

### Physical blocks

- `physical_blocks.txt` (off by default) finds where the real blade meets an enemy's attack,
  within 60 cm in the last 0.25 s. From a right angle between the player's blade and the way
  the enemy's moves there (or the two blades, below 100 cm/s), up to 10 degrees
  is a perfect parry with both hands, up to 25 a soft one, and up to 45 a block. With one
  hand, the best is a soft parry. Each has its own pulse. The left hand never steers the
  blade, and on the hilt it is not the game's block while this is on.
- `block_selftest` checks these rules, and how far apart the blades are.
- At first, the mod gave these attacks to the game as hits of kind 1. That does not block
  them: of 11, 9 did 10 damage and 2 did 5. The 7 that it left alone did 5. Then it
  skipped the game's sword hit, but physics contacts ask for the same hit. Both ask in one
  place, so that is where the mod now leaves the attack out, and for 0.2 s after that.
- In the headset, the 6 attacks that it met cost no health, and the 7 others did.
- In a recorded fight, it met 15 of 18 attacks, and none of the 15 cost health. The other 3
  did. At first, it used the angle between the two blades, and missed more good blocks.
- **Sparks and a push** (`no_block_effects.txt` turns both off). A block makes a flash and 48
  sparks where the blades meet, bigger for a better block. The attack pushes the drawn blade
  by 18 degrees for a block, 12 for a soft parry and 5 for a perfect one, or 0.6 of that with
  both hands. It comes back round the grip. Real hits and blocks use the blade from
  before the push, so it is no swing. In the headset, both feel great.
- If the angle is wrong where the blades are nearest, but was right in the 0.25 s before, it
  is a block, and never a parry. On an older recording, that meets 17 of 20 attacks, and
  not 16.
- `sparks_selftest` checks where the sparks go, and draws them on Windows' software device.
- **A clash in the controllers** instead of one pulse: a hard hit, and then a ring that beats
  and fades. A block is short and dull, and a perfect parry rings for up to 0.6 s. A left hand
  on the hilt feels 0.7 of it. It is made up, as a block has no sound yet. In the headset, it
  "feels like a clash".
- **The sparks can be in the game's window too, for recordings** (`window_sparks.txt`, off by
  default). They are drawn after the image is copied for the headset. A recorded fight had
  them, and met 37 attacks with no damage. It did not meet 15 others.
- **Known problems:** the enemies do not react to a block, and there is no sound and no slow
  motion after a perfect parry.

### Other changes

- At the end of a climb, the fingers come back with the arms. They used to wait until the
  arms were all the way back, 0.8 s later, while the game still moved them.

### Hands that touch things

- **Jin's hands stop at solid things** (`hand_touch.txt` turns it on, and can be added or
  removed while playing): walls, rocks, trees, posts, people and horses, but not grass or
  water. They slide along surfaces and can reach round posts. A hand lets go, and glides
  to the player's, when it is more than 60 cm away, or when it is behind something thin
  with nothing between it and the shoulder.
  - Only the drawn hand stops. The sword still follows the player's real hands. It is off
    while a hand holds the scabbard, or is kept on the handle in a draw.
  - The camera update finds the surfaces with the game's ray function, and the pose uses
    them on the newest hand. The logic is in `HandTouch.h`, and `hand_touch_selftest`
    checks it.
- **Known problems:** big rocks and carriages stop the hands before their visible
  surface, and metal ornaments on railings do not stop them. A hand can go a little into
  some flat objects: only its wrist, knuckles and fingertips are checked. The blade still
  goes through walls.
- **Fingers (the first version, since replaced: see "Open hands" above):** `fingers.txt`
  turned it on. Fingers closed on the hilt and scabbard, and bend out
  of surfaces and the other hand's fingers. The logic is in `FingerPose.h`, and
  `finger_pose_selftest` checks it. Headset test:
  - Closing on the hilt and scabbard should only happen through grab anchors, which are
    not built yet.
  - On surfaces they look unnatural and react too late, and the hands' fingers go through
    each other. The default pose should be an open hand.

### Room scale

- **Jin follows the player's steps** (`room_scale.txt` turns it on, and can be added or
  removed while playing). After a step of 8 cm, his real position moves until he is
  under the player. If the neck goes down as in a lean, by 3 cm or more, that is 35 cm. The room's centre
  moves as far as he really did, so the view stays 1:1. Anything the game pushes back
  does not count, and he stops pushing against a wall.
  - It is off while a stick is used, and while he rides, climbs, rolls or is in the air.
  - The logic is in `RoomFollow.h`, and `room_follow_selftest` checks it.
- **His legs step:** each foot stays planted while he follows the player or turns, and
  steps when it is 14 cm from where it should be. One foot moves at a time, and lands
  beside the other, so his legs do not cross. Once he has stopped, small steps bring his
  feet back under him. `no_room_steps.txt` turns the steps off, and can be added or
  removed while playing. The game has his legs when the stick walks him, and while he
  rides, climbs, rolls or is in the air. The logic is in `NativeStep.h`, and
  `native_step_selftest` checks it.
- **Crouching** no longer counts room scale's movement as walking, which could make it
  fade.
- **Known problems:** a planted foot's toes still turn with his body, and the game's
  walking animation is not used for these steps. A lean and a step can look the same. The player's view can go through walls. In the headset test, the view moved by
  itself by up to 3 cm in one image, which the player did not notice.

### Sword by hand

- **Drawing:** hold the right grip on the handle and pull. The blade follows the real
  distance between the hands, and is free after 60% of its length (52 cm). Hold the
  scabbard's mouth with the left grip to start sooner. Clicking the left stick then
  pushes the hilt up 8 cm, and the sword is free after 50% (43 cm). Letting go early
  slides it back in.
- **Putting it away:** hold the right grip, slide the blade into the mouth and let go
  with at least 60% of it inside. It goes in and out along the blade's
  curve. `sword_curve.txt` sets its radius in cm (normally 600; 0 is straight, and a
  negative one bends the other way) and how far from the guard it is level
  (normally 16). Both can be changed while playing.
- **Turned half way:** the katana and scabbard are turned 180 degrees round their length,
  so the katana does not roll over on its way to the hand. `no_sword_turn.txt` turns
  this off.
- **Holding the scabbard:** hold the left grip at its mouth, and it keeps its place and angle
  in the left hand, with or without the katana in it. The katana can be drawn from it
  and put back in it at any angle.
- **Dropping the scabbard:** let go more than 25 cm from the hip and it falls, or flies
  when thrown, with the katana if that is inside. Nearer, it goes back in the holster.
  Not in the middle of a draw or a slide in, with a lost hand, or in a menu. Nothing
  can be drawn from it on the ground, or put in it.
- **Dropping the katana:** the right grip has to be held to keep it. Letting go drops or
  throws it, unless at least 60% of the blade is in the scabbard. A lost hand, or a grip
  let go in a menu, does not drop it. It stays where it lands, and cannot be drawn until
  it is picked up. While it is in the hand, RB does not reach the game.
- **Landing:** dropped things lie along the ground, or on top of water. Three rays, cast
  with the game's own ray function, find the ground under the bottom, middle and top. It
  rests on the points that would hold it up, at no more than 50 degrees, and rolls to a
  side slope. Without an answer, it lands at the height of Jin's feet.
  `no_ground_rays.txt` always does that, and can be added or removed while playing. The
  rays are in `GroundRay.cpp`.
- **Sticking in the ground:** a katana that hits the ground point first stays in it, at
  its own angle. It has to go in at 150 cm/s or more, within 45 degrees of straight in. It
  goes in 6 cm, or up to 12 cm when it is faster. It can also be pushed in by hand: let go
  slowly with the tip 3 to 30 cm in, and it stays exactly there. A fourth ray is under
  the curved blade's real tip. It lies down on water, puddles, stone, river rock, metal,
  ice, tiles and bodies, and can stick in everything else. The game says what each
  surface is, and the log shows it. `no_blade_stick.txt` turns this off, and can be added or
  removed while playing.
- **Picking it up:** press the right grip within 2 m of the handle, and it glides to the
  hand. `force_pull_speed.txt` sets how fast (20 to 1000 cm/s, normally 290), and can
  be changed while playing. `realistic_grab.txt` needs the hand within 45 cm instead.
  Fast travel gives it back. Menus, D-pad right, dying and loading do not. The
  scabbard is picked up the same way with the left grip. Near a dropped scabbard, the
  left grip picks it up instead of blocking. Fast travel gives it back too. The logic is in `NativeDrop.h`, and
  `native_drop_selftest` checks it.
- **The sword stays in Jin's hand** when the mod moves his arms (`NativeSword.h`).
  `no_sword_hold.txt` turns this off.
- **Blade weight:** the handle stays in the hand, and the blade trails by up to 15
  degrees and settles. Turning with the stick does not swing it, and it stops near the
  scabbard. It only changes what is shown. `sword_weight.txt` is 0 (off) to 2, and can be
  changed while playing. The logic is in `NativeWeight.h`, and
  `native_weight_selftest` checks it.
- **Sideways pulls no longer get stuck.** In one draw, the hands were 82 cm further apart,
  but nothing counted, because the pull was to the side of the scabbard.
- **Orange highlight:** the scabbard lights up when the player tries to put the katana
  away: with the right grip held, and the blade near the mouth and pointing at it. It is
  worked out with the camera that each image is drawn with, so it stays on the scabbard
  in both eyes. It also shows through Jin's body. `no_highlight.txt` turns it off.
- **Only the player's own draw puts it in his hand.** X, Y, LB and automatic swings
  cannot draw it, including while he rolls or climbs. A sword that the game draws is
  shown in the scabbard. The game may still use these buttons for other things with
  the sword put away, such as stealth attacks and standoffs. Those do not work from
  there yet.
- **No put-away animation:** after it is slid in, the game still has the sword drawn and
  the mod shows it in the scabbard, so it can be drawn again at once. Cutscenes may
  show it in his hand.
- **The game no longer puts the sword away by itself** after 15 seconds while the player
  holds it. The change is only installed when the game's code there is as expected.
- **The scabbard's mouth stays on the hip** unless the left hand holds it. It turns up to
  35 degrees toward a draw, and back when the blade is out. It follows the
  hand in the same way when the katana is put away with one hand. The game moved it
  on his hips while the sword was drawn.
- `no_sword_draw.txt` turns off drawing by hand, the holster, and the button and timer
  changes. The logic is in `NativeDraw.h` and `SwordButtons.h`, and `native_draw_selftest`
  checks it.
- **Known problems:** the highlight is drawn over the image, not on the scabbard's own
  model. It can be hard to get the blade to start going in, and with the
  scabbard held, Jin's right hand can be about 60 cm from the player's in a sideways
  pull, until the blade is free. Jin's fingers do not close
  around the scabbard. After dying, the scabbard can be held in the wrong
  place. Dropped things can lean too steeply (up to 50 degrees) near walls and
  rocks. They go through walls, and do not move with what they landed on.
  While the bow is out, a dropped katana shows on his hip (it
  cannot be drawn from there).
- **README:** a GIF of the katana and scabbard (`assets/sword.gif`), and the sword's
  features, controls, settings and known problems.
- **Settings for the launcher:** [LAUNCHER-SETTINGS.md](docs/LAUNCHER-SETTINGS.md) lists
  every setting, and the adjusted values that need one.
- **Hardware watch:** `write=1` in `hw.trigger` logs every write with the functions that
  led to it. See [HW-WATCH.md](docs/HW-WATCH.md).

### Removed

- **Local dev files:** raw bone logs, palette dumps, the generated `bone_map.json`,
  Blender scripts for one computer, and an agent setup note. Git now ignores them.
- **`assets/jin_body.obj`:** this model was exported from the game, which the project's
  own rules do not allow. Nothing in the build used the repository's copy. Model and
  texture files are now ignored by git.

### Fixed

- **Recentering faced the wrong way:** it used the game camera's heading, which
  drifts away from Jin because the view does not follow it. Recentering in the
  middle of play was 77 to 155 degrees off. It now uses the way his drawn body
  faces, and so do teleports and returns from menus.
- **Facing after a menu:** the menu screen is fixed in the room, but the view was
  still measured from the last recenter (5 to 39 degrees off). Closing a menu now
  measures the direction again, and keeps the position.
- **Jin doubled in the right eye while moving:** the right image is one game frame
  newer but uses the left one's frozen camera, and he had moved up to 7.4 cm in
  between. Both images now use the left one's finished pose (`NativeHold.h`), on
  foot and on the horse. `no_pair_hold.txt` turns it off.
- **The horse's lead doubled in the right eye:** the horse moved between the images
  (up to 4.4 cm in the log). It has its own skeleton (122 joints, palette at `+0x278`
  of the mount), which is now held the same way. With it held, Jin moved 0.0 cm
  between the images in all 44 checks. Only mounts with the recorded horse's vtable
  are held. `no_horse_hold.txt` turns it off.
- **Head tracking in gameplay:** the headset drives the game's real camera through
  `View::SetPose`, with rotation, 1:1 leaning and a level horizon. The hook passes
  its own matrix, so the game's camera state is never written. Before this, the
  world was stuck to the player's face.
- **World scale:** the rendered FOV matches the headset, and each image is shown with
  the pose and FOV it was rendered with. A narrow 16:9 view used to be stretched
  across the lenses.
- **Shaking:** images were paired with the head pose from one frame too early. A
  recorded trace put the correct pairing at 0.005 degrees median error, 37 times
  less than one frame off.
- **64 images per second:** the duplicate-Present filter used a 15.6 ms clock and
  dropped most frames. Capture now copies the correct flip-model backbuffer on the
  present queue without blocking the game.
- **Viewpoint sliding:** the eyes follow Jin's root, plus a smoothed head offset,
  instead of the chase camera.
- **Turning:** only the head and the right stick turn the player. The stick is not
  corrected for gaze, because the game already moves Jin relative to the view. An
  earlier correction here made the player curve.
- **Black left eye:** each eye has its own single-layer swapchain, and images stay in
  `RENDER_TARGET` as `XR_KHR_D3D12_enable` requires. Both changes were made
  together, so which one fixed it is not known.
- **X and Y buttons:** they were read from the wrong controller and never worked.
- **Body anchor:** the camera's up vector was published as its forward vector.
- **Head hiding:** the first version edited skeleton matrices that are not drawn, so
  the head was never hidden, although the log and an earlier commit said it was.
- **Stack-overflow crash with the Steam overlay:** 14 of the 19 crash dumps from
  2026-11-21 and 2026-11-27 are one infinite loop, `HookPresent` -> DXGI `Present`
  -> `gameoverlayrenderer64.dll` -> `HookPresent` (`0xC00000FD`). Every new
  swapchain makes the overlay inline-hook the function in vtable slot 8, so the
  second one made it hook our vtable detour and overwrite its only "original"
  pointer. Present/Present1 are now inline-hooked on the DXGI functions and the
  vtable is left alone. A depth limit logs `present: RECURSION` if another hook
  ever chains back into ours. Nested and `DXGI_PRESENT_TEST` calls no longer
  count as frames or copy the backbuffer.
- **Body snap while walking:** the stage registration was dropped once Jin was
  2 m from where it was taken, which drew one unregistered frame and then
  re-registered against the current head yaw (74.6 degrees in one frame with the
  head turned 60 degrees). Teleports are now detected from the step between two
  latches, re-register in the same latch, and carry the body yaw.
- **Logs survive a relaunch:** the previous logs are kept as `tsushimavr.1.log`
  (newest) to `tsushimavr.10.log`. Steam's relaunch used to erase the last one.

### Added

- **Body follow:** Jin's chest and spine lean with the player (up to 45 degrees of
  bend) and turn with the head beyond 35 degrees (up to 60 degrees). The turn fades
  out toward straight behind him, so it cannot flip sides. Four spine joints share
  the movement, and bone lengths are kept.
  `no_body_follow.txt` turns it off, and `body_test.txt` holds a fixed pose for
  checking it on screen.
  - The lean follows an estimate of the base of the player's neck, so looking down
    is not a lean. With the first estimate, looking up or down moved Jin's neck by
    about 10 cm. New values fitted to recorded nods (`neck_offset.txt`) cut that to
    about 3 cm, and the player saw his chest stay still.
  - Recentering uses the full head pose, so the head does not have to be level.
  - Known problem: a small step looks like a lean until the next recenter.
- **Crouching:** Jin's body goes down when the player crouches, with his feet
  planted, by up to 50 cm. The spine bend is subtracted first, so a lean is not
  counted twice. It fades out when he moves or his feet are not under him, and is
  off while he rides. `no_leg_follow.txt` turns it off, and `body_test.txt` takes a
  fourth number for the crouch in cm.
  - A leg pose was sometimes refused, which would drop the whole crouch in one
    frame. In the refusal that was measured, the game had stretched a straight leg
    by 5%, past a limit of 2 cm. Legs are now recognised by their proportions and
    may be up to 10% long. An earlier refusal has no measurements, so its cause is
    not known. Refusals log the leg lengths.
- **Body facing the view** (`NativeTurn.h`): on foot, Jin's whole drawn body lines
  up with the player's view. The game's own root is not changed.
  - When he moves, each foot keeps the game's step along the way he travels, so a
    planted foot does not slide. Its sideways offset turns with the body, so the
    legs do not cross when he backpedals. The game's high heel kick would come in
    front of him, so the lifted foot is lowered and flattened.
  - He keeps following until he stands still. Before that, letting go of the stick
    swung him to the game's heading and back (164 degrees in one log).
  - An earlier version split the turn between hips and chest, which left his hips
    35-55 degrees off in a sidestep. Another turned him through the neck, and the
    next through the hips while his run still leaned. Both put the camera in the
    wrong place going backward.
- **Upright posture and auto-centre** (`NativePosture.h`): in the game's pose, his
  head is usually 7.5 cm ahead of his hips standing and 27.9 cm moving. The extra
  lean is removed on foot, the camera sits over the upright head, and the body is
  shifted to close the gap that is left. In the headset, this put the camera right
  in every direction and stopped the view inside him on foot. The turn the game
  gives his chest (24 degrees on average, 78 at most) is removed too.
- **Riding posture:** in the saddle, the spine alone removes the extra lean and
  closes the gap to the camera, up to 15 cm, so the hips and legs do not move. With
  it, 57 readings standing still or moving normally had 0.0 cm left on average and
  1.4 at most. One of 6 at a gallop had 28.3. `no_riding_upright.txt` turns it off.
- **Backing up on the horse** (`HorseBack.h`, `NativeHorse.h`): pulling straight back
  stops the horse, then backs it up at a slow walk. The game has no backward walk, so
  its horse turns around and walks, and the drawn one does not turn.
  - **The stick** is held at zero until the horse stops. Then the push rises from 0.35
    until the horse moves. A fixed push of 0.35 did nothing in 18 tries. In the
    last two sessions, all 14 walks started at 0.39 or 0.40. It uses the speed of the
    game's horse: Jin moves with the drawn one, so his speed made the push rise too
    far and the horse rush. `no_horse_back.txt` turns all of this off.
  - **Facing** (`no_horse_turn.txt`): the drawn horse turns around the saddle, and
    keeps the heading it had before the backup. It keeps it after the player lets go,
    until a push lasts 0.25 s. (The stick counts as pushed for 0.1 s after letting
    go, and taking that as riding off spun the horse round.)
  - **Legs:** each hoof's step is scaled by the cosine of the turn, so it steps
    backward. The hoof moves in one piece and the leg above meets it. The first
    version turned the hoof back level, which could pull the joints apart.
  - **Neck:** a recording of the game window showed it bend hard into the turn. Four
    joints share taking that out, down to 10 degrees of sway plus a tenth of the
    rest. Taking out all of it looked stiff.
  - **Straight path** (`no_horse_straight.txt`): the drawn horse is moved off the
    game's one, by 2 m at most, so it goes straight back. Jin stays with it: he was
    12 cm from its saddle on average, and 117 cm from the game's. It covers at least
    60% of the distance the game's horse does, because waiting for the turn felt like
    a pause. Riding on closes the gap, but nothing slides at rest. The offset was
    still at its limit in 10 of 87 readings in the last session.
  - **Riding off:** straight on, the drawn horse waits for the game's one to turn
    back. To a side, it used to wait too, until it was dragged sideways at up to 450
    cm/s and swung round. Now it turns to where the stick points (the view's heading
    plus the stick angle) at once. In a simulation of the logged rides, that cut the
    sideways slide by 79%. If the game's horse turned the long way round, which was
    never logged, it would slide about 30% more than before.
  - In the headset, the last build was smooth in every direction, with nothing worse
    than before.
- **Longer sun shadows** (`ShadowDistance.h`): the mod doubles the game's
  `CSM2_SHADOW_DISTANCE` (`+0x1498844`, 200 m in play). The game can change this value
  itself, so the mod only multiplies values it did not write. The other two
  distances are not changed. `shadow_distance.txt` sets the scale.
  - In the headset, far shadows reached further, but near ones were blurrier at shadow
    quality 2. At quality 3, they were sharp enough.
  - What quality 3 costs is not known. Two stand-still runs (34 readings each) had
    medians of 131.5 fps at quality 2 and 133.3 at 3, but means of 139.3 and 133.9.
    They were 11.5 m and 26 degrees apart, so they cannot be compared. `-Stereo`
    still sets quality 2.
- **Detailed grass further away** (`GrassDetail.h`): blades have 15 or 7 points, and
  the game changes to 7 past 12.5 m, times a scale of its own. Two hooks multiply
  that distance by 4, along with a 10 to 12.5 m range that the shader gets (probably
  where blades take the simpler shape). They are installed only if the game's code
  matches. `grass_detail.txt` sets the scale.
  - The number of points is not given to the shader, so it is probably built into it.
    It is not changed.
  - In the headset, 4 times looked clearly better and stayed smooth.
  - In a stand-still test at quality 3 (12 to 17 readings each), the median frame rates
    were 126.3 fps with neither, 127.2 with only shadows or only grass, and 128.0 with
    both. Something other than graphics may have been the limit.
- **Horse skeleton map:** the legs, neck, hooves and saddle of the 122-joint horse,
  from 560 recorded poses of one horse (`NativeHorse.h`).
- **Hiding Jin in loops on the horse (test only):** `riding_hide.txt` hides him when
  the view is more than 120 degrees from the way he faces. It is off by default,
  because it removes his shadow too, and it hid him too soon in the headset.
  - The first version put the camera somewhere else. Jin's root tilts on the horse
    (5.6 degrees in a typical moving sample, 33 at most) and never did on foot, and
    the code took its z as up. That made false gaps of up to 55 cm for each metre of
    height. The posture code now uses world up.
- **Arm stretch:** a hand out of reach lengthens both arm bones alike, by up to 30%.
  In the headset, 15% was not enough and 30% was just right.
- **Climbing** (`NativeClimb.h`): the game has Jin's whole body while he climbs. No
  field in his data was found to mean climbing. `+0xA80` best fits "off the ground"
  (it was 3 in jumps too), and `+0x140` is what he stands on. So the signal is a
  hand more than 12 cm above his head in the game's own pose, while off the ground.
  In one session, it was 27-34 cm above in 4 rises to a hold, and at least 4 cm
  below in 7 other stretches. It ends after 0.4 seconds on the ground.
- **Thatched roofs:** `pawn+0x6C0` is 1 on thatch. It was 1 in all 95 samples there,
  and 0 in all 300 upright ones elsewhere and 97 off-ground ones (jumps and ledge
  climbs). Four short climbs in another recording also set it, and their surface is
  not known.
  - The game has his body on thatch. The climbing signal missed it, because his hands
    stay low and he counts as on the ground. The mod turned him up to 166 degrees to
    the view as if he were standing, then swung him back as he climbed down, which
    looked like a flip.
  - **Hop instead of climbing down:** the mod presses a button once each time he is on
    thatch, when the player starts down. It needs to be within 4 m (sideways) of the
    last ground he stood on and 0-3 m above it. Up to 1.5 m it presses B, for a small
    drop, because A jumps 50-100 cm up. Above that it presses A. Higher up, the game
    climbs down as usual. `no_thatch_hop.txt` turns this off.
  - **Hidden body:** he faces the roof, so a player looking down behind him looked out
    through his body. It is hidden when the view is more than 90 degrees from the
    roof, and shown again under 75. The whole skeleton moves 20 m down. Shrinking it
    onto the hips left something there, curled up in a ball. `no_thatch_hide.txt`
    turns this off.
- **Rolls:** the game has Jin's arms in a roll, which needs a recent dodge press,
  speed and low hips together. A roll that turns into a climb does not give the arms
  back in between.
- **D-pad, L3 and menu button:** hold the right stick click and push the left stick
  for the D-pad. Left stick click is now L3, and START moved to the left menu
  button. The player checked all four D-pad directions, R3 and hold-to-recenter in
  the headset.
- **Elbows follow the chest:** their directions and the shoulder-height limit come
  from the drawn chest instead of the player's heading and world up, which were
  wrong once the chest could turn and lean.
- **Jin's real arms:** his arms and hands follow the controllers. The upper arm,
  forearm and hand move as separate pieces (see the arm stretch). Both eyes of a
  stereo pair use the same controller sample. `no_jin_arms.txt` and
  `hand_offset.txt` adjust this live.
- **Elbow lift:** bending the wrist raises the elbow, from 25 to 80 degrees with an
  eased start and stop. A raised elbow stops at shoulder height, or at the
  shoulder-to-wrist line when reaching overhead. `elbow_lift.txt` changes the range.
- **Hidden head:** Jin's head, hair, helmet and mask are hidden in first person, so
  headgear can stay equipped (`show_head.txt` turns this off).
- **Matched-pair stereo** (`stereo_on.txt`): consecutive game frames render the two
  eyes from one frozen view, with parallel cameras at the headset's eye distance.
  Only complete pairs are shown. Moving objects can be one game frame apart.
- **Camera ownership as game state:** whoever sets the main view decides between VR
  and the virtual screen. This replaces hardcoded menu coordinates.
- **Full-width rendering:** the engine's horizontal FOV is narrowed to the
  headset's, for about 1.85 times the horizontal detail at 16:9
  (`no_view_fill.txt` turns this off).
- **Recenter:** hold the right stick click, or create `recenter.txt`. A tap sends R3.
- **On-screen pose checks** (`pose_test.txt`): `1` raises Jin's skeleton by 1 m, `2`
  raises only the poses for the right eye, and `3 <first> <last>` raises a range of
  joints. Compare captures with the check on and off.
- **Pose trace:** `pose_trace.txt` records 20 seconds, and
  `tools/analyze_pose_trace.py` measures the camera-to-image delay.
- **Scripts:** `tools/deploy.sh`, `tools/restart_game.sh` and
  `tools/vr_graphics.ps1`. With `-Stereo`, a 20-second test at 2560x1440 averaged
  151 fps and 71.5 pairs per second, up from 62-65 pairs per second.
- **Offline tests:** `camera_math_selftest`, `native_arms_selftest` and
  `native_spine_selftest`.
- **Audio probe** (`audio_probe.txt`, read at startup): logs the Wwise listener and
  the sounds around it. Read-only.

- **Offline input self-test:** `proxy_input_selftest.exe` runs the production
  `ProxyInput.cpp` without the game. New checks cover the REVIEW-VRIK-2 5.1
  grid (registration yaw, body yaw, room offset), walking and teleporting.

- Initial repository: roadmap, architecture, combat design, research, risks and
  build notes for a VR-first conversion of Ghost of Tsushima: Director's Cut.
- D3D12 probe (`tsushimavr.asi`): device, queue and swapchain discovery; module
  and game-build logging; root constant-buffer and descriptor-table snapshots
  to a binary dump for offline camera hunting.
- `tools/analyze_cbv.py`: finds matrix-like blocks in the constant-buffer dump.
- Memory matrix scanner: `scan.trigger` produces `scan_<tick>.txt` with
  orthonormal 4×4 candidates; `tools/diff_scans.py` diffs two scans to locate
  the camera view matrix.
- Verified on game build `v1053.9.0623.1807` (Steam): probe loads, hooks D3D12,
  observes 7 queues, 2 devices and a 1600×900 flip swapchain.
- All seven GoTFix signature patterns still match the 2026 build; the cutscene-FOV
  mid hook (`module+0xA33211`) is installed.
- **Camera found:** a live 4×4 camera transform in heap memory responds to writes
  (25° yaw whips the view into Jin's shoulder). Address is session-specific;
  pointer-chain and restore-after-render experiments are next.
- Tools: `poke_matrix.py` (temporary matrix write/restore), `hold_matrix.py`
  (per-frame read-modify-write), `pointer_scan.py`, `find_camera_by_player.py`,
  `analyze_scans.py`, `dump_mem.py`.
- One-shot 25° write moves the camera rig; a held 10° read-modify-write is
  corrected before rendering. The address is rig state, not the render view
  matrix — the page-guard probe is the next step.
- Page guard caught the camera-matrix writer: `module+0xEDF068` inside a
  transform batch builder (`module+0xEDEEF0`), called from `module+0xB2E1B7`.
  Full call stack and registers are in `docs/RE-NOTES.md`; the camera entry is
  at `rax+0x240` in the palette.
- **Camera control verified:** the builder entry/return hook applies a live yaw
  offset to the camera palette matrix; 10° visibly rotated the whole view and 0°
  restored it. Two alternating camera bases observed; both must be driven next.
- **OpenXR live:** D3D12-bound session, 2688×2880 stereo swapchain, HMD
  orientation sampling, composition layer (test pattern) and a browser mirror of
  eye 0 (`%TEMP%\tsushimavr\xr_preview.bmp`). The headset is no longer black.
- **Mono game image in the headset:** the Present hook copies the game backbuffer
  and a fullscreen-triangle blit submits it to both eyes; the browser mirror now
  shows the game's menu rather than a test pattern.
- **AER stereo verified:** the game renders alternating eyes with a per-eye
  camera toe-in; the side-by-side capture shows 2,897 differing samples (max
  delta 276) on a 30,240-sample grid. Live tuning via `stereo_toe.txt` and
  `stereo_ipd.txt`.
- **VR input:** OpenXR action set attached to the Oculus Touch profile, driving a
  ViGEm virtual Xbox 360 pad (`input: virtual Xbox 360 pad connected`,
  `xr: controller actions attached`). Mappings in `docs/VR-INPUT.md`.
- **Controller pose tracking:** grip poses for both hands are sampled each frame
  (`xr: hand 0 pose=...`, `xr: hand 1 pose=...`) and a debug hand/sword overlay is
  drawn into the XR image.
- **Auto-focus:** the mod finds the game window and forces it to the foreground
  when the XR session runs or controller activity arrives, so Touch input no
  longer needs a manual desktop click.
- **Cutscene suspend:** automatic. New Game intro captured
  `camera: cutscene hold (fov=0.563…0.694 rad, manual=0, letterbox=0)` and HMD
  writes stopped. `cutscene_hold.txt` remains a manual test toggle.
- **Collision scaffolding:** swept blade-vs-capsule and bow draw/launch self-tests
  pass at startup. With controllers tracked, a real right-hand swing above
  1.2 m/s logs `melee: hit` and pulses the controller; a right-trigger draw and
  release logs `bow: release draw=... speed=...`.
- **Training scenario:** create `training_mode.txt` next to the game exe. The
  overlay shows a magenta sword target and a 3-pip status strip (sword hit, bow
  release, both hands tracked) plus a one-line instruction in the log.
- **Stereo toggle:** `stereo_on.txt` next to the game exe enables AER stereo with
  per-eye toe-in; remove it for the stable mono quad screen. Stereoscopic preview
  shows real left/right parallax (`xr: eye diff max=582–723`).
- **VRIK body visible:** green torso and leg segments render in both eyes
  alongside the cyan arms and magenta training target.
- **Hardware watch (`hw.trigger`):** up to four DR0-DR3 data breakpoints armed
  from a file next to the DLL, on every thread including threads created later.
  Expressions resolve pointer chains (`rbx=caller`, `[rbx+0x98]+0xC0`) with
  `VirtualQuery` validation, so the camera caller's look-at buffer and pointer
  fields can be watched without hand-copying heap addresses. The probe logs the
  RIP, module offset, thread and full register set at the first unique access
  sites, plus a five-second hit summary per slot; `hw.stop` disarms. Nothing is
  written. `tools/hw_watch.py` writes the camera look-at watch set (or a custom
  one) next to the DLL; see `docs/HW-WATCH.md`.

- **Virtual screen fills the quad:** with the quad layer active the game image fills the 1.6×0.9 m screen (no inset sub-viewport).

- **Skeleton bone probe:** the camera probe records the last pose position from
  the pose-copy hook (`module+0x806E50`) and, once a second, scans the transform
  job's TRS source array (`[rbx+0x168]`, stride 0x30, count at `[rbx+0xF8]`)
  read-only. Records whose position is within 250 cm of the head log as
  `bone: index=... pos=(...) quat=(...) scale=(...)`, closest first, followed by
  the index-adjacent records as parent/child candidates and a one-line scan
  summary. The pointer and count are validated with `VirtualQuery`/limits and
  the array is never written.

- **Bone map verified:** `tools/map_glb_to_palette.py` parses GLB skin 13,
  matches the live 655-bone palette by the 13.43/29.18/24.08 cm arm signature
  and left/right symmetry, and writes `docs/BONE-MAP.md` plus
  `tools/bone_map.json`. The live palette follows the GLB order on the body
  chain; the arm map is `498 -> 499 -> 505 -> 513` and
  `545 -> 546 -> 553 -> 561`. Candidate shoulders/wrists that vary are
  coincident twist bones (499/500, 505/506, 511-514 and mirror counterparts),
  not a different palette order. The report records confidence, edge-length,
  symmetry and random-permutation controls.

- **Proxy rest-pose renderer:** `src/game/ProxyRenderer.cpp` uploads the proxy
  asset's bind-world rest mesh (2,392 vertices at LOD2310) into its own root
  signature, flat-shaded PSO and dynamic vertex buffer, then draws it in world
  space 1.5 m in front of the eye or at a supplied anchor. It is opt-in via
  `proxy_body.txt` or `proxy_render.txt` beside the game exe, never reads the game
  palette, and logs `proxy: renderer ready verts=...` and `proxy: first draw`.
  `ProxyBody` now keeps a thread-safe CPU snapshot for the renderer.

- **Proxy CPU pose/skinning/IK core:** `src/game/ProxyPose.cpp` composes the
  656 parent-local rest TRS in topological order, builds row-vector skin
  matrices (`inverseBind * world`), CPU-skins positions and normals with four
  weights, and implements the two-bone arm IK (wrist target, pole vector,
  reach/elbow clamps, frame matching), clamped 30° spine yaw and the clamped
  HMD neck/head ladder (70° yaw, 50° swing). A deterministic self-test runs at
  Probe startup and logs `proxypose: selftest`; it validates the built-in rest
  chain and, when the asset is present, the real LOD2310 skeleton: rest skin
  0.000160 cm, arm lengths 29.18/24.08 cm, wrist error < 1e-5 cm, untouched
  lower body 0.000160 cm, no NaN. The same suite builds as
  `build/bin/proxy_pose_selftest.exe` for an asset-free run.

- **Proxy input/anchor layer:** `src/game/ProxyInput.{h,cpp}` latches the HMD
  and grip poses once per game frame, converts metres to centimetres once, and
  anchors the proxy body to the final eye pose from the camera pose path. Hips,
  spine and chest come from the proxy's rest bones (or the measured GLB
  fallbacks); a documented HMD-only fallback holds the last camera position when
  tracking or the camera hook is lost. A 1 Hz `proxyinput: snapshot ...` line
  and a 34-check math/anchor self-test report the state. Read-only: no game
  memory is written. See `docs/PROXY-INPUT.md`.

- **Enemy targeting lead + opt-in actor scan:** Ghidra string/xref work pinned
  the combatant health model on game build `v1053.9.0623.1807`: current health
  is a float at actor `+0x1974`, max health at `+0x1970`, guard points at
  `+0x1980`, written by `module+0x69F3D0` / `+0x69F600`; the lethal-damage test
  (`module+0x850460`) reads the same field. New `enemy_scan.txt` flag triggers
  one bounded read-only heap pass that finds actor objects near the player via
  their bone palette, logs pointer/position/health candidates to
  `enemy_scan_<tick>.txt`, and rechecks them 750 ms later for stable offsets.
  New `tools/ghidra/XrefStrings.java` finds string code/data xrefs without full
  analysis. Findings and offsets in `docs/RE-NOTES.md`.

- **CyberpunkVRPort parity plan:** `docs/CYBERPUNK-PARITY-PLAN.md` reviews the
  MIT CyberpunkVRPort source (commit `1337b43`) against TsushimaVR and lays out
  the structure for a same-caliber mod: a file-cited parity map across
  rendering, camera, OpenXR, body/FBT, equipment, combat, UI, input, telemetry
  and packaging; a target module architecture with frame contracts, a data-flow
  diagram and an authoritative game-state policy; nine milestones (M0 alpha
  hardening → M1 camera lock/pose ledger → M2 true stereo → M3 native
  body/equipment → M4 combat hitboxes → M5 training dojo → M6
  performance/foveation → M7 menus/comfort → M8 release packaging), each with
  measurable acceptance evidence; stereo, camera-injection, body, latency,
  foveation and framegen decisions; a risk register; an MIT reuse checklist with
  attribution obligations; and ten file-level first work items.

- **Public pre-alpha positioning:** the README now states the real status
  (pre-alpha, milestone M0) with what works today, what does not, and a
  "Want to help?" section; adds `CONTRIBUTING.md` (build, test gates, RE-note
  format, conventions, PR evidence) and `THIRD_PARTY_NOTICES.md` (vendored
  safetyhook/Zydis/ViGEmClient/Ultimate ASI Loader, OpenXR-SDK, adapted
  methodology and the no-game-assets policy).

- **Immersive projection fixed:** VDXR renders an identity-pose projection layer
  as a virtual screen, which was the "floating rectangle" in gameplay. Mono now
  submits the right-eye pose with one symmetric union FOV for both views (no
  identity pose, no per-eye FOV mismatch), so the game reaches the lens edges
  without doubled vision. Runtime acceptance is logged
  (`xr: endFrame result=... layers=... projection=...`), and the view dump
  (`xr: views=2 ... view0/view1 pose+fov`) confirms both eyes are located.
- **World-anchored proxy body:** the stage registration translation is frozen at
  the camera anchor (`hmdOrigin`) and `BodyOriginStage` maps the game camera into
  stage space, so physical room-scale movement no longer drags the body; it moves
  only with Jin. Verified in headset: the cyan body stays put when stepping
  sideways.
- **One body yaw frame:** `anchor.bodyYawDeg` is the single yaw used by the
  anchor, basis, feet and IK; grips are transformed through `stageToBody`. Live
  tuning via `body_yaw.txt` (degrees, CCW about game +Z) for the asset facing.
- **Diagnostics:** red/blue full-field projection test (`proj_test.txt`), shared
  slice test (`proj_slice1.txt`) and per-view pose/FOV dump.
- **Unified body/IK transform (REVIEW-VRIK-2):** stage placement now uses the
  live HMD rotated by the registered `qStage` and maps it exactly onto the eye
  anchor; the renderer derives its origin and basis from
  `inverse(stageToBody)` instead of an independent live-HMD + axis-permutation
  reconstruction. This removes the yaw-dependent hand displacement (36–51 cm in
  the reviewer's reproduction) that pushed hands into the torso through a band of
  theta. The input self-test's clamp case now turns the HMD as well as the eye.
- **Shoulder skin retarget:** 78 shoulder-cap vertices (within 22 cm of the
  clavicle head, including the upper-arm twist children) now bind to the
  clavicle instead of the upper arm, so the shoulder line follows the torso
  rather than the hand when the torso yaws.
- **Clavicle follow (disabled):** each clavicle could rotate a clamped 30% toward
  the wrist target; disabled after the shoulder reweight because it pulled the
  shoulder cap toward the hand instead of the torso.
- **Body follows the player, with a torso dead zone:** the proxy root now follows
  the live HMD/room-scale position (feet offset from the game anchor), so it stays
  under the player when stepping; game locomotion still shifts the offset. Body
  yaw holds inside a 25° head-yaw dead zone and turns toward the aim beyond it, so
  glancing does not swing the torso.
- **Stage registration yaw:** the physical stage is now rotated onto Jin's camera
  heading (`proxyinput: stage registration yaw=...`). Before this, stage +X was
  assumed to be Jin's forward, so every grip target landed rotated by the camera
  heading — the arms-crossed/80 cm-sideways error. The registration is recomputed
  on XR resume and carried through `stageToBody`, grip orientations and the body
  basis.
- **Continuous elbow pole:** the arm solver now keeps per-hand pole state,
  projects the anatomical hint, holds the previous pole through the projection
  singularity, flips to stay on the same branch and rate-limits the change, so
  elbows cannot pop mid-sweep (docs/REVIEW-VRIK.md §4.3).
- **VRIK baseline pass (docs/REVIEW-VRIK.md):** disabled the uncalibrated HMD
  head rotation (a neutral pose requested a clamped -70° yaw / 50° swing and
  distorted the neck/shoulder silhouette) and the raw grip-orientation hand
  target (an OpenXR grip frame is not a hand-bone frame; it clamped the palm).
  Arms now solve from grip positions only, and pose dedupe uses the input
  sequence instead of milliseconds. Shoulder/grip-mount calibration and
  twist-helper distribution are the next steps in the review.
- **Development-build notice:** README opens with a clear "not a user release —
  pre-alpha source for contributors; please wait for a release" banner, and the
  GitHub description/topics say the same.

- **Exact-build gate:** new `src/core/GameBuild.{h,cpp}` hashes the running
  `GhostOfTsushima.exe` (CNG SHA-256) and compares it with the pinned build
  `v1053.9.0623.1807` (`ED0931B6…`, 29,324,752 bytes). `Probe::Start` logs
  `build: ... supported=1/0`; on an unsupported exe the pattern, page-guard and
  camera hooks are skipped and the game continues flat. Verified live:
  `size=29324752 ... supported=1`.

- **Grip -> hand mount calibration:** `src/game/HandMount.{h,cpp}` measures the
  controller grip -> proxy hand-bone offset and rotation (median translation,
  hemisphere-aligned mean quaternion) when `hand_mount_capture.txt` appears,
  validates it (finite, `|translation| <= 15 cm`, quaternion length `> 0.5`) and
  writes `hand_mount.txt` next to the game exe. `ProxyRenderer` applies the mount
  to the wrist target and to `SolveArm`'s hand orientation, reloads the file when
  its timestamp changes and logs the applied target. Protocol and file format are
  in `docs/PROXY-INPUT.md`.
- **XR session-resume guard:** a `SessionEpoch()` change re-registers the stage
  origin without snapping body yaw (`proxyinput: xr epoch -> N (re-anchor)`),
  resets the proxy pose/elbow-pole cache for one frame, and rejects a grip more
  than 150 cm from the head (`proxy: grip rejected dist=...cm`), so a
  desktop/headset round-trip no longer leaves the body mangled.

### Changed

- **Old palette hooks are off by default** (`legacy_camera_hooks.txt` installs some
  of them for research). They edit skeleton data, not the camera.
- **The toe-in stereo prototype is gone.** `stereo_on.txt` now turns on matched-pair
  stereo.
- **Diagnostics are off by default:** `DumpCbvs`, `HookList`, `HookDescriptors`
  and `SweepIntervalMs` default to 0. The rig heap scan, bone probe and per-bone
  rig dump now need `rig_scan.txt` next to the exe.
- **Final-render camera oracle, wider net:** the probe now records each
  descriptor heap's pointer, GPU handle base, descriptor size and heap type at
  creation, resolves root descriptor tables to their CBV descriptors, reads the
  resource GPU VA and scans 256 bytes for the camera palette basis. Mapped
  UPLOAD/READBACK buffers are read directly; DEFAULT-heap CBVs are reported once
  and never mapped or dereferenced. Matches log as
  `cbv: camera basis table=... desc=... va=... offset=... dots=...` at most four
  times a second (`CameraLogsPerSec=4`). A rotating sweep over mapped UPLOAD
  buffers (`SweepIntervalMs=500`) covers constant buffers that are never bound
  as a root CBV.

