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
  launcher's **Play** page checks it and has a **Get ViGEmBus** button that opens that page,
  and its **System** page also checks that it is running; it never installs a driver by
  itself.
- **An OpenXR runtime set as Windows' active one**: your headset's PC software does it
  (Virtual Desktop's Streamer, the Meta Quest Link app, SteamVR's settings, or Windows Mixed
  Reality). The **System** page's **Set up OpenXR...** says how for each.

The Visual C++ runtime is no longer needed: the mod and the launcher carry their own.

The launcher checks all of this before **Play**. When something VR needs is missing, Play
in VR says what and asks whether to start the game anyway (No is the default). The
**System** page shows the rest: your graphics card and driver, Windows' version, the OpenXR
runtime, whether the game folder can be written, other D3D hooks in the game folder
(ReShade and the like), programs that clash with the mod, and how the last start went.

## Install

1. Close the game.
2. Unzip everything in the zip into the game's folder, next to `GhostOfTsushima.exe`. In
   Steam: right-click the game, **Manage**, **Browse local files**.
3. Open `TsushimaVR.exe` in that folder. Its **Play** page says in one line whether you can
   play, and lists what is missing, each with a button to fix it (**Get ViGEmBus**, **Get the
   runtime**). After installing something, press **Check again**.
4. Leave the **Recommended** card chosen, pick your headset's software under **Headset
   software**, and press **Play**. The game starts through Steam.

The first time the launcher opens in a game folder with no TsushimaVR settings, it puts in
the tested ones: the setup the mod is developed and tested with. A folder that already has
any of them keeps them all as they are. In the alpha the **Mod settings** and **Debug**
pages are not shown: the mod's own settings are not open to change yet. The side bar has
**Play**, **Graphics**, **System** and **Help and logs**.

## Graphics settings

For VR, the launcher changes the game's own graphics settings: Very High, 2560 x 1440 in
a borderless window, no upscaling, and no dynamic resolution, frame generation or lens
effects. Your own settings are kept the first time it changes them. **Flat** puts them
back, and so does uninstalling.

## Play flat

Choose the **Flat** card on the launcher's Play page. The mod then does nothing at all.

## When something goes wrong

On the launcher's **Help and logs** page, **Copy a report** copies what the launcher found
(the checks and everything on the **System** page) and the end of the mod's log
(`tsushimavr.log` in the game folder). **Copy report** on the System page copies the same
report. Paste it into your bug report, with what you did and what went wrong.

## Troubleshooting

### The game closes by itself a few seconds after it starts (NVIDIA)

On some NVIDIA cards and drivers (seen with an RTX 5070 Ti and driver 617.42) the driver's
shader compiler can crash while the mod gets its own drawing ready. The mod's log,
`tsushimavr.log` in the game folder, then has a line with `CRASH` and `nvgpucomp64.dll`.

The mod makes its drawing pipelines one at a time, a few seconds after the headset shows
the game, and the log says which one it is making (`pipeline: making ...`). After a crash
like this, the next start leaves that one out by itself, and writes a file for it in the
game folder: `no_highlight_pipeline.txt` (the scabbard's highlight),
`no_sparks_pipeline.txt` (the sparks of a block), `no_gadget_meshes_pipeline.txt` (the
gourd, kunai and bombs worn on Jin), `no_vignette_pipeline.txt` (the comfort vignette) or
`no_hud_pipeline.txt` (the HUD's panel in front of
you). The game plays the same without them,
without that effect. Delete the file to try again, for example after a driver update. You
can also make these files yourself (empty text files) to leave an effect out.

If the game still closes, try these in order, and start the game after each one:

1. **Safe mode.** Open `TsushimaVR.exe` and press **Play**: after a crash like this it
   offers safe mode. Choose **Yes**. The headset shows the game, and the mod's extras are off
   for that one start; your settings come back the next time you open the launcher.
2. **Close the programs that draw over games**: RivaTuner Statistics Server (it comes with
   MSI Afterburner: right-click its icon by the clock and exit it), the Steam overlay (Steam,
   **Settings**, **In Game**, turn off the Steam Overlay while in-game), and other overlays
   (the NVIDIA app's overlay, Discord's). The launcher's **System** page lists the ones it
   finds running.
3. **A different NVIDIA driver.** Install the newest one from NVIDIA, or, if the crashes
   began with a driver update, the one before it. Choose a clean installation when the
   installer offers one.

Then send `tsushimavr.log`, `tsushimavr_crash.dmp` and `tsushimavr_progress.txt` from the
game folder (**Open game folder** on Help and logs), and the launcher's report (**Copy a
report**).

## Uninstall

Close the game, then press **Uninstall...** on the launcher's **Help and logs** page, or
double-click `TsushimaVR-uninstall.bat` in the game folder. It puts back your own graphics settings and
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
| `TsushimaVR\` | The licences, and `manifest.txt`: the commit, the self-tests and every file's SHA-256 |
