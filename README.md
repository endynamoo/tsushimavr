[![TsushimaVR trailer: the beach charge, finishers and the end card](assets/trailer.gif)](https://github.com/endynamoo/tsushimavr/releases/download/v0.1.263/TsushimaVR-trailer.mp4)

*Click for the full trailer with sound (47 s).*

# Genkō: Fallen Tsushima

*Formerly **TsushimaVR**. Only the name changed: the repository stays [endynamoo/tsushimavr](https://github.com/endynamoo/tsushimavr), and the launcher (`TsushimaVR.exe`), the mod's files, your saves and updates are unchanged. Genkō (元寇) is the name of the Mongol invasions of Japan: in this world Jin died on the bridge, and Tsushima has fallen.*

**Rolling alpha: v0.1.430** · Total working hours: **107** · Update from the launcher (Auto update, or Settings → Help → Check updates).

> **⚠️ v0.1.425 is the "Bleeding edge" update: experimental and untested.** A night of new combat, skills and systems went in at once, and most of it has not been tried in the headset yet. Expect bugs, back up your save, and report what breaks. If something blocks you, set it off with the launcher's switches or open an issue.

**▶ Watch the dev clips and Shorts on YouTube: [@sudosecretformula](https://www.youtube.com/@sudosecretformula)**

**🔬 How this is built:** an AI research effort to find the edge of what is possible: [AI Research Notes](docs/AI-RESEARCH.md)

> ### 🔀 Looking for VR in the original Ghost of Tsushima? Use GoTVR.
>
> **[GoTVR by YouBungy](https://github.com/YouBungy/GhostofTsushimaVR)** is a 6DoF, motion-controlled VR mod for Ghost of Tsushima: Director's Cut. It covers the game you know: the story, the open world and the combat, in VR. **If you want to play vanilla Ghost of Tsushima in VR, that's the mod for you.** Go give it a star and support it. Their README credits our collision code, and we're glad to share it.
>
> **This project goes in a different direction: it's a total conversion.** We're building a fan-made **"1.5" expansion** on top of Ghost of Tsushima. We take content from the **Legends** mode (its enemies, classes and gear) and use it to build a **new single-player experience**, with new VR gesture attacks made for your hands. GoTVR and Genkō: Fallen Tsushima play differently. They're two separate mods for two different experiences.
>
> **To avoid confusion, this project will get a new name for its stable release.**

## The open alpha is released: v0.1.263

**Download:** [TsushimaVR v0.1.263](https://github.com/endynamoo/tsushimavr/releases/tag/v0.1.263): the launcher and the zip, with the install steps on the release page.

A **VR-first total conversion built on Ghost of Tsushima: Director's Cut** (PC): first person in a
headset, Jin's own body following yours, and a katana you draw, swing, block and parry
with your hands.

**This marks the open alpha as released.**

### How to play the alpha

> **The rolling alpha has begun.** Fixes and features now ship as they are made, as releases numbered 0.1.x (x grows with every change). **Update from the launcher:** tick **Auto update (recommended)** on its home screen to install new releases by themselves, or use **Settings → Help → Check updates**. The version you are on is under the launcher's name.

> **⚠️ From here on, the mod can break your saves.** The next updates (0.2, "the Big Crunch") change the game's own progress: they complete story tasks, free and retake villages, and keep their own save beside the game's. **Back up your save folder before playing** (`Documents\Ghost of Tsushima DIRECTOR'S CUT\`, one folder per Steam account; with OneDrive it is under `OneDrive\Documents`), and use a **fresh save slot** for the mod, not your main playthrough.

- **The intro mission is cut from the alpha.** It does not play cleanly in VR yet (its
  tutorials and its first standoff get stuck). Play it **flat**: pick the **Flat** preset in
  the launcher (screen, mod off), until you are in the open world.
- **Then switch to VR** in the launcher and play the open world: fight, explore, ride, and try
  the story and side missions.
- **Tell us what breaks and what doesn't:** which missions work in VR and which don't. Please
  [open an issue](https://github.com/endynamoo/tsushimavr/issues/new) with the launcher's
  report, the mission's name, and what happened.

**Future me was in a hurry, so I'm back already.** The rolling alpha is moving: the camera anchor, seeing through Jin's body, the title menu and the Big Crunch (0.2) are being worked on now. Keep reporting what breaks. Thank you for testing.

## Features

Everything added since the first frame in the headset (2026-11-21). **✅** has been seen
working in the headset. **🟡** is built and on, but not verified in the headset yet. Report
anything that does not work for you.

### VR and the view

- ✅ The game in an OpenXR headset, in stereo 3D, with matched left and right images
- ✅ First person from your head with 6DoF, and recentering (hold the right stick click)
- ✅ Room scale: walk in your room, with Jin stepping his feet to follow
- ✅ A sphere around your eyes (16.5 cm) that hides the inside of meshes you walk into
- ✅ Jin's head and helmet hidden from your own view, and armour near the eye in the saddle
- ✅ The HUD on floating panels, and menus, maps and loading on a floating screen
- 🟡 The game's prompts and markers (interacts, the objective) in your eyes outside a
  fight, and a clean view in a fight (no glints or telegraphs)
- 🟡 The HUD stays clean when Jin is hit (no red cards), the bow's names are whole, and the
  low-health and revive prompts show in a fight
- ✅ Steadier rendering: anti-aliasing (SMAA), longer sun shadows, detailed grass further
  away, and nothing temporal
- ✅ Hop off low thatched roofs

### Jin's body

- ✅ Jin's own arms and body follow yours, with a spine that leans and a body that turns
  to your view
- ✅ Fingers that bend round what you hold
- ✅ Hands that stop at solid things, and buzz when they touch
- ✅ Combat haptics: feel, not warnings
- ✅ Sneaking: crouching for real crouches Jin, and enemies notice a crouched Jin at half
  speed; no more crouch-slides while running or after a sprint
- 🟡 Downed is not dead: the game has his body until he gets up, and the sword stays in his
  hand; when he dies it flies out of it

### The katana

- ✅ Draw it from the scabbard by hand, with one hand or two, and sheathe it back
- ✅ Drop it, throw it, pull it back to your hand, and stick it in the ground, with weight
- ✅ The drawn blade stops at walls, rocks, trees and Jin's own body
- ✅ No more auto-sheathes: the thumb's push only raises the hilt, only your own pull draws,
  and holding the scabbard with the sword out never sheathes it (the tip must point in)
- 🟡 Wipe the blood off with a pinch of the left trigger
- 🟡 The scabbard and the tanto's sheath are solid: they block, and hit as blunt weapons

### Combat

- ✅ Real hits: damage by how hard and where you swing, with stabs, heavy swings and thrusts
- ✅ The game's own blocks, soft and perfect parries, slow motion and counters, from the
  real blade: with one hand or both, 30% easier than before, and spears and naginata met
  15% further out
- ✅ Sparks where the blade meets steel, trees, walls and rock, and a clash in the
  controllers
- ✅ Finishers and executions, and ending a downed enemy's suffering
- ✅ The view stays on Jin's head through the game's own moves
- ✅ Mushin, the focus, a toggle: the left stick clicked with the left grip on the scabbard
  (never the click alone) slows the world to a tenth until you click again or sheathe, Jin keeps his speed and
  the world's wind blows along his gaze; a hard swing dashes him into the nearest enemy (no
  new-game lock any more)
- 🟡 Mushin's finer points: the next swing dashing to the next enemy, momentum while running
  straight, Jin's steps kept at real speed, a
  dash that runs just over the ground, the wind swirling round Jin, and more of the game's
  animation in the strike (the game's dive strike is refused for now: the strike is X)
- 🟡 Kage-Kubi (work in progress, off by default; `kage_kubi.txt` turns it on): with the tanto
  in your hand, a tap of the right stick click blinks Jin to the nearest enemy in front, kills
  him, and drops smoke on him for a chain of assassinations
- 🟡 Iai Flash (reworked, not yet tried in the headset; `iai.txt` with `off` turns it off): draw
  the katana fast with the blade already sweeping across, and the nearest enemy in front within
  2 m gets the game's own perfect-parry counter slash, at normal speed, with no parry first and
  no dash; if the game will not start it, the mod's own cut when he is within the blade's reach;
  either hand, then 6 s to cool down
- 🟡 Chi-Homura, the blood blaze (new, untested): grip the scabbard with the left hand and the
  hilt with the right, then hold the right trigger half a second: for 12 s (or until you sheathe) every hit
  you land heals Jin by a quarter of its damage, for 1 Resolve; the Legends Samurai's vampire
  sword fire on the blade and round Jin once its effects are found (`chi_homura.txt probe`)
- 🟡 The challenge (new, untested; it replaced the scripted standoff): a thumb on the thumb rest
  with the scabbard held sends the enemies in front at Jin; then any draw or pull is an Iai
  Flash, each cut that lands slows time, and the cuts chain (docs/CHALLENGE.md)
- 🟡 Swatting arrows away with the blade
- 🟡 Enemies who guard against real swings (some classes deflect, most don't yet), and now
  play the game's own blocked reaction when they do (never taking Jin's body)
- 🟡 Damage by power and body part, from the game's own melee damage (so it grows with Jin's
  upgrades): pokes are weak, firm cuts as before, head and neck hits end fights
- 🟡 Mushin without animations: every swing in the focus is your own hit, slicing through a
  group with no finisher or paired move taking Jin's body; a storm rolls in with lightning near
  the fight, and the sky clears when you sheathe

### Enemies

- ✅ Several melee enemies attack at once, and archers shoot in turns
- 🟡 Enemies sidestep your swings with the game's own dodge
- ✅ Bigger fights and more groups in the open world; invasions overrun
- 🟡 Enemies that evade and guard with their own moves (real hits now count toward their
  decision to guard, as the game's own attacks do: after one or two hits; the first try did
  nothing in the headset, the second is not tested yet)
- ✅ Animals can be fought with real cuts and stabs (never your own horse)

### Weapons and gadgets

- ✅ The tanto: reverse grip, sneak stabs and assassinations, dropped like the katana
- 🟡 Gadgets leave the hand the moment you let go of the grip (kunai, sticky and smoke bombs),
  flying along your hand's line
- 🟡 Empty hands: the grip alone points the index and raises the thumb; grip and trigger make
  a fist
- 🟡 Assassinations only with the tanto in your hand: with the katana, a hit on an unaware
  enemy is a plain sword strike
- ✅ The VR bow, done: an arrow from the quiver in an archer's pinch, nocked by bringing it near
  the string, drawn with two fingers hooked on it and loosed only when you let go, with a
  little aim help (43% more since 2026-12-06)
- 🟡 Jin's own quiver where your hand takes arrows, showing as many arrows as you have; none
  left, none taken
- ✅ Gadgets on Jin's body, the game's own models: a kunai on the left forearm, the healing
  gourd on the right hip, a sticky bomb on the chest and a smoke bomb over the shoulder
  (rough shading); one you have none of is hidden and cannot be taken

### Riding

- ✅ The left stick alone steers, and the view turns with your head
- ✅ RT mounts, and the horse comes to a thumb at your mouth or D-pad left
- ✅ The sword drawn from the saddle, and leaping from it onto an enemy
- 🟡 Reins that follow your hands

### Cutscenes and the story

- ✅ Cutscenes through Jin's eyes where the shot allows, otherwise on a floating screen
- ✅ Hold A for 2 s to fast-forward a cutscene (B stops it); a quick A still reaches the game
- ✅ Young Jin's flashback in his eyes
- 🟡 Tutorials that stop time pass on their own

### Menus, the launcher and safety

- ✅ Straight to the title menu: the boot movie is skipped
- ✅ The title menu cut down to Start, Load Game and Quit Game, with Options in the corner
  (behind a development switch for now)
- 🟡 The title menu in the Legends red in the headset (off by default: `legends` in
  `title_background.txt`; the real Legends scene behind it is in progress)
- ✅ A VR menu with a pointer from your index finger, and a first-open guide to the controls
- ✅ The launcher: tested presets, a Flat preset (the mod off), the settings, auto-updates,
  a controls page with clips, the reports for bug reports, and an uninstaller
- ✅ Checks before Play: the game's version, the gamepad driver (ViGEmBus) and the OpenXR
  runtime; no Visual C++ runtime needed
- ✅ A crash handler, launch progress and safe mode, so a bad start is never stuck
- ✅ The NVIDIA driver fix (thanks to phoennx)
- ✅ Signatures for 82 of the game's 85 offsets, so a game update can be followed, and 95
  self-tests in every build

### Not in the alpha

- The intro mission in VR (play it flat, above)
- Hands stopping at rocks, ornaments and flat surfaces; Jin's head in his shadow; VR
  interactions with doors and objects; the blocks' own sounds

## Known jank

What we know is rough in the alpha. If you hit something not on this list, please
[open an issue](https://github.com/endynamoo/tsushimavr/issues/new).

- **The intro mission** gets stuck in VR (its tutorials and its first standoff): play it flat.
- **Enemies don't block real swings well yet.** Some play their guard, most just take the
  hit, and a finisher can go to a different enemy than the one you hit. New, not tested in
  the headset yet: a guarding enemy plays the game's own blocked reaction, and enemies
  sidestep with the game's own dodge (before, about 2 of 300 dodges played).
- **Animation locks and crashes in combat** can still happen on enemy moves we haven't
  found yet.
- **Cutscenes:** the game moves its actors for each shot, so Jin and the scene can jump
  between cuts in his eyes. Some scenes stay on the floating screen. The skip
  fast-forwards; it is not the game's own skip.
- ~~**The HUD can glitch when Jin is hit**~~ **Fixed, not tested in the headset yet:** the
  red hit flash no longer makes red cards, the bow's names are whole, and the low-health and
  revive prompts show in a fight. The game's prompts, door interacts and the objective marker
  are still not always shown in your eyes.
- ~~**The sword puts itself away**~~ **Fixed, not tested in the headset yet** (bout 208): the
  thumb's push no longer starts a draw that a passing hand sheathes, a hand on the raised hilt
  takes the hilt and not the sticky bomb, one left press never takes the bow and the scabbard
  together (the scabbard no longer falls with the bow), and no put-away by holding the blade
  at the scabbard in a fight.
- ~~**Downed, Jin is taken for dead or keeps swinging**~~ **Fixed, not tested in the headset
  yet:** downed, the game has his body and the sword stays in his hand; on his death it flies
  out.
- **Mushin is still being tuned:** moving in the focus still feels sticky (fixed, not tested
  in the headset yet: Jin's own steps, turns and falls now run on his real-time clock inside the
  game's move solve, so no more floating falls or speed jumps). Its strikes are now your own
  hits with no animation lock, and the storm, night sky and lightning are new.
- ~~**Holding the scabbard sheathes the sword**~~ and ~~**crouch-slides while running**~~
  **Fixed** (confirmed in the headset, 2026-12-06).
- **Gadgets leave late** (0.8 to 1 s after you let go): **fixed, not tested in the headset
  yet** (they now spawn at your hand on release).
- **Grabbing has per-hand quirks:** a new grab system (any hand, any item, by how your hand
  meets the handle) is being built; for now it only logs where it would choose differently.
- **Kage-Kubi is a work in progress** (off by default): its first bout was janky (the tanto
  went back to its sheath and the enemy was not always killed). Reworked; still waits for its
  animation.
- ~~**Seeing inside Jin's body when looking down**~~ **Fixed:** the camera is now a fixed anchor on his upper body with a small bubble for your head, his body follows your head every frame (strict room scale, as in Cyberpunk 2077's VR port), and the eye never sinks below 18 cm over his neck.
- **The view can shake** in some places.
- **Standoffs:** the scripted standoff is gone (2026-12-08); the challenge replaces it and is
  not tested yet.
- **Young Jin in the flashback has no body:** you see through his eyes, and the game's
  buttons play the sparring.
- **Sneaking:** enemies may still spot you sooner than you expect.
- **Hands and surfaces:** big rocks and carriages stop your hands in empty air, metal
  ornaments don't stop them, and hands sink a little into flat things.
- **Jin's head is missing from his shadow**, because it is hidden from your view.
- **No hand interactions yet:** doors, loot and prayers still use the game's buttons.
- **Blocks have no sound of their own.**
- ~~**The bow is rough**~~ **Fixed:** the arrow notches in its place as soon as it is near the string, its front stays on the bow, the draw is shorter, the hand holds it like an archer, and it leaves only when you let go of the grip (held past the game's 4-second limit, your hand trembles first).
- **The gadgets are rough**, and their shading needs work. (A gadget you have none of is now
  hidden and cannot be taken.)
- **The two eyes are one game frame apart**, so fast things can look slightly different in
  each eye. A smooth 72 pairs a second needs about 144 fps. Native stereo (both eyes from one
  game frame) is being built, off by default.
- **New and untested** (2026-12-06): dismemberment, sword gashes, 2.5x blood, weapon physics
  (spin, bounce, sticking), the tanto's force pull and sheath, tosses between hands, and the
  game-pad-free input (off by default).

If you can see Jin's head or helmet in the headset, something is wrong: please report it.

## The launcher

Install, update, settings and the controls guide, before the game starts.

| | |
|---|---|
| ![The launcher's home: Play, the preset, the headset, and auto update](assets/launcher-home.png) | ![Graphics: the tested presets, and the VR or flat settings](assets/launcher-graphics.png) |
| *Home: Play, with the headset and auto update* | *Graphics: tested presets, a Flat preset, and the settings* |
| ![Mod settings: the sword, the tanto, combat and more, each with its own box](assets/launcher-mod-settings.png) | ![Comfort: snap or smooth turning, snap fade and a vignette](assets/launcher-comfort.png) |
| *Mod settings: every feature on its own box* | *Comfort: turning, snap fade and a vignette* |

### The controls guide

Every control on a card with the controller's buttons lit, on foot, with the sword, riding,
with the bow and gadgets, and in menus. In the game, a prayer clap at your chest (both grips
and triggers, hands together) opens it in VR.

| | |
|---|---|
| ![The controls guide, on foot: move, walk in your room, turn](assets/launcher-controls-on-foot.png) | ![The controls guide, the sword: draw it, hold the scabbard, the thumb push](assets/launcher-controls-sword.png) |
| *On foot* | *The sword* |
| ![The controls guide, menus: the motion guide by prayer clap, the cutscene skip, pause and map](assets/launcher-controls-menus.png) | |
| *Menus* | |

## The title menu

![The title menu: Start, Load Game and Quit Game on the left, the cursor moving between them, and a small Options in the bottom-right corner, over the katana in the silver grass](assets/title-menu.gif)

*The title menu, cut down to Start, Load Game and Quit Game, with Options in the corner (in progress, behind `main_menu.txt`; the corner icons are the recording's controller overlay).*

## Clips

Newest first, all recorded from the game window. From 2026-12-03 on they show the right
eye only (the mod tags each image with its eye, so the eyes never mix); the older ones show
one eye's view, slightly brightened and corrected to the headset's shape.

### Week of 2026-12-07

![In a darkening storm, lightning strikes around Jin as Mushin slows the world; his draw-cuts dash him from one enemy to the next across the field, cutting each down](assets/mushin-storm.gif)

*Mushin, work in progress: L3 with the left hand on the scabbard slows the world to a tenth, a storm rolls in with lightning
round the enemies, and each draw-cut dashes Jin into the next one (bout 224).*

![Under an open sky, an enemy's attack meets the katana held in one hand, and a burst of golden sparks marks the perfect parry](assets/perfect-parry-sparks.gif)

*A perfect parry with one hand, timed with LB, and the game's own sparks (bout 220).*

![Under storm clouds, Jin holds the katana in a reverse grip, the blade hanging below his fist, and cuts at an enemy coming in](assets/reverse-grip.gif)

*The reverse grip: the blade below the fist, ready to cut (bout 224).*

![In a field at dusk, the katana is passed from the left hand to the right and back, the fingers opening to let go and closing round the hilt to catch it](assets/katana-toss.gif)

*Tossing the katana between hands: let go, and the other hand catches it (bout 225).*

![On a dirt path at dusk, the katana goes back in its scabbard, the open right hand reaches to the hip, draws the tanto in a reverse grip and turns it forward](assets/tanto-reverse.gif)

*Open hands, then the tanto drawn from the hip in a reverse grip (bout 224).*

### Earlier (2026-11-21 to 2026-12-06)

![In Mushin's slowed time, Jin draw-cuts and dashes from one enemy to the next, cutting each down in turn](assets/mushin-chain.gif)

*Mushin's first chain of draw-cut dashes (2026-12-06).*

![In a standoff at sunset, the enemy charges, time slows after the kick, and Jin's draw-cut from the scabbard cuts him down](assets/standoff-draw-cut.gif)

*A standoff, ended with a draw-cut from the scabbard (2026-12-04).*

![The right hand takes a kunai from the left forearm and throws it](assets/gadget-kunai.gif)

*Gadgets by hand: a kunai from the left forearm (2026-12-03).*

![Drawing the katana by hand, sticking it in the ground, dropping and pulling back both the katana and scabbard, and sliding the blade back in](assets/sword.gif)

*The katana by hand: draw, stick in the ground, drop, pull back and sheathe (2026-11-30).*

More clips:
skills: [Kage-Kubi](assets/kage-kubi.gif) (12-06);
Mushin: [dash](assets/mushin-dash.gif), [dash through the grass](assets/mushin-dash-2.gif) (12-04);
the tanto: [draw](assets/tanto-draw.gif), [stab](assets/tanto-stab.gif) (12-04);
the beach battle: [finisher](assets/beach-finisher.gif), [blocks with sparks](assets/sparks.gif) (12-04);
gadgets: [gourd](assets/gadget-gourd-heal.gif), [sticky bomb](assets/gadget-sticky-bomb.gif),
[smoke bomb](assets/gadget-smoke-bomb.gif), [bow](assets/bow-assisted-shot.gif) (12-03);
combat: [perfect dodge and dash strike](assets/perfect-dodge-dash-strike.gif),
[finisher on an archer](assets/finisher-archer.gif), [finisher by a lantern](assets/finisher-by-lantern.gif),
[spearman sidesteps](assets/spearman-sidestep.gif) and [again](assets/spearman-sidestep-2.gif) (12-03),
[spear clash](assets/spear-clash-sparks.gif), [hit then block](assets/samurai-hit-then-block.gif) (12-02),
[death drops the katana](assets/death.gif), [two hands, room scale, riding](assets/progress.gif) (12-01);
riding: [draw in the saddle](assets/horse-sword-draw.gif), [leap attack](assets/horse-leap-attack.gif) (12-03).

Physical combat is unfinished: see the [current status](docs/STATUS.md).

## Controls

| Controller | Action |
|---|---|
| Left stick | Move where you look |
| Right stick | Turn |
| Right stick click | Tap to crouch or stand (the game's crouch, no R3), hold 0.8 s to recenter (it buzzes) |
| Hold right stick click, then push the left stick | D-pad (start the push within 0.8 s) |
| Left stick click | L3 (run, gallop). With the scabbard held or the sword drawn: Mushin, the focus, on and off |
| Right stick click with the tanto in your hand | Work in progress, with `kage_kubi.txt` only: Kage-Kubi, a black-out blink to the nearest enemy in front (8 m), the kill, then smoke on him to chain assassinations |
| Right trigger held 0.5 s with the left grip on the scabbard and the right on the hilt | New: Chi-Homura, 12 s of life steal (each hit heals Jin by a quarter of its damage), 1 Resolve, 30 s cooldown |
| Left menu button | The VR menu (Resume, Game menu = the game's START, Map, Equipment, Settings, Quit); `menu_button.txt game` for START |
| A / B (right), X / Y (left) | A / B, X / Y |
| Triggers | LT, RT |
| Right grip | Hold it to draw and keep hold of the katana. Let go to drop, throw or put it away. Near a dropped katana, pulls it to your hand. Otherwise RB |
| Left grip | Hold the scabbard, or pull a dropped one to your hand. Otherwise LB |
| A thumb on the thumb rest, the scabbard held | Start a challenge |
| Hold A for 2 s in a cutscene | Fast-forward it (B stops) |
| RT near your horse | Mount |
| D-pad left, or a thumb on a thumb rest with the hand at your mouth | Call the horse |
| Left grip behind the left shoulder, right grip behind the right hip | Take the bow, and an arrow from the quiver; pull it back past the bow and let go to shoot |
| Right grip at the left forearm / right hip / right chest / over the right shoulder | Take a kunai / the healing gourd / a sticky bomb / a smoke bomb. Throw by letting go; drink from the gourd with its hand's trigger at your mouth |

The settings files, and what each one does, are in the
[current status](docs/STATUS.md#live-settings). The launcher changes them too.

## More

- [Current status](docs/STATUS.md): what works, known limits, controls, settings, the
  roadmap, requirements and the vision
- [Installing](docs/INSTALL.md) and [dev releases](docs/RELEASE.md)
- [Contributing](CONTRIBUTING.md): building, self-tests, scripts and the repository's
  layout
- [Architecture in UML](docs/ARCHITECTURE-UML.md): components, key types and sequences, updated with each release
- [Signatures](docs/SIGNATURES.md) and [pointer chains](docs/POINTER-CHAINS.md): finding the
  game's code and data again after an update
- [The invasion](docs/INVASION.md): the lore, bigger fights, planned events, and the road to a stable VR release and a total conversion
- [Changelog](CHANGELOG.md) and the [documentation](docs/STATUS.md#documentation)

## Non-goals

- No game assets are shipped. You must own Ghost of Tsushima: Director's Cut.
- No multiplayer, no anti-cheat circumvention (the game has none), no piracy support.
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
- [AMD FidelityFX](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK) — RCAS
  sharpening (from FSR 1) and the FidelityFX API's structure layouts (MIT). No AMD DLLs
  are shipped; the game's own FSR (and the driver's FSR 4) does the upscaling.
- The headset table and the "draw in the eye's shape" idea of the experimental
  `resolution.txt` follow the launcher of
  [dariulone/cyberpunk-vr-port](https://github.com/dariulone/cyberpunk-vr-port) (MIT, written
  again; see [docs/HEADSET-RESOLUTION.md](docs/HEADSET-RESOLUTION.md)); the game's resolution
  is read at GoTFix's `resolution` place (MIT).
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

<!-- CHANGELOG:BEGIN -->
<!-- CHANGELOG:END -->

## Available for contracting

I'm available for independent, AI-assisted contracting: game modding, reverse engineering, VR, and tools. Reach me through my GitHub profile, [@endynamoo](https://github.com/endynamoo), or by opening an issue here.
