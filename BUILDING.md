# Building Genkō: Fallen Tsushima from source

Genkō: Fallen Tsushima was called TsushimaVR until 2026-12-09, and the repository, binaries and files keep that name.
Players don't need any of this: the [releases](https://github.com/endynamoo/tsushimavr/releases/latest) are built,
tested and installed by the launcher ([installing](docs/INSTALL.md)). This page is for building the mod yourself.

The repository holds only source code. It contains no game files, and none are needed to build. The mod reads the
game's own data at runtime from your installed copy.

## Requirements

| What | Version | Notes |
|---|---|---|
| Windows | 10 or 11, x64 | |
| Visual Studio | 2026 (18), with the **Desktop development with C++** workload | The project is C++23. Tested with MSVC 19.52. |
| Windows SDK | 10.0.2xxxx (installed with the workload) | Its `dxc.exe` builds the shaders to DXIL. Without it the build still works, with a warning, and the shaders are DXBC only. |
| CMake | 3.25 or newer | Tested with 4.4. |
| Git | any | |
| Internet, on the first configure | | CMake fetches the [OpenXR SDK](https://github.com/KhronosGroup/OpenXR-SDK) (`release-1.0.34`, Apache-2.0) for the OpenXR loader. |

Python isn't needed for the build. The rest of the third-party code is in `externals/`: safetyhook, Zydis and
ViGEmClient ([notices](THIRD_PARTY_NOTICES.md)).

To run the mod you also need **Ghost of Tsushima DIRECTOR'S CUT on Steam, version v1053.9.1110.1020**, and a PC VR
headset with an active OpenXR runtime ([installing](docs/INSTALL.md#what-you-need)).

## Build

In a Developer PowerShell, or any shell with CMake on the path:

```powershell
git clone https://github.com/endynamoo/tsushimavr.git
cd tsushimavr
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release --parallel
```

A clean build of `main` took about 3 minutes on our development PC. Everything lands in `build\bin\`:

| File | What it is |
|---|---|
| `tsushimavr.asi` | The mod itself, loaded into the game by an ASI loader |
| `tsushimavr.ini` | Its default settings |
| `TsushimaVR.exe` | The launcher: install, settings, update checks and Play |
| `TsushimaVR-uninstall.ps1`, `TsushimaVR-uninstall.bat` | The uninstaller |
| `TsushimaVR-safe-mode.bat` | Starts the game with the mod off |
| `*_selftest.exe` | About 400 offline self-tests (no game, headset or GPU needed) |

`nvwgf2umx_fake.dll` and `process_audio.exe` are test and recording helpers; they aren't part of an install.

## Self-tests

Every self-test must pass:

```powershell
Get-ChildItem build\bin\*_selftest.exe | ForEach-Object { & $_.FullName > $null; if ($LASTEXITCODE) { "FAIL $($_.Name)" } }
```

No output means all of them passed.

## Install your build into the game

The mod needs the **[Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader)** by ThirteenAG, v10.0.4
(MIT). Take `dinput8.dll` from `Ultimate-ASI-Loader-NoPDB_x64.zip` and place it in the game folder **renamed to
`d3d12.dll`**.

1. Close the game.
2. Open the game folder: in Steam, right-click the game, then **Manage**, then **Browse local files**. It's the folder
   with `GhostOfTsushima.exe`.
3. Copy `d3d12.dll` (the loader) there.
4. Copy these files from `build\bin\` there too: `tsushimavr.asi`, `tsushimavr.ini`, `TsushimaVR.exe`,
   `TsushimaVR-uninstall.ps1`, `TsushimaVR-uninstall.bat` and `TsushimaVR-safe-mode.bat`.
5. Open `TsushimaVR.exe` there and press **Play**. On its first start in a game folder, the launcher writes the
   tested settings.

You can also install the latest release with the launcher first, and then copy your own `tsushimavr.asi` over it.

**To uninstall,** run `TsushimaVR-uninstall.bat`, or delete `d3d12.dll`, `tsushimavr.asi` and the mod's files. The
mod keeps its own save ("TsushimaVR Save") apart from the game's saves.

## Package a release the way we do

`tools\dev_release.ps1` makes the same zip a player gets. It:

1. builds a commit from a clean `git archive` copy;
2. runs every self-test, and stops on any failure;
3. downloads the pinned ASI loader and checks its SHA-256;
4. writes the zip with a manifest of every file's SHA-256, plus the launcher on its own.

```powershell
powershell -ExecutionPolicy Bypass -File tools\dev_release.ps1 -Ref <commit> -Tag v0.4.0
```

The output goes to `build\release\` (ignored by git).

## More

- [CONTRIBUTING.md](CONTRIBUTING.md): the scope, the rules for contributions, and the code conventions.
- [AGENTS.md](AGENTS.md): how the project is worked on day to day.
- Licence: [MIT](LICENSE). Third-party code and its licences: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
