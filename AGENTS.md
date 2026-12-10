# AGENTS.md

Rules for AI coding agents (and humans) working on TsushimaVR. They come from how this project
has actually been run; follow them unless the maintainer says otherwise.

How this project uses AI, and what we've learned from it: [docs/AI-RESEARCH.md](docs/AI-RESEARCH.md).
Also read: [CONTRIBUTING.md](CONTRIBUTING.md) (scope and licensing), [docs/RE-NOTES.md](docs/RE-NOTES.md)
(what is known about the game build), [docs/RESEARCH.md](docs/RESEARCH.md) (license matrix),
[docs/ARCHITECTURE-UML.md](docs/ARCHITECTURE-UML.md) (architecture diagrams, once merged).

## Scope

- Single-player, offline. No online/Legends multiplayer, no anti-cheat or platform-check
  circumvention, no networking.
- No game assets in the repository: no extracted meshes, textures, audio, archives or saves.
  Features must work without game-derived files.
- Anything that writes game memory sits behind a switch or a validated state, with a fail-safe.

## Clean room and licenses

- Research on other games and mods uses public sources only (docs, wikis, patch notes, videos,
  papers): facts and ideas, cited with links. Never decompile, copy or paraphrase their code or assets.
- MIT/BSD/Apache/BSL code may be adapted with credit in README "Crediting and licenses" and
  THIRD_PARTY_NOTICES.md. Check the actual LICENSE file first; no license file means no use.
- GPL and unlicensed projects (GoTVR, OFXR-Bridge, 3Dmigoto, VRto3D) are reference only.
  GoTVR's research is credited; its code is never used.

## Git and GitHub

- Never push to `main`. Work on `feat/...` or `fix/...` branches and open a pull request.
- GitHub writes (push, PR, merge, release) go through the maintainer's approval gate. The maintainer
  confirms every merge and release.
- Every PR needs a passing security review of its head commit before merge. Keep public notes about
  security vague.
- Never commit secrets, signature dumps (`gotvr_sigs.txt`), recordings or private data.
- Every PR bumps the README's top line ("Rolling alpha: v0.1.x · Total working hours: N"). The last
  number is the count of merged changes since the last tag.
- After a merge to `main`, build and publish a release (`tools/dev_release.ps1`), since players only get
  published releases. Copy every folder a release build needs (`src`, `tests`, `tools`, `shaders`, `docs`,
  `CMakeLists.txt`, notices), and test-build the release before publishing.
- Update docs/ARCHITECTURE-UML.md in every release PR for the subsystems that changed.

## Worktrees and files

- Use a git worktree per task under `build/housekeeping/build/<name>`. Never `git worktree remove`
  without checking its untracked and ignored files first; recordings were lost that way once.
- Recordings, clips and save backups live outside git.
- Back up the game save before testing anything that changes it (fortress re-occupation, spawns,
  inventory).
- Don't write outside the worktree, a scratch folder or the recordings folder, except to deploy to
  the game folder for a test.

## Building and testing

```
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
set MSBUILDDISABLENODEREUSE=1
cmake --build build --config Release -- -m
build\bin\*selftest*.exe          (all must pass)
powershell -File tools\check_formats.ps1
```

- Put the logic in headers with no game or Windows code, so selftests can cover it. Every change
  ships with selftests.
- Every log line's format must match its arguments (check_formats).
- A new switch file is registered in `src/launcher/LauncherCore.h` and `tools/uninstall.ps1`
  (launcher_selftest enforces both).
- Deploy with `tools/deploy.sh` (it refuses while the game runs), start the game from the launcher
  (TsushimaVR.exe), and record every test bout.

## Design rules

- **Decouple.** Build systems that any weapon, item or interaction can use, with per-item data in one
  table, not per-item code. Examples: the weapon system (`WeaponObjects.h`: force pull, hold, blood),
  the defense event bus (`DefenseEvents.h`), auto-interact (`AutoInteract.h`), hits to kill (`HitsToKill.h`).
- **Research first.** For anything more than a small fix, write findings in `docs/` before writing code.
  Every research hand-back gets a follow-up build task.
- **The mod owns its settings.** Shipped defaults (`ShippedDefaults.h`) match the maintainer's current
  setup, with features on. The launcher never writes, removes or renames a mod switch file, on Save, Play,
  install or update (LauncherCore.h `LauncherMayWrite`, launcher_selftest); its Developer box only lists
  them, read only. Players edit the .txt files ([docs/MOD-SETTINGS.md](docs/MOD-SETTINGS.md)).
- **OpenXR, not a fake gamepad.** Move features off emulated pad presses to direct game calls driven by
  OpenXR input (docs/OPENXR-ONLY.md), one feature at a time, behind a switch until verified in the headset.
- **Physical first.** VR actions should be what the player's body does: hands, grips, swings,
  orientation-independent aiming. Avoid button gates where a gesture works.
- **Evidence.** Diagnose from the game's log and recordings before changing code. Quote the log lines.
  Never claim something works until it has been confirmed in the headset; say "untested" otherwise.
- Logging must never block the game or XR threads, and probes are turned off once their research is done.

## Media

- GIFs: one eye only, chosen by the eye tag (`oneeye_gif.py`), from 60 fps recordings, with no shake.
- Record only the game's own audio (process loopback), never the PC mix or private apps on screen.
- Music must be licensed (for example NCS) and credited.

## Working with the maintainer

- Keep replies short during test sessions; detail goes in docs and commit messages.
- The test sheet (outside the repo) is a short numbered "test this" list for the installed build,
  rewritten after each build.
- At most 5 sub-agents at once. Give each a narrow brief with log evidence and the files to avoid.
