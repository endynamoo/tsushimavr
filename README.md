# Tsushima VR

> **Development build, not a player release yet.** This repository is pre-alpha source.
> The open alpha will be a zip with a launcher (see [docs/INSTALL.md](docs/INSTALL.md)).

A **VR-first conversion of Ghost of Tsushima: Director's Cut** (PC): first person in a
headset, Jin's own body following yours, and a katana you draw, swing, block and parry
with your hands.

**Open alpha: Friday, 2026-12-04.** · **Last update: the night of 2026-12-01.** ·
**Total working hours so far: 41.**

## Clips

Newest first. All were recorded from the game window at normal speed, in one session
each, and show one eye's view, slightly brightened and corrected to the headset's shape.

![Blocks, soft parries and perfect parries with a katana, with a flash and sparks where the blades meet](assets/sparks.gif)

*Blocks, soft parries and perfect parries (2026-12-01). Better blocks make bigger sparks,
and the blade is pushed back. In this fight, 37 attacks were met and none cost any
health. The sparks are normally drawn only in the headset.*

![Jin is hit and dies. The katana falls from his hand and lies in yellow leaves as the enemy walks up](assets/death.gif)

*When Jin dies, his hand lets go of the katana (2026-12-01). It comes back after the
load. The red flash and the text are the game's own.*

![Real swings of the katana hitting enemies, a perfect parry and a soft parry with both hands, three blocks with one hand, and three cuts that finish an enemy](assets/combat.gif)

*Real swings of the katana hit enemies through the game's own damage system, with no
attack button, and the real blade blocks and parries (2026-12-01, an earlier build,
before the sparks).*

![Drawing the katana with both hands, holding its hilt with both, sliding it back into the scabbard, taking real steps, touching a wall and riding](assets/progress.gif)

*A two-handed draw, both hands on the hilt, putting the katana away, real steps with
room scale, a hand on a wall, and riding (2026-12-01).*

![Drawing the katana by hand, sticking it in the ground, dropping and pulling back both the katana and scabbard, and sliding the blade back in](assets/sword.gif)

*Drawing the katana by hand, sticking it in the ground, dropping and pulling back the
katana and scabbard, and sliding the blade back in (2026-11-30).*

Physical combat is unfinished and off by default: see the
[current status](docs/STATUS.md).

## Timeline to the open alpha

| When | What |
|---|---|
| **2026-11-21** | The start: the game's camera found and controlled, an OpenXR session, the game in the headset, and the controllers as a game pad |
| **2026-11-22 to 27** | A proxy body and IK experiments, and a check that the mod only touches the one game build it knows |
| **2026-11-29** | First person from the headset with 6DoF, stereo 3D, Jin's own arms and body following yours, riding, thatched roofs, and longer shadows and grass |
| **2026-11-30** | The katana by hand: draw, put away, drop, throw, pull back and stick in the ground, with weight. Room scale with stepping feet, hands that stop at solid things, and first fingers |
| **2026-12-01** | Grips on the hilt and scabbard. Real hits, and blocks and parries with the real blade, with sparks and a clash in the controllers. A launcher, an uninstaller and a dev release pipeline. Signatures for 82 game offsets, so a game update can be followed. 29 self-tests |
| **Next** | Enemies that guard, damage by how hard and where a swing hits, reactions to parries, sword physics, staying in range of enemies, three hand problems with surfaces, VR interactions, cutscenes, the intro mission and the open world, and a new player's install of the zip |
| **2026-12-04** | **Open alpha:** a zip with the tested settings on. Whether there is also an installer is decided on the day |
| **After** | The beta, with polish for the hands |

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

<!-- CHANGELOG:BEGIN -->
<!-- CHANGELOG:END -->
