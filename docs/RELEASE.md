# Dev releases

`tools/dev_release.ps1` is the local release pipeline. It is run on the development PC
after every merge into `main`, to see what a new player gets and goes through. Nothing it
makes is published: it is all in `build\release`, which git ignores.

## On GitHub (Actions)

The same script also runs on GitHub's Windows machines (`windows-2025-vs2026`), so anyone can see that a release
is built from the source in this repo:

- **`.github/workflows/build.yml`** builds every pull request and every push to `main` from a clean copy, runs every
  self-test and packages the zip. The zip and the logs are kept as the run's artifacts for 14 days.
- **`.github/workflows/release.yml`** builds a release and attaches the zip, `TsushimaVR.exe` and `SHA256SUMS.txt` to a
  **draft** release. Start it from the Actions tab (**Release (draft)**, **Run workflow**, with the tag), or by pushing
  a version tag. The maintainer writes the notes and publishes the draft by hand; nothing is published by the workflow.

A release built there has no Controls page clips: they are game footage that is never committed.

## After a merge into main

```powershell
powershell -ExecutionPolicy Bypass -File tools\dev_release.ps1 -IfNew
```

1. **Fetch** `origin`, and take `origin/main` (or `-Ref <commit>`). With `-IfNew`, it stops
   if that commit was released already.
2. **A clean copy** of the commit with `git archive`: only what is committed, without
   local files, settings or earlier builds.
3. **Configure and build from scratch** (Release). CMake downloads the OpenXR loader, as
   on a new machine. `-OpenXrSource <folder>` uses a local copy instead.
4. **Every self-test.** If one fails, there is no release.
5. **The ASI loader:** Ultimate ASI Loader v10.0.4, downloaded from its GitHub release and
   checked against a pinned SHA-256. It is the build that the development setup uses.
6. **The zip,** `build\release\TsushimaVR-dev-<date>-<commit>.zip`, with the files of
   [INSTALL.md](INSTALL.md): the mod, the loader as `d3d12.dll`, the launcher, the
   uninstaller, the tested settings (written by `TsushimaVR.exe --write-tested-settings`,
   so that there is one list), the licences, and `TsushimaVR\manifest.txt` with the
   commit, the self-test results and every file's SHA-256.

The logs of each step are in `build\release\<commit>`.

## As a new player

```powershell
powershell -ExecutionPolicy Bypass -File tools\dev_release.ps1 -Install
```

With the game closed, this:

1. **Sets the development files aside** in `build\release\devstate`: every file that the
   uninstaller would remove (its list is read from the zip's own uninstaller), the
   loader, and the game's graphics settings, as a `.reg` file.
2. **Unzips the release** into the game folder, as a player would.

Then be a new player: read `TsushimaVR-INSTALL.md`, open `TsushimaVR.exe`, and play. Try
the uninstaller too, as a player would: `-RestoreDev` works either way.

```powershell
powershell -ExecutionPolicy Bypass -File tools\dev_release.ps1 -RestoreDev
```

This runs the release's own uninstaller if it is still there, moves the development files
back, and imports the graphics settings that were kept.

`-Install` refuses while a release is installed, and both refuse while the game runs.
`-GameDir` and `-GraphicsKey` are for tests with another folder and another registry key.

## A public release (the launcher installs it)

`tools\dev_release.ps1 -Ref <sha> -Tag v0.1.0-alpha-rc2` writes `tag: <tag>` into the manifest, the zip `TsushimaVR-<tag>.zip` and puts the launcher next to it as
`TsushimaVR-<tag>.exe`. On GitHub, make the release with that same tag (a pre-release while alpha) and upload both: the zip as it is, and the exe renamed to `TsushimaVR.exe`. GitHub each asset its SHA-256 (`digest`), which the launcher checks before it installs the; the launcher finds the release through the API and installs the `TsushimaVR-*.zip`
(docs/LAUNCHER-DESIGN.md, "Install and update"). Never reuse a tag for other files.

## What it does not show

- **A different PC.** The prerequisite (an OpenXR
  runtime) are already installed on the development PC. The launcher's Play page shows
  what it finds, but only another PC, or a virtual machine without them, shows a player
  who lacks them.
- **A different game version.** Only the supported one is installed here.
- **A download.** The zip is not published: that needs its own approval.
