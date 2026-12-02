# Installing TsushimaVR

TsushimaVR is an unfinished VR mod for Ghost of Tsushima DIRECTOR'S CUT on PC. This is a
development release: expect problems, and keep your saves backed up.

## What you need

- **The Steam version of the game, version v1053.9.0623.1807.** Other versions are not
  supported: the launcher says so on its Play page, and the mod stays off there, so the
  game is played flat.
- **A PC VR headset with Meta Quest Touch controllers** (Quest 2, 3, 3S or Pro), and the
  PC software it connects through: Virtual Desktop, Meta Quest Link or SteamVR. It was
  tested with Virtual Desktop.
- **ViGEmBus**, which lets the VR controllers act as a game controller. Install it from
  <https://github.com/nefarius/ViGEmBus/releases> (the `.exe` of the latest release).
- **The Visual C++ 2015-2022 runtime (x64).** Most PCs have it already. If not, install it
  from <https://aka.ms/vs/17/release/vc_redist.x64.exe>.

## Install

1. Close the game.
2. Unzip everything in the zip into the game's folder, next to `GhostOfTsushima.exe`. In
   Steam: right-click the game, **Manage**, **Browse local files**.
3. Open `TsushimaVR.exe` in that folder. Its **Play** page says in one line whether you can
   play, and lists what is missing, each with a button to fix it (**Get ViGEmBus**, **Get the
   runtime**). After installing something, press **Check again**.
4. Leave the **Recommended** card chosen, pick your headset's software under **Headset
   software**, and press **Play**. The game starts through Steam.

The mod's settings start as they were tested for this release. Change them on the launcher's
**Mod settings** page; **Default** puts them all back (it does not change graphics).

## Graphics settings

For VR, the launcher changes the game's own graphics settings: Very High, 2560 x 1440 in
a borderless window, no upscaling, and no dynamic resolution, frame generation or lens
effects. Your own settings are kept the first time it changes them. **Flat** puts them
back, and so does uninstalling.

## Play flat

Choose the **Flat** card on the launcher's Play page. The mod then does nothing at all.

## When something goes wrong

On the launcher's **Help and logs** page, **Copy a report** copies what the launcher found
and the end of the mod's log (`tsushimavr.log` in the game folder). Paste it into your bug
report, with what you did and what went wrong.

## Uninstall

Close the game, then press **Uninstall...** on the launcher's **Help and logs** page, or
double-click `TsushimaVR-uninstall.bat` in the game folder. It puts back your own graphics settings and
removes the mod's files. The ASI loader (`d3d12.dll`) is removed too, unless another mod
still needs it. ViGEmBus and the Visual C++ runtime stay installed, as other programs use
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
