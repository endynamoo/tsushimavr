# Installing Genkō: Fallen Tsushima

Genkō: Fallen Tsushima (formerly TsushimaVR: its files keep that name) is an
unfinished VR mod for Ghost of Tsushima DIRECTOR'S CUT on PC. This is a development release:
expect problems, and keep your saves backed up.

## What you need

- **The Steam version of the game, version v1053.9.1110.1020** (Steam's update of
  2026-12-03: update the game in Steam first). Other versions are not supported: the
  launcher says so on its home screen, and the mod stays off there, so the game is played
  flat.
- **A PC VR headset with Meta Quest Touch controllers** (Quest 2, 3, 3S or Pro), and the
  PC software it connects through: Virtual Desktop, Meta Quest Link or SteamVR. It was
  tested with Virtual Desktop.
- **No gamepad driver.** Since 2026-12-15 the VR controllers go straight into the game's own
  pad: ViGEmBus is no longer needed. It is legacy, used only if `vr_input.txt` says `vigem`;
  then the launcher's **System** page checks it and its **ViGEmBus** button (shown only then) opens
  <https://github.com/nefarius/ViGEmBus/releases>. The launcher never installs a driver.
- **An OpenXR runtime set as Windows' active one**: your headset's PC software does it
  (Virtual Desktop's Streamer, the Meta Quest Link app, SteamVR's settings, or Windows Mixed
  Reality). **Settings**, **System**, **OpenXR** says how for each.

The Visual C++ runtime is no longer needed: the mod and the launcher carry their own.

The launcher checks all of this before **Play**. When something VR needs is missing, Play
in VR says what and asks whether to start the game anyway (No is the default). The
**System** page shows the rest: your graphics card and driver, Windows' version, the OpenXR
runtime, whether the game folder can be written, other D3D hooks in the game folder
(ReShade and the like), programs that clash with the mod, and how the last start went.

## Install: just run the launcher

1. Close the game.
2. Download `TsushimaVR.exe` from the release page,
   <https://github.com/endynamoo/tsushimavr/releases>, and open it. It can be anywhere
   (Downloads is fine).
3. It finds the game through Steam (or press **Browse** in **Settings**, **System**).
   The banner says **Not installed**: press **Install**. The launcher checks your PC first
   (Windows, the graphics card, the game and its version, an OpenXR runtime, the
   game folder and free disk space), says what it found, and asks. Then it downloads the
   latest release from GitHub, checks it (the zip's SHA-256 against the release, and every
   file against the release's manifest), and puts it in the game folder. If the game folder
   needs administrator rights, Windows asks for them, for the copy only.
4. Under the big **Play** button, one line says whether you can play. If something is
   missing it names it, with one button to fix it (**Install**, **Browse** ...). After installing
   something, press **Recheck**.
5. Pick your headset's software under **Headset** and press **Play**. The game
   starts through Steam.

The launcher is now in the game folder too (`TsushimaVR.exe`); either copy works.

**Or by hand, as before**: unzip everything in the release's zip into the game's folder,
next to `GhostOfTsushima.exe` (in Steam: right-click the game, **Manage**, **Browse local
files**), and open `TsushimaVR.exe` there.

Why not a `git clone`: the repository is the source code, and building it needs Visual
Studio. A release is the built mod, tested, with every file's SHA-256 in its manifest: that
is what the launcher installs.

The first time the launcher opens in a game folder with no settings of the mod, it puts in
the tested ones: the setup the mod is developed and tested with. A folder that already has
any of them keeps them all as they are, through installs and updates too.

## Updates

**The rolling alpha has begun (2026-12-05).** Releases are numbered 0.1.x, and x grows by the number of changes since the last release, so a higher number is always newer. The launcher shows the version under its name.

Each time it opens, the launcher asks GitHub for the latest release (one small request).
When there is a newer one, a banner says **Update available** with an **Update** button.
Nothing is installed without that button (or Auto update, below), and never an older version. An update keeps your
settings; the files it replaces (and files of older versions that are no longer used) go to
`TsushimaVR\backup-<date>` in the game folder, and if anything fails, everything is put back.
**Settings**, **Help** shows the version and has **Updates**. What the
launcher did, step by step, is in `%LOCALAPPDATA%\TsushimaVR\launcher.log`.

**Auto update (recommended)**: tick it on the home screen, under Skip launcher, to join the
rolling alpha: you get the newest bug fixes and features as they ship. It is off until you
tick it. When it is on and a newer release is out, the launcher downloads it, runs the same
checks as the Update button (GitHub's SHA-256 of the zip, every file against the zip's
manifest, nothing missing and nothing extra, GitHub's own servers only), installs it, and
starts again as the new version ("Updated to <version>" under Play). It never installs an
older or the same version, never while the game runs or Skip launcher counts down, never in
a folder that needs administrator rights (press Update for that), and never in a developer's
folder (`launcher_dev.txt`). If anything fails, the line under the banner says why and the
old install stays as it was.

A `d3d12.dll` or `dinput8.dll` in the game folder that is not the ASI loader the mod uses
(another mod's) is left as it is; the launcher says so.

## The launcher

The home screen has the big **Play** button, one line about whether you can play, and
**Settings**. **Settings** has **Controls** (every control in five tabs: Movement, Sword, Riding, Gear,
Menus), **Graphics** (the cards: Recommended, Performance, Quality, Custom, Flat, and the
game's graphics under them), **System** (your PC and what
the mod needs, and **Report**) and **Help** (the version, **Updates**, **Log**, **Report**,
**Folder**, **Guide**, **Calibrate**, **Uninstall**). The mod's own settings are not open to change.

**Skip launcher**: tick it (on the home screen, or at the bottom of Settings), and opening
`TsushimaVR.exe` starts the game after a 3-second countdown, with your settings as they
were last time. It only does so after a start that reached the headset; when the last start
failed, a new release is out (shown once), or something VR needs is missing, the launcher
opens instead and says why. **Stop** stops the countdown.

**The safe mode launcher**: `TsushimaVR-safe-mode.bat` in the game folder, or hold **Shift**
while opening `TsushimaVR.exe`. It always opens the launcher, turns Skip launcher off, and
offers **Safe** (the mod's extras off for one start) and **Flat** (play flat). Use it if
the game keeps failing to start, or to play flat.

## Graphics settings

For VR, the launcher changes the game's own graphics settings: Very High, 2560 x 1440 in
a borderless window, no upscaling, and no dynamic resolution, frame generation or lens
effects. Your own settings are kept the first time it changes them. **Flat** puts them
back, and so does uninstalling.

## Play flat

Choose the **Flat** card in the launcher's **Settings**, **Graphics** (or press **Flat** in the safe mode launcher). The mod then does nothing at all.

## When something goes wrong

In the launcher's **Settings**, **Help**, **Report** copies what the launcher found
(the checks and everything on the **System** page) and the end of the mod's log
(`tsushimavr.log` in the game folder). **Report** on the System page copies the same
report. Paste it into your bug report, with what you did and what went wrong.

## Troubleshooting

### The game closes by itself a few seconds after it starts (NVIDIA)

On some NVIDIA cards and drivers (seen with an RTX 5070 Ti and driver 617.42) the driver's
shader compiler can crash while the mod gets its own drawing ready. The mod's log,
`tsushimavr.log` in the game folder, then has a line with `CRASH` and `nvgpucomp64.dll`.

The driver runs its compiler on threads with a small stack (64 KB), and its compiler can
need more. The mod now gives those threads 1 MB (the log says `driverstack: ...`), to stop
this crash on the RTX 5070 Ti with driver 617.42. An empty
`no_driver_stack_fix.txt` in the game folder turns this off.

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
game folder (**Folder** on Help), and the launcher's report (**Report**).

## Uninstall

Close the game, then press **Uninstall...** in the launcher's **Settings**, **Help and
logs**, or double-click `TsushimaVR-uninstall.bat` in the game folder. It puts back your own
graphics settings and removes the mod's files, the launcher's backups and
`%LOCALAPPDATA%\TsushimaVR` (its log and downloads), and the mod's preview image in `%TEMP%\tsushimavr`. The ASI loader (`d3d12.dll`) is removed too, unless another mod
still needs it. ViGEmBus, if you installed it for an older version, stays installed, as other
programs use it: remove it in Windows' **Installed apps** if nothing else needs it.

## What is in the zip

| File | What it is |
|---|---|
| `tsushimavr.asi`, `tsushimavr.ini` | The mod |
| `d3d12.dll` | Ultimate ASI Loader v10.0.4 (MIT), which loads the mod |
| `TsushimaVR.exe` | The launcher (also on the release page on its own: it installs the zip) |
| `TsushimaVR-safe-mode.bat` | The safe mode launcher (`TsushimaVR.exe --safe`) |
| `TsushimaVR-uninstall.bat`, `.ps1` | The uninstaller |
| `TsushimaVR\` | The licences, and `manifest.txt`: the commit, the tag, the self-tests and every file's SHA-256. The launcher adds `installed.txt` and keeps its backups here (`backup-<date>`) |
