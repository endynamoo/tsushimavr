# Tsushima VR

> **Development build — not a user release.** This repository is pre-alpha source
> for contributors. There is no installable testing build yet; if you are a player
> who wants to try the mod, please wait and watch the repository for a release.

A **VR-first conversion of Ghost of Tsushima: Director's Cut** (PC) — not a camera
hack bolted onto a flat game, but a rework built around tracked hands, a real body,
physical steel, and a physical bow.

> **Status: pre-alpha (milestone M0 — alpha hardening).** Not ready for players.
> The injection and VR pipeline work, but this is a development build; expect
> sharp edges and incomplete features. Progress and the plan to parity live in
> [docs/CYBERPUNK-PARITY-PLAN.md](docs/CYBERPUNK-PARITY-PLAN.md).

**Working today (verified on the pinned build):**

- ASI prototype loads, hooks D3D12 and creates an OpenXR session bound to the
  game's own device and queue.
- Head-tracked view: world-pinned quad for menus, cutscenes and pause; mono
  projection layer for gameplay.
- OpenXR controllers drive the game through a virtual Xbox pad; haptics on sword
  hits and bow release.
- Camera control through palette/pose hooks; cutscene hold via FOV + letterbox.
- CPU-skinned proxy body: 656-joint pose, two-bone arm IK, HMD head rotation.
- Prototype melee sweep and bow draw/ballistics with training counters.

**Not working yet:**

- True per-eye stereo — the AER prototype is reverted (no toe-in hack ships).
- First-person Jin body and equipment rendered from the game's own rig.
- Game-resolved sword/bow damage from real contacts (enemy hitboxes).
- A playable training scenario, menus/HUD in VR, comfort options.
- Performance features (foveation, frame generation) and release packaging.

## Want to help?

This is a good moment to join: the architecture is written down, the probe and
VR pipeline are proven, and the hard problems are well scoped.

- **Reverse engineering:** menu/pause/cutscene state flags, Jin's head/neck bone
  chain, weapon sockets, enemy hitboxes and the native damage path.
- **D3D12 rendering:** a real second eye view (or a validated AER+OSR path),
  depth capture and submission, per-eye upscalers.
- **Animation/IK:** native pose writing, full-body IK, hand/weapon attachment.
- **QA:** scripted headset sessions, regression captures, patch-day validation.
- **Docs:** keeping RE notes and the parity plan current.

Open an issue with what you can test (headset, runtime, GPU, game build) before
sending a PR. See [CONTRIBUTING.md](CONTRIBUTING.md).

## Vision

- **Stereo + 6DoF first.** True per-eye rendering, head tracking, world scale, OpenXR
  (VDXR / SteamVR / Quest Link), depth submission, comfort options.
- **You are Jin.** First-person camera at the eyes, a visible full-body avatar driven
  by VRIK (head + hands + optional trackers), hand collision, physical holsters.
- **The blade is the interface.** Swings are tracked, not button-mashed. Blocks,
  parries, deflections and blade interceptions are resolved by real blade-vs-blade
  contact, then handed to the game's own combat reactions.
- **The bow is a bow.** Nock, draw length → power, anchor, release, ballistics.
- **VR-first game design.** Stances become styles with distinct physical mechanics and
  perks; encounters are re-tuned for roomscale duels; HUD becomes diegetic where possible.
- **Modern VR features.** Asymmetric per-eye projection, fixed foveated rendering,
  reprojection, OSR/AFW reconstruction, haptics, calibration, seated/standing modes.

## Non-goals

- No game assets are shipped. You must own Ghost of Tsushima: Director's Cut.
- No multiplayer, no anti-cheat circumvention (the game has none), no piracy support.
- No paid distribution. Free mod, MIT source.

## Requirements (target)

| | |
|---|---|
| Game | Ghost of Tsushima: Director's Cut (Steam/Epic), build pinned in [docs/BUILDS.md](docs/BUILDS.md) |
| OS | Windows 10 21H2+ / Windows 11, x64 |
| Runtime | OpenXR (Virtual Desktop VDXR, SteamVR, Quest Link) |
| GPU | D3D12, 8 GB+ VRAM (dev box: RX 9070 XT 16 GB) |
| Headset | Any OpenXR HMD with 6DoF; Index/Touch/Vive controller profiles |

## Build

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release
```

Output: `build/bin/Release/tsushimavr.asi` (plus a `tsushimavr.ini` next to it).
Install for development: Ultimate ASI Loader as `d3d12.dll` in the game folder, then
`tsushimavr.asi` beside it. The final distribution will use our own proxy DLL
(see [ADR-0001](docs/ARCHITECTURE.md#adr-0001--loader-strategy)).

## Repository layout

Directories marked *(target)* exist in the plan but are not populated yet.

```
src/common/     logging, ini, small utilities (no engine knowledge)
src/loader/     ASI entry point (later: d3d12 proxy + export forwarders)
src/platform/   D3D12 hooks, command recording, resource tracking, page guard
src/xr/         OpenXR session, actions, swapchains, frame loop, haptics
src/game/       Ghost of Tsushima bindings: camera, actor scan, proxy body, physics
src/core/       mod lifecycle, config, version/build guards (target)
src/render/     stereo paths, eye targets, image-pose ledger, UI layers (target)
src/body/       native pose writer, VRIK, calibration, holsters (target)
src/combat/     swing classifier, contact arbiter, native combat bridge (target)
docs/           architecture, parity plan, RE notes, designs, per-build data
tools/          dev scripts (probe, dump, scan, Blender, Ghidra helpers)
res/            default ini
```

## Roadmap at a glance

| Gate | Meaning | Status |
|---|---|---|
| **G0** | Probe DLL loads, camera found and overridable in flat mode | ✅ |
| **G1** | **In-game VR**: stereo + 6DoF, HUD, cutscenes, playable | 🟡 mono view + quads; no true stereo |
| **G2** | Embodiment: body, hands, holsters, crouch, climb | 🟡 proxy body + IK; no native body |
| **G3** | Sword combat: swing intent, block/parry/intercept, duels | ⬜ prototype sweep only |
| **G4** | Bow + ghost tools physically controlled | 🟡 draw/ballistics prototype |
| **G5** | VR-first redesign: styles, encounters, progression vertical slice | ⬜ |

Milestone-level detail with acceptance evidence:
[docs/CYBERPUNK-PARITY-PLAN.md](docs/CYBERPUNK-PARITY-PLAN.md).

## Documentation

- [Parity plan](docs/CYBERPUNK-PARITY-PLAN.md) — CyberpunkVRPort comparison,
  target architecture, milestones, decisions, risks and first work items
- [Roadmap](docs/ROADMAP.md) — phases, gates, effort, fallbacks
- [Alpha criteria](docs/ALPHA-CRITERIA.md) / [A2 beta tasks](docs/A2-BETA-TASKS.md)
- [Architecture](docs/ARCHITECTURE.md) — how the pieces fit, reuse map, ADRs
- [XR pipeline](docs/XR-PIPELINE.md) / [VR input](docs/VR-INPUT.md)
- [Camera injection](docs/CAMERA-INJECTION.md) — matrix conventions and hooks
- [Combat design](docs/COMBAT-DESIGN.md) — physical sword/bow model, styles
- [Proxy body plan](docs/PROXY-BODY-PLAN.md) / [IK body design](docs/IK-BODY-DESIGN.md)
- [Research](docs/RESEARCH.md) — game facts, reference projects, licenses
- [RE notes](docs/RE-NOTES.md) — signatures, offsets, structures (per game build)
- [Builds](docs/BUILDS.md) — pinned game builds and compatibility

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
