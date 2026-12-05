# Tsushima VR

**Calling testers and early adopters:** clone it or try the launcher EXE, and tell me how it
feels. **Players: stand by just one more day.** I'm finishing the jank and the standoffs, so
you can jump into combat and tell me how it feels, while the rolling alpha kicks in and there
is always something new to test.

**If Flat2VR discord mods see this, please look at my autoban from your server.**

> **Development build, not a player release yet.** This repository is pre-alpha source.
> The open alpha will be a zip with a launcher (see [docs/INSTALL.md](docs/INSTALL.md)).

A **VR-first conversion of Ghost of Tsushima: Director's Cut** (PC): first person in a
headset, Jin's own body following yours, and a katana you draw, swing, block and parry
with your hands.

**Open alpha: Friday, 2026-12-04.** · **Last update: the Alpha v0.1 release candidate, the
night of 2026-12-03.** · **Total working hours so far: 75.**

## The full update lands before midnight (2026-12-04): this is the alpha

**The last rolling candidate is out:** [v0.1.0-alpha-rc.20261204.2152](https://github.com/endynamoo/tsushimavr/releases/tag/v0.1.0-alpha-rc.20261204.2152). The next release is the Alpha.

- An updated launcher, and the jank ripped out.
- Offense complete; defense in progress.
- Gadgets in your hands.
- All in VR: cutscenes work, seen from Jin's perspective, and you can skip them.
- Intense combat.
- Ready for players.

Jump in and follow us as we convert the game with our rolling alpha, or load your save and
see what feels different. The next clip shows the modern VR features: standoffs, more
gesture controls, and the launcher you can expect for the alpha release.

## Alpha v0.1 release candidate (2026-12-03)

**Download:** [TsushimaVR-alpha-v0.1.0-rc1.zip](https://github.com/endynamoo/tsushimavr/releases/tag/v0.1.0-alpha-rc1)
(the release page has the install steps). Tested as a new player would install it, started
from the launcher. Tick **Auto update (recommended)** on the launcher's home screen to join the
rolling alpha: the newest bug fixes and features install themselves as they ship (see
[docs/INSTALL.md](docs/INSTALL.md#updates)).

**If you can see Jin's head or helmet in the headset, something is wrong:** please
[open an issue](https://github.com/endynamoo/tsushimavr/issues/new) with the launcher's report
(**Help and logs**) and `tsushimavr.log` from the game folder.

- **Enemies that work together** and are trying to murder you as quickly as possible:
  several attack at once, archers shoot in turns, and they evade and guard with their own
  moves.
- **Invasions mean overrun:** more enemies spawn, and closer together, not scattered.
  *But wait: does that feel like an invasion to you?* Tell me.
- **Enemies react to your physical sword.** Their guard is not all the way wired yet, so you
  will run into animation locks, and crashes on animations I haven't found yet. Those need
  correcting, and your reports help.
- **Gadgets by hand:** the kunai on your left forearm, the gourd on your right hip (drink to
  heal), a sticky bomb on your chest and a smoke bomb over your shoulder. Grab them and throw
  them for real. Their shading still needs work, and there is jank.
- **The VR bow:** take an arrow from the quiver at your hip, lock it in, draw and loose, with
  a little help onto the enemy you aimed at.
- **Heavy attacks and thrusts** from big swings and stabs.

Let's work together to make the game even more legendary!

## The combat update (2026-12-02)

Fights are now played with the real katana, through the game's own moves:

- **The game's own blocks and parries** from the real blade: a blade put across an attack
  blocks, and a fast swing against it (with both hands) is a soft or perfect parry, with
  the game's slow motion and counters. Spears are met by their point.
- **Damage by how hard and where a swing hits**, with stabs.
- **Finishers and executions:** a killing swing becomes the game's finisher, a stab into a
  broken guard its execution, and a swing with X held ends a downed enemy's suffering. The
  view stays on Jin's head through them.
- **Recoil** of the blade and hand by the enemy's weapon, and **sparks** where the blade
  meets trees, walls and rock. The drawn katana stops at solid things.
- **Bigger fights:** many more swordsmen and up to 6 archers attack at once, and more groups spawn
  in the open world. Jin keeps his own pace in a fight.
- **Animals** can be fought with real cuts and stabs. Fighting other people (NPCs) is
  planned.
- **Arrows** can be swatted away with the blade.
- **Riding:** the left stick alone steers, the view turns with your head, and the horse is
  called with D-pad left or a thumb at the mouth.

Still outstanding for the alpha: **enemies that block your swings** (they guard and
parry the game's own attacks, but not real swings yet), **the VR bow** and **the gadgets**
(the healing gourd and kunai from Jin's body). Both are in the build, unfinished. The
launcher's tested settings now turn all of this on. More in the
[current status](docs/STATUS.md).

## Clips

Newest first, all recorded from the game window. The clips of 2026-12-03 show the whole
window, brightened; the older ones show one eye's view, slightly brightened and corrected
to the headset's shape.

### Gadgets by hand (2026-12-03)

Recorded in the right eye only: the mod tags each image with its eye, so the alternating eyes
never mix. The gadgets are the game's own models, worn on Jin's body where the hand reaches
for them, hidden behind his arms and lit by the scene around them.

![The right hand takes a kunai from the left forearm and throws it](assets/gadget-kunai.gif)

*A kunai taken from the left forearm and thrown.*

![In the middle of a fight, the right hand takes the gourd from the hip and lifts it to drink](assets/gadget-gourd-heal.gif)

*The gourd from the hip, a drink to heal mid-fight.*

![After an arrow, the right hand takes a sticky bomb from the chest and throws it, and the blast takes the enemy down](assets/gadget-sticky-bomb.gif)

*A sticky bomb from the chest, thrown at an enemy.*

![The right hand reaches over the shoulder for a smoke bomb and throws it, and smoke blooms](assets/gadget-smoke-bomb.gif)

*A smoke bomb from over the shoulder.*

![The bow is drawn and an arrow flies into an enemy](assets/bow-assisted-shot.gif)

*A bow shot, helped a little onto the enemy (at most 4 degrees, sideways only).*

### Combat

![A spearman's thrust slides past at arm's length as Jin dodges by him, then the view rushes at the next enemy in a red blur](assets/perfect-dodge-dash-strike.gif)

*A perfect dodge of a spearman's thrust, in the game's slow motion, then the dash strike
(2026-12-03).*

![The katana goes into an archer's chest face to face, the screen flashes red from another enemy's hit, and the blade comes up for the next ones](assets/finisher-archer.gif)

*A finisher on an archer, then the katana comes up for the next enemies (2026-12-03).*

![The katana goes down into an enemy lying by a stone lantern, then comes up as another enemy runs in along the path](assets/finisher-by-lantern.gif)

*A finisher on an enemy by a stone lantern, with the next one already running in
(2026-12-03).*

![Under a tree, a spearman steps sideways out of the katana's path, and his thrust flashes the screen red](assets/spearman-sidestep.gif)

![A spearman sidesteps the katana again and comes back at Jin](assets/spearman-sidestep-2.gif)

*Spearmen step sideways out of the cut, then strike back (2026-12-03).*

![Riding a black horse down a road, a hand reaches across to the hilt at the hip, draws the katana and holds it out to the side](assets/horse-sword-draw.gif)

*Drawing the katana by hand in the saddle (2026-12-03).*

![With the katana drawn, Jin rides at a red-armoured enemy and leaps from the saddle onto him, and the enemy ends up in the grass](assets/horse-leap-attack.gif)

*A leap from the horse onto a red-armoured enemy (2026-12-03).*

![A spearman closes in, and sparks fly where the katana meets his spear](assets/spear-clash-sparks.gif)

*The combat update (2026-12-02): the real blade meets a spear, and the game makes its own
clash, with sparks.*

![A samurai's hit flashes the screen red, then his next swing meets the raised katana with sparks](assets/samurai-hit-then-block.gif)

*Taking a hit, then blocking the next swing with the real blade (2026-12-02).*

![Blocks, soft parries and perfect parries with a katana, with a flash and sparks where the blades meet](assets/sparks.gif)

*Blocks, soft parries and perfect parries (2026-12-01). Better blocks make bigger sparks,
and the blade is pushed back. In this fight, 37 attacks were met and none cost any
health. The sparks are normally drawn only in the headset.*

![Jin is hit and dies. The katana falls from his hand and lies in yellow leaves as the enemy walks up](assets/death.gif)

*When Jin dies, his hand lets go of the katana (2026-12-01). It comes back after the
load. The red flash and the text are the game's own.*

![Drawing the katana with both hands, holding its hilt with both, sliding it back into the scabbard, taking real steps, touching a wall and riding](assets/progress.gif)

*A two-handed draw, both hands on the hilt, putting the katana away, real steps with
room scale, a hand on a wall, and riding (2026-12-01).*

![Drawing the katana by hand, sticking it in the ground, dropping and pulling back both the katana and scabbard, and sliding the blade back in](assets/sword.gif)

*Drawing the katana by hand, sticking it in the ground, dropping and pulling back the
katana and scabbard, and sliding the blade back in (2026-11-30).*

Physical combat is unfinished: see the [current status](docs/STATUS.md).

## Timeline to the open alpha

| When | What |
|---|---|
| **2026-11-21** | The start: the game's camera found and controlled, an OpenXR session, the game in the headset, and the controllers as a game pad |
| **2026-11-22 to 27** | A proxy body and IK experiments, and a check that the mod only touches the one game build it knows |
| **2026-11-29** | First person from the headset with 6DoF, stereo 3D, Jin's own arms and body following yours, riding, thatched roofs, and longer shadows and grass |
| **2026-11-30** | The katana by hand: draw, put away, drop, throw, pull back and stick in the ground, with weight. Room scale with stepping feet, hands that stop at solid things, and first fingers |
| **2026-12-01** | Grips on the hilt and scabbard. Real hits, and blocks and parries with the real blade, with sparks and a clash in the controllers. A launcher, an uninstaller and a dev release pipeline. Signatures for 82 game offsets, so a game update can be followed. 29 self-tests |
| **2026-12-02** | **The combat update:** the game's own blocks, parries and counters from the real blade, damage by how hard and where a swing hits, finishers and executions, recoil, sparks on the world, a katana that stops at solid things, bigger fights, animals, swatting arrows, smoother riding and a horse call. A first VR bow and gadgets on Jin's body. A crash after finishers fixed, and every log line checked. The launcher's tested settings are the fight setup. 43 self-tests |
| **2026-12-03** | **The Alpha v0.1 release candidate:** enemies that work together, evade and guard against the real sword (not all wired yet), overrun invasions, heavy attacks and thrusts, the VR bow with a quiver and a little aim help, and gadgets by hand (kunai, gourd, sticky and smoke bombs) on the game's own models, hidden behind Jin's arms and lit by the scene. An NVIDIA fix. 56 self-tests |
| **Next** | Finishing the jank, standoffs, the enemies' guard all the way wired, Jin's head in his shadow, three hand problems with surfaces, VR interactions, cutscenes, the intro mission and the open world, and a new player's install of the zip |
| **2026-12-04** | **Open alpha:** a zip with the tested settings on. Whether there is also an installer is decided on the day |
| **About a week later (2026-12-11)** | **The beta:** no jank. Parity with Cyberpunk 2077's PCVR mod: its rendering and VR menus. Physical horse reins, a dismemberment framework, and something about an invasion... |

The gates for the alpha are in [docs/ALPHA-CRITERIA.md](docs/ALPHA-CRITERIA.md).

## Controls

| Controller | Action |
|---|---|
| Left stick | Move where you look |
| Right stick | Turn |
| Right stick click | Tap for R3, hold 0.8 s to recenter (it buzzes) |
| Hold right stick click, then push the left stick | D-pad (start the push within 0.8 s) |
| Left stick click | L3 (run, gallop) |
| Left menu button | START |
| A / B (right), X / Y (left) | A / B, X / Y |
| Triggers | LT, RT |
| Right grip | Hold it to draw and keep hold of the katana. Let go to drop, throw or put it away. Near a dropped katana, pulls it to your hand. Otherwise RB |
| Left grip | Hold the scabbard, or pull a dropped one to your hand. Otherwise LB |
| Left stick click, with the scabbard held | Push the hilt up with your thumb |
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
- [Khronos OpenXR-SDK-Source](https://github.com/KhronosGroup/OpenXR-SDK-Source) (Apache-2.0).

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
| notagameaddict | Tester, QA, Designer |
| phoenx | Tester, QA, Designer, Software Engineer |

<!-- CHANGELOG:BEGIN -->
<!-- CHANGELOG:END -->
