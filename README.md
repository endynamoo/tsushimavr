> **🛤️ Beta week: the beta lands Friday, December 18.** This week is a feature freeze: native stereo finished, fortresses that react when you win or lose them, new Oni enemies, the secret jutsu Shuradō: Kanashibari, and the VR menu. Then polish. [The plan](#beta-week-december-1418) · Latest: [v0.3.2](docs/release-notes/v0.3.2.md), 🧪 native stereo in the launcher.

<p align="center">
  <img src="assets/tanto-leader.gif" width="49%" alt="One tanto stab to the neck drops a camp leader">
  <img src="assets/mushin-final.gif" width="49%" alt="Mushin: the world slows and each cut chains to the next enemy">
  <img src="assets/enemy-sword.gif" width="49%" alt="A fallen Mongol's saber force-pulled into the hand and used for the next kill">
  <img src="assets/onryo-leap-2.gif" width="49%" alt="Onryō's Leap over the treetops, a second leap in mid-air, down to the beach">
</p>

*One tanto stab, Mushin's slowed time, an enemy's own sword, and Onryō's Leap: all with your own hands, in the headset. More clips [below](#clips).*

# Genkō: Fallen Tsushima

*Formerly **TsushimaVR**. Only the name changed: the repository stays [endynamoo/tsushimavr](https://github.com/endynamoo/tsushimavr), and the launcher (`TsushimaVR.exe`), the mod's files, your saves and updates are unchanged. Genkō (元寇) is the name of the Mongol invasions of Japan: in this world Jin died on the bridge, and Tsushima has fallen.*

**Rolling pre-beta: v0.3.2, the Shura update (修羅)** · Total working hours: **146** · Update from the launcher (Auto update, or Settings → Help → Check updates).

*The last number of the version goes up with every change that lands, so it shows how far the mod has come.*

> **Ki (気) replaces cooldowns.** Skills and jutsu cost Ki, and nothing has a cooldown: you "cool down" when you die. See [Ki](#ki-instead-of-cooldowns).

> **Jin buffs incoming.** Combat is tough right now. The plan is to buff both sides each update, Jin and the enemies, until it gets truly wild, and only then think about nerfing anything.

A **VR-first total conversion built on Ghost of Tsushima: Director's Cut** (PC). You play in
first person in a headset. Jin's body follows yours, and you fight with your own hands: draw,
swing, parry, throw and pull back the katana and the tanto, punch and parry with your
forearms, shoot the bow and throw gadgets.

**▶ Dev clips and Shorts on YouTube: [@sudosecretformula](https://www.youtube.com/@sudosecretformula)** · [The alpha trailer (47 s)](https://github.com/endynamoo/tsushimavr/releases/download/v0.1.263/TsushimaVR-trailer.mp4)

**🔬 How this is built:** an AI research effort to find the edge of what is possible: [AI Research Notes](docs/AI-RESEARCH.md)

> ### 🔀 Looking for VR in the original Ghost of Tsushima? Use GoTVR.
>
> **[GoTVR by YouBungy](https://github.com/YouBungy/GhostofTsushimaVR)** is a 6DoF, motion-controlled VR mod for Ghost of Tsushima: Director's Cut. It covers the game you know: the story, the open world and the combat, in VR. **If you want to play vanilla Ghost of Tsushima in VR, that's the mod for you.** Go give it a star and support it. Their README credits our collision code, and we're glad to share it.
>
> **This project goes in a different direction: it's a total conversion.** We're building a fan-made **"1.5" expansion** on top of Ghost of Tsushima. We take content from the **Legends** mode (its enemies, classes and gear) and use it to build a **new single-player experience**, with new VR gesture attacks made for your hands. GoTVR and Genkō: Fallen Tsushima play differently. They're two separate mods for two different experiences.
>
> **To avoid confusion, this project now has its own name: Genkō: Fallen Tsushima.**

## Beta week (December 14–18)

The beta is a **feature freeze**: everything below goes in this week, then we polish it as smooth as we can.
Work lands every day in one update, **"Stairway to Beta, Day N"**. 🧪 marks what stays experimental.

- **Done already:** fundamental combat, jutsu (one-handed too), ragdoll deaths and a more physical body.
- **Monday:** 🧪 **native stereo, finished**: the same detail radius in both eyes, FSR with its own history in each eye,
  a higher frame rate, and the last flicker between the eyes. A check that the intro rides through to the beach.
- **The world reacts:** 🏯 **fortresses that win and lose.** Free one and it's restored: villagers come back, then
  shops. Lose one and the Mongols fortify it, with more of their culture around it and more enemies. Plus 👹 **Legends
  Oni** with their masks and rules, ⛩ **Shuradō: Kanashibari** (a preview), and one collision layer that every weapon
  inherits, so enemy weapons collide with everything.
- **The VR menu:** equipment and the war table on one menu, research into the VR menu replacing the game's own
  inventory, a **jutsu loadout** you equip yourself, research for a **samurai creator** (heads, bodies, voices), and
  cleaner dismemberment.
- **If there's room:** the samurai creator's first version, and claws and gauntlets (research).
- 🧪 **PSVR2** ([docs/PSVR2.md](docs/PSVR2.md), needs a PSVR2 tester): a first-run controls card, Settings → Hands
  → 🧪 Controller (Auto / Sense) and 🧪 Handedness (Auto / Right / Left). With Sense controllers a held sword's grip
  gets a little margin, touch buzzes need a squeeze, and the right hand draws. The D-pad (right stick in, push the
  left stick) already works on Sense. Without the headset in-house these ship 🧪 experimental until testers confirm them.
- **Thursday:** the freeze: crashes, smoothness, notes. **Friday: the beta.**

**After the beta:** small ways to gather resources at freed villages and stables (fishing a pond, picking herbs).

## The latest release: v0.3.1, the Shura hotfix

[v0.3.1](docs/release-notes/v0.3.1.md) (2026-12-12) is a hotfix on top of the pre-beta:

- 🧪 **Native stereo:** both eyes rendered in the same frame, each with its own buffers, shadows, fog and
  anti-aliasing history. It's opt-in (Graphics → 🧪 Native stereo) and heavier than alternate eye rendering. Use
  **SMAA** with it ([picture settings](#picture-native-stereo-and-resolution)).
- **The thumb-rest hotfix:** on controllers without a thumb rest (PSVR2, Index, Vive, WMR, Pico), your thumb resting
  on the stick works instead, for the horse call, the one-hand seal, Raiken, Ibuki and the challenge start. Pick it
  in the launcher: Controls → 🧪 Thumb rest (Yes or No; the launcher warns under Play if your controllers disagree).
- **A sharper picture:** the game always runs in Window mode, so the resolution you pick reaches the headset, and
  Auto uses your headset's own eye size. 🧪 Headset and Scale, the main graphics control, at the top of the Graphics page.
- **Fewer crashes after dying,** fixed at the source.
- **Brute gear:** pick up Heavy Shieldmen's shields (still to block, swung to parry) and brutes' maces and axes.
  Dropped enemy gear stays about 2 minutes.
- **Calibration once:** only on your first start; Recalibrate is on the VR main menu.

### The pre-beta: v0.3.0, the Shura update

The pre-beta (2026-12-11) is a full release on top of the Onryō update; its
[release notes](docs/release-notes/pre-beta-draft.md) and [the changelog](CHANGELOG.md) list everything. Fixes after
it ship as rolling updates (the version on the top line). The highlights:

- **The spawner crash fixed at its root,** and a crash at Jin's death guarded against.
- **Perfect parries count in the game:** the mod's perfect is the game's own perfect parry (seen in the headset).
- **The stuck "New Ghost Weapon" card is gone,** switched off where the game makes it.
- 🧪 **Jutsu:** seven hand-sign spells, cast with both hands (empowered), one hand while the other holds a weapon,
  or two fists in hand-to-hand. Genjutsu is new: the next blow that would kill you swaps you with your killer.
- 🧪 **Ki instead of cooldowns:** one pool of up to 5 Ki for every skill and jutsu, earned by fighting well.
- 🧪 **Raiken** (Mushin for your fists) and **Ibuki** (a breath that fills your Ki), from a karate stance.
- 🧪 **Parries only:** a still blade no longer blocks; swing into the attack to parry.
- 🧪 **Dash-kills:** after a perfect parry or a perfect dodge, your next swing dashes Jin in and kills.
- 🧪 **The punch dash:** punch at an enemy a few metres away and Jin dashes in with the blow.
- 🧪 **Enemy weapons:** swords, spears, halberds, pikes, glaives and bladed staffs, two hands steering a pole.
- 🧪 **Decapitations:** a hard killing cut across the neck takes the head off (not brutes, bosses or duelists).
- 🧪 **The view in finishers and assassinations:** an enemy's head or body that comes into the eye is
  gently pushed out of the view and hidden until the kill ends, instead of being cut open.
- 🧪 **Hit reactions** (off by default): a punch snaps an enemy's head back with the blow.
- 🧪 Groundwork: the game's 80 weapon types read for future weapons, the Legends spawn-in effect for the spirit,
  and a log-only probe for mesh slicing.

### The update before it: v0.2.36, the Onryō update

[v0.2.36](https://github.com/endynamoo/tsushimavr/releases/tag/v0.2.36) (2026-12-10). What's new in it is marked
**New:** under [Features](#features). The highlights:

- **Onryō's Leap:** Jin jumps about 2.5 times higher, leaps again in mid-air, and takes no fall damage.
- **Run by swinging your arms,** up to twice Jin's sprint.
- **New ways to fight:** both blades in one fist (Ikken Nitō), a sword in one hand and a fist in the other, bare
  hands, and enemies' swords taken with a force pull.
- **Skills:** Mushin keeps Jin at full speed and drains Resolve; Chi-Homura's blade burns black and red.
- **The tanto:** a held trigger makes a neck or head stab the game's own assassination.

The update before it, **0.2, the Samurai update** (2026-12-09), brought the spirit start, bigger enemy groups, the
challenge's chain-slash and the mod's own VR menu.

## Download and play

**Get the newest release:** [Releases](https://github.com/endynamoo/tsushimavr/releases/latest). Each one has the
launcher (`TsushimaVR.exe`) and the zip, with the install steps on the release page ([installing](docs/INSTALL.md)).
The first open alpha was [v0.1.263](https://github.com/endynamoo/tsushimavr/releases/tag/v0.1.263) (2026-12-05).

You need Ghost of Tsushima: Director's Cut on PC, an OpenXR headset with motion controllers, and a GPU that can
render the game twice. The launcher checks the game's version, the gamepad driver (ViGEmBus) and the OpenXR runtime
before you play.

**It's a rolling pre-beta.** Fixes and features ship as soon as they're made, as numbered releases (0.3.x now). In the
launcher, tick **Auto update (recommended)** on the home screen, or use **Settings → Help → Check updates**. The
version you're on is shown under the launcher's name.

> **⚠️ Back up your save.** 0.2, 0.3 and the coming updates (the Big Crunch) change the game's own progress. They complete
> story tasks (0.2's spirit start completes the prologue), free and retake villages, and keep their own save next to
> the game's. Back up your save folder before playing (`Documents\Ghost of Tsushima DIRECTOR'S CUT\`, one folder per
> Steam account; with OneDrive it's under `OneDrive\Documents`), and use a **fresh save slot** for the mod, not your
> main playthrough.

**How to play:**

1. **Start a New game in VR.** The intro ride plays in the headset; when the horse goes down the screen fades, and you
   wake on the shore as the spirit of Jin, an adult and alone, with your katana, tanto and armour. If you can't move
   on the shore, restart the game.
2. **Play the open world:** fight, explore and ride. The controller's menu button opens the mod's VR menu; the
   game's own menus are under **Game menu** there, on a floating screen. Sometimes you have to hold A or press B to
   leave them.
3. **Tell us what breaks.** Please [open an issue](https://github.com/endynamoo/tsushimavr/issues/new) with the
   launcher's report, the mission's name and what happened. Check [Known issues](#known-issues) first. Most new
   features have an off switch in the launcher if something feels wrong.

### Picture: native stereo and resolution

All on the launcher's **Settings → Graphics** page. The ones marked 🧪 are experimental: new, not fully tested, and
they may change.

![Graphics: the Headset and Scale at the top, native stereo, the FSR 4 recommendation, the presets, and the VR upscaling and frame generation](assets/launcher-graphics.png)

- 🧪 **Headset and Scale, the main graphics control (top of the page):** they set how many pixels each eye renders,
  the biggest effect on sharpness and frame rate. Start at your headset's preset, 100%; lower it for more frame rate,
  raise it for sharpness. Presets for the Quest 2, 3, 3S and Pro, PSVR2, Index, Pico 4, Pimax, Bigscreen Beyond 2,
  Reverb G2 and Vive Pro 2; **Auto** uses your headset's own eye size. The Scale goes from 50% to 200%.
- The game always runs in **Window** mode, so the size you pick reaches the headset, not your monitor's.
- 🧪 **Native stereo** (off by default, opt in): both eyes rendered in the same frame. Off, the mod uses **alternate
  eye rendering**: one eye per game frame, so the two eyes are a frame apart, and a smooth 72 pairs a second needs
  about 144 fps. Native stereo is heavier; lower the Scale for more speed.
- **Recommended: FSR 4 (tested).** With native stereo, each eye gets its own FSR history (FSR 4 on a Radeon RX 9000,
  from AMD's driver). **VR upscaling** (the VR settings) picks it: **Automatic** is FSR native AA per eye, and **FSR
  Quality upscaling** gives the most frame rate. SMAA stays selectable. DLSS and XeSS per eye are being worked on
  (🧪 soon): they stay selectable but are marked as not per eye yet. The line above the presets says what VR uses and
  why.
- 🧪 **Frame generation (FSR, per eye)** (the VR settings): the mod's own FSR frame generation, a made frame between
  the eye pairs, each eye on its own. It needs native stereo and an FSR pick. The game's own frame generation stays
  off in VR (it mixes the eyes); the Flat settings keep it, and V-Sync, as before (V-Sync is hidden in VR: the headset
  paces the frames).

## Controls

### Moving, menus and riding

| Controller | Action |
|---|---|
| Left stick | Move where you look |
| Right stick | Turn |
| Right stick click | Tap to crouch or stand, hold 0.8 s to recenter (it buzzes). With the tanto in hand and an enemy in front: Kage-Kubi |
| Hold the right stick click, then push the left stick | D-pad, on every controller (PSVR2 Sense too; start the push within 0.8 s) |
| Left stick click | L3 (run, gallop). With the left grip on the scabbard and the sword in it: Mushin on and off |
| Both stick clicks (L3 + R3) | Hide or show the frame-rate panel |
| Left menu button | The mod's VR menu (Resume, Game menu, Map, Equipment, Settings, Quit); press again or B to close |
| A quick clap (both grips and triggers, palms together at your chest, let go at once) | Also opens the VR menu |
| A / B (right), X / Y (left) | A / B, X / Y (A jumps; A again in the air is Onryō's second leap) |
| Triggers | LT, RT |
| Hold A for 2 s in a cutscene | Fast-forward it (B stops); off by default, turn it on with `cutscene_skip.txt` or the launcher |
| Swing your arms | Walk, run and sprint by how fast you swing; past a sprint, faster arms take Jin up to twice his sprint |
| Crouch for real, or tap the right stick click | Crouch and sneak: enemies notice a crouched Jin more slowly |
| Walk or jump into the saddle, or RT near your horse | Mount |
| Grip a rein (either hand, anywhere) | Take the reins: push to go, pull to stop, move to turn, whip to speed up |
| D-pad left, or a thumb on a thumb rest (or, on controllers without one, resting on the stick) with the hand at your mouth | Call the horse |
| Left grip on the scroll on the right forearm (with `map_scroll.txt`) | Open the map; let go to close it |

### Weapons, fists and gadgets

| Controller | Action |
|---|---|
| Right grip | Hold to draw and keep hold of a weapon. Let go to drop, throw or put it away. Pointed at a dropped weapon, pulls it to your hand. Otherwise RB |
| Left grip | Hold the scabbard, or pull a weapon to your hand. Otherwise LB |
| Point at a dead enemy's sword, spear, halberd, pike, glaive or bladed staff and grip | 🧪 Pull it into your hand; a pole is steered with both hands along its haft |
| Swing into an attack | Parry. 🧪 Parries only: a blade or forearm held still in the way no longer blocks |
| After a perfect parry (katana) or a perfect dodge, swing | 🧪 Dash-kill: Jin dashes to the attacker and kills him (elites and bosses take a heavy hit instead) |
| Empty hands | The grip alone points the index finger and raises the thumb; grip and trigger make a fist, and a fist punches |
| Punch at an enemy a few metres away | 🧪 The punch dash: Jin dashes in and the punch lands; the next punch soon after chains to another enemy |
| Hold the trigger with the tanto out, then stab the neck or head | The game's own assassination, from either hand |
| Right trigger held 0.5 s with a sword in the right hand (the katana or a taken sword, not the tanto) | 🧪 Chi-Homura on and off |
| Draw the katana fast and across, at an enemy in front | Iai Flash |
| The left grip on the scabbard, the left thumb on the thumb rest (or, on controllers without one, resting on the left stick) | Start a challenge: the enemies within 40 m come at you |
| Slash again within 2.0 s after a challenge cut | Chain-slash: dash to the next enemy and cut him down (up to five) |
| Both fists (grip and trigger), thumbs ON the thumb rests (or, without thumb rests, resting on the sticks), chambered at your ribs | 🧪 Raiken on; the same stance held 1 s, or taking a weapon, ends it |
| Both fists (grip and trigger), thumbs OFF the thumb rests (or off the sticks), still at your ribs, nothing in your hands | 🧪 Ibuki: fills your Ki at once |
| Left grip behind the left shoulder, right grip behind the right hip | Take the bow, and an arrow from the quiver; draw past the bow and let go to shoot |
| Right grip at the left forearm / right hip / chest / over the right shoulder | Take a kunai / the healing gourd / a sticky bomb / a smoke bomb. Throw by letting go; drink from the gourd with its hand's trigger at your mouth |

### Ki instead of cooldowns

🧪 **Ki (気)** is the mod's own pool for its skills and jutsu. You hold up to **5 Ki** and start a session with 3.
**Nothing has a cooldown:** Ki is the only limit, and you "cool down" when you die (after a respawn or a load you
have at least 2 Ki). You earn Ki by fighting well: a perfect parry 0.5, a perfect dodge 0.4, a parry 0.1, a kill
0.25, a decapitation 0.5, a hand-to-hand kill 0.35. Out of combat it slowly fills back up to 1. **Ibuki** fills it
at once. The game's own Resolve (healing, reviving) is separate and untouched. Tune it in `ki.txt`
([mod settings](docs/MOD-SETTINGS.md)).

| Skill | How | Ki |
|---|---|---|
| 🧪 **Mushin** (無心) | Left grip on the scabbard (sword sheathed), click the left stick: a toggle; click again or sheathe to end | 1 |
| 🧪 **Raiken** (雷拳) | The fists chambered at your ribs, thumbs on the thumb rests (or on the sticks without them): a toggle | 1 |
| 🧪 **Ibuki** (息吹) | The same chamber, thumbs off the thumb rests (or off the sticks), while Ki isn't full | free (fills Ki) |
| 🧪 **Kage-Kubi** (影首) | The tanto in hand, tap the right stick click | 1 |
| **Iai Flash** (居合) | Draw the katana fast at an enemy | free |
| 🧪 **Chi-Homura** (血焔) | Right trigger held 0.5 s with a sword in the right hand, or its sign: a toggle | 1 |
| 🧪 **Jutsu** | Hand signs (below) | 1 to 3 |

### Jutsu (hand signs)

🧪 Every jutsu is experimental. There are three ways to cast them:

- **Two hands (the clap): EMPOWERED.** With nothing in your hands, hold both grips and both triggers with the palms
  together in front of your chest for a moment; a hum in the controllers says the seal is ready. Then tip a hand
  about 90° (the fingertips **forward**, away from your chest, or **back** toward you) and hold it a moment. Let a
  grip go to cancel. A two-hand cast is **empowered**: a much stronger spell for about a quarter more Ki.
- **One-hand seal: plain.** For when the other hand holds a sword or a spear, or between punches. Make a fist with
  one free hand, with **all three**: grip, trigger and your thumb on the thumb rest (on controllers without one, resting on the stick), so grabbing never seals. Hold it
  still at the **centre of your chest**, then tip it **forward**, **back**, **in** (toward your body's middle) or
  **out**. The two-hand spells are a tip **out** first, then a second tip.
- **Fist seal: EMPOWERED.** In hand-to-hand, both fists (grip and trigger) knuckle to knuckle at the middle of your
  chest, then tip them the same way as the one-hand seal. It counts as a two-hand cast.

| Jutsu | Two-hand sign (the clap) | One-hand seal and fist seal | What it does | Ki | Empowered (two hands) |
|---|---|---|---|---|---|
| **Ghost Host** | Right hand forward | Forward | A toggle: echoes of Jin fight on your side, striking every few seconds and with each of your swings, until you make the sign again or Ki runs out (each echo hit and each hit you take costs a little Ki) | 2 | 1.5× the ghosts |
| **Kemuri** (煙) | Right hand back | Back | A smoke bomb at your feet, to vanish | One of your smoke bombs, or 1 without one | Three bombs: a wall of smoke |
| **Chi-Homura** (血焔) | Left hand forward | In | A toggle: the blade burns black and red, and every hit you land heals Jin by a quarter of its damage. Also the right trigger with a sword | 1 | Twice the heal |
| **Genjutsu** (幻術) | Both hands forward | Out, then forward | The sky turns black. The next blow that would kill you doesn't: you and your killer swap places in smoke and slow motion, and you stab him in the back. The fight goes on. The sign again ends it | 2 | You're left with half your health, not a quarter |
| **Hachiman's Fury** | Both hands back, then both forward | Out, then back | A chain of dash-cuts through up to 3 enemies | 3 | Up to 5 enemies |
| **Spirit Dog** | Left hand back, right hand forward | Out, then in | A dog fights on your side for 20 s | 2 | 30 s |
| **Guide** (the VR menu) | Left hand back | Out, then out | Opens the mod's VR menu | free | — |
| ⛩ **Shuradō: Kanashibari** (修羅道・金縛り) | A secret sign. Find it | — | A secret jutsu: the onryō can take its enemies to the realm they sent it to (Next Week) | ? | — |

A spell that is still running (Ghost Host up, Chi-Homura burning) is turned off by casting it again. The signs are
in `hand_signs.txt` and the costs in `ki.txt` ([how jutsu work](docs/JUTSU.md)).

The settings files, and what each one does, are in the [current status](docs/STATUS.md#live-settings) and
[mod settings](docs/MOD-SETTINGS.md). The launcher changes them too.

### The launcher

Install, update, settings and the controls guide, before the game starts.

| | |
|---|---|
| ![The launcher's home: Play, the preset, the headset, and auto update](assets/launcher-home.png) | ![Graphics: the experimental Headset and Scale at the top, native stereo, the FSR 4 recommendation, the presets, and the VR upscaling and frame generation](assets/launcher-graphics.png) |
| *Home: Play, with the headset and auto update* | *Graphics: presets, 🧪 Headset, 🧪 Scale and 🧪 Native stereo* |

The mod's own settings are `.txt` files in the game folder: the launcher never changes them, except the picks marked
🧪 on its Graphics and Controls pages ([mod settings](docs/MOD-SETTINGS.md)).

### The controls guide

Every control on a card, with the controller's buttons lit: on foot, with the sword, riding, with the bow and
gadgets, and in menus. Above the cards, the 🧪 **Thumb rest** pick: on controllers without a thumb rest, pick **No**
and rest your thumb on the stick instead: touched, not pressed. The mod never switches by itself; if your
controllers report otherwise, **⚠ Check Thumb Rest Settings** shows under Play.

| | |
|---|---|
| ![The controls guide, on foot: move, walk in your room, turn, with the experimental Thumb rest pick above the cards](assets/launcher-controls-on-foot.png) | ![The controls guide, the sword: draw it, hold the scabbard, the thumb push, with the Thumb rest pick above](assets/launcher-controls-sword.png) |
| *On foot, with the 🧪 Thumb rest pick* | *The sword* |
| ![The controls guide, menus: the motion guide, the cutscene skip, pause and map](assets/launcher-controls-menus.png) | ![The title menu: Start, Load Game and Quit Game on the left, and a small Options in the corner, over the katana in the silver grass](assets/title-menu.gif) |
| *Menus* | *The title menu* |

## Features

**✅** has been confirmed in the headset. **🟡** is built and on, but not confirmed yet. **🧪** is experimental: new, not fully
tested, and it may change (where it's off by default, turn it on with its settings file). **🔜** is coming.
**New:** is new in the Onryō update; **Pre-beta:** is new in the Shura update.

### VR and the view

- ✅ The game in an OpenXR headset, in stereo 3D, with matched left and right images
- ✅ First person from your head with 6DoF, and recentering (hold the right stick click)
- ✅ Room scale: walk in your room, and Jin steps his feet to follow
- ✅ A fixed camera anchor on Jin's upper body, so you never see inside his body
- ✅ Jin's head and helmet hidden only in your view, so his shadow keeps its head and helmet
- ✅ New: his head follows your headset, so his shadow nods and turns with you
- ✅ The HUD on floating panels, and menus, maps and loading on a floating screen
- 🧪 The game's HUD on, minimal or off in the headset (`game_hud.txt`): minimal keeps subtitles, the
  heal/revive prompt, cards and the prompts in the world; off shows the world alone. Menus, map and the mod's own
  banners always show, and the first step toward our own VR HUD
- ✅ Steadier rendering: anti-aliasing (SMAA), longer sun shadows, and detailed grass further away
- ✅ Grass that bends away from Jin's body and hands as you walk through it
- ✅ Grass and flowers aligned for VR: no bands or popping, every detail change blends over 3 s, and both eyes match
  (`foliage.txt`)
- 🔧 Sharpness: each eye sharpened on its own (`upscale.txt`): backlogged
- ✅ **Alternate eye rendering (AER):** one eye per game frame; the default
- 🧪 **Native stereo** (opt in: Graphics → 🧪 Native stereo): both eyes rendered in the same frame, each with its own
  buffers, sun and moon, occlusion, fog and anti-aliasing history. Heavier than AER. **FSR 4 per eye is recommended** (tested;
  SMAA stays selectable); DLSS and XeSS per eye are being worked on ([picture settings](#picture-native-stereo-and-resolution))
- 🧪 FSR per eye (`upscale.txt` `fsr per_eye`, testing): the game's FSR with its own history for each eye, with native stereo
- 🧪 Headset-shaped resolution: the game renders at your eye's own size and shape, with 🧪 Headset presets and a
  50–200% 🧪 Scale, the main graphics control at the top of the launcher's Graphics page; the game always runs in
  Window mode so the size reaches the headset
- 🧪 FSR frame generation per eye: the VR settings' Frame generation box on the launcher's Graphics page (needs native
  stereo and FSR); the game's own frame generation stays off in VR
- 🧪 Smoother fights in the headset: the headset gets its own GPU queue, so its frame rate no longer drops behind a
  busy game in big fights
- ✅ A debug panel in the headset, low on the left, showing the frame rate; both stick clicks (L3+R3) hide and show it
- 🔜 The HUD stays clean when Jin is hit: the red flash stays in the world
- ✅ The game's pop-ups and its notification banner are smaller and closer to the centre, each on its own panel
- 🔜 The game's level-up and new-item cards held on a small panel of their own, with no flicker (the item banner is
  turned off in this update)
- ✅ No tutorial pop-ups (they can be turned back on)
- 🔜 The flat game's progression cards (unlocks, rewards, level-ups) stamped out (`progression.txt`); see
  [Cutscenes and the story](#cutscenes-and-the-story) for experience itself
- ✅ A quick dark-red edge pulse when a fight starts, and the game's fight-start blur is now held off entirely
- ✅ Seamless boot (`seamless_boot.txt`): with a save, from calibration to black, then a fade straight into Jin, with
  no title, menu or loading screen

### Jin's body

- ✅ Jin's arms and body follow yours, with a spine that leans and a body that turns to your view
- ✅ Fingers that bend round what you hold, and hands that stop at solid things and buzz when they touch
- ✅ Sneaking: crouching for real crouches Jin, and enemies notice a crouched Jin at half speed
- ✅ New: a small push toward your target with every melee swing or punch, never with the bow (`lunge.txt`)
- 🧪 New: **Onryō's Leap**: Jin jumps about 2.5 times higher, leaps once more in mid-air, and takes no fall damage (`jump.txt`)
- 🔜 Squeeze gaps and crawlspaces taken by walking into them, with no button (loot, doors and shrines are left alone)
- ✅ Run by swinging your arms: walk, run and sprint by how fast you swing; new: past a sprint, faster arms take Jin
  up to twice his sprint speed
- ✅ Downed is not dead: the game has his body until he gets up, and the sword flies from his hand when he dies (no way to bring him back yet)

### The weapon system

Every weapon shares one set of rules: the katana, the tanto, their scabbards, and the weapons still to come
([the weapon system](docs/WEAPON-SYSTEM.md)).

- ✅ Draw the katana from its scabbard by hand, and sheathe it back, with or without the grip pressed
- ✅ Drop it, throw it, and stick it in the ground, with weight and real physics: weapons bounce off stone, thud into
  dirt, stick in trees and roll down slopes
- ✅ Dual-wield the katana and the tanto; they collide with each other
- ✅ The tanto in a reverse grip: sneak stabs and assassinations
- ✅ Two-handing for any weapon your hands fit on: the first hand leads, and the fingers interlock on the tanto
- ✅ Tosses between hands at your hand's real speed and spin; a hard spin flips the grip
- 🧪 Force pull for every weapon, enemies' swords included, with either hand, aimed where your controller points
  (palm up, down or sideways); a weapon stuck in the ground always comes out
- ✅ Enemies' swords: pull one in, and it follows your hand until you let go
- 🧪 Pre-beta: **enemies' pole weapons** (`enemy_weapons.txt`: `take`, on): spears, halberds, pikes, glaives and
  bladed staffs, taken like a sword. Both hands steer a pole along its haft; the head cuts, the point stabs and the
  haft shoves (`nopoles` keeps to swords)
- ✅ Force pull at any angle of the wrist, aimed by your reach as well as where you point
- ✅ Two-handing without snaps: the blade stays where it is when the leading hand changes
- ✅ Clean forward and reverse grips for either hand, and the left hand as the main hand
- ✅ **Ikken Nitō** (一拳二刀, "one fist, two blades"): hold the katana and pinch the tanto with the trigger.
  *Musashi held a sword in each hand; the onryō holds both in one.*
- 🧪 Every weapon stops at Jin's body, walls, rocks and trees; a weapon that sinks into the ground is lifted back out
- 🧪 The tanto's sheath held the way you hold the katana's hilt, with the other hand drawing the tanto, and the tanto
  never sheathes itself on a block
- ✅ Dropped-weapon finder: a small orange marker over every dropped weapon or scabbard, even in tall grass, that
  pulses within force-pull reach
- 🧪 Wipe the blood off with a pinch of the left trigger: one full stroke from the guard to the tip cleans the blade
- 🔜 Your equipment is remembered with each save: what you carry, and a tanto left in the world stays where it lay

### Combat

- ✅ Real hits: damage by how hard and where you swing, with stabs, heavy swings and thrusts
- ✅ The game's own parries, perfect parries, slow motion and counters, from the real blade, with one hand or two
- ✅ Enemies block, sidestep and parry you, and several attack at once
- ✅ Sparks where the blade meets steel, trees, walls and rock, and a clash in the controllers
- ✅ Finishers and executions
- ✅ The tanto's perfect parry, then a stab: the game's own impale, with the tanto kept in your hand
- 🧪 A set number of hits to kill: 5 for most enemies, 6 for brutes and bosses, 8 for Oni and elites, 9 for Oni
  brutes (a head hit counts double); open-world fights no longer cut your damage to a third
- ✅ Backstabs: a tanto stab at the neck kills from any side, aware or not, bosses included; tanto stabs hit as hard as
  the katana
- ✅ New: hold the trigger with the tanto out to make a neck or head stab the game's assassination, from either hand; without it the stab still kills
- 🧪 New: enemies rush in to save their friend during your finishers and assassinations, and a hit can break your kill
- ✅ The mod's perfect parry counted as the game's own perfect parry (pre-beta, seen in the headset)
- 🧪 New: perfect parries twice as easy and perfect dodges 15% easier
- 🧪 With the tanto, a perfect dodge goes to the tanto's impale; if the game refuses, the mod's own counter strikes
- 🧪 Pre-beta: parries only (no guard). Holding the blade (or a forearm) still in an attack's path no longer blocks it: the hit
  lands. Swing into the attack to parry; the word `guard` in `physical_blocks.txt` brings plain blocks back
- 🧪 Spears: a swing into the shaft parries, a small flick into it is a perfect parry, and a met parry
  never leaks damage
- 🧪 Dismemberment: a killing cut across the neck or a limb takes it off, instead of the game's finisher
  - 🧪 Pre-beta: decapitations by a hard killing cut across the neck (`dismember.txt` `head_across`, `head_power`);
    brutes, bosses and duelists keep their heads
  - 🧪 Beta: a clean cut. The head comes off as in the game's own decapitation, leaving the neck stump with nothing
    stretched (`head_fly puppet` brings back the flying head, which stretches the neck). Arms cut by the game's
    finishers drop free of the body and fall away from it
- 🧪 Pre-beta: hit reactions (`hit_react.txt`, off by default): a punch snaps an enemy's head back with the blow
- 🧪 Blood and gashes: a wound where each cut lands, and both blades get bloodier with every hit
- ✅ Perfect dodge with the katana, then a swing: the counter strike (the game still refuses its dive strike)
- 🧪 Pre-beta: **dash-kills** (`dodge_counter.txt`). After a perfect parry with the katana (whether the game slowed
  time or not) or a perfect dodge, your next real swing, in any direction, dashes Jin to the attacker (or the
  nearest enemy in view) and kills him through his guard; elites and bosses take a heavy hit instead
- 🧪 Swatting arrows away with the blade
- ✅ Animals can be fought with real cuts and stabs (never your own horse)

### Hand-to-hand (`hand_to_hand.txt`)

- ✅ Punch with your fists, and parry with your forearms; an empty-hand parry never draws the katana
- ✅ Grip and trigger on an empty hand make a fist, and a fist punches even with a weapon in the other hand; open hands
  never hit, and a fist grabs nothing
- 🧪 Punches do light damage, wear down a guard and stagger; a hard punch to the head stuns and knocks him back
  (elites lose their guard, bosses stagger)
- 🧪 A hard head punch knocks a normal enemy down, with the game's own fall and get-up (elites stumble)
- 🧪 Pre-beta: **the punch dash** (`hand_to_hand.txt` `dash`): a fast punch aimed at an enemy a few metres away dashes
  Jin to him in real time and the punch lands as he arrives; the next punch soon after chains to another enemy.
  Not while you run by swinging your arms
- 🧪 Pre-beta: **Raiken** and **Ibuki**, the fist skills (see [Skills](#skills))
- 🔜 Coming: the charged punch, Jin's launching kick after a perfect forearm parry, and hand-to-hand weapons such as
  iron claws and gauntlets with retractable blades

### Skills

- ✅ **Mushin** ([how it works](docs/MUSHIN.md)), the focus: with the left grip on the scabbard, click the left stick.
  The world slows to a tenth while Jin keeps his speed. Hard swings dash him into the nearest enemy, and each strike
  chains to the enemy you look at. A storm rolls in with lightning, and clears when you sheathe. Click again, or
  sheathe, to end it.
  - ✅ New: Jin moves at normal speed in the slowed world and runs at twice his sprint
  - 🧪 New: a toggle: it costs 1 Ki once and runs until you click it off (`mushin_drain`/`mushin_swing` in ki.txt
    bring back a running cost)
- ✅ **Iai Flash:** draw the katana at an enemy within about 4 m in front for your own cut, or up to 20 m away
  for a dash and cut (`iai.txt`); it costs no Ki. New: sheathing after a parry no longer waits 1.5 s, so the next flash is ready sooner
- ✅ **Chi-Homura**, the blood blaze: with a sword in the right hand (the katana or a taken enemy sword, not the
  tanto), hold the right trigger for half a second; no scabbard grip. No cooldown: Ki is the only limit.
  It is a toggle: until you hold the trigger again (or make its sign again) every hit you land heals Jin by a
  quarter of its damage, for 1 Ki once, and the blade burns with the game's own fire; sheathing keeps it lit for
  the next draw (the fire is new and untested)
  - 🧪 New: black and red fire that runs up the blade as it lights and dies back down as it ends (`fx color` for other colours)
- 🧪 New: **Raiken (雷拳)**, the thunder fist ([how it works](docs/RAIKEN.md), `raiken.txt`): *"Mushin quiets the
  blade. Raiken lets the storm into the hands."* Close both fists (grip and trigger), thumbs on the thumb rests (or, on controllers without one, resting on the
  sticks), and
  chamber them at your ribs like a karate stance for a moment: Mushin's slowed world and storm, for 1 Ki, but for
  your fists. No one-hit kills: punch as fast as you like, and every punch aimed at an enemy out of reach dashes
  Jin into him and lands, chaining from enemy to enemy; lightning crackles along Jin's body. Hold the stance
  again for a second, or take up a weapon, to end it
- 🧪 New: **Ibuki (息吹)**, the breath of life ([how it works](docs/IBUKI.md), `ibuki.txt`): *"Breathe in the storm;
  let it fill you."* Raiken's rib chamber with the thumbs OFF the thumb rests (or, on controllers without one, off the sticks),
  nothing in either hand: hold the
  fists still at your ribs for a moment while Ki is not full and it fills at once, with one strong pulse and a
  circular wind pulse from Jin that pushes the grass outward. Already full: a light buzz and "Ibuki: Ki is full".
  No cooldown
- 🧪 **Kage-Kubi** (影首, `kage_kubi.txt`, on): with the tanto in hand, tap the right stick click to blink to the
  nearest enemy in front, for 1 Ki. Time slows for 3 s, Jin kills him (taking his head off), and a smoke bomb goes
  off where he lands, for a chain of assassinations. With no enemy in front, the tap is a crouch
- ✅ **The challenge** ([how it works](docs/CHALLENGE.md)), which replaces the standoffs: the left grip on the scabbard
  and the left thumb on the thumb rest (or, on controllers without one, resting on the left stick) call the enemies within 40 m, and the enemies watching Jin spot him at once.
  Your first cut kills the nearest, dashing in to him if he's past 2 m; after that, any draw or pull is an Iai Flash.
  The chain-slash, with no slow motion: slash again within 2.0 s (lighter swings count) and Jin dashes to the
  next enemy and cuts him down, up to five in a row

### Jutsu (hand-sign spells)

All 🧪 experimental. How to cast each one, with two hands, one hand or two fists, is in the
[jutsu table](#jutsu-hand-signs) under Controls, and the design is in [docs/JUTSU.md](docs/JUTSU.md).

- 🧪 Pre-beta: **three ways to cast:** the clap (two hands, empowered), the one-hand seal (a weapon in the other hand,
  or between punches) and the fist seal (two fists in hand-to-hand, empowered)
- 🧪 Pre-beta: **Ki, no cooldowns:** each spell costs Ki (1 to 3); an empowered cast costs about a quarter more and is
  much stronger
- 🧪 **Ghost Host** (a toggle), **Kemuri** (a smoke vanish), **Chi-Homura** from a sign, **Hachiman's Fury** (a chain
  of dash-cuts), the **Spirit Dog**, and the **guide** sign that opens the VR menu
- 🧪 Pre-beta: **Genjutsu (幻術):** both hands tipped forward casts the illusion (2 Ki) and the sky turns black; the
  next blow that would kill you doesn't: you and your killer swap places in smoke and slow motion, and you stab him
  in the back as he thinks he stabbed you. The fight goes on. Make the sign again to end it

### Enemies

- ✅ Bigger fights and more groups in the open world, and invasions overrun
- ✅ Several melee enemies attack at once, and archers shoot in turns
- 🧪 New: Legends Oni in single player (`oni.txt`, `legends_enemies.txt`): two roaming Oni groups of three beside
  the Mongols. Each fighter fights by the Legends class rules: Oni archers roll away, Oni berserkers guard and
  answer, and the Oni take more hits. The Mongols stay the game's own. The Oni masks aren't in yet
- ✅ Bigger groups (`more_enemies.txt`): every hostile group and camp nearby is three times bigger (the spawner's crash is fixed in the pre-beta and it ran in the headset with no rosters lost). The file can ask
  for more (up to `size 12`, `animals` for wildlife), but nine times crashed the game in testing. Use a spare save
  slot: a camp may keep its extras in your save
- 🧪 A red tone in the world near Oni-held camps (`legends_world.txt`), a first prototype; new: it follows the Oni
  that are still alive, and fades when they're dead
- 🧪 Mongols and Oni as two separate sides: two Oni groups of three appear beside the game's Mongol groups
- 🧪 One spawn system behind every enemy and ally the mod adds
- 🧪 New: more of the dead along the roads: up to 16 bodies, 30 m apart, instead of the game's two
- 🔜 In progress: Mongols dressed in their tribes' costumes, picked per spawn

### Weapons and gadgets

- ✅ The VR bow: an arrow from the quiver in an archer's pinch, nocked near the string, drawn with two fingers and
  loosed when you let go, with a little aim help
- ✅ Gadgets on Jin's body, using the game's own models: a kunai on the left forearm (thrown the moment you let go),
  the healing gourd on the right hip, a sticky bomb on the chest and a smoke bomb over the shoulder; one you have
  none of is hidden
- 🔜 Jin's quiver shows as many arrows as you have
- 🧪 Gadgets leave your hand the moment you let go, along your hand's line
- 🧪 Getting new items no longer pauses the game
- 🧪 The map scroll (`map_scroll.txt`): a scroll on the right forearm; grab it and the map opens

**Loot:**

- 🧪 Enemies drop loot when they die, more often from tougher enemies, with rarities shown by colour
- 🧪 Real enemy swords as katana loot, and gadget pouches
- 🧪 Pick it up and let go at its place on Jin's body to equip it; a hip satchel holds more
- 🔜 In progress: armour as loot

### Riding

- ✅ The left stick steers, and the view turns with your head
- ✅ Walk or jump into the saddle to mount (RT works too), and the horse comes to a thumb at your mouth (on the thumb rest, or on the stick without one) or D-pad left
- ✅ The sword drawn from the saddle, and leaping from it onto an enemy
- ✅ Room scale in the saddle, with no sliding after you get off
- 🧪 Free reins: grab either rein anywhere, with either hand; the rope runs through your fist and slides
- ✅ The horse call, healing and assassinations now ask the game directly, with no pretend button press
- 🧪 Riding by the reins: push to go, pull to slow and stop, move them to turn, and whip them to speed up a step at a
  time

### Cutscenes and the story

- 🧪 **Being stamped out, in progress:** the intro stamped, the skills, level-up and experience pop-ups stamped, and
  much more to be rebuilt for VR. New: experience itself is stopped, so no Legend level or technique
  point comes from play (`progression.txt`; `xp` lets it add up again)
- ✅ **The spirit start** (0.2): a New game plays the intro ride in VR. When the horse goes down, the screen
  fades to black, the prologue is completed for you, and you wake on the shore after the bridge as the spirit of
  Jin, an adult and alone, with your katana, tanto and armour. Iki Island's opening stays closed, and the game's
  tutorials are completed under the black. The stamp's gifts (stances and techniques) are off by default.
- 🔧 Skipping the cutscene before the ride starts it at once: backlogged, low priority for now; the skip ships off
- ✅ The red sky and the sun override stay off during the intro and every cutscene, which have their own lighting

### The launcher, menus and safety

- ✅ Straight to the title menu (the boot movie is skipped), cut down to Start, Load Game and Quit Game
- ✅ A VR menu with a pointer from your index finger, and a first-open guide to the controls
- ✅ A VR main menu: a red, Legends-style realm on start instead of black, and a panel with a laser from either hand
  (Continue, Load, New game, Settings, Quit), with an Auto load box in the launcher
- ✅ Picking New game, Continue or Load hands the headset to the game as soon as it has a picture
- ✅ The controller's menu button opens the mod's VR menu (Resume, Game menu, Map, Equipment, Settings, Quit)
  instead of the game's; the game's menus show on the floating screen
- ✅ A separate mod save, "TsushimaVR Save", in the game's folder: carry your save over, start fresh, or use the
  original. It is kept on your PC only (no cloud sync), so back up your saves first
- ✅ The launcher: tested presets, a Flat preset, the settings, auto-updates, a controls page with clips, reports for
  bug reports, and an uninstaller
- ✅ No Visual C++ runtime needed; a crash handler, launch progress and safe mode, so a bad start never leaves you stuck
- ✅ The NVIDIA driver fix (thanks to phoenx)
- ✅ Signatures for 82 of the game's 85 offsets, so a game update can be followed, and over 150 self-tests in every build

## Known issues

If you hit something that isn't listed here, please [open an issue](https://github.com/endynamoo/tsushimavr/issues/new).

- **Frame generation: leave it OFF in VR.** The launcher turns it off when you Play in VR, and if it's turned on in the game's menu, the mod now holds AMD's FSR frame generation off in the headset (not yet tested in the headset). NVIDIA's DLSS frame generation isn't held off yet. In AMD Adrenalin, turn Fluid Motion Frames (AFMF) off for the game too.
- **Iai Flash** works but triggers too rarely; a fix is in progress.
- **Known bugs I'm still investigating:** soft shadows, pop-in, and a black screen at boot that can last a while
  (possibly the game compiling its shaders). **The seamless boot** can hold that black screen for a while after
  calibration.
- **Finishers** can cause a slight stutter.
- **The cutscene skip** is off by default (it broke the new start). If you turn it back on, skipping just before the
  ride starts the spirit start right there, and you skip the ride. Please report where else it breaks.
- **Stuck on the shore** (no walking, no sword): restart the game. It should work the first time.
- **Much of 0.3 is new.** Many of its features were built and tested in one long day; if one misbehaves, switch it
  off in the launcher's settings and tell us.
- **Story missions are being stamped out.** After the spirit start, the game's own story and its NPCs may still show
  up in places while we replace them with our own events.
- **The game's menus** (map, gear, skills, options) open from the VR menu's **Game menu** and show on a floating
  screen, driven with the controller's buttons for now. Sometimes you have to hold A or press B to leave them. A VR
  version of each is coming.
- **Flower-field pop-in on AMD (Radeon RX 9000 series).** From testing on an RX 9070 XT, the pop-in in flower fields
  looks like an AMD issue on the 9000 series. In the footage other YouTubers have posted, the flower fields look
  fixed. If the pop-in is still really bad for you, please [open an issue](https://github.com/endynamoo/tsushimavr/issues/new)
  with your graphics card while we work on a fix for AMD.
- **Crouching with the right stick click** can turn into a dodge while the katana is drawn; try it with the katana
  sheathed. A proper fix comes with moving the controls off the emulated gamepad.
- **Closing the game** could crash it (the AMD crash popup). This build has a second fix, still untested.
- **The dive strike after a perfect dodge** is refused by the game for now; a counter plays instead.
- **Animation locks and crashes** can still happen on enemy moves we haven't found yet.
- **Cutscenes:** the game moves its actors for each shot, so the view can jump between cuts. The skip fast-forwards;
  it isn't the game's own skip.
- **The two eyes are one game frame apart** (alternate eye rendering), so fast things can look slightly different in
  each eye. A smooth 72 pairs a second needs about 144 fps. 🧪 Native stereo (Graphics page) renders both eyes in the
  same frame; with it, a few far effects (fog light lists) may still be slightly off in the right eye.
- **Hands and surfaces:** big rocks can stop your hands in empty air, metal ornaments don't, and hands sink a little
  into flat things.
- **Few hand interactions yet:** squeeze gaps and the horse work by walking in, but doors, loot and prayers still use
  the game's buttons.
- **Young Jin in the flashback has no body.**

If you can see Jin's head or helmet in the headset, something is wrong: please report it.

## Roadmap

- **Pre-beta: Friday, December 11, 2026** (released: v0.3.0, the Shura update).
- **Beta: Friday, December 18, 2026.** This week's plan: [Beta week](#beta-week-december-1418).

The beta is where Genkō turns into its own game. It's gated on these features:

- ✅ **Fundamental combat, complete.** Enemies block, sidestep and parry you, and damage follows how hard and where you swing. This is done and confirmed in the headset.
- ✅ 🥷 **Jutsu spells:** hand signs made with your controllers: seven spells in the pre-beta (🧪 experimental), from **Ghost Host** allies to **Hachiman's Fury** and **Genjutsu**, cast with two hands, one hand or two fists.
- 🔜 👹 **New enemies**, from the Legends mode: Oni with their masks and rules (beta week).
- ✅ ⚔️ **New weapons:** enemies' dropped weapons, brutes' shields, maces and axes. Iron claws and gauntlets with retractable blades are being researched.
- ✅ 🌍 **A more physical world:** ragdoll deaths, reins in your hands, and weapons that stick, bounce and roll.
- ✅ 🧍 **A more physical Jin.**
- 🔜 🏯 **Fortress systems** that start to show where the game is going, and how its systems will be redone.
- 📜 **No story mode.** The game's own story is out from the beta on. We're making a new one.

**Coming next:**

- **FSR, DLSS and XeSS with native stereo:** each eye with its own history, so the upscalers work with it (SMAA for
  now).
- **The game's menus in VR:** every tab (map, gear, skills, options) read and driven from our own VR panels.
- **A 3D lobby in the game:** the main menu inside the game's own world, with a samurai standing in it, instead of the
  red realm drawn over the title screen.
- **A shared task-graph gate:** one rule for every system that writes to the game's story missions (the story stamp,
  overrun, fortresses, tutorials), so they never change them at the same time.
- **Our own story:** the first village after the beach is the first camp to free, with Yuna as the first samurai to
  join you, your gear stolen and won back by hand.
- **Items in VR:** a notice in the HUD for each new item, then a VR inventory.
- **Armour and costumes:** armour as loot, and enemies in their tribes' costumes.
- **An overrun world:** camps and villages to clear and hold, garrisons that refill, freed towns that get their people
  back, and battlefields with the dead.
- **Hand-to-hand:** the launching kick after a perfect forearm parry, the charged punch, and claws and gauntlets in
  the weapon system.
- **Ragdoll deaths**, doors, loot and prayers by hand, and **fortresses** to take and hold.
- **Controls straight from OpenXR**, with no emulated gamepad underneath (this fixes the crouch for good).
- **The Big Crunch** ([plan](docs/BIG-CRUNCH-0.2.md)): the story out, an overrun Tsushima to clear and free, and
  villages to defend.
- **Goal: 4-player co-op for the new story mode:** fight the invasion together as four legendary samurai (a long-term goal, after the single-player story).
- **Goal: standalone headsets, starting with the Quest 3 (aimed for on or before Q4 2027):** the mod and the game running on the headset itself, with your own copy of the game. It's a long-term goal, not a promise for any one release; graphics will be tuned for the headset first.

## Clips

Newest first, all recorded from the game window. From 2026-12-03 on they show the right eye only.

![Jin brings his hands together and tips them forward; the sky above the forest turns black as the Genjutsu illusion is cast](assets/genjutsu-sky.gif)

*The vengeful spirit comes back with new skills: Genjutsu (幻術) cast with a hand sign, and the sky turns black (2026-12-11, bout 305).*

![In Mushin's slowed storm, Jin swings a fallen Mongol's long pike two-handed through a group of enemies under the trees](assets/pike-mushin.gif)

*A fallen enemy's pike in Mushin: two hands steer it along the haft, the head cuts and the haft shoves (2026-12-11, bout 303).*

![Jin picks up a fallen Mongol's spear and carries it through the village, the long shaft and steel head in his hand](assets/enemy-spear.gif)

*Enemy weapons are in, the halberd included: take a fallen enemy's spear, halberd or sword and fight with it, with the katana's own handling; two hands steer a pole along its haft (2026-12-11, bout 294).*

![The pre-beta in ten seconds: a flurry of punches, a roll under an attack, and two Kage-Kubi kills that take the head off](assets/prebeta-reel.gif)

*The pre-beta in ten seconds: punches, a roll, and Kage-Kubi taking heads (2026-12-11, bout 294).*

![With the tanto in hand, Jin blinks to a Mongol under a wooden walkway and cuts his head off; the head flies](assets/kage-kubi-decap.gif)

*Kage-Kubi: blink to the nearest enemy, time slows, and one stab takes his head off (2026-12-11, bout 294).*

![Jin blinks onto an archer, kills him at the neck, and a smoke bomb bursts where he lands](assets/kage-kubi-smoke.gif)

*Kage-Kubi again: the kill, then the smoke where you land, ready to chain to the next (2026-12-11, bout 294).*

![In a sunny village yard, Jin fights bare-handed in red armour, landing punches on a Mongol shieldman with sparks on impact](assets/punch-flurry.gif)

*Hand-to-hand: punches now snap onto the enemy and land, with damage by how hard you swing and how tight your fist is (2026-12-11, bout 294).*

![Bare-handed, Jin rolls clear of Mongol attacks in the village yard and comes back up swinging](assets/h2h-dodges.gif)

*Rolling clear of attacks between punches, no sword needed (2026-12-11, bout 294).*

![The world turns grey and stormy as Mushin begins; Jin draws and cuts through the Mongols at a standoff](assets/mushin-toggle.gif)

*Mushin as a toggle: it costs one Ki and runs until you click it off (2026-12-11, bout 294).*

![Jin sprints down a wooden bridge and a dirt path while the player's arms pump in view, faster with each swing](assets/arm-sprint.gif)

*Run by swinging your arms: the faster you pump them, the faster Jin goes, up to twice his sprint (2026-12-10, bout 290).*

![Jin leaps high over the treetops on a hillside, leaps again in mid-air, and lands on the beach below with no fall damage](assets/onryo-leap-2.gif)

*Onryō's Leap: over the trees, a second leap in mid-air, and down to the beach with no fall damage (2026-12-10, bout 290).*

![Under a stormy sky, Jin pulls a fallen Mongol's saber into his hand, then cuts down an enemy with it](assets/enemy-sword.gif)

*Take the enemy's sword: force pull a fallen Mongol's saber into your hand and fight with it (2026-12-10, bout 288).*

![In a sunny camp yard, Jin rushes an armoured Mongol leader with the katana and the tanto in one hand and drives the tanto into his neck; the leader drops at once](assets/tanto-leader.gif)

*Ikken Nitō: one tanto stab to the neck, with the katana in the same hand, and the camp's leader goes down. 242 health, gone in one stab (2026-12-10, bout 283).*

![The world slows under a dark storm while Jin dashes from one Mongol to the next, cutting each down in a burst of light and blood](assets/mushin-final.gif)

*Mushin: the world slows, and each draw-cut dashes Jin to the next enemy. Eight kills in fourteen seconds, until Resolve ran out (2026-12-10, bout 281).*

![In a sunny village yard, Jin fights with a katana wrapped in coiling black and red flame; the fire trails the blade through each cut and kill](assets/chi-homura-wip.gif)

*Chi-Homura, work in progress: the blade burns black and red for 12 s, and each hit heals Jin (2026-12-10, bout 281).*

![In a sunny village, Jin rushes a Mongol brute in front of his group and drives the tanto into his neck; the game's assassination plays out in a spray of blood](assets/assassination-rush.gif)

*The tanto's assassination: rush in, hold the trigger, and drive the blade into his neck, even from the front (2026-12-10, bout 280).*

![Jin leaps high from the grass, leaps again in mid-air onto a thatched roof, and drops into the village unharmed](assets/onryo-leap.gif)

*Onryō's Leap: Jin died on the bridge, and what walks Tsushima now is an onryō, a vengeful spirit. He leaps higher, leaps again in mid-air, and no fall can hurt him (2026-12-10, bout 280).*

![Bare-handed, Jin fights Mongols in a sunny village yard, punching them to the ground with both fists](assets/hand-to-hand.gif)

*Hand to hand: no weapon, just your fists (2026-12-10, bout 270).*

![On a grassy hillside, Jin punches a Mongol with his free hand while the katana stays in his other hand](assets/sword-and-punch.gif)

*Sword and fist at once: the katana in one hand, a punch from the other, with no mode switch (2026-12-10, bout 270).*

![In a sunny village yard, Jin fights a group of Mongols with the katana and the tanto pinched in the same fist, cutting them down one after another](assets/katana-tanto-dual-fight.gif)

*Katana and tanto in one fist: the tanto pinched with the trigger beside the katana (2026-12-10, bout 270).*

![In a sunlit forest, a Mongol leader in red armour trades blows with Jin; a parry throws sparks, the katana cuts him down in a spray of blood, and the game's finisher ends him](assets/invasion-boss-fight.gif)

*The invasion has begun: a Mongol leader, a parry, and the finisher (2026-12-09, bout 268).*

![In a green forest, Jin draws and cuts down the nearest Mongol, then slash after slash dashes him from one enemy to the next until five are down](assets/chain-slash-five.gif)

*The challenge's chain-slash: five kills in under five seconds, each slash dashing Jin to the next enemy (2026-12-09, bout 268).*

![In a sunny meadow, a dual-sword Mongol attacks; the katana meets his blade in a perfect parry and the next cut kills him in a burst of blood](assets/duel-perfect-parry.gif)

*A dual-sword Mongol: a perfect parry, then the killing cut (2026-12-09, bout 263).*

![At night on the burning beach, the horse goes down in an explosion, the screen fades to black, and Jin wakes on the grey shore, his hands in the sand and his katana at his hip](assets/spirit-start.gif)

*The spirit start: the horse goes down, the screen fades, and Jin wakes on the shore with his gear (2026-12-09, bout 262).*

![Under a blood-red sky, Jin raises his hands toward a burning sun over a red field and forest](assets/legends-never-die.gif)

*Legends never die: a first look at the red Legends tone in the open world (2026-12-09, bout 245, alternate eye rendering).*

![In a sunny meadow, an Oni archer rolls and sidesteps away from the katana again and again, keeping his distance](assets/oni-archer-rolls.gif)

*An Oni archer rolls away from every cut to keep his distance (2026-12-08, bout 240).*

![In a wooded clearing, an Oni berserker takes the katana's cuts on his guard and answers them, again and again](assets/oni-blocks.gif)

*An Oni berserker guards each cut and answers it, with no animation lock on either side (2026-12-08, bout 240).*

![Under a stormy sky with lightning flashing, time slows and Jin dashes from one Mongol to the next, cutting down five of them in a row](assets/mushin-chain-5.gif)

*Mushin, five kills in under ten seconds, every cut the player's own swing (2026-12-08, bout 240).*

![In a grassy field, the tanto meets a spearman's attack in a burst of sparks; he comes in again with the spear raised, and Jin parries and drives the tanto into him](assets/tanto-parry-impale.gif)

*A perfect parry with the tanto, then the game's own tanto impale (2026-12-08, bout 239).*

![On a sunny dirt path, the spearman's thrusts are turned aside by the tanto in one hand, each meeting of the blades a clean parry](assets/tanto-spear-parry.gif)

*The tanto against a spear: parries read from where the blades meet, in a reverse grip (2026-12-08, bout 237).*

![Both hands close on the tanto's short handle, fingers interlocked, and Jin fights with it two-handed in a sunny clearing](assets/tanto-two-hands.gif)

*Two hands on the tanto, fingers interlocked on its short handle (2026-12-08, bout 237).*

![By a sunny riverbank, a bear circles Jin; he sidesteps its charges with the tanto in his hand, then drives the tanto into it, and the bear and Jin both go down](assets/bear-tanto.gif)

*A tanto against a bear: dodge its charges, then one last stab. Both go down (2026-12-08, bout 231).*

![In a grassy field under a grey sky, the katana is tossed from the right hand to the left and back, each hand catching it by the hilt in the air](assets/katana-toss.gif)

*Tossing the katana between hands, caught in the air by the hilt (2026-12-07, bout 229).*

![In a moonlit field, the katana and the tanto, one in each hand, are struck together again and again with bursts of white sparks](assets/dual-wield-clash.gif)

*Dual-wielding: the katana and the tanto collide, with sparks and a buzz (2026-12-07, bout 229).*

![At night, holding only the hilt, Jin slides the katana back into the scabbard at his hip, without gripping the scabbard](assets/sheathe-no-grip.gif)

*Sheathing by the hilt alone, with no grip on the scabbard (2026-12-07, bout 229).*

![At dusk, a dropped katana lands on the dirt, then the tanto falls from the open hand and sticks point-first in the ground](assets/weapon-physics.gif)

*Weapon physics: the katana lands, and the tanto sticks in the ground point-first (2026-12-07, bout 226).*

![In a darkening storm, lightning strikes around Jin as Mushin slows the world; his draw-cuts dash him from one enemy to the next across the field, cutting each down](assets/mushin-storm.gif)

*Mushin: the world slows to a tenth, a storm rolls in, and each draw-cut dashes Jin into the next enemy (bout 224).*

![Under storm clouds, Jin holds the katana in a reverse grip, the blade hanging below his fist, and cuts at an enemy coming in](assets/reverse-grip.gif)

*The reverse grip (bout 224).*

![On a dirt path at dusk, the katana goes back in its scabbard, the open right hand reaches to the hip, draws the tanto in a reverse grip and turns it forward](assets/tanto-reverse.gif)

*The tanto drawn from the hip in a reverse grip (bout 224).*

![Under an open sky, an enemy's attack meets the katana held in one hand, and a burst of golden sparks marks the perfect parry](assets/perfect-parry-sparks.gif)

*A one-handed perfect parry and the game's own sparks (bout 220).*

![In a standoff at sunset, the enemy charges, time slows after the kick, and Jin's draw-cut from the scabbard cuts him down](assets/standoff-draw-cut.gif)

*A standoff, ended with a draw-cut from the scabbard (2026-12-04). Standoffs are retired; the challenge replaces them.*

![Drawing the katana by hand, sticking it in the ground, dropping and pulling back both the katana and scabbard, and sliding the blade back in](assets/sword.gif)

*The katana by hand: draw, stick in the ground, drop, pull back and sheathe (2026-11-30).*

More clips:
skills: [Mushin's first chain](assets/mushin-chain.gif), [Kage-Kubi](assets/kage-kubi.gif),
[Mushin dash](assets/mushin-dash.gif), [dash through the grass](assets/mushin-dash-2.gif);
the tanto: [draw](assets/tanto-draw.gif), [stab](assets/tanto-stab.gif);
the beach battle: [finisher](assets/beach-finisher.gif), [blocks with sparks](assets/sparks.gif);
gadgets: [kunai](assets/gadget-kunai.gif), [gourd](assets/gadget-gourd-heal.gif),
[sticky bomb](assets/gadget-sticky-bomb.gif), [smoke bomb](assets/gadget-smoke-bomb.gif),
[bow](assets/bow-assisted-shot.gif);
combat: [perfect dodge and dash strike](assets/perfect-dodge-dash-strike.gif),
[finisher on an archer](assets/finisher-archer.gif), [finisher by a lantern](assets/finisher-by-lantern.gif),
[spearman sidesteps](assets/spearman-sidestep.gif) and [again](assets/spearman-sidestep-2.gif),
[spear clash](assets/spear-clash-sparks.gif), [hit then block](assets/samurai-hit-then-block.gif),
[death drops the katana](assets/death.gif);
riding: [draw in the saddle](assets/horse-sword-draw.gif), [leap attack](assets/horse-leap-attack.gif).

## More

- [Changelog](CHANGELOG.md): every release, with what's confirmed, what's new and what's known
- [Current status](docs/STATUS.md): what works, known limits, controls, settings, the roadmap, requirements and the
  vision
- [Installing](docs/INSTALL.md) and [releases](docs/RELEASE.md)
- [Contributing](CONTRIBUTING.md): building, self-tests, scripts and the repository's layout
- [Signatures](docs/SIGNATURES.md) and [pointer chains](docs/POINTER-CHAINS.md): finding the game's code and data
  again after an update
- [The invasion](docs/INVASION.md) and [the Big Crunch](docs/BIG-CRUNCH-0.2.md): the lore, bigger fights, and the
  road to a stable release and a total conversion
- [The weapon system](docs/WEAPON-SYSTEM.md), [Mushin](docs/MUSHIN.md), [the challenge](docs/CHALLENGE.md) and the
  rest of the [documentation](docs/STATUS.md#documentation)
- [AI Research Notes](docs/AI-RESEARCH.md): how this project is built with AI

## The official Ghost of Tsushima: Legends anime

Crunchyroll and Aniplex released the **first-look trailer** for the *Ghost of Tsushima: Legends* anime on
2026-12-08 ([watch it on YouTube](https://www.youtube.com/watch?v=B0616nDdsTE),
[Crunchyroll's announcement](https://www.crunchyroll.com/news/latest/2026/12/8/ghost-of-tsushima-legends-anime-first-look-trailer-kappei-yamaguchi)).
It's directed by Takanobu Mizuno at Kamikaze Douga, with story composition by Gen Urobuchi, and premieres on
Crunchyroll in 2028. **Please support the official creators** by watching it on their channels. This mod
isn't affiliated with the anime or its makers.

## Non-goals

- No game assets are shipped. You must own Ghost of Tsushima: Director's Cut.
- No use of the game's online Legends servers, no anti-cheat circumvention (the game has none), no piracy support.
- No paid distribution. Free mod, MIT source.

## Crediting and licenses

Our code is MIT (see [LICENSE](LICENSE)). We adapt MIT-licensed work from:

- [dariulone/cyberpunk-vr-port](https://github.com/dariulone/cyberpunk-vr-port) — OpenXR
  runtime, OSR reconstruction, haptics, HUD quad, VRIK patterns (MIT).
- [Syncher-source/wrpuppets-fbt-ik](https://github.com/Syncher-source/wrpuppets-fbt-ik) —
  engine-independent full-body IK (MIT).
- [Lyall/GoTFix](https://github.com/Lyall/GoTFix) — Ghost of Tsushima signatures and
  pattern-scan methodology (MIT).
- [cursey/safetyhook](https://github.com/cursey/safetyhook) — hooking (BSL-1.0).
- [Khronos OpenXR-SDK-Source](https://github.com/KhronosGroup/OpenXR-SDK-Source) (Apache-2.0).

**Clean-room research reference:** [YouBungy/GhostofTsushimaVR](https://github.com/YouBungy/GhostofTsushimaVR)
(GoTVR). Findings were documented as a written specification and re-implemented
independently; no code was taken.

GPL projects (OFXR-Bridge, 3Dmigoto, VRto3D) are **reference only** — no code is copied.
See [docs/RESEARCH.md](docs/RESEARCH.md) for the full license matrix.

Ghost of Tsushima is a trademark of Sony Interactive Entertainment. This is an
unofficial, non-commercial community mod, not affiliated with Sucker Punch, Nixxes,
Sony or PlayStation.

### Testers

**Huge thanks** to our testers from the community Discord, for actively testing the
builds, reporting bugs and quality assurance, and for their ideas for the design. The mod
is better for every report.

| Tester | Roles |
|---|---|
| notagameaddict ([YouTube](https://www.youtube.com/@NotAGameAddict)) | Tester, QA, Designer, Marketing |
| phoenx | Tester, QA, Designer, Software Engineer |
| YouGotColdYogurt ([YouTube](https://www.youtube.com/channel/UCc8ChcHA6Asg8PvVDG6wtlg)) | Tester (PSVR2 headset and Sense controllers), YouTuber |

### Reviews and listings

- [UnflatVR: TsushimaVR](https://unflatvr.com/game/pcvr/tsushimavr-endynamoo/)
- [Full Dive: "TsushimaVR: A Physical Katana, an Open Alpha, and One Modder"](https://www.youtube.com/watch?v=OHwaacyrmtE), video by [Full Dive](https://www.youtube.com/@FullDiveVRNews)
- [VR Xtrem: "Gears of War Is Now Full VR + Ghost of Tsushima Gets Two VR Mods | PCVR Mod News #10"](https://www.youtube.com/watch?v=DWcOP8hmEb4&t=107s), video by [VR Xtrem](https://www.youtube.com/@VRXtrem)
- [YouGotColdYogurt: first live gameplay impressions on PSVR2](https://www.youtube.com/watch?v=NrWDmGzHUaM), video by [YouGotColdYogurt](https://www.youtube.com/channel/UCc8ChcHA6Asg8PvVDG6wtlg)

We proudly support those who support us. If you've reviewed, listed, covered or made a video about
TsushimaVR, [let us know](https://github.com/endynamoo/tsushimavr/issues/new) and we'll add you here. Other
sites that want to list the mod are welcome too.

### YouTubers and press

Feel free to use any GIF or clip from this page or the [assets](assets) folder in your videos and articles. A link
back to the repo is appreciated. Feedback on your clips is welcome too.

**[📦 Press kit (Dropbox)](https://www.dropbox.com/scl/fo/lax977dgt0i2qx08sm2ch/AAohovW8rDmciLlz7dDF3AM?rlkey=b1u7g9phl7t4e9vhw0pxox9e6&dl=0)**: 8 horizontal 1080p action clips from the 0.2 tests, in two zips
(silent, and with only the game's own audio), plus an optional SEO sheet with titles, a description, tags and
clip captions.


<!-- CHANGELOG:BEGIN -->
<!-- CHANGELOG:END -->

## Available for contracting

I'm available for independent, AI-assisted contracting: game modding, reverse engineering, VR, and tools. Reach me through my GitHub profile, [@endynamoo](https://github.com/endynamoo), or by opening an issue here.

## A note to Flat2VR

To the Flat2VR team: I have a lot of respect for what you've built for flat-to-VR modding. If you're
ever open to revisiting my ban, I'd be glad to rejoin the community and contribute in a positive way.
Whenever you feel it's right, thank you for considering it.
