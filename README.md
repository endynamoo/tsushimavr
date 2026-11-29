# Tsushima VR

> **Development build — not a user release.** This repository is pre-alpha source
> for contributors. There is no installable testing build yet; if you are a player
> who wants to try the mod, please wait and watch the repository for a release.

A **VR-first conversion of Ghost of Tsushima: Director's Cut** (PC) — not a camera
hack bolted onto a flat game, but a rework built around tracked hands, a real body,
physical steel, and a physical bow.

> **Status: pre-alpha.** Not ready for players. First-person VR, stereo 3D and
> Jin's real arms work on the development setup, but combat, menus and packaging
> do not. It is **not yet comparable to the Cyberpunk 2077 VR mod**; the gaps are
> tracked in [docs/CYBERPUNK-PARITY-PLAN.md](docs/CYBERPUNK-PARITY-PLAN.md).

**Working today** (checked in a headset on 2026-11-29: the pinned game build,
Virtual Desktop's OpenXR runtime at 72 Hz and an RX 9070 XT; other headsets and
runtimes are untested):

- **Head tracking:** first-person 6DoF from Jin's head, life-size, with 1:1 leaning
  and a level horizon. It goes through the engine's own camera functions, and the
  game's camera state is never written.
- **Stereo 3D:** consecutive game frames render the left and right eye from one
  frozen head pose, with parallel cameras at the headset's own eye distance. Only
  complete pairs are shown. Off by default (`stereo_on.txt`).
- **Jin's real arms:** his own arms and hands follow the controllers, with fixed bone
  lengths. The elbows follow a wrist-bend rule tuned in the headset.
- **Jin's upper body:** his chest and spine lean with the player and turn once the
  head is more than 35 degrees from where his body faces. The elbows follow the
  chest. The game still animates his hips and legs.
- **Clear view:** Jin's head, hair, helmet and mask are hidden in first person.
- **Movement:** you move where you look, and only your head and the right stick turn
  you. Hold the right stick click to recenter.
- **Menus and scripted cameras** appear on a virtual screen, chosen by which camera
  controls the game's main view.
- **Input:** the controllers act as a virtual Xbox pad.

**Known limits:**

- The two eyes are one game frame apart, so moving objects can differ slightly
  between them. A full 72 pairs per second needs about 144 fps. At 2560x1440 with
  the `-Stereo` graphics settings, a 20-second test averaged 151 fps and 71.5 pairs
  per second.
- A small step looks the same as a lean, so Jin stays bent until you recenter. The
  neck pivot was fitted to one player (`neck_offset.txt` adjusts it).
- Jin's hands can stop short of the controllers, most noticeably when reaching
  forward while running. In one session the gap reached 21 cm, and the five largest
  gaps came with a 17-22 cm backward lean. The cause is not confirmed; arm length
  is also a possibility.
- Jin's arms ignore the game's arm animations, so button attacks do not move them.
- A crash involving the Steam overlay has been fixed in code, but its suspected
  trigger (recreating the swapchain, for example by changing resolution) has not
  been retested in game.

**Not working yet:**

- Both eyes rendered in the same game frame.
- Jin's hips and legs following the player.
- Weapons in hand, real sword and bow hits, blocking and parrying. Only early swing
  and bow prototypes exist.
- VR menus and HUD, comfort options, in-headset settings and a training area.
- Foveated rendering, frame generation, FSR 4, an installer and long play tests.

## Want to help?

This is a good moment to join: the architecture is written down, the probe and
VR pipeline are proven, and the hard problems are well scoped.

- **Reverse engineering:** weapon sockets, enemy hitboxes and the native damage
  path, and a way to render a second view in the same game frame.
- **D3D12 rendering:** a same-frame second eye, off-axis projection, depth capture
  and submission, per-eye upscalers.
- **Animation/IK:** hip and leg tracking, arm reach, blending with the game's animations, and
  weapons in hand. Jin's arms already use the drawn skeleton.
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

Output: `build/bin/tsushimavr.asi`, a default `tsushimavr.ini` and five self-tests.
All five must pass:

```powershell
.\build\bin\camera_math_selftest.exe
.\build\bin\native_arms_selftest.exe
.\build\bin\native_spine_selftest.exe
.\build\bin\proxy_input_selftest.exe
.\build\bin\proxy_pose_selftest.exe
```

`proxy_pose_selftest` also checks a locally generated character asset when one is
present. The asset is not in this repository.

Install for development: Ultimate ASI Loader as `d3d12.dll` in the game folder, then
`tsushimavr.asi` beside it. The final distribution will use our own proxy DLL
(see [ADR-0001](docs/ARCHITECTURE.md#adr-0001--loader-strategy)).

### Development scripts

Run the `.sh` scripts from Git Bash. The default paths expect a standard Steam
install.

| Script | What it does |
|---|---|
| `tools/deploy.sh` | Runs the self-tests, backs up the installed files and installs the build. Refuses while the game is running. |
| `tools/restart_game.sh` | Closes the game, deploys and relaunches through Steam. **Unsaved progress is lost.** |
| `tools/vr_graphics.ps1` | Applies VR graphics settings with the game closed, after backing up the current ones. `-Stereo` lowers four expensive effects. |
| `tools/analyze_pose_trace.py` | Measures camera-to-image latency from a recorded trace. |

## Controls

| Controller | Action |
|---|---|
| Left stick | Move where you look |
| Right stick | Turn |
| Right stick click | Tap for R3, hold 0.8 s to recenter (it buzzes) |
| Left stick click | START |
| A / B (right), X / Y (left) | A / B, X / Y |
| Triggers / grips | LT, RT / LB, RB |

### Live settings

Create these files next to `GhostOfTsushima.exe`. Changes apply within about a
second, with no restart. Delete a file to return to the default.

| File | Effect |
|---|---|
| `stereo_on.txt` | Stereo 3D |
| `recenter.txt` | Recenter once (the file is deleted) |
| `eye_offset.txt` | `<forward> <up>` from Jin's head joint in cm (default `0 8`) |
| `hand_offset.txt` | `<length> <depth>` from the grip to the wrist in cm (default `2 3`) |
| `elbow_lift.txt` | `<start> <full>` wrist bend for the elbow lift in degrees (default `25 80`) |
| `no_jin_arms.txt` | Give Jin's arms back to the game |
| `no_body_follow.txt` | Give Jin's chest and spine back to the game |
| `neck_offset.txt` | `<back> <down>` from the eyes to the base of the neck in cm (default `10.5 14.7`) |
| `show_head.txt` | Show Jin's head |
| `no_view_fill.txt` | Use square pixels instead of filling the headset's view |
| `cutscene_hold.txt` | Use the game's own camera on the virtual screen |

Other trigger files in the source are diagnostics.

## Repository layout

Directories marked *(target)* exist in the plan but are not populated yet.

```
src/common/     logging, ini, small utilities (no engine knowledge)
src/loader/     ASI entry point (later: d3d12 proxy + export forwarders)
src/platform/   D3D12 hooks, command recording, resource tracking, page guard
src/xr/         OpenXR session, actions, swapchains, frame loop, haptics
src/game/       Ghost of Tsushima bindings: camera, actor scan, proxy body, physics
src/core/       exact game-build check; lifecycle and config (target)
src/render/     frame capture with per-image poses, stereo pairs, pose trace
src/body/       full-body VRIK, calibration, holsters (target; arms are in src/game)
src/combat/     swing classifier, contact arbiter, native combat bridge (target)
tests/          offline self-tests
docs/           architecture, parity plan, RE notes, designs, per-build data
tools/          dev scripts (probe, dump, scan, Blender, Ghidra helpers)
res/            default ini
```

## Roadmap at a glance

| Gate | Meaning | Status |
|---|---|---|
| **G0** | Probe DLL loads, camera found and overridable in flat mode | ✅ |
| **G1** | **In-game VR**: stereo + 6DoF, HUD, cutscenes, playable | 🟡 6DoF and stereo work (eyes one frame apart); no VR HUD |
| **G2** | Embodiment: body, hands, holsters, crouch, climb | 🟡 Jin's real arms and upper body follow the player; hips and legs do not |
| **G3** | Sword combat: swing intent, block/parry/intercept, duels | ⬜ prototype sweep only |
| **G4** | Bow + ghost tools physically controlled | 🟡 draw/ballistics prototype |
| **G5** | VR-first redesign: styles, encounters, progression vertical slice | ⬜ |

Milestone-level detail with acceptance evidence:
[docs/CYBERPUNK-PARITY-PLAN.md](docs/CYBERPUNK-PARITY-PLAN.md).

## Documentation

> **Some of these documents are older than the current code.** The camera, XR
> pipeline, proxy body and IK documents still describe earlier approaches. For
> example, the "palette camera" turned out to be skeleton data. Start with
> "Current findings" in [docs/RE-NOTES.md](docs/RE-NOTES.md) and the comments in
> `src/game/CameraProbe.cpp`, `src/game/CameraMath.h`, `src/game/NativeArms.h`,
> `src/game/NativeSpine.h` and `src/render/FrameCapture.h`.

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
