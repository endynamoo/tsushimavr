# Installing TsushimaVR

TsushimaVR is an unfinished VR mod for Ghost of Tsushima DIRECTOR'S CUT on PC. This is a
development release: expect problems, and keep your saves backed up.

## What you need

- **The Steam version of the game, version v1053.9.1110.1020** (Steam's update of
  2026-12-03: update the game in Steam first). Other versions are not supported: the
  launcher says so on its Play page, and the mod stays off there, so the game is played
  flat.
- **A PC VR headset with Meta Quest Touch controllers** (Quest 2, 3, 3S or Pro), and the
  PC software it connects through: Virtual Desktop, Meta Quest Link or SteamVR. It was
  tested with Virtual Desktop.
- **ViGEmBus**, which lets the VR controllers act as a game controller. Install it from
  <https://github.com/nefarius/ViGEmBus/releases> (the `.exe` of the latest release). The
  launcher's **System** tab checks it and has a **Get ViGEmBus...** button that opens that
  page; it never installs a driver by itself.
- **An OpenXR runtime set as Windows' active one**: your headset's PC software does it
  (Virtual Desktop's Streamer, the Meta Quest Link app, SteamVR's settings, or Windows Mixed
  Reality). The **System** tab's **Set up OpenXR...** says how for each.

The Visual C++ runtime is no longer needed: the mod and the launcher carry their own.

The launcher checks all of this before **Play**. Without ViGEmBus or an OpenXR runtime, Play
in VR says what is missing and offers to fix it first, or to play anyway. A game version
that is not supported, a missing ASI loader, a game folder that cannot be written, and other
D3D hooks in the game folder (ReShade and the like) are warnings.

## Install

1. Close the game.
2. Unzip everything in the zip into the game's folder, next to `GhostOfTsushima.exe`. In
   Steam: right-click the game, **Manage**, **Browse local files**.
3. Open `TsushimaVR.exe` in that folder. Its **Play** and **System** pages show whether everything above
   is there.
4. Choose **In VR**, and your headset's software under **Headset**, then press **Play**.
   The game starts through Steam.

The zip comes with the settings that were tested turned on. The launcher can change them,
and **Defaults** turns them all back to the mod's own defaults.

## Graphics settings

For VR, the launcher changes the game's own graphics settings: Very High, 2560 x 1440 in
a borderless window, no upscaling, and no dynamic resolution, frame generation or lens
effects. Your own settings are kept the first time it changes them. **Flat** puts them
back, and so does uninstalling.

## Play flat

Choose **Flat** on the launcher's Play page. The mod then does nothing at all.

## Uninstall

Close the game, then press **Uninstall...** in the launcher, or double-click
`TsushimaVR-uninstall.bat` in the game folder. It puts back your own graphics settings and
removes the mod's files. The ASI loader (`d3d12.dll`) is removed too, unless another mod
still needs it. ViGEmBus stays installed, as other programs use
them: remove them in Windows' **Installed apps** if nothing else needs them.

## What is in the zip

| File | What it is |
|---|---|
| `tsushimavr.asi`, `tsushimavr.ini` | The mod |
| `d3d12.dll` | Ultimate ASI Loader v10.0.4 (MIT), which loads the mod |
| `TsushimaVR.exe` | The launcher |
| `TsushimaVR-uninstall.bat`, `.ps1` | The uninstaller |
| `*.txt` | The tested settings that are turned on |
| `TsushimaVR\` | The licences, and `manifest.txt`: the commit, the self-tests and every file's SHA-256 |
