# Features

Everything Genkō: Fallen Tsushima does, area by area. Back to the [README](README.md); the controls are in
[CONTROLS.md](CONTROLS.md).

**✅** has been confirmed in the headset. **🧪** is experimental: new, not confirmed in the headset yet, and it may
change (where it's off by default, turn it on with its settings file). **🔜** is coming.

## VR and the view

- ✅ The game in an OpenXR headset, in stereo 3D, with first person from your head in 6DoF, and recentering (hold
  the right stick click)
- ✅ Room scale: walk in your room, and the body steps its feet to follow
- 🧪 Seated play: the crouch's depth and the belt's height follow your calibration
- ✅ A fixed camera anchor on the upper body, so you never see inside it
- ✅ The head and helmet hidden only in your view, so your shadow keeps them, and nods and turns with your headset
- ✅ **Native stereo** (Graphics → 🧪 Native stereo, the recommended way): both eyes rendered in the same
  frame, each with its own buffers, sun and moon, shadows, occlusion, fog and histories; the same detail radius in
  both eyes and no flicker. The tested settings are baked in
- ✅ **FSR 4 per eye**, native stereo's default anti-aliasing: each eye with its own FSR history (tested on
  AMD RX 9000; other cards get the game's FSR). SMAA stays as an option
- 🧪 DLSS and XeSS per eye (NVIDIA and Intel cards): selectable, untested
- ✅ Alternate eye rendering (AER): one eye per game frame, when native stereo is off
- 🧪 Headset-shaped resolution: Headset presets and a 50–200% Scale, the main graphics control; the game always
  runs in Window mode so the size reaches the headset
- ✅ Frame generation per eye: the game's own, picked in its graphics menu, run for each eye (with native stereo and FSR)
- 🧪 A loading circle during the mod's own fades to black, so you know it's loading
- 🧪 A performance meter for the mod's own cost (about 0.04 ms a frame on the game's thread)
- 🧪 Smoother fights in the headset: the headset gets its own GPU queue
- ✅ A health-only HUD (`game_hud.txt`) on one flat panel that follows your body: your health, the game's prompts and
  subtitles. The whole HUD, minimal or off are there too
- ✅ Peripheral cues (`peripheral_cues.txt`): a glow at the edge of your view when you're seen, a pulse when you're
  targeted, and blood from the side you're hit from
- ✅ Menus, maps and loading on a floating screen
- ✅ Steadier rendering, longer sun shadows, and detailed grass further away; grass and flowers aligned for VR
- ✅ Grass that bends away from your body and hands
- ✅ A debug panel low on the left with the frame rate; both stick clicks (L3+R3) hide and show it
- ✅ Ink banners, the mod's and the game's alerts alike; no tutorial pop-ups
- ✅ A quick dark-red edge pulse when a fight starts, with the game's fight-start blur held off
- ✅ Seamless boot (`seamless_boot.txt`): with a save, from calibration straight into the world

## Your body

- ✅ Arms and body follow yours, with a spine that leans and a body that turns to your view
- ✅ Fingers that bend round what you hold, and hands that stop at solid things and buzz when they touch
- 🧪 **The forearm twist** spread along the forearm's twist joints, so the wrist no longer twists like a
  lollipop (`forearm_twist.txt`)
- ✅ **The crouch:** a real crouch or the stick-click tap, sized by your calibration, and tall grass no longer stands you up
- 🧪 **Sneaking** ([how it works](docs/SNEAK.md)): how low you are and how fast you move decide how soon enemies notice
- ✅ A small push toward your target with every melee swing or punch, never with the bow (`lunge.txt`)
- 🧪 **Onryō's Leap:** jump about 2.5 times higher, leap once more in mid-air, and take no fall damage (`jump.txt`);
  in Mushin, jumps run on your own clock
- ✅ Run by swinging your arms: walk, run and sprint by how fast you swing, up to twice the sprint
- ✅ Downed is not dead: the game has the body until it gets up, and the sword flies from your hand when you die
- 🔜 Squeeze gaps and crawlspaces taken by walking into them, with no button

## The weapon system

Every weapon shares one set of rules: the katana, the tanto, their scabbards, the enemies' weapons and the ones still
to come ([the weapon system](docs/WEAPON-SYSTEM.md)).

- ✅ Draw the katana from its scabbard by hand, and sheathe it back, with or without the grip pressed
- ✅ Drop it, throw it, and stick it in the ground, with weight and real physics: weapons bounce off stone, thud into
  dirt, stick in trees and roll down slopes
- ✅ Dual-wield the katana and the tanto, the tanto in a reverse grip, two-handing for any weapon your hands fit on,
  and tosses between hands at your hand's real speed and spin
- ✅ **Ikken Nitō** (一拳二刀, "one fist, two blades"): hold the katana and pinch the tanto with the trigger
- ✅ Clean forward and reverse grips for either hand, and the left hand as the main hand
- 🧪 Force pull for every weapon, enemies' too, with either hand, aimed where your controller points
- ✅ Enemies' swords: pull one in, and it follows your hand until you let go
- 🧪 **Enemies' pole weapons:** spears, halberds, pikes, glaives and bladed staffs; both hands steer a pole along its
  haft, the head cuts, the point stabs and the haft shoves
- 🧪 Shields (still to block, swung to parry, and a shield bash), maces and axes; dropped enemy gear stays about 2 minutes
- 🧪 **One collision layer for every weapon:** any held weapon collides with any other, a weapon lying on the
  ground stops a held one, and shields and maces have real shapes
- 🧪 **The back slot** (`back_slot.txt`): sling a taken weapon over your right shoulder and reach back for
  it; a shield has its own place there. Kept with your equipment
- 🧪 Every weapon stops at your body, walls, rocks and trees
- ✅ A small orange marker over every dropped weapon or scabbard, pulsing within force-pull reach
- 🧪 Wipe the blood off with a pinch of the left trigger, guard to tip

## Combat

- ✅ Real hits: damage by how hard and where you swing, with stabs, heavy swings and thrusts
- ✅ The game's own parries, perfect parries (the mod's perfect parry is the game's), slow motion and counters, from
  the real blade, with one hand or two
- ✅ Enemies block, sidestep and parry you, and several attack at once
- ✅ Sparks where the blade meets steel, trees, walls and rock, and a clash in the controllers
- ✅ **Perfect parries and perfect dodges slow the world,** you at full speed: your next clean cut pulls you in and
  becomes the kill, with the katana or the tanto (`dodge_counter.txt`)
- ✅ Finishers and executions, seen from a camera that steps back to show you both. 🧪 They draw from the game's many
  kill animations and never repeat the last two, and control comes back when the kill is over
- 🧪 **The two-handed beheading:** both hands on the katana, the right trigger held, one strike at the neck
- ✅ **The air dash:** hold the right trigger in the air to leap at an enemy and assassinate them from above
- ✅ **Solid enemies and shields:** a slash bites and stops, a stab goes in and has to be drawn out, and a shield's wood
  stops the blade (`blade_body.txt`, `shield_stop.txt`). 🧪 Hitting a shield sounds like one
- ✅ Brutes press the attack instead of rolling away. 🧪 Solid hits stagger enemies and break their guard
- ✅ Backstabs: a tanto stab at the neck kills from any side, bosses included; hold the trigger to make it the game's
  assassination
- ✅ **Magnetic blocking** (`physical_blocks.txt`): your blade is drawn to the strike and pushed back by it. A held guard
  blocks with a little damage through; a swing into the attack parries
- 🧪 A set number of hits to kill: 5 for most enemies, 6 for brutes and bosses, 8 for Oni and elites, 9 for Oni
  brutes (a head hit counts double)
- 🧪 Enemies rush in to save their friend during your finishers, and a hit can break your kill
- 🧪 Spears: a swing into the shaft parries, a small flick into it is a perfect parry
- 🧪 **Dismemberment** (`dismember.txt`): a hard killing cut across the neck takes the head off (brutes, bosses and
  duelists keep theirs)
  - ✅ The head flies, closed at the neck, above a clean stump
  - ✅ Arms cut by the game's finishers drop free and are pushed away from the body
  - 🧪 **Mushin dismembers every kill**: the head, or the arm nearest the cut
- 🧪 Blood and gashes: a wound where each cut lands, and bloodier blades with every hit
- 🧪 Hit reactions (`hit_react.txt`): an enemy's body gives where you hit it, and brutes give less
- 🧪 Swatting arrows away with the blade
- ✅ Animals can be fought with real cuts and stabs (never your own horse)

## Hand-to-hand (`hand_to_hand.txt`)

- ✅ Punch with your fists, and parry with your forearms; an empty-hand parry never draws the katana
- ✅ Grip and trigger make a fist, and a fist punches even with a weapon in the other hand; open hands never hit
- 🧪 Punches do light damage, wear down a guard and stagger; a hard head punch stuns or knocks a normal enemy down
- 🧪 **The punch dash:** a fast punch at an enemy a few metres away dashes you in and lands; the next chains on
- 🧪 **Raiken** and **Ibuki**, the fist skills (see [Skills](#skills))
- 🔜 The charged punch, a launching kick after a perfect forearm parry, and claws and gauntlets with retractable
  blades (researched)

## Skills

- ✅ **Mushin** ([how it works](docs/MUSHIN.md)): 🧪 hold a weapon and chamber both hands at your ribs, as Raiken's stance
  (since 2026-12-18; the left stick click is the run's again). The world
  slows to a tenth while you keep your speed, hard swings dash you into the nearest enemy, and each strike chains to
  the enemy you look at. A storm rolls in, and clears when you sheathe. 🧪 A toggle for 1 Ki
  - ✅ **Enemy voices slow down with the world** (`voice_slow.txt`)
- ✅ **Iai Flash:** draw the katana at an enemy within about 3 m for your own cut, or up to 8 m away for a dash and
  cut (`iai.txt`: `reach`, `dash_reach`); free
- ✅ **Chi-Homura**, the blood blaze: cast its hand sign with a sword drawn. Every hit
  heals you by a quarter of its damage, and the blade burns 🧪 black and red
- 🧪 **Raiken (雷拳)**, the thunder fist ([how it works](docs/RAIKEN.md)): *"Mushin quiets the blade. Raiken lets the
  storm into the hands."* Mushin's slowed world and storm for your fists; every punch at an enemy out of reach dashes
  you in
- 🧪 **Ibuki (息吹)**, the breath of life ([how it works](docs/IBUKI.md)): *"Breathe in the storm; let it fill you."*
  Fills your Ki at once, with a wind pulse that pushes the grass outward
- 🧪 **Kage-Kubi** (影首): with the tanto in hand, tap the right stick click to blink to an enemy who hasn't noticed you,
  take their head in slowed time, and vanish in smoke, ready to chain
- ✅ **The challenge** ([how it works](docs/CHALLENGE.md)): the left grip on the scabbard and the left thumb on the
  thumb rest call the enemies within 40 m. Your first cut kills the nearest; slash again within 2.0 s to dash to the
  next, up to five in a row. 🔜 The war horn; 🧪 at a fortified place
  the challenge can bring an Oni wave, and a win terrifies the ones left

## Jutsu (hand-sign spells)

🧪 Experimental unless marked; how to cast each is in the [jutsu table](CONTROLS.md#jutsu-hand-signs), the design in
[docs/JUTSU.md](docs/JUTSU.md).

- 🧪 Three ways to cast: the clap (two hands, empowered), the one-hand seal and the fist seal (empowered)
- 🧪 Ki, no cooldowns: each spell costs 1 to 3 Ki
- 🧪 **Bunshin** (the shadow double, Ghost Host before), **Kemuri**, **Chi-Homura**, **Genjutsu**, **Hachiman's Fury**, the **Spirit Dog** and the
  **Guide**
- 🧪 **The jutsu loadout:** equip your jutsu on the VR menu's Jutsu page (6 slots; the secret stays hidden)
- ✅ ⛩ **Shuradō: Kanashibari** (preview): a secret jutsu. Find the sign
- ✅ The mod's own sounds for the hand signs, the clap, the cast and the realm

## Enemies and the world

- ✅ Bigger fights and more groups in the open world (`more_enemies.txt`), and invasions overrun. Use a spare save
  slot: a camp may keep its extras in your save
- ✅ Several melee enemies attack at once, and archers shoot in turns
- 🧪 **Legends Oni** in single player (`oni.txt`, `legends_enemies.txt`): Oni groups beside the Mongols, each
  fighter by the Legends class rules (archers roll away, berserkers guard and answer); **with their Oni
  masks**
- ✅ 🏯 **Fortress reactions** (`fortress_react.txt`): freeing and fortifying camps is verified; 🧪 the rest is new. Free a
  place and it's restored (liberated, villagers back, shops in Komatsu and Azamo); lose one (a failed attempt or a
  death there) and it's fortified, from level 1 (more enemies, smoke) to 3 (a stronghold with two Oni and a counter
  wave). The War table shows the levels. Only the mod's own save is touched, backed up first
- 🧪 **Spawn zones** (`zones.txt`): about 300 automatic zones, your own marks (Ctrl+F7 or the War table),
  all 5 groups of the dead opened, freed areas quiet and fortified areas busier
- 🧪 A red tone in the world near Oni-held camps (`legends_world.txt`), fading when they're dead
- 🧪 More of the dead along the roads
- 🔜 Mongols dressed in their tribes' costumes; a War table zone list

## Gadgets, loot and the VR menu

- ✅ The VR bow: an arrow from the quiver in an archer's pinch, drawn with two fingers and loosed when you let go
- ✅ **Multi-nock:** up to four arrows held and loosed together. 🧪 Arrows curve into the enemy you aim at
- ✅ Gadgets on your body: kunai on the left forearm, thrown the moment you let go, several at once if you like (🧪 up to five).
  They arc into the nearest enemy and stay in the body
- 🧪 **The gadget belt:** the healing gourd, the smoke bomb and the sticky bomb side by side on the armour's
  surface at your real belt line; drawn at the game's depth and lit by its sun
- 🧪 The map scroll (`map_scroll.txt`, off by default): grab the small scroll on your right side and the map opens
- 🧪 Enemies drop loot, with rarities shown by colour; pick it up and let go at its place on your body to equip it
- ✅ The mod's VR menu in brushed ink, one word a button, with a pointer from your index finger
- 🧪 Our own tales on the War table: a war phase, raid and fortress quests, with the Guiding Wind to the one you track
- 🧪 Walk up to a "Collect" reward to take it
- ✅ **The bamboo strike by hand:** one fast, clean cut, and the stalks come apart where the blade went through
- 🧪 **Gadgets cost Ki instead of ammunition** ([Ki](CONTROLS.md#ki-instead-of-cooldowns)), so there's always one to use
- ✅ **The Inventory page**, with drop; 🧪 **Equipment:** wear, stash and drop the mod's gear (the game's Gear tab sends
  you here)
- ✅ **The samurai creator** (Samurai): hair, beard, class look, mask and helmet, shown live with an out-of-body camera.
  Saved per save slot, never in the game's save. 🔜 Class sounds
- 🧪 The War table map, north up, with "you are here"
- ✅ **The training yard** (a page of the VR menu): dummies, 12 lessons on a two-row coach strip, a sparring
  partner; you can't die and ammo isn't used up
- 🔜 Equipment and loot v2 (in testing): armour as loot, the game's own gear from our menu

## Riding

- ✅ The left stick steers, and the view turns with your head
- ✅ Walk or jump into the saddle to mount (RT works too); ✅ the horse comes to a thumb at your mouth again
  (on the thumb rest, or on the stick with Thumb rest: No) or D-pad left
- ✅ The sword drawn from the saddle, and leaping from it onto an enemy; 🧪 the tanto too
- ✅ Room scale in the saddle, with no sliding after you get off
- 🧪 Free reins: grab either rein anywhere, with either hand; push to go, pull to stop, move them to turn, whip them
  to speed up (whichever hand holds the reins steers)

## The start and the story

- ✅ **The spirit start:** a New game plays the intro ride in VR. When the horse goes down, or ✅ when you get
  off it anytime during the beach charge, the screen fades, the prologue is completed for you, and you wake on the
  shore as the onryō with your katana, tanto and armour
- 🧪 **The story is being stamped out:** the intro, the skills, level-up and experience pop-ups stamped, and
  experience stopped (`progression.txt`). No story mode: we're making a new one
- ✅ The red sky and the sun override stay off during the intro and every cutscene

## The launcher, menus and safety

- ✅ Straight to the title menu (the boot movie is skipped), cut down to Start, Load Game and Quit Game
- ✅ A VR main menu in a red, Legends-style realm, with a laser from either hand (Continue, Load, New game,
  Settings, Quit), and an Auto load box in the launcher
- ✅ A separate mod save, "TsushimaVR Save", kept on your PC only (no cloud sync), so back up your saves first
- ✅ The launcher: tested presets, a Flat preset, auto-updates, a controls guide with clips, reports for bug reports,
  and an uninstaller
- 🧪 **The Graphics page:** Headset and Scale as the main control, "Recommended: FSR 4 (tested)", the VR
  upscaling pick, and native stereo's tested set baked in
- ✅ The **Thumb rest** pick, Yes or No, with a warning under Play on a mismatch
- 🧪 PSVR2 ([docs/PSVR2.md](docs/PSVR2.md)): a first-steps card, Controller and Handedness picks, a grip grace with
  Sense controllers, clearer D-pad text. No PSVR2 in-house, so it stays 🧪 until testers confirm it
- ✅ No Visual C++ runtime needed; a crash handler, launch progress and safe mode
- ✅ The NVIDIA driver fix (thanks to phoenx)
- ✅ Signatures for 82 of the game's 85 offsets, so a game update can be followed, and 365 self-tests in every
  build
