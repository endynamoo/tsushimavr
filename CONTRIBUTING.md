# Contributing to Genkō: Fallen Tsushima

The project was called Tsushima VR (TsushimaVR) until 2026-12-09; the repository, the
binaries and the files keep that name.

Thanks for looking. This is a pre-alpha project: the pipeline runs, but most of
the interesting work is still ahead. Contributions are welcome from reverse
engineers, D3D12/OpenXR developers, animation/IK people, and testers with a
headset.

## Before you start

- Read [docs/CYBERPUNK-PARITY-PLAN.md](docs/CYBERPUNK-PARITY-PLAN.md) — it is the
  current architecture and milestone plan.
- Check [docs/RE-NOTES.md](docs/RE-NOTES.md) for what is already known about the
  pinned game build.
- Open an issue describing what you want to work on (or comment on an existing
  one) so two people do not reverse the same offset twice.

## Scope and rules

- **Single-player, offline, campaign only.** No online/Legends support, no
  anti-cheat or platform-check circumvention, no networking.
- **No game assets in the repo.** No extracted meshes, textures, audio, archives
  or saves. Test assets are generated locally from a legally owned install and
  stay untracked.
- **No incompatible code.** MIT/BSD/Apache/BSL code may be adapted with
  attribution. GPL code (OFXR-Bridge, 3Dmigoto, VRto3D) is reference only —
  reading it for technique is fine, copying it is not.
- **Opt-in writes.** Anything that writes game memory must be behind an explicit
  flag or a validated state, with a restore/fail-safe path.

## Build

Requirements: Windows 10/11 x64, Visual Studio 2022+ with the C++/D3D12
workload, CMake 3.25+, and the game installed.

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release --parallel
```

Outputs in `build/bin/`:

- `tsushimavr.asi` — the mod
- `TsushimaVR.exe` — the launcher, with `TsushimaVR-uninstall.ps1` and `.bat`
- `proxy_pose_selftest.exe` — asset-free math/IK self-test

The CMake configure fetches the OpenXR loader (Apache-2.0) with FetchContent.

## Testing

Every change must keep these green:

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
.\build\bin\native_sword_selftest.exe
.\build\bin\native_draw_selftest.exe
.\build\bin\native_drop_selftest.exe
.\build\bin\highlight_selftest.exe
.\build\bin\native_weight_selftest.exe
.\build\bin\room_follow_selftest.exe
.\build\bin\native_step_selftest.exe
.\build\bin\hand_touch_selftest.exe
.\build\bin\self_touch_selftest.exe
.\build\bin\swing_selftest.exe
.\build\bin\block_selftest.exe
.\build\bin\sparks_selftest.exe
.\build\bin\finger_pose_selftest.exe
.\build\bin\hilt_anchor_selftest.exe
.\build\bin\shadow_distance_selftest.exe
.\build\bin\stick_shift_selftest.exe
.\build\bin\proxy_input_selftest.exe
.\build\bin\proxy_pose_selftest.exe
.\build\bin\launcher_selftest.exe
.\build\bin\signatures_selftest.exe
```

`tools/deploy.sh` runs its list of self-tests before it installs, and `tools/dev_release.ps1`
runs every `*_selftest.exe` in `build/bin` (one per file in `tests/`).

`signatures_selftest` also checks every signature against the game's exe when it finds
one (Steam's default folder, `TSUSHIMAVR_GAME_EXE`, or a path as its argument).

and, in-game, the startup log lines:

```
proxypose: selftest overall=PASS
proxyinput: self-test PASSED
melee: selftest hit=1 ... miss=1
bow: selftest ...
```

For VR changes, attach to the log (`tsushimavr.log` beside the game exe) and
include the relevant evidence in the PR: camera anchor, stereo/eye state,
frame-time line, and what you saw in the headset. Screenshots of the browser
mirror are useful; state whether the capture was mono or stereo.

Deployment for development: Ultimate ASI Loader as `d3d12.dll` in the game
folder, `tsushimavr.asi` beside it. Remove both to uninstall.

## Installing for development

Install for development: Ultimate ASI Loader as `d3d12.dll` in the game folder, then
`tsushimavr.asi` beside it. The final distribution will use our own proxy DLL
(see [ADR-0001](docs/ARCHITECTURE.md#adr-0001--loader-strategy)).

## Development scripts

Run the `.sh` scripts from Git Bash. The default paths expect a standard Steam
install.

| Script | What it does |
|---|---|
| `tools/deploy.sh` | Runs the self-tests, backs up the installed files and installs the build. Refuses while the game is running. |
| `tools/restart_game.sh` | Closes the game, deploys and relaunches through Steam. **Unsaved progress is lost.** |
| `tools/vr_graphics.ps1` | Applies VR graphics settings with the game closed, after backing up the current ones. `-Stereo` lowers four expensive effects. The launcher does the same for players. |
| `tools/dev_release.ps1` | The local release pipeline. Run it after every merge into `main`: it builds `origin/main` from a clean copy, runs every self-test and packages the zip that a player gets (`build/release`). `-Install` then installs that zip into the game folder as a new player would, with the development files set aside, and `-RestoreDev` puts them back. See [docs/RELEASE.md](docs/RELEASE.md). |
| `tools/uninstall.ps1` | The uninstaller that is shipped as `TsushimaVR-uninstall.ps1`, with a `.bat` to start it. |
| `tools/analyze_pose_trace.py` | Measures camera-to-image latency from a recorded trace. |
| `tools/make_signatures.py` | Makes a byte signature for every game offset in `tools/signature_targets.txt` (`src/core/Signatures.h`, `docs/SIGNATURES.md`). After a game update, `--exe <new exe> --verify` shows which ones are still found, and where. Needs `pefile`, `capstone` and `numpy`. When you add an offset to the mod, add it to the targets and run the script again. |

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

## Reverse-engineering contributions

Record findings in `docs/RE-NOTES.md` with:

- game build (`v1053.9.1110.1020` since 2026-12-03, [docs/BUILDS.md](docs/BUILDS.md)) and module-relative offsets, never
  absolute addresses;
- how the offset was found (pattern, page guard, xref, static analysis);
- what was verified live vs inferred;
- registers/structures with sizes and conventions (row-vector vs column-vector
  matters — see `docs/CAMERA-INJECTION.md`);
- a safe way to re-verify after a game update.

Prefer a pattern + site guard over a bare offset. Every new write needs a
restore path.

## Code conventions

- C++23 as configured by CMake; no exceptions across the D3D12/OpenXR boundary.
- Keep engine knowledge in `src/game/`; `src/platform/` publishes events, not
  policy.
- One owner per camera/pose value; do not stack offsets in several hooks.
- Hot paths: no per-frame file I/O, no unbounded scans, no `Log` bursts without
  rate limiting.
- Prefer the existing helpers (`common/`, `platform/MemRead`, `ProxyPose`) over
  new copies. The cleanup review in `docs/CYBERPUNK-PARITY-PLAN.md` lists the
  known duplication.
- Comments explain *why* and cite build offsets/measurements, not *what*.

## Pull requests

- One logical change per PR; keep the mono path working.
- Update `CHANGELOG.md` under `[Unreleased]` in the same commit.
- Add new settings, and values that players may want to change, to
  [docs/LAUNCHER-SETTINGS.md](docs/LAUNCHER-SETTINGS.md).
- A switch the mod should ship on goes in `src/core/ShippedDefaults.h` (written into the game
  folder once, never over the player's file), and every switch file in `tools/uninstall.ps1`;
  `launcher_selftest` checks both.
- A release PR updates [docs/ARCHITECTURE-UML.md](docs/ARCHITECTURE-UML.md) (its "How to
  update" section).
- Update the relevant doc when behaviour or an offset changes.
- Include evidence: build output, self-test lines, log excerpts, and (for VR)
  what the headset showed.
- By contributing you agree your work is licensed under the project's MIT
  license (inbound = outbound).
