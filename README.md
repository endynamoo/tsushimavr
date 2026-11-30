# Tsushima VR

> **Development build — not a user release.** This repository is pre-alpha source
> for contributors. There is no installable testing build yet; if you are a player
> who wants to try the mod, please wait and watch the repository for a release.

A **VR-first conversion of Ghost of Tsushima: Director's Cut** (PC) — not a camera
hack bolted onto a flat game, but a rework built around tracked hands, a real body,
physical steel, and a physical bow.

![Looking around and down at Jin's tracked hands and body, in first person](assets/gameplay.gif)

*Recorded from the game window on 2026-11-29, at normal speed: two short clips from
one session, brightened and corrected to the headset's shape. One eye's view per
frame, and the frame rate is far lower than in the headset.*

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
- **Jin's real arms:** his own arms and hands follow the controllers. A hand out of
  reach can stretch the arm by up to 30%. The elbows follow a wrist-bend rule tuned
  in the headset.
- **Jin's body faces your view:** on foot, his whole body lines up with it, and he
  backpedals instead of turning around. His feet follow the game's steps. When he
  stands still, small looks are free. His chest turns past 35 degrees, and the rest
  of him follows when you look more than 50 degrees away for half a second.
- **Upright posture:** the game's running lean and sideways stance are removed on
  foot, and his body is kept centred under the camera. Your own lean bends his spine.
- **Riding:** the game's lean is removed in the saddle too. His spine keeps his
  shoulders under the camera, on slopes as well, while his hips and legs stay put.
- **Backing up on the horse:** pull straight back to stop it, then keep holding to
  back up at a slow walk. It keeps facing the same way, and backs up in a straight
  line. Push in any direction to ride off.
- **Climbing and rolls:** the game animates his whole body while he climbs, and his
  arms while he rolls.
- **Thatched roofs:** his body is hidden while you look away from the roof. When you
  start climbing down a low one, the mod presses a button so he drops or hops off.
- **Crouching:** when you crouch while Jin stands still on foot, his body goes down
  and his knees bend over planted feet. This is off while riding.
- **Clear view:** Jin's head, hair, helmet and mask are hidden in first person.
- **Movement:** you move where you look, and only your head and the right stick turn
  you. Hold the right stick click to recenter, which faces you the way Jin's body
  does. Closing a menu does the same.
- **Longer shadows and detailed grass:** the sun's shadows reach twice as far as the
  game's own distance, and the detailed grass blades reach four times as far (from
  about 12 m to about 50 m).
- **Menus and scripted cameras** appear on a virtual screen, chosen by which camera
  controls the game's main view.
- **Input:** the controllers act as a virtual Xbox pad.

**Known limits:**

- The two eyes are one game frame apart, so moving objects can differ slightly
  between them. Jin and his horse are each drawn in one place for both. A full
  72 pairs per second needs about 144 fps. At 2560x1440 with the `-Stereo` graphics
  settings, a 20-second test averaged 151 fps and 71.5 pairs per second.
- A small step looks the same as a lean, so Jin stays bent until you recenter. The
  neck pivot was fitted to one player (`neck_offset.txt` adjusts it).
- Jin's hands can still stop short of the controllers at times. In the last session
  measured, a hand was more than 1 cm short in 2 of 82 readings, once by 24 cm.
- Climbing is recognised by Jin reaching above his head while off the ground, which
  comes from a small number of climbs. Perching on a roof edge is not recognised, so
  his body can still turn there.
- The hop off thatch cannot see what is below. It happens only within 4 m (sideways)
  of the last ground he stood on and at most 3 m above it, and assumes the ground
  below is about as high. Other surfaces may count as thatch, though none did in the
  headset test. His shadow disappears while his body is hidden.
- When the horse backs up, the game's own horse really turns around and walks. The
  one you see, with Jin and the camera, is drawn up to 2 m away from it. Collisions
  and the ground's height still follow the game's horse, so near rocks and walls or
  on slopes, the two can differ. A short test of both looked fine. The gap closes as
  you ride on, and all at once if you get off. It comes from recordings of one horse,
  and it is off on tilted ground where the horse's root tilts, which was never seen.
- If the game's horse turns the long way round when you ride off to a side, the
  horse you see can slide more. This has only been seen in a simulation.
- When the horse turns in a loop, you can sometimes see inside Jin. The view stays
  put while he turns, so you probably look back through him.
- In the saddle, his spine closes a gap of up to 15 cm. A bigger one was seen once
  at a gallop, with 28 cm left.
- Hiding Jin's head also hides it, and any headgear, in his shadow.
- Longer shadows made near shadows blurrier at the game's shadow quality 2. With
  quality 3, they looked sharp enough in the headset. On one computer, standing
  still at quality 3, longer shadows and grass had no frame rate cost that could be
  measured, but something else may have been the limit. Other computers are
  untested. `vr_graphics.ps1 -Stereo` still sets quality 2, because what quality 3
  costs is not known. To use 3, change shadow quality in the game's settings.
- Grass keeps its detailed blades further away, but they have no more points than
  before. Grass shadows are not any finer.
- Outside climbs and rolls, Jin's arms ignore the game's arm animations, so button
  attacks do not move them.
- A crash involving the Steam overlay has been fixed in code, but its suspected
  trigger (recreating the swapchain, for example by changing resolution) has not
  been retested in game.

**Not working yet:**

- Both eyes rendered in the same game frame.
- Real foot tracking, and showing equipped headgear.
- Weapons in hand, real sword and bow hits, blocking and parrying. Only early swing
  and bow prototypes exist.
- VR menus and HUD, comfort options, in-headset settings and a training area.
- Foveated rendering, frame generation, FSR 4, an installer and long play tests.

## Want to help?

This is a good moment to join: the architecture is written down, the probe and
VR pipeline are proven, and the hard problems are well scoped.

- **Reverse engineering:** collision queries, enemy hitboxes and the native damage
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

Output: `build/bin/tsushimavr.asi`, a default `tsushimavr.ini` and 13 self-tests.
All of them must pass:

```powershell
.\build\bin\camera_math_selftest.exe
.\build\bin\native_arms_selftest.exe
.\build\bin\native_spine_selftest.exe
.\build\bin\native_legs_selftest.exe
.\build\bin\native_turn_selftest.exe
.\build\bin\native_hold_selftest.exe
.\build\bin\native_posture_selftest.exe
.\build\bin\native_climb_selftest.exe
.\build\bin\native_horse_selftest.exe
.\build\bin\shadow_distance_selftest.exe
.\build\bin\stick_shift_selftest.exe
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
| Hold right stick click, then push the left stick | D-pad (start the push within 0.8 s) |
| Left stick click | L3 (run, gallop) |
| Left menu button | START |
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
| `no_body_follow.txt` | Give Jin's body back to the game, except his arms |
| `no_leg_follow.txt` | Turn crouching off |
| `no_body_turn.txt` | Keep Jin's body facing the way the game turns him |
| `no_walk_turn.txt` | Turn Jin the way he walks, as the game does |
| `no_upright.txt` | Keep the game's lean and sideways stance, and turn auto-centre off |
| `no_riding_upright.txt` | Keep the game's lean on the horse, without auto-centre |
| `no_square.txt` | Keep only the sideways stance |
| `no_reach_buffer.txt` | Do not stretch Jin's arms |
| `no_climb_release.txt` | Keep the player's pose while climbing |
| `no_thatch_hop.txt` | Climb down thatch as the game does, without the hop |
| `no_thatch_hide.txt` | Always show Jin's body on thatch |
| `no_roll_release.txt` | Keep the player's arms in rolls |
| `no_pair_hold.txt` | Let Jin and his horse move between the two eyes' images |
| `no_horse_hold.txt` | Let only the horse move between them |
| `no_horse_back.txt` | Send the stick to the game as it is on the horse, so pulling back turns it around |
| `no_horse_turn.txt` | Let the horse you see turn around and curve as the game's does when it backs up |
| `no_horse_straight.txt` | Let it curve, but keep facing the same way |
| `shadow_distance.txt` | How many times further the sun's shadows reach, `0.5` to `4` (default `2`; `1` is the game's own) |
| `grass_detail.txt` | How many times further the detailed grass reaches, `1` to `4` (default `4`; `1` is the game's own) |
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
| **G2** | Embodiment: body, hands, holsters, crouch, climb | 🟡 Jin's real arms and body follow the player, and climbs are left to the game; no holsters or foot tracking |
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
