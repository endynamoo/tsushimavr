[![TsushimaVR trailer: the beach charge, finishers and the end card](assets/trailer.gif)](https://github.com/endynamoo/tsushimavr/releases/download/v0.1.263/TsushimaVR-trailer.mp4)

*Click for the full trailer with sound (47 s).*

# Genkō: Fallen Tsushima

*Formerly **TsushimaVR**. Only the name changed: the repository stays [endynamoo/tsushimavr](https://github.com/endynamoo/tsushimavr), and the launcher (`TsushimaVR.exe`), the mod's files, your saves and updates are unchanged. Genkō (元寇) is the name of the Mongol invasions of Japan: in this world Jin died on the bridge, and Tsushima has fallen.*

**Rolling alpha: v0.2.43, the Samurai update** · Total working hours: **139** · Update from the launcher (Auto update, or Settings → Help → Check updates).

> **Turned off in this update, back soon:** the extra-enemies spawner (more enemies near camps and groups) and the small item banner. Both need a little more time to iron out.
>
> **Testers, please try the new stuff in this update:**
> - **Swing your arms to run.** Walk, run and sprint by how fast you swing, and past a sprint faster arms take Jin up to twice his sprint speed. How does it feel?
> - **Try every weapon style.** Katana, tanto, both blades in one fist (Ikken Nitō), sword and fist, bare hands, enemy swords. Which feel good, and which don't?
> - **Look over the skills** and how they work (Mushin, Chi-Homura, Iai Flash, Kage-Kubi, Onryō's Leap). Should any of them get a buff?
> - **Enemy difficulty is lowered for now** while we fix a bug in the spawner; it goes back up once that's fixed. It's still balanced and fun as it is.
> - **Perfect parries are experimental** right now: they're being tuned, and some the mod sees as perfect still count as a plain block in the game. A fix comes as a hotfix, maybe tonight, or with tomorrow's big update. We don't want them too easy, so tell us how they feel.
> - **Got a skill idea?** Lightning striking enemies from a jutsu, or anything you'd want to see: leave it as a feature request in the [Issues](https://github.com/endynamoo/tsushimavr/issues).

*The last number of the version goes up with every change that lands, so it shows how far the mod has come.*

> **Jin buffs incoming.** Combat is tough right now. The plan is to buff both sides each update, Jin and the enemies, until it gets truly wild, and only then think about nerfing anything.

A **VR-first total conversion built on Ghost of Tsushima: Director's Cut** (PC). You play in
first person in a headset. Jin's body follows yours, and you fight with your own hands: draw,
swing, block, parry, throw and pull back the katana and the tanto, punch and block with your
forearms, shoot the bow and throw gadgets.

**▶ Dev clips and Shorts on YouTube: [@sudosecretformula](https://www.youtube.com/@sudosecretformula)**

**🔬 How this is built:** an AI research effort to find the edge of what is possible: [AI Research Notes](docs/AI-RESEARCH.md)

> ### 🔀 Looking for VR in the original Ghost of Tsushima? Use GoTVR.
>
> **[GoTVR by YouBungy](https://github.com/YouBungy/GhostofTsushimaVR)** is a 6DoF, motion-controlled VR mod for Ghost of Tsushima: Director's Cut. It covers the game you know: the story, the open world and the combat, in VR. **If you want to play vanilla Ghost of Tsushima in VR, that's the mod for you.** Go give it a star and support it. Their README credits our collision code, and we're glad to share it.
>
> **This project goes in a different direction: it's a total conversion.** We're building a fan-made **"1.5" expansion** on top of Ghost of Tsushima. We take content from the **Legends** mode (its enemies, classes and gear) and use it to build a **new single-player experience**, with new VR gesture attacks made for your hands. GoTVR and Genkō: Fallen Tsushima play differently. They're two separate mods for two different experiences.
>
> **To avoid confusion, this project now has its own name: Genkō: Fallen Tsushima.**

> ### ⚔️ 0.2: the Samurai update (2026-12-09)
> **This update is for testing the intro and heading out into the open world.** Tell me where you crash, and tell me
> what looks weird. Little by little, from today to next week, we'll fill the world back up with enemies.
>
> **YouTubers:** I'm watching, and I've been loving the clips. Please send me your feedback. Grab the
> **[📦 press kit](https://www.dropbox.com/scl/fo/lax977dgt0i2qx08sm2ch/AAohovW8rDmciLlz7dDF3AM?rlkey=b1u7g9phl7t4e9vhw0pxox9e6&dl=0)**: 8 horizontal 1080p action clips, silent or with game audio only, plus optional SEO.
>
> **Hotfixes ship as they're made:** the last number of the version counts them (v0.2.12 has 12 since 0.2 was put
> together). Update from the launcher.
>
> **Test the combat, and break it.** Things are broken, and I want you to find more. If you see an issue that isn't
> already listed under Known issues, [open a ticket](https://github.com/endynamoo/tsushimavr/issues/new). Lots still
> to come: the pre-beta is this Friday.
>
> **This build is for experiencing the intro and VR my way.** Start a **New game** in VR: the intro ride plays in the
> headset, and when the horse goes down the screen fades and you wake on the shore as the spirit of Jin, with your
> gear. You'll notice a lot more enemies on the beach, and they look very different. They're waiting for you, but you
> won't fight them just yet.
>
> - **The cutscene skip is off** in this build: it was causing issues with the new start. You can turn it back on
>   (`cutscene_skip.txt`, or the launcher), and please tell me where else it breaks.
> - **If you can't move when you reach the shore,** restart the game. You should be able to move the first time.
> - **The game's menus (Skills and the rest):** press the controller's menu button for the VR menu, pick **Game menu**,
>   and the game's screen shows on the floating screen behind it, with the button to leave it. Sometimes you have to
>   hold A or press B to get out. Smoothing this out is the next priority; 0.2 ships now so you can start
>   testing the combat and sending feedback.
> - **Enemies:** groups and camps are three times bigger, with two Oni groups of three. A bigger "war scale" (nine
>   times) was tried tonight and crashed the game in long fights, so it's back to triple; we'll fill the world back
>   up little by little.
> - **Rendering:** 0.2 renders with alternate eye rendering (one eye per game frame). Native stereo is being worked on,
>   planned for the next update.
>   **Picture settings:** turn on upscaling for your graphics card in the game's graphics menu: **FSR 4** (AMD),
>   **DLSS** (NVIDIA) or **XeSS** (Intel). With upscaling on, the game turns its own anti-aliasing off, so there's no
>   anti-aliasing setting to pick. On a strong PC that runs without upscaling, anti-aliasing is fine to use instead.
>   Leave **frame generation off** for now: it's broken in VR (see Known issues).
>
> **Testers, now is the time.** I have time right now to fix things fast, and I won't have this much time later, so
> reports sent now get fixed now.

## 📣 Pre-beta this Friday, beta next Friday

- **Pre-beta: Friday, December 11, 2026.**
- **Beta: Friday, December 18, 2026.**

The beta is where Genkō turns into its own game. It's gated on these features:

- ✅ **Fundamental combat, complete.** Enemies block, sidestep and parry you, and damage follows how hard and where you swing. This is done and confirmed in the headset.
- 🥷 **Jutsu spells:** hand signs made with your controllers: six spells built, from **Ghost Host** allies to **Hachiman's Fury** (untested).
- 👹 **New enemies**, from the Legends mode.
- ⚔️ **New weapons:** enemies' dropped weapons, and hand-to-hand weapons such as iron claws and gauntlets with retractable blades.
- 🌍 **A more physical world:** ragdoll deaths, reins in your hands, and weapons that stick, bounce and roll.
- 🧍 **A more physical Jin.**
- 🏯 **Fortress systems** that start to show where the game is going, and how its systems will be redone.
- 📜 **No story mode.** The game's own story is out from the beta on. We're making a new one.

## 🎬 The official Ghost of Tsushima: Legends anime

Crunchyroll and Aniplex released the **first-look trailer** for the *Ghost of Tsushima: Legends* anime on
2026-12-08 ([watch it on YouTube](https://www.youtube.com/watch?v=B0616nDdsTE),
[Crunchyroll's announcement](https://www.crunchyroll.com/news/latest/2026/12/8/ghost-of-tsushima-legends-anime-first-look-trailer-kappei-yamaguchi)).
It's directed by Takanobu Mizuno at Kamikaze Douga, with story composition by Gen Urobuchi, and premieres on
Crunchyroll in 2028. **Please support the official creators** by watching it on their channels. This mod
isn't affiliated with the anime or its makers.

## Download and play

**Get the newest release:** [Releases](https://github.com/endynamoo/tsushimavr/releases/latest). Each one has the
launcher (`TsushimaVR.exe`) and the zip, with the install steps on the release page. The first open alpha was
[v0.1.263](https://github.com/endynamoo/tsushimavr/releases/tag/v0.1.263) (2026-12-05).

You need Ghost of Tsushima: Director's Cut on PC, an OpenXR headset with motion controllers, and a GPU that can
render the game twice. The launcher checks the game's version, the gamepad driver (ViGEmBus) and the OpenXR runtime
before you play.

**It's a rolling alpha.** Fixes and features ship as soon as they're made, as numbered releases (0.2.x now). In the
launcher, tick **Auto update (recommended)** on the home screen, or use **Settings → Help → Check updates**. The
version you're on is shown under the launcher's name.

> **⚠️ Back up your save.** 0.2 and the coming updates (the Big Crunch) change the game's own progress. They complete
> story tasks (0.2's spirit start completes the prologue), free and retake villages, and keep their own save next to
> the game's. Back up your save folder
> before playing (`Documents\Ghost of Tsushima DIRECTOR'S CUT\`, one folder per Steam account; with OneDrive it's
> under `OneDrive\Documents`), and use a **fresh save slot** for the mod, not your main playthrough.

**How to play:**

1. **Start a New game in VR.** The intro ride plays in the headset; when the horse goes down the screen fades, and you
   wake on the shore as the spirit of Jin, an adult and alone, with your katana, tanto and armour. If you can't move
   on the shore, restart the game.
2. **Play the open world:** fight, explore and ride. The controller's menu button opens the mod's VR menu; the
   game's own menus are under **Game menu** there.
3. **Tell us what breaks.** Please [open an issue](https://github.com/endynamoo/tsushimavr/issues/new) with the
   launcher's report, the mission's name and what happened. Most new features have an off switch in the launcher if
   something feels wrong.

## Where it stands (0.2, 2026-12-09)

**Confirmed in the headset:**

- **Fundamental combat is complete.** Enemies block, sidestep and parry you, and defend after real hits. Damage
  follows how hard and where you swing.
- **Weapon physics is complete.** Thrown and dropped weapons bounce off stone, thud into dirt, stick in trees and
  roll down slopes. A throw carries your hand's force and spin.
- **Two-handing** the katana and the tanto: the first hand leads, the second holds on, and the fingers interlock on
  the tanto's short handle.
- **The tanto's perfect parry, then a stab:** the game's own impale, with the tanto kept in your hand.
- **Tossing a weapon between hands**, caught in the air; a hard spin flips the grip.
- **Grass that bends away** from Jin's body and hands.
- **Dual-wielding** with a clash, the **seamless boot**, **getting on your horse** by walking or jumping into the
  saddle, **Eternal Sunshine**, and the **perfect dodge counter** with the katana.
- **Parry**, **defence**, the **kunai** (now thrown the moment you let go), and the katana's sheathe and L3 hilt
  slide-up.
- **Jin's head hidden only in your view,** so his shadow keeps its head and helmet.
- **A cleaner HUD:** the game's pop-ups and banner smaller and closer to the centre, no tutorial pop-ups, and the
  debug panel low on the left.

**New and untested in 0.2** (details in [the changelog](CHANGELOG.md)):

- **The spirit start:** a New game plays the intro ride in VR, then you wake on the shore as adult Jin, alone, with
  your gear. Iki Island's opening stays shut. The flat game's tutorials and its unlock, reward and level-up cards are
  stamped out (XP itself isn't stopped yet).
- **Bigger groups:** enemy groups and camps x3, two Oni groups of three; enemies that never show up are retired one
  at a time (the faster retiring crashed the game).
- **Enemies die in a set number of hits:** 5 for most enemies, 6 for brutes and bosses, 8 for Oni and elites, 9 for
  Oni brutes (a head hit counts double). Open-world fights no longer cut your damage to a third.
- **The tanto hits harder,** and a stab at the neck kills from any side, bosses included.
- **The challenge** reaches enemies up to 40 m away, and the enemies watching Jin spot him at once. The first cut
  dashes in to an enemy past 2 m, and the chain-slash gives you 2.0 s to slash again (lighter swings count).
- **The menu button** opens the mod's VR menu; the game's menus are under **Game menu**.
- **Jin's head turns with your headset,** so his shadow nods and turns with you.
- **Arm sprint** up to twice Jin's sprint, **your equipment remembered** with each save, and **more roadside dead**
  (up to 16).
- **Mushin** drains Resolve while it runs, and Jin runs at twice his sprint in it.
- **Force pull for every weapon**, enemies' swords too, and they follow your hand.
- **Free-fist punches,** a head punch that knocks him back, gashes where cuts land, and a blade wipe that cleans the
  whole blade.
- **Reins** that run through your fist, **Oni masks** on Legends enemies, and the **Chi-Homura** fire blade.
- **Fixes:** the rare crash in the first seconds after starting the game, hands and dropped weapons stopping at
  rocks again, and two more crashes: one when closing the game, and one when extra enemies joined a fight.

## Features

**✅** has been confirmed in the headset. **🟡** is built and on, but not confirmed yet. **🧪** is experimental and
off by default (turn it on in the launcher or with its settings file).

> **In testing now (built 2026-12-10, not yet confirmed):** the enemy groups' extra members finally appear (the x3 was counted but never seen); a steady view after many reloads; item cards become a small banner with no freeze; the right trigger (or walking in) mounts the horse and takes loot, doors and prompts; arm swings carry Jin up to 3x his run, with a quick dash; a hard head punch launches a normal enemy; enemies' swords with both grips; an easier tanto sheathe; weapons fly from Jin's hands when he dies; a riding tune for pop-in. Being built: Chi-Homura's fire, Kage-Kubi's blink and smoke assassinations, a 2.5x jump with a double jump, the view kept out of enemies' bodies, and the spirit respawn.

### VR and the view

- ✅ The game in an OpenXR headset, in stereo 3D, with matched left and right images
- ✅ First person from your head with 6DoF, and recentering (hold the right stick click)
- ✅ Room scale: walk in your room, and Jin steps his feet to follow
- ✅ A fixed camera anchor on Jin's upper body, so you never see inside his body
- ✅ Jin's head and helmet hidden only in your view, so his shadow keeps its head and helmet
- ✅ New: his head follows your headset, so his shadow nods and turns with you
- ✅ The HUD on floating panels, and menus, maps and loading on a floating screen
- ✅ Steadier rendering: anti-aliasing (SMAA), longer sun shadows, and detailed grass further away
- ✅ Grass that bends away from Jin's body and hands as you walk through it
- ✅ Grass and flowers aligned for VR: no bands or popping, every detail change blends over 3 s, and both eyes match
  (tune it on the launcher's Picture page)
- 🟡 Sharpness: each eye sharpened on its own (the launcher's Picture page: Sharpness)
- ✅ **Alternate eye rendering (AER)** is how 0.2 renders: one eye per game frame.
- 🔜 **Native stereo** (both eyes rendered at the same moment, every headset refresh) is being worked on and is planned
  for the next update. The launcher's Picture page has an early "both eyes in each frame" test mode; it isn't true
  native stereo yet, and it makes sun shadows on leaves flicker
- 🧪 FSR per eye (Picture → Sharpness, testing): the game's FSR with its own history for each eye, with that test mode
- 🧪 Headset-shaped resolution, **experimental**: the game renders at your eye's own size and shape (2880p on the
  owner's Quest), and the launcher has a picker per headset
- 🧪 Smoother fights in the headset: the headset gets its own GPU queue, so its frame rate no longer drops behind a
  busy game in big fights
- ✅ A debug panel in the headset, low on the left, showing the frame rate; both stick clicks (L3+R3) hide and show it
- 🟡 The HUD stays clean when Jin is hit: the red flash stays in the world
- ✅ New: the game's pop-ups and its notification banner are smaller and closer to the centre, each on its own panel
- 🟡 New: the game's level-up and new-item cards held on a small panel of their own, with no flicker
- ✅ New: no tutorial pop-ups (they can be turned back on)
- 🟡 New: the flat game's progression cards (unlocks, rewards, level-ups) stamped out (`progression.txt`); XP itself
  isn't stopped yet
- 🟡 A quick dark-red edge pulse when a fight starts, and the game's fight-start blur is now held off entirely
- ✅ Seamless boot (`seamless_boot.txt`): with a save, from calibration to black, then a fade straight into Jin, with
  no title, menu or loading screen

### Jin's body

- ✅ Jin's arms and body follow yours, with a spine that leans and a body that turns to your view
- ✅ Fingers that bend round what you hold, and hands that stop at solid things and buzz when they touch
- ✅ Sneaking: crouching for real crouches Jin, and enemies notice a crouched Jin at half speed
- ✅ New: a small push toward your target with every melee swing or punch, never with the bow (`lunge.txt`)
- 🧪 New: **Onryō's Leap**: Jin jumps about 2.5 times higher, leaps once more in mid-air, and takes no fall damage (`jump.txt`)
- 🟡 Squeeze gaps and crawlspaces taken by walking into them, with no button (loot, doors and shrines are left alone)
- ✅ Run by swinging your arms: walk, run and sprint by how fast you swing; new: past a sprint, faster arms take Jin
  up to twice his sprint speed
- ✅ Downed is not dead: the game has his body until he gets up, and the sword flies from his hand when he dies (no way to bring him back yet)

### The weapon system

Every weapon shares one set of rules: the katana, the tanto, their scabbards, and the weapons still to come.

- ✅ Draw the katana from its scabbard by hand, and sheathe it back, with or without the grip pressed
- ✅ Drop it, throw it, and stick it in the ground, with weight and real physics
- ✅ Dual-wield the katana and the tanto; they collide with each other
- ✅ The tanto in a reverse grip: sneak stabs and assassinations
- ✅ Two-handing for any weapon your hands fit on: the first hand leads, and the fingers interlock on the tanto
- ✅ Tosses between hands at your hand's real speed and spin; a hard spin flips the grip
- 🧪 Force pull for every weapon, enemies' swords included, with either hand, aimed where your controller points
  (palm up, down or sideways); a weapon stuck in the ground always comes out
- ✅ Enemies' swords: pull one in, and it follows your hand until you let go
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
- 🟡 New: your equipment is remembered with each save: what you carry, and a tanto left in the world stays where it lay

### Combat

- ✅ Real hits: damage by how hard and where you swing, with stabs, heavy swings and thrusts
- ✅ The game's own blocks, parries, perfect parries, slow motion and counters, from the real blade, with one hand
  or two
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
- 🧪 New: perfect parries twice as easy and perfect dodges 15% easier, with the mod's perfect counted as the game's
- 🧪 With the tanto, a perfect dodge goes to the tanto's impale; if the game refuses, the mod's own counter strikes
- 🧪 Spears: a still blade across the shaft parries, a small flick into it is a perfect parry, and a met block
  never leaks damage
- 🧪 Dismemberment: a killing cut across the neck or a limb takes it off, instead of the game's finisher
- 🧪 Blood and gashes: a wound where each cut lands, and both blades get bloodier with every hit
- ✅ Perfect dodge with the katana, then a swing: the counter strike (the game still refuses its dive strike)
- 🧪 Swatting arrows away with the blade
- ✅ Animals can be fought with real cuts and stabs (never your own horse)

### Hand-to-hand (`hand_to_hand.txt`)

- ✅ Punch with your fists, and block and parry with your forearms; an empty-hand parry never draws the katana
- ✅ Grip and trigger on an empty hand make a fist, and a fist punches even with a weapon in the other hand; open hands
  never hit, and a fist grabs nothing
- 🟡 Punches do light damage, wear down a guard and stagger; a hard punch to the head stuns and knocks him back
  (elites lose their guard, bosses stagger)
- 🟡 New: a hard head punch knocks a normal enemy down, with the game's own fall and get-up (elites stumble)
- 🔜 Coming: the charged punch, Jin's launching kick after a perfect forearm parry, and hand-to-hand weapons such as
  iron claws and gauntlets with retractable blades

### Skills

- ✅ **Mushin**, the focus: with the left grip on the scabbard, click the left stick. The world slows to a tenth while
  Jin keeps his speed. Hard swings dash him into the nearest enemy, and each strike chains to the enemy you look at.
  A storm rolls in with lightning, and clears when you sheathe. Click again, or sheathe, to end it.
  - ✅ New: Jin moves at normal speed in the slowed world and runs at twice his sprint; Resolve drains while it runs
    (1 every 3 s, and a little more per cut), and Mushin ends when it runs out
- 🟡 **Iai Flash:** draw the katana at an enemy within about 2.5 m in front, and your own cut lands (`iai.txt`)
- ✅ **Chi-Homura**, the blood blaze: grip the scabbard and the hilt, then hold the right trigger for half a second.
  For 12 s every hit you land heals Jin by a quarter of its damage, for 1 Resolve, and the blade burns with the
  game's own fire (the fire is new and untested)
  - 🧪 New: black and red fire that runs up the blade as it lights and dies back down as it ends (`fx color` for other colours)
- 🟡 **Kage-Kubi** (`kage_kubi.txt`): with the tanto in hand, click the right stick to blink to the nearest enemy in
  front, kill him and drop smoke for a chain of assassinations
- ✅ **The challenge** ([how it works](docs/CHALLENGE.md)), which replaces the standoffs: the left grip on the scabbard
  and the left thumb on the thumb rest call the enemies within 40 m, and the enemies watching Jin spot him at once.
  Your first cut kills the nearest, dashing in to him if he's past 2 m; after that, any draw or pull is an Iai Flash.
  New: the chain-slash, with no slow motion: slash again within 2.0 s (lighter swings count) and Jin dashes to the
  next enemy and cuts him down, up to five in a row

### Jutsu (hand-sign spells)

- 🟡 The seal stance: both grips together at the chest, then tip one hand about 90° and hold it a moment to cast;
  you feel a hum in the controllers. Each spell costs Resolve and has a cooldown
- 🟡 **Ghost Host:** echoes of Jin that fight on your side
- 🟡 **Chi-Homura** from a sign, and **Kemuri**, a smoke vanish
- 🟡 **Guide:** a sign that opens the VR menu
- 🟡 **Hachiman's Fury:** a chain of dash-cuts from two signs
- 🟡 **Spirit Dog:** a dog on Jin's side for 20 s

### Enemies

- ✅ Bigger fights and more groups in the open world, and invasions overrun
- ✅ Several melee enemies attack at once, and archers shoot in turns
- 🟡 Legends Oni in single player (`legends_enemies.txt`): Oni members with Oni rules and their Oni masks; the
  Mongols stay the game's own
- ✅ Bigger groups (`more_enemies.txt`): every hostile group and camp nearby is three times bigger. The file can ask
  for more (up to `size 12`, `animals` for wildlife), but nine times crashed the game in testing. Use a spare save
  slot: a camp may keep its extras in your save
- 🧪 New: Legends Oni in groups of their own, made by the game itself
- 🧪 A red tone in the world near Oni-held camps (`legends_world.txt`), a first prototype; new: it follows the Oni
  that are still alive, and fades when they're dead
- 🧪 Mongols and Oni as two separate sides: two Oni groups of three appear beside the game's Mongol groups
- 🧪 One spawn system behind every enemy and ally the mod adds
- 🧪 New: more of the dead along the roads: up to 16 bodies, 30 m apart, instead of the game's two
- 🔜 In progress: Mongols dressed in their tribes' costumes, picked per spawn

### Weapons and gadgets

- ✅ The VR bow: an arrow from the quiver in an archer's pinch, nocked near the string, drawn with two fingers and
  loosed when you let go, with a little aim help
- ✅ Gadgets on Jin's body, using the game's own models (new: the kunai throws the moment you let go): a kunai on the left forearm, the healing gourd on the right
  hip, a sticky bomb on the chest and a smoke bomb over the shoulder; one you have none of is hidden
- 🟡 Jin's quiver shows as many arrows as you have
- 🧪 Gadgets leave your hand the moment you let go, along your hand's line
- 🟡 New: getting new items no longer pauses the game
- 🧪 The map scroll (`map_scroll.txt`): a scroll on the right forearm; grab it and the map opens

**Loot** (new, untested):

- 🧪 Enemies drop loot when they die, more often from tougher enemies, with rarities shown by colour
- 🧪 Real enemy swords as katana loot, and gadget pouches
- 🧪 Pick it up and let go at its place on Jin's body to equip it; a hip satchel holds more
- 🔜 In progress: armour as loot

### Riding

- ✅ The left stick steers, and the view turns with your head
- ✅ Walk or jump into the saddle to mount (RT works too), and the horse comes to a thumb at your mouth or D-pad left
- ✅ The sword drawn from the saddle, and leaping from it onto an enemy
- ✅ Room scale in the saddle, with no sliding after you get off
- 🧪 Free reins: grab either rein anywhere, with either hand; the rope runs through your fist and slides
- ✅ The horse call, healing and assassinations now ask the game directly, with no pretend button press
- 🧪 Riding by the reins: push to go, pull to slow and stop, move them to turn, and whip them to speed up a step at a
  time

### Cutscenes and the story

- 🟡 **Being stamped out, in progress:** the intro stamped, the skills, level-up and experience pop-ups stamped, and
  much more to be rebuilt for VR. New, untested: experience itself is stopped, so no Legend level or technique
  point comes from play (`progression.txt`; `xp` lets it add up again)
- ✅ New in 0.2, **the spirit start:** a New game plays the intro ride in VR. When the horse goes down, the screen
  fades to black, the prologue is completed for you, and you wake on the shore after the bridge as the spirit of
  Jin, an adult and alone, with your katana, tanto and armour. Iki Island's opening stays closed, and the game's
  tutorials are completed under the black. The stamp's gifts (stances and techniques) are off by default.
- 🔧 Skipping the cutscene before the ride starts it at once: backlogged, low priority for now; the skip ships off in 0.2
- ✅ The red sky and the sun override stay off during the intro and every cutscene, which have their own lighting

### The launcher, menus and safety

- ✅ Straight to the title menu (the boot movie is skipped), cut down to Start, Load Game and Quit Game
- ✅ A VR menu with a pointer from your index finger, and a first-open guide to the controls
- ✅ A VR main menu: a red, Legends-style realm on start instead of black, and a panel with a laser from either hand
  (Continue, Load, New game, Settings, Quit), with an Auto load box in the launcher
- ✅ New: picking New game, Continue or Load hands the headset to the game as soon as it has a picture
- ✅ New: the controller's menu button opens the mod's VR menu (Resume, Game menu, Map, Equipment, Settings, Quit)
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

- **Frame generation is broken in VR: leave it OFF.** Turning on the game's Frame Generation (Settings → Graphics) breaks the mod in the headset. A fix is planned for next week. If you already turned it on, set it back to Off before you start.
- **Known bugs I'm still investigating:** soft shadows, pop-in, and a black screen at boot that can last a while
  (possibly the game compiling its shaders).
- **Finishers** can cause a slight stutter.
- **The cutscene skip** is off for 0.2 (it broke the new start). Turn it back on if you like, and report where it breaks.
- **Stuck on the shore** (no walking, no sword): restart the game. It should work the first time.
- **The cutscene skip, if you turn it back on:** skipping just before the ride starts the spirit start right there,
  and you skip the ride.
- **Much of 0.2 is new.** Many of its features were built and tested in one long day; if one misbehaves, switch it
  off in the launcher's settings and tell us.
- **Story missions are being stamped out.** After the spirit start, the game's own story and its NPCs may still show
  up in places while we replace them with our own events.
- **The game's menus** (map, gear, skills, options) open from the VR menu's **Game menu** and show on a floating
  screen, driven with the controller's buttons for now. Sometimes you have to hold A or press B to leave them. A VR
  version of each is coming.
- **Flower-field pop-in on AMD (Radeon RX 9000 series).** From the owner's own testing on an RX 9070 XT, the pop-in
  in flower fields looks like an AMD issue on the 9000 series. In the footage other YouTubers have posted, the flower
  fields look fixed. If the pop-in is still really bad for you, please [open an issue](https://github.com/endynamoo/tsushimavr/issues/new)
  with your graphics card while we work on a fix for AMD.
- **The seamless boot** can hold a black screen for a while after calibration (the long black screen at boot above).
- **Crouching with the right stick click** can turn into a dodge while the katana is drawn; try it with the katana
  sheathed. A proper fix comes with moving the controls off the emulated gamepad.
- **Closing the game** could crash it (the AMD crash popup). This build has a second fix, still untested.
- **The dive strike after a perfect dodge** is refused by the game for now; a counter plays instead.
- **Animation locks and crashes** can still happen on enemy moves we haven't found yet.
- **Cutscenes:** the game moves its actors for each shot, so the view can jump between cuts. The skip (off in 0.2)
  fast-forwards; it isn't the game's own skip.
- **The two eyes are one game frame apart** (alternate eye rendering), so fast things can look slightly different in
  each eye. A smooth 72 pairs a second needs about 144 fps. Native stereo, the fix, is planned for the next update.
- **Hands and surfaces:** big rocks can stop your hands in empty air, metal ornaments don't, and hands sink a little
  into flat things.
- **Few hand interactions yet:** squeeze gaps and the horse work by walking in, but doors, loot and prayers still use
  the game's buttons.
- **Young Jin in the flashback has no body.**

If you can see Jin's head or helmet in the headset, something is wrong: please report it.

## Coming next

- **Native stereo:** both eyes rendered at the same moment, planned for the next update (0.2 uses alternate eye
  rendering).
- **The flat game's progression stamped out:** experience and levelling stopped too, not just their cards.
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
- **The Big Crunch:** the story out, an overrun Tsushima to clear and free, and villages to defend.
- **Goal: 4-player co-op for the new story mode:** fight the invasion together as four legendary samurai (a long-term goal, after the single-player story).
- **Goal: standalone headsets, starting with the Quest 3 (aimed for on or before Q4 2027):** the mod and the game running on the headset itself, with your own copy of the game. It's a long-term goal, not a promise for any one release; graphics will be tuned for the headset first.

## Controls

| Controller | Action |
|---|---|
| Left stick | Move where you look |
| Right stick | Turn |
| Right stick click | Tap to crouch or stand, hold 0.8 s to recenter (it buzzes) |
| Hold the right stick click, then push the left stick | D-pad (start the push within 0.8 s) |
| Left stick click | L3 (run, gallop). With the left grip on the scabbard: Mushin on and off |
| Right trigger held 0.5 s, left grip on the scabbard and right on the hilt | Chi-Homura |
| Right stick click with the tanto in hand | Kage-Kubi (with `kage_kubi.txt`) |
| Left menu button | The mod's VR menu (Resume, Game menu, Map, Equipment, Settings, Quit); press again or B to close |
| A / B (right), X / Y (left) | A / B, X / Y |
| Triggers | LT, RT |
| Right grip | Hold to draw and keep hold of a weapon. Let go to drop, throw or put it away. Pointed at a dropped weapon, pulls it to your hand. Otherwise RB |
| Left grip | Hold the scabbard, or pull a weapon to your hand. Otherwise LB |
| Empty hands | The grip alone points the index finger and raises the thumb; grip and trigger make a fist, and a fist punches |
| The left grip on the scabbard, the left thumb on the thumb rest | Start a challenge: the enemies within 40 m come at you |
| Slash again within 2.0 s after a challenge cut | Chain-slash: dash to the next enemy and cut him down (up to five) |
| Both grips and triggers, hands together at your chest | Open the controls guide in VR |
| Hold A for 2 s in a cutscene | Fast-forward it (B stops); off in 0.2, turn it on with `cutscene_skip.txt` or the launcher |
| Walk or jump into the saddle, or RT near your horse | Mount |
| Grip a rein (either hand, anywhere) | Take the reins: push to go, pull to stop, move to turn, whip to speed up |
| D-pad left, or a thumb on a thumb rest with the hand at your mouth | Call the horse |
| Left grip behind the left shoulder, right grip behind the right hip | Take the bow, and an arrow from the quiver; draw past the bow and let go to shoot |
| Swing your arms past a sprint | Run faster, up to twice Jin's sprint, the faster your arms move |
| Left grip on the scroll on the right forearm (with `map_scroll.txt`) | Open the map; let go to close it |
| Right grip at the left forearm / right hip / chest / over the right shoulder | Take a kunai / the healing gourd / a sticky bomb / a smoke bomb. Throw by letting go; drink from the gourd with its hand's trigger at your mouth |

The settings files, and what each one does, are in the [current status](docs/STATUS.md#live-settings). The launcher
changes them too.

## The launcher

Install, update, settings and the controls guide, before the game starts.

| | |
|---|---|
| ![The launcher's home: Play, the preset, the headset, and auto update](assets/launcher-home.png) | ![Graphics: the tested presets, and the VR or flat settings](assets/launcher-graphics.png) |
| *Home: Play, with the headset and auto update* | *Graphics: tested presets, a Flat preset, and the settings* |
| ![Mod settings: the sword, the tanto, combat and more, each with its own box](assets/launcher-mod-settings.png) | ![Comfort: snap or smooth turning, snap fade and a vignette](assets/launcher-comfort.png) |
| *Mod settings: every feature on its own box* | *Comfort: turning, snap fade and a vignette* |

### The controls guide

Every control on a card, with the controller's buttons lit: on foot, with the sword, riding, with the bow and
gadgets, and in menus.

| | |
|---|---|
| ![The controls guide, on foot: move, walk in your room, turn](assets/launcher-controls-on-foot.png) | ![The controls guide, the sword: draw it, hold the scabbard, the thumb push](assets/launcher-controls-sword.png) |
| *On foot* | *The sword* |
| ![The controls guide, menus: the motion guide, the cutscene skip, pause and map](assets/launcher-controls-menus.png) | ![The title menu: Start, Load Game and Quit Game on the left, and a small Options in the corner, over the katana in the silver grass](assets/title-menu.gif) |
| *Menus* | *The title menu* |

## Clips

Newest first, all recorded from the game window. From 2026-12-03 on they show the right eye only.

![Jin sprints down a wooden bridge and a dirt path while the player's arms pump in view, faster with each swing](assets/arm-sprint.gif)

*Run by swinging your arms: the faster you pump them, the faster Jin goes, up to twice his sprint (2026-12-10, bout 290).*

![Jin leaps high over the treetops on a hillside, leaps again in mid-air, and lands on the beach below with no fall damage](assets/onryo-leap-2.gif)

*Onryō's Leap: over the trees, a second leap in mid-air the way you look, and down to the beach with no fall damage (2026-12-10, bout 290).*

![Under a stormy sky, Jin pulls a fallen Mongol's saber into his hand, then cuts down an enemy with it](assets/enemy-sword.gif)

*Take the enemy's sword: force pull a fallen Mongol's saber into your hand and fight with it. Swords for now, more weapons later (2026-12-10, bout 288).*

![Bare-handed, Jin fights Mongols in a sunny village yard, punching them to the ground with both fists](assets/hand-to-hand.gif)

*Hand to hand: no weapon, just your two fists. Throw real punches and the Mongols go down (2026-12-10, bout 270).*

![On a grassy hillside, Jin punches a Mongol with his free hand while the katana stays in his other hand](assets/sword-and-punch.gif)

*Sword and fist at once: the katana stays in one hand while the other punches. No mode switch, just your two hands (2026-12-10, bout 270).*

![In a sunny camp yard, Jin rushes an armoured Mongol leader with the katana and the tanto in one hand and drives the tanto into his neck; the leader drops at once](assets/tanto-leader.gif)

*Ikken Nitō, one fist and two blades: one stab to the neck with the tanto, held in the same hand as the katana, and the camp's leader goes down: 242 health, gone in one stab. **Yes, the tanto is that deadly** (2026-12-10, bout 283).*

![The world slows under a dark storm while Jin dashes from one Mongol to the next, cutting each down in a burst of light and blood](assets/mushin-final.gif)

***Mushin.*** *Grip the scabbard and click the left stick: the world slows while Jin keeps his own speed, and each draw-cut dashes him to the next enemy. Eight kills in fourteen seconds, until Resolve ran out (2026-12-10, bout 281).*

![In a sunny village, Jin rushes a Mongol brute in front of his group and drives the tanto into his neck; the game's assassination plays out in a spray of blood](assets/assassination-rush.gif)

*The tanto's assassination: rush in, hold the trigger, and drive the blade into his neck, even from the front with his friends watching. Work in progress: next, his friends will rush in to stop you, and an aerial one is still to come (2026-12-10, bout 280).*

![Jin leaps high from the grass, leaps again in mid-air onto a thatched roof, and drops into the village unharmed](assets/onryo-leap.gif)

***Onryō's Leap.*** *Jin died on the bridge, and what walks Tsushima now is an onryō, a vengeful spirit: he leaps about 2.5 times higher, leaps once more in mid-air, and no fall can hurt him (2026-12-10, bout 280).*

![In a sunny village yard, Jin fights with a katana wrapped in coiling black and red flame; the fire trails the blade through each cut and kill](assets/chi-homura-wip.gif)

*Chi-Homura, the blood blaze: grip the scabbard and the hilt, hold the right trigger, and the blade burns black and red for 12 s while each hit heals Jin. **Work in progress:** the fire now runs up the blade as it lights and dies back down as it ends (2026-12-10, bout 281).*

![In a sunny village yard, Jin fights a group of Mongols with the katana and the tanto pinched in the same fist, cutting them down one after another](assets/katana-tanto-dual-fight.gif)

*Katana and tanto in one fist: the tanto pinched with the trigger beside the katana, each blade with its own swings and cuts (2026-12-10, bout 270).*

![In a sunlit forest, a Mongol leader in red armour trades blows with Jin; a parry throws sparks, the katana cuts him down in a spray of blood, and the game's finisher ends him](assets/invasion-boss-fight.gif)

***The invasion has begun.*** *(2026-12-09, bout 268)*

![In a green forest, Jin draws and cuts down the nearest Mongol, then slash after slash dashes him from one enemy to the next until five are down](assets/chain-slash-five.gif)

*The challenge's chain-slash: five kills in under five seconds. The first draw dashes Jin to the nearest enemy, and each slash right after a kill dashes him to the next, in real time (2026-12-09, bout 268).*

![At night on the burning beach, the horse goes down in an explosion, the screen fades to black, and Jin wakes on the grey shore, his hands in the sand and his katana at his hip](assets/spirit-start.gif)

*The spirit start: a New game plays the intro ride in VR; when the horse goes down the screen fades, and Jin wakes on the shore with his gear (2026-12-09, bout 262).*

![In a sunny meadow, a dual-sword Mongol attacks; the katana meets his blade in a perfect parry and the next cut kills him in a burst of blood](assets/duel-perfect-parry.gif)

*A dual-sword Mongol in the open: a perfect parry, then the killing cut, with the gashes and blood where the blade lands (2026-12-09, bout 263).*

![Under a blood-red sky, Jin raises his hands toward a burning sun over a red field and forest](assets/legends-never-die.gif)

***Legends never die.*** *The sky turns red: a first look at the Legends tone coming to the open world, drawn through the game's own lighting and fog (2026-12-09, bout 245, alternate eye rendering).*

![In a sunny meadow, an Oni archer rolls and sidesteps away from the katana again and again, keeping his distance](assets/oni-archer-rolls.gif)

*An Oni archer that won't stand still: every time the blade comes in, he rolls back and aside and opens the distance again (2026-12-08, bout 240).*

![In a wooded clearing, an Oni berserker takes the katana's cuts on his guard and answers them, again and again](assets/oni-blocks.gif)

*The Oni fight back. Cuts land where the blade really meets them, and this berserker guards and answers each one; there's no animation lock on either side (2026-12-08, bout 240).*

![Under a stormy sky with lightning flashing, time slows and Jin dashes from one Mongol to the next, cutting down five of them in a row](assets/mushin-chain-5.gif)

*Mushin, five in a row. Time slows, and every draw-cut dashes Jin to the next Mongol and cuts him down: five kills in under ten seconds, every cut the player's own swing (2026-12-08, bout 240).*

![In a grassy field, the tanto meets a spearman's attack in a burst of sparks; he comes in again with the spear raised, and Jin parries and drives the tanto into him](assets/tanto-parry-impale.gif)

*A perfect parry with the tanto, finished with a stab. The parry is read from the blades meeting, the game agrees and slows time, and the thrust that follows plays the game's own tanto impale, with the tanto kept in the hand (2026-12-08, bout 239).*

![On a sunny dirt path, the spearman's thrusts are turned aside by the tanto in one hand, each meeting of the blades a clean parry](assets/tanto-spear-parry.gif)

*The tanto against a spear: a short blade, a long reach, and Jin parries it anyway. The perfect parries are read from where the blades actually meet, in a reverse grip, one hand (2026-12-08, bout 237).*

![Both hands close on the tanto's short handle, fingers interlocked, and Jin fights with it two-handed in a sunny clearing](assets/tanto-two-hands.gif)

*Two hands on the tanto. Its handle is short, so the fingers interlock instead of stacking, and the second hand only holds on while the first one leads (2026-12-08, bout 237).*

![By a sunny riverbank, a bear circles Jin; he sidesteps its charges with the tanto in his hand, then drives the tanto into it, and the bear and Jin both go down](assets/bear-tanto.gif)

*A tanto against a bear, and a fight that goes all the way: Jin reads its charges, steps out of the way, and finishes it with one last stab. He goes down with it, both of them dead on the riverbank (he gets back up after, off camera). Every dodge and stab is the player's own body, with no animation lock (2026-12-08, bout 231).*

![In a grassy field under a grey sky, the katana is tossed from the right hand to the left and back, each hand catching it by the hilt in the air](assets/katana-toss.gif)

*Tossing the katana between hands, caught in the air by the hilt (2026-12-07, bout 229).*

![In a moonlit field, the katana and the tanto, one in each hand, are struck together again and again with bursts of white sparks](assets/dual-wield-clash.gif)

*Dual-wielding: the katana and the tanto collide, with sparks and a buzz (2026-12-07, bout 229).*

![At dusk, a dropped katana lands on the dirt, then the tanto falls from the open hand and sticks point-first in the ground](assets/weapon-physics.gif)

*Weapon physics: the katana lands, and the tanto sticks in the ground point-first (2026-12-07, bout 226).*

![At night, holding only the hilt, Jin slides the katana back into the scabbard at his hip, without gripping the scabbard](assets/sheathe-no-grip.gif)

*Sheathing by the hilt alone, with no grip on the scabbard (2026-12-07, bout 229).*

![In a darkening storm, lightning strikes around Jin as Mushin slows the world; his draw-cuts dash him from one enemy to the next across the field, cutting each down](assets/mushin-storm.gif)

*Mushin: the world slows to a tenth, a storm rolls in, and each draw-cut dashes Jin into the next enemy (bout 224).*

![Under an open sky, an enemy's attack meets the katana held in one hand, and a burst of golden sparks marks the perfect parry](assets/perfect-parry-sparks.gif)

*A one-handed perfect parry and the game's own sparks (bout 220).*

![Under storm clouds, Jin holds the katana in a reverse grip, the blade hanging below his fist, and cuts at an enemy coming in](assets/reverse-grip.gif)

*The reverse grip (bout 224).*

![On a dirt path at dusk, the katana goes back in its scabbard, the open right hand reaches to the hip, draws the tanto in a reverse grip and turns it forward](assets/tanto-reverse.gif)

*The tanto drawn from the hip in a reverse grip (bout 224).*

![In a standoff at sunset, the enemy charges, time slows after the kick, and Jin's draw-cut from the scabbard cuts him down](assets/standoff-draw-cut.gif)

*A standoff, ended with a draw-cut from the scabbard (2026-12-04). Standoffs are retired since; the challenge replaces them.*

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
- [The weapon system](docs/WEAPON-SYSTEM.md), [Mushin](docs/MUSHIN.md) and the rest of the
  [documentation](docs/STATUS.md#documentation)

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

### Reviews and listings

- [UnflatVR: TsushimaVR](https://unflatvr.com/game/pcvr/tsushimavr-endynamoo/)
- [Full Dive: "TsushimaVR: A Physical Katana, an Open Alpha, and One Modder"](https://www.youtube.com/watch?v=OHwaacyrmtE), video by [Full Dive](https://www.youtube.com/@FullDiveVRNews)
- [VR Xtrem: "Gears of War Is Now Full VR + Ghost of Tsushima Gets Two VR Mods | PCVR Mod News #10"](https://www.youtube.com/watch?v=DWcOP8hmEb4&t=107s), video by [VR Xtrem](https://www.youtube.com/@VRXtrem)

We proudly support those who support us. If you've reviewed, listed, covered or made a video about
TsushimaVR, [let us know](https://github.com/endynamoo/tsushimavr/issues/new) and we'll add you here. Other
sites that want to list the mod are welcome too.

**YouTubers and press:** feel free to use any GIF or clip from this page or the
[assets](assets) folder in your videos and articles. A link back to the repo is appreciated.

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
