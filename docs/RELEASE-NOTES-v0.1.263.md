# TsushimaVR v0.1.263: the open alpha

> **Status (2026-12-10):** Historical: the release notes of the open alpha. Newer releases: CHANGELOG.md.

> **Released 2026-12-05 as v0.1.263, the open alpha.** The intro mission is cut from the alpha:
> play it **flat** (the launcher's Flat preset) until you are in the open world, then switch to VR
> and play the open world. Report which missions work and which break on GitHub issues. The
> developer is back Monday to patch the intro mission and the reported issues.


TsushimaVR turns Ghost of Tsushima DIRECTOR'S CUT on PC into a first-person VR game. You
see the world through Jin's eyes. His arms and body follow yours. You draw, swing, block
and parry with a real katana in your hands.

This is an alpha. It is unfinished. Expect bugs, back up your saves, and tell us what you
find.

## What is in the alpha

- **First person in a headset.** Jin's head is your head, life-size, in stereo 3D.
- **Jin's own body.** His arms follow the controllers, his body faces where you look, and
  he crouches when you crouch. Room scale lets you step around.
- **The katana by hand.** Grip the hilt and pull to draw it. Slide it back into the
  scabbard to put it away. Drop it, throw it, stick it in the ground, or pull it back to
  your hand. The blade stops at walls, trees, rock and Jin's own body.
- **Real combat.** Your swings and stabs hit enemies. A harder swing does more damage. A
  big two-handed swing is a heavy attack. A killing swing plays the game's finisher.
- **Blocks and parries with the blade.** Hold the blade across an attack to block. Swing
  into it to parry. With both hands at the last moment, it is a perfect parry, with the
  game's slow motion and counter. You can swat arrows away.
- **Mushin**, Jin's first ability: hand on the scabbard, push the hilt up, and the world
  slows for a few seconds.
- **Standoffs.** Grip the scabbard and touch the left thumb rest to start one. Wait with
  your hand on the hilt, then draw and cut as the enemy attacks.
- **The tanto.** Crouch, grip it at your waist, and hold it to an unaware enemy's neck.
- **The bow.** Take it from your back, take an arrow from your hip, draw and let go.
- **Gadgets on Jin's body.** Kunai, sticky bombs and smoke bombs to grab and throw. The
  healing gourd to drink from.
- **Riding.** Hold the reins to ride and steer, or use the left stick. Call the horse with
  your thumb at your mouth.
- **Bigger fights.** More enemies attack at once, archers shoot in turns, and more groups
  spawn in the open world.
- **Cutscenes in Jin's eyes** where possible, otherwise on a floating screen. Hold A for
  2 seconds to skip one.
- **A floating HUD and a guide.** Clap your hands together at your chest (both grips and
  both triggers, no sword in hand) to open the controls guide in the headset.
- **A launcher** that installs, updates, checks your PC, sets the graphics for VR, and
  uninstalls.

## Controls

The full list is in [CONTROLS.md](CONTROLS.md). The launcher's **Controls** page has the
same list with clips, and the guide opens by itself in the headset the first time you play.

The basics:

- **Move:** left stick, where you look. **Turn:** right stick. **Recenter:** hold the
  right stick in.
- **Jump, climb:** A. **Interact:** Y. **Dodge:** B. **Pause:** left menu button.
- **Draw the katana:** right grip on the hilt, pull. **Attack:** swing it.
- **Block, parry:** put the blade in the way of the attack, or swing into it.

## Known issues

- **Enemies do not block your real swings well yet.** Some play their guard, most just
  take the hit. Their dodges often do not play. A finisher can go to a different enemy than the one you
  hit.
- **Animation locks and crashes in combat can still happen**, on enemy moves we have not
  found yet. Please report them.
- **Cutscenes:** the game moves its actors for each shot, so Jin and the scene can jump
  between cuts in his eyes. Some scenes stay on the floating screen. The skip fast-forwards;
  it is not the game's own skip.
- **Young Jin in the first mission's flashback has no body.** You see through his eyes,
  but his body is the game's, and the game's buttons play the sparring.
- **Sneaking:** we have not found how fast enemies notice you. Crouching for real crouches
  Jin, but enemies may still spot you sooner than you expect.
- **Hands and surfaces:** big rocks and carriages stop your hands in empty air, metal
  ornaments do not stop them, and hands sink a little into flat things.
- **Jin's head is missing from his shadow**, because it is hidden so you do not see it.
- **No hand interactions yet.** Doors, loot and prayers still use the game's buttons.
- **Blocks have no sound of their own.**
- **The bow and the gadgets are rough.** Their shading needs work.
- **Not seen in the headset yet:** the reins that follow your hands, the flashback view,
  the tutorial prompt that stops time ("Point L to target enemies"), prompts in your eyes
  out of a fight, the scabbard as a weapon, and the more crowded intro battle.
- **The two eyes are one game frame apart.** Fast-moving things can look slightly
  different in each eye. A smooth 72 pairs per second needs about 144 fps.

If you can see Jin's head or helmet in the headset, something is wrong: please report it.

## What you need

- **The Steam version of Ghost of Tsushima DIRECTOR'S CUT, v1053.9.1110.1020.** On other
  versions the mod stays off and the game plays flat.
- **A PC VR headset with Meta Quest Touch controllers** and an **OpenXR runtime** set as
  Windows' active one (Virtual Desktop, Meta Quest Link or SteamVR).
- **ViGEmBus.** The launcher checks it and links to it.
- Tested on a **Quest 3 through Virtual Desktop**, with an **AMD Radeon RX 9070 XT**. Other
  headsets, runtimes and graphics cards are untested.
- **NVIDIA (RTX 50 series):** on an RTX 5070 Ti with driver 617.42, the driver's shader
  compiler could crash a few seconds after start. The mod now gives those threads a bigger
  stack. If the game still closes, see "Troubleshooting" in [INSTALL.md](INSTALL.md):
  safe mode, closing overlays, or another driver.

## Install

1. Close the game.
2. Download `TsushimaVR.exe` from the
   [release page](https://github.com/endynamoo/tsushimavr/releases) and open it.
3. It finds the game through Steam. Press **Install**. It checks your PC, downloads the
   release, checks every file, and puts it in the game folder.
4. Under **Play**, one line says whether you can play. Fix anything it names.
5. Pick your headset's software under **Headset** and press **Play**.

The first start puts in the tested settings. More in [INSTALL.md](INSTALL.md).

## Update

When a newer release is out, the launcher shows **Update available**. Press **Update**.
Your settings are kept, and the old files are backed up. Tick **Auto update
(recommended)** on the home screen to get new releases by themselves.

## Uninstall

Close the game. In the launcher, open **Settings**, **Help**, and press **Uninstall...**.
Or double-click `TsushimaVR-uninstall.bat` in the game folder. It puts your graphics
settings back and removes the mod's files.

## Report a bug

1. In the launcher, open **Settings**, **Help**, and press **Copy report**.
2. Open an issue on [GitHub](https://github.com/endynamoo/tsushimavr/issues/new).
3. Paste the report. Say what you did and what went wrong.
4. After a crash, also attach `tsushimavr.log`, `tsushimavr_crash.dmp` and
   `tsushimavr_progress.txt` from the game folder (**Game folder** on the Help page).
