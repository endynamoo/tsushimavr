# The launcher: design

`TsushimaVR.exe` is the first thing a player opens. It has one job before the open alpha
(Friday 2026-12-04): **get a new player from the zip to the headset without reading
anything else**, and give a tester a way to send what went wrong. This page is the plan:
the screens, the look, the words, and the code behind them. What is built is marked
**(built)**; the rest is **(later)**.

Screenshots of the built version: `build\shots\*.png` (not committed; see "Testing" below).

## The ink look (2026-12-18, `feat/launcher-art`)

The owner: "Have a sub also start updating our launcher with the same art style and we need to update the
controls and any other stale information." The launcher now wears the VR menu's sumi-e look
([MenuInk.h](../src/game/MenuInk.h), the previews in `captures/menu-art/`):

- **Colours**: dark warm ink pages (24, 16, 14), a darker side bar, light paper ink for text, vermilion for
  what is lit, a gold brush rule under each header (Launcher.cpp `color`).
- **Headers**: each settings page has a seal (a kanji in a vermilion square: 操 Controls, 画 Graphics, 機
  System, 助 Help, 改 Mod; 設 over the side bar), its title in spaced Palatino Linotype capitals, the gold rule,
  and a painting at the right (`LauncherArt.h HeaderOf`). Home: the seal 元, "GENKŌ · FALLEN TSUSHIMA", the
  rule, and two paintings (the moon and a pine at the left, a torii before the red sun with the onryō at the
  right), clear of Play, its line and its cards.
- **Buttons**: an ink stroke each (soft start, frayed end, fibres; `LauncherArt.h Stroke`, MenuInk.h
  RowWash's look): lacquer red, lit vermilion with a gold line when pointed at or focused, deeper while
  pressed, dull brown when it cannot be used; Play and Install / Update always lit. Each has its icon and
  **one word** (Updates, Log, Report, Folder, Saves, Browse, OpenXR, Safe, Flat, Understood...; the
  longer meaning is the hover tip). The side bar's pages and the Controls tabs have icons too.
- **Pictures**: painted by `tools/launcher_art_bake.py` with the VR menu's brush (it imports
  `tools/menu_art_bake.py`), baked into `src/launcher/LauncherArtData.h` (5 bits ink, 3 accent, run-length,
  base64); no game image. Made once at the size drawn (the Windows scale included) and blended with
  AlphaBlend. `launcher_selftest` decodes every picture and checks every name the launcher asks for.
- **Legacy**: the System page's ViGEmBus button shows only when `vr_input.txt` asks for the old pad and the
  driver is missing.
- Previews: `captures/launcher-art/` (made with `--game <a scratch folder with an empty
  GhostOfTsushima.exe> --page N --no-update-check` and a window capture).

## Principles

1. **One line says whether you can play.** At the top of the first page, in green or red.
2. **Every problem has its fix next to it.** A button that downloads, opens or browses,
   not a paragraph.
3. **Choose, don't configure.** Cards for the common choices; every setting is still there
   for the testers who want it.
4. **The mod's contract does not change.** A setting is a file in the game folder (see
   [LAUNCHER-SETTINGS.md](LAUNCHER-SETTINGS.md)). The launcher writes those files and the
   game's graphics values in the registry, and nothing else. **No change to the contract.**
5. **Win32 and one exe.** No runtime to install (static CRT), so the launcher can start on a
   PC that lacks the Visual C++ runtime and say so.
6. **Logic is pure and tested.** What the launcher decides is in `LauncherCore.h`, checked
   by `launcher_selftest`. `Launcher.cpp` only gathers facts and draws.

## Screens

Since 2026-12-04 (the owner: "They just want a big fat Play button in front and a Settings
menu where you can tweak stuff"), the launcher has two views: **Home** and **Settings**.
The window is 960 x 640 at 100% and scales with Windows' DPI. Pictures of every view, from
a fake game folder: `build\shots\*.png` (not committed; see "Testing").

### Home (built)

```
+--------------------------------------------------------------------------------+
| TsushimaVR                                                        [ Settings ] |
| alpha, v0.1.0-alpha-rc1                                                        |
|                                                                                |
|  ( Update available: v0.1.1 (you have v0.1.0-alpha-rc1).       [  Update  ] ) |
|                                                                                |
|                          +----------------------------+                        |
|                          |            PLAY            |                        |
|                          +----------------------------+                        |
|                           VR  .  Recommended graphics                          |
|                  ViGEmBus: Missing: the VR controllers cannot move Jin.        |
|                       [ Get ViGEmBus ]   [ Recheck ]                           |
|                                                                                |
| [x] Skip launcher: next time, start the game right away (hold Shift to see this)|
|                 ( Headset [ Virtual Desktop  v ]  [ ] Skip launcher )          |
+--------------------------------------------------------------------------------+
```

- **The banner** is there only when the launcher can install something: "Not installed",
  "Update available", or a build that is not a release (Install / Update / Install release),
  and while an install runs (its progress). Nothing else is ever shown in it.
- **Play**: the vermilion button in the middle, 232 x 64 at 100% with a large, normal-weight label (smaller since bout 132: the owner found the first one obnoxious); it and what is under it move up when there is no banner. The headset's software and Skip launcher sit in a quiet card at the bottom. It saves everything (as before), warns about clashing
  programs, offers safe mode after a failed start, and starts the game through Steam.
- **The mode line**: VR and the card chosen in Settings, or Flat; in the safe mode launcher,
  or after Skip launcher stopped, the reason, in amber.
- **One status line and one fix** (`Home()` in `LauncherCore.h`): "Ready for VR",
  or the first thing that stops the chosen mode with its fix button (Install, Get ViGEmBus,
  Browse...) and "N more". Recheck only when there is a problem. Labels are a word or three (the owner, bout 133); longer words are hover tips (`Tip`).
- **The name and version**, centred at the top: "Alpha 0.1.0 RC1 · build 4f29bcb" from the
  release in the game folder (its tag and commit), or this launcher's own build
  (`TSUSHIMAVR_VERSION` and `TSUSHIMAVR_COMMIT`, set by CMake from git; `VersionLine`).
- **Headset**, **Skip launcher** and **Auto update (recommended)**, in a quiet card as wide as Play. Headset lists plain
  names only (`HeadsetList`): the runtimes the mod supports today (Virtual Desktop, SteamVR,
  Meta Quest Link) that are installed, and Windows' active one by name if it is another;
  Windows' active one is shown unless the player chose another. Paths are only in the report.

### Settings (built)

A side bar with **Back** and the sections, in the order of `SettingsPages()`; a
bottom bar with **Skip launcher**, **Save** and **Done** (Done is Back; Play saves too).

| Section | `--page` | Players | With `launcher_dev.txt` | What is on it |
|---|---|---|---|---|
| (Home) | 0 | yes | yes | above |
| Controls | 7 | yes | yes | every control in five tabs (Movement, Sword, Riding, Gear, Menus), a card each: a looping clip of the action (or a drawing of the controller) over the name and one short line ([CONTROL-CLIPS.md](CONTROL-CLIPS.md)); opens by itself at the start, with a "Start here" line, Understood and a "Don't show again" tick, until that tick is ticked (`controls_seen` in the State), and from the home screen's Controls button ([CONTROLS.md](CONTROLS.md)) |
| Graphics | 1 | yes | yes | the five preset cards, and under them the game's graphics for VR and for flat |
| Comfort | 6 | yes | yes | turning (smooth or snap, the snap's fade) and the vignette ([COMFORT.md](COMFORT.md)) |
| System | 4 | yes | yes | Game; Details, Recheck, Browse, Report, OpenXR (ViGEmBus only for the legacy pad); This PC, Checks, Other |
| Help | 3 | yes | yes | Version and Updates; Log, Report, Folder, Guide, Calibrate; the report; Uninstall |
| Mod settings | 2 | no | yes | every mod setting (below) |
| Debug | 5 | no | yes | the diagnostics (below) |

`launcher_dev.txt` next to `TsushimaVR.exe` (`DevLauncher()`) makes it a development
launcher; players never see Mod settings or Debug, and `--page 2` or `5` opens Home
(`PageShown`, `OpenPage`, `SettingsPages`, tested). Both hidden pages are still built, so
Save and Play write every setting and switch as the files had them.

The cards (Graphics):

| Card | Mode | Game graphics | Tested |
|---|---|---|---|
| Recommended | VR | Very High, 2560 x 1440 borderless, no upscaling, FSR native AA, lens effects off | yes |
| Performance | VR | as Recommended, with FSR Balanced and the lighter effects | not yet |
| Quality | VR | 3840 x 2160, FSR Quality, Very High | not yet |
| Custom | VR | what is set below the cards | - |
| Flat | flat (`flat_mode.txt`) | the player's own, as before the launcher | yes |
### Mod settings: one page (built)

```
+------------------+-------------------------------------------------------------+
|   Play           |  Mod settings                                               |
|   Graphics       |  Default is how the mod was tested for this release. ...    |
| > Mod settings   |  Sword                                                  ^   |
|                  |  How the katana and scabbard behave in your hands.      #   |
|                  |    [x] Draw, put away and drop the katana by hand       #   |
|                  |    [ ] Realistic grab (within 45 cm) instead of force   |   |
|                  |    Force pull speed (cm/s)        [ 290 ]  20 to 1000   |   |
|                  |    ...                                                  |   |
|                  |  Combat                                                 |   |
|                  |  Hits, blocks and parries with the real blade.          v   |
|                  +-------------------------------------------------------------+
|                  |  [ ] Show advanced  [Default]                [Save] [PLAY] |
+------------------+-------------------------------------------------------------+
```

The owner's feedback after the first try (2026-12-02): every mod setting on one page that
scrolls, with a heading and a one-line hint for each group (Sword, Combat, Hands, Body,
Movement, Picture), instead of a side-bar entry per group. The wheel, the scroll bar and
the keyboard scroll it (Tab keeps the focused row in view). The diagnostics are not here:
they have their own Debug page.

**Default** is the owner's tested settings: the nine switches marked `tested` in
`LauncherCore.h` (anchors, open hands, fingers, hand touch, self touch, room scale, real
hits, physical blocks, stereo in pairs) are on, and everything else is at the mod's own
default. That is `Default()`, so the button, a fresh install (no
`tsushimavr_launcher.ini` yet: the page shows the defaults, and Play writes them) and the
release zip (`--write-tested-settings`) are all the same, and every player starts as the
owner plays. Default does not touch graphics, nor the Debug page's switches.


The 42 settings of `Settings()`, one row each. Numbers show their range on the right.
**Show advanced** (the few rows that are mostly for fixing how things look) and **Default**
are in the bottom bar only on this page.

### System (built)

```
System                                                              [Check again]
This PC, what the mod needs before Play, and what else runs. ...
+ This PC ------------------------------------------------------------------+
| ✓ Graphics card   AMD Radeon RX 9070 XT (AMD, 1002:7550), 16200 MB, driver ... |
| ✓ Other cards     none                                                    |
| ✓ Windows         Windows 11 26H2 (build 26300.9974, 10.0)                 |
| ✓ OpenXR runtime  Virtual Desktop (Windows' active one)                   |
+ Before Play --------------------------------------------------------------+
| ✓ ViGEmBus is installed and running (for the controllers).                |
| ✓ OpenXR runtime: Virtual Desktop                                         |
| ! Also in the game folder: dxgi.dll (ReShade). It hooks the game's ...    |
+ Other programs and the last start ----------------------------------------+
| ✓ Programs        none running that clash with the mod                    |
| ✓ Other hooks     none in the game folder                                 |
| ! Last start      2026-12-03 19:00, reached "session", did not close ...  |
| ✓ Crash files     tsushimavr_crash.dmp: none;  tsushimavr.log: 120 KB, ... |
+---------------------------------------------------------------------------+
[Copy report]                              [Get ViGEmBus...] [Set up OpenXR...]
```

Main's older launcher had this as a tab; it came back into the dark design on 2026-12-03
as three cards (`TsvCard`: a rounded box in the field colour, its lines through
`ControlColor` on `Surface::Card`). Players see it.

- **This PC** (`FindSystem`, `SystemInfo.h`): the main graphics card with its driver, the
  others, Windows' version, and the OpenXR runtime (Windows' active one, and the one the
  mod uses if Headset software picks another).
- **Before Play** (`Preflight.h`): what the mod needs, a little deeper than the Play page:
  ViGEmBus installed *and running*, the runtime's `.json` and the `.dll` it names, the game
  version, the mod and the ASI loader, whether the game folder can be written, and other
  D3D hooks (ReShade, Special K) in the game folder. Six rows; the last says how many more
  there are, and the report has them all.
- **Other programs and the last start**: programs that clash (RivaTuner and the like, which
  Play also warns about), other hooks, the last start from `tsushimavr_progress.txt` (how
  far it got, a crash, the pipeline being made), and the crash dump and log files.
- **Check again** (as on Play) finds the runtimes, the PC and the game again; the headset
  software picked stays picked. **Get ViGEmBus...** (only lit when ViGEmBus is missing or
  not running) opens its release page after saying what to do; nothing is installed by the
  launcher. **Set up OpenXR...** says how each headset's software sets itself as Windows'
  runtime. **Copy report** is the Help page's: one report.

### Debug (built, `launcher_dev.txt` only)

Title, a line on what the diagnostics are, the presets (**Combat bout**, **AI bout**, **Body
bout**, **All debug off**: `DebugPresets()`), a line naming the preset the boxes match
(`MatchDebugPreset`) or how many are on, and the switches of `DebugSwitches()` by group
(Combat, Enemy AI and directors, Body, Input and markers, Rendering), each a check box with
its file name and what it logs. It scrolls as Mod settings does. A preset sets the whole
list; Save or Play writes the files. Each only logs; [DEBUG-TOOLS.md](DEBUG-TOOLS.md) says
what to record and which script reads it. Main's older launcher had this as a tab with a
list view; it is a page of the dark design's own check boxes now.

### Help and logs (built)

```
Help and logs
When something goes wrong, the log says what the mod did in the last game.
[Open the log      ]  tsushimavr.log in the game folder, from the last time the game ran.
[Copy a report     ]  Copies the text below (with the System page), for a bug report.
[Open game folder  ]  Where the mod, its settings and its older logs are.
[Install guide     ]  What the mod needs, and how to install it.
+---------------------------------------------------------------------------+
| TsushimaVR report                                                         |
| release: 33cbe63          mode: VR        headset runtime: ...            |
| VR graphics: Recommended (0 0 2560 1440 0 3 5 1 0 0 1)                    |
| checks:  ok Game version: ...   PROBLEM ViGEmBus: Missing ...             |
| before play: (the System page's card)   system: GPU, Windows, last start  |
| setting files: real_hits.txt room_scale.txt ...                           |
| end of tsushimavr.log: (the last 40 lines)                                |
+---------------------------------------------------------------------------+
[Uninstall...]  Removes the mod and puts back your own graphics settings.
```

The report is what a tester pastes into an issue: the release commit (from
`TsushimaVR\manifest.txt`), the mode, the runtime, the VR graphics, every check, the
System page's lines (before Play, this PC, other programs and hooks, the last start, the
crash files, and a line for NVIDIA cards), the setting files that are present, and the end
of the log. There is one report (`MakeReport`): **Copy a report** here and **Copy report**
on System copy the same text, after looking at what runs again. If the clipboard cannot be
used, the launcher says to copy it from this page. It holds no user name: only the game
folder's settings and the runtime's path.

## Flows

**First time** (built):

1. Download `TsushimaVR.exe` from the release and open it (from anywhere). It finds the
   game through Steam, and the banner says "Not installed": **Install** checks, asks,
   downloads, verifies and installs (see "Install and update"). Or unzip the release's zip
   into the game folder and open the launcher there, as before.
2. The line under Play says what is missing, with its button (Get ViGEmBus ...). Install
   it, then **Check again**. The line turns green.
3. Pick the headset software if it is not Windows' active one.
4. The **Recommended** card is lit already, and the mod settings are the defaults (the
   owner's tested ones).
5. **Play**: the launcher writes the files and the graphics, starts Steam's
   `steam://rungameid/2215430`, and closes.

**Returning player** (built): Home, with everything as it was saved: one click on Play (or
none, with Skip launcher). A new release shows its banner once. To go flat: Settings,
Graphics, the **Flat** card; or the safe mode launcher's **Play flat**.

**After a crash or a bug** (built): Help and logs (or System), **Copy a report**, paste it
with what happened.

**Game updated by Steam** (built): the Game version row turns red, the summary says one
thing to fix, Flat still works. Fixed by a mod update.

## Look

- **Ink and paper.** Near-black pages (`#17181B`), a darker side bar (`#0E0F11`), warm
  paper text (`#EAE4D6`), dim text for what is secondary (`#9D988D`), boxes and buttons
  in `#24262B` with a `#3C3F46` line.
- **One accent: vermilion** (`#B8362A`), the colour of a seal: the chosen card's border,
  the chosen page's bar, ticked boxes, and the Play button. Nothing else is red except a
  problem's mark and text (a lighter `#E47262`), and the status colours green (`#93AD80`,
  ready) and amber (`#DBAB52`, note or not tested).
- **Type**: Windows' own UI font (Segoe UI), one size up from Windows' default for
  reading at 1080p; page titles at 1.6 times, semibold.
- **Controls are the system's** (buttons, check boxes, combo boxes, edit boxes), drawn by
  the launcher through `NM_CUSTOMDRAW`, `WM_CTLCOLOR*` and the `DarkMode_CFD` theme for
  combo boxes. So Tab, Space, Enter and screen readers work as in any Windows dialog. A
  dark title bar comes from `DWMWA_USE_IMMERSIVE_DARK_MODE`.
- **DPI**: system-aware, every size through `S()`, fonts from Windows' metrics at the
  system DPI.

## Words

- **A word or three** for every label, button and heading (the owner, bout 133: "simple,
  concise and understandable"): no parentheses, no explanations inline. What needs more is a
  hover tip (`Tip` in Launcher.cpp).
- Short and plain: "Missing: the VR controllers cannot move Jin.", not "ViGEmBus driver
  service not detected".
- Say what to do: "Not found. Choose the folder with GhostOfTsushima.exe."
- Name things as the player knows them: "Virtual Desktop", "Meta Quest Link", not the
  manifest's path (it is in the drop-down too, for testers).
- No "Error": a problem is "Missing" or "Not ...". A thing that is not tested says
  "Not tested yet".

## Backend

```
LauncherCore.h (pure, launcher_selftest)          Launcher.cpp (Win32)
-----------------------------------------         ----------------------------------------
Settings(), FromFile, FileWanted, FileText   <--  reads and writes the files in the game folder
Profile, GraphicsValues, ProfileText/From    <--  the registry key (or TSUSHIMAVR_TEST_GRAPHICS_KEY)
PresetText, PresetProfile, MatchPreset       <--  the cards
Facts -> Checks -> Blockers, Summary         <--  gathers Facts: Steam, hash thread, services,
FixLabel, FixUrl                                    DLLs, OpenXR registry, the running game
VdfValues, RuntimeName                       <--  finds the game and the runtimes
LastLines, ReleaseCommit, InfoLine, Report   <--  the Help page and the clipboard
TabHint                                      <--  the pages
Page, PageName, PageShown, OpenPage          <--  the side bar, --page, launcher_dev.txt
DebugSwitches, DebugPresets, MatchDebugPreset <-- the Debug page
Preflight.h Check (diagnostics_selftest)     <--  the System page's Before Play
SystemInfo.h GpuLine, FindClashes, ...       <--  the System page's PC and programs
```

- **Settings**: the file contract is unchanged. One file per setting in the game folder; an
  "off" file turns a default off; an "on" file turns a feature on; numbers are text. The mod
  reads them, and a missing file is still the mod's own default. The launcher's Default is
  the tested settings, so Default writes exactly the nine tested files (and removes the
  others); `launcher_selftest` checks that set. `launcher_selftest` checks that the mod
  reads each file and that `tools/uninstall.ps1` removes each.
- **The launcher's own state**: `tsushimavr_launcher.ini` in the game folder: the VR and
  Flat profiles, "advanced", and the player's original graphics values
  (`original.<name>`), which Flat, "put my own back" and the uninstaller restore.
- **Status checks**: the launcher gathers `Facts` (Windows calls); `Checks()` turns them
  into rows with a level, words and a fix; `Blockers()` and `Summary()` decide the line
  and whether Play asks first. All of that is tested with made-up facts.
- **Presets**: a card is a `Profile` and a mode. Lighting a card is a comparison of the
  profile's line, so there is no extra state to save.
- **Errors**: a write that fails lists the files that could not be written; nothing is
  half-applied for numbers (all are checked first). The registry is only written while the
  game is closed. Every message says what to do next.
- **Logs**: the mod writes `tsushimavr.log` in the game folder and keeps ten older ones
  (`tsushimavr.1.log` ...). The launcher reads the last 64 KB of the current one (shared
  read, so it works while the game runs).

## Install and update (built, 2026-12-04)

The owner: "have the exe do a git clone, do a dependency check, and set up the folder so
that people don't have to take that whole folder and put it in their game folder. They can
just run the exe and have it set it up and check the version and update it if it needs to
be updated."

**Not a git clone, the release zip.** A player has no git and no compiler, and a clone is
the source. A release zip (`tools/dev_release.ps1`) is the built artefact that passed every
self-test, with `TsushimaVR\manifest.txt` naming each file's SHA-256, and GitHub's API gives
the zip's own SHA-256 (the asset's `digest`). So the launcher installs releases:

1. **Find the game** as before (Steam's libraries, or the folder it is in, or Browse). The
   exe can run from anywhere: Downloads is fine.
2. **Check the version** on each start, in a thread (`CheckForUpdate`): one GET of
   `https://api.github.com/repos/endynamoo/tsushimavr/releases` (pre-releases count while
   in alpha). The newest release with a `TsushimaVR-*.zip` and a SHA-256 is compared with
   what the game folder has: the manifest's `tag:` (releases made with `-Tag`), or
   `TsushimaVR\installed.txt` (what the launcher installed), or, for a release without a
   tag, the tag's commit (`Accept: application/vnd.github.sha`). `Decide` gives Not
   installed, Up to date, Update available, Newer than the latest (nothing: **never a
   downgrade**), a development build (no manifest), or an unknown build. Offline or
   GitHub's hourly limit: a quiet line on Help and logs, nothing else.
3. **Install / Update** from the player's button, or by itself only with Auto update (9). First the
   **dependency check** (`DependencyCheck`): Windows 10 or 11, the graphics card, the game
   (and that it is closed), its version (the pinned build v1053.9.1110.1020: another only
   warns, the mod stays off), ViGEmBus, an OpenXR runtime, whether the folder can be written
   (Program Files may need administrator rights: Windows asks, for the copy only), and free
   disk space. Blocking items stop it; the rest are listed in the question.
4. **Download** from `https://github.com/endynamoo/tsushimavr/releases/download/<tag>/<asset>`:
   the URL is made from the tag and the asset's name (both checked as plain names), never
   taken from the answer. WinHTTP, HTTPS only, TLS 1.2 or 1.3; redirects are followed by
   the launcher and each host must be GitHub's own (`HostAllowed`: github.com,
   objects.githubusercontent.com, release-assets.githubusercontent.com); answers have size
   limits (4 MB for the API, 64 MB for the zip). The zip's size and SHA-256 must be the
   release's.
5. **Verify everything before the folder changes** (`InstallZip`): a strict zip reader
   (`Archive.h`: store and DEFLATE only, no zip64, no encryption, limits on files and
   sizes, a CRC for each file), every path a plain relative name in the game folder,
   `TsushimaVR\` or `assets\` (no `..`, no drive, never the game's own files), and every
   file's SHA-256 against the manifest inside, with nothing in the zip that the manifest
   does not list.
6. **Stage, back up, move**: the files are written to `TsushimaVR\update\` and read back;
   then the old ones go to a dated **`TsushimaVR\backup-<date>\`**; then the new ones are
   moved in. Any failure moves everything back (`rolling back` in the log). The two newest
   backups are kept.
7. **Clean up an older version safely**: what is set aside is only what is the mod's: the
   new and the old manifest's files, the known files of older releases and development builds
   (`KnownOldFiles`: `jin_body.obj`, `tsushimavr_cbv.bin` ...) and the development switches
   (`DevSwitches()` but `launcher_dev.txt`). Never the player's settings (`Settings()`,
   `flat_mode.txt`, `xr_runtime.txt`, `tsushimavr_launcher.ini`), never the game's files,
   and never a `d3d12.dll` or `dinput8.dll` that is not the pinned ASI loader (by SHA-256):
   another mod's is left, with a warning. The pinned loader as `dinput8.dll` (an older setup)
   is set aside, so that the mod is not loaded twice.
8. **After**: `installed.txt` (tag, commit, asset, date), the tested settings in a folder
   that has none (as a first start), and the launcher restarts if it replaced itself (the
   running exe is renamed into the backup, which Windows allows). From outside the game
   folder, the launcher in the folder is the zip's own copy (the one its manifest names).
9. **Auto update (built, 2026-12-04)**. The owner: "Alpha users get a tick on the launcher
   that says Auto update. It pulls the latest release, does security checks on it, extracts
   and installs it, and automatically restarts the launcher." A check box **Auto update
   (recommended)** in the home card under Skip launcher (tooltip: "Join the rolling alpha:
   get the newest bug fixes and features as they ship."), saved as `auto_update=0/1` in
   `tsushimavr_launcher.ini`, **off by default**: the label does the recommending.
   - Same source and setting as the Update button: `CheckForUpdate` with
     `kIncludePrereleases` (one constant, true while in alpha, so the alpha pre-releases
     count); drafts and releases without a zip or a digest are skipped as before.
   - `MaybeAutoUpdate` runs after each update check, when Skip launcher's countdown ends
     without playing or is stopped, and when the tick is turned on. `DecideAuto` installs only
     when the tick is on, the state is Update available (never Install over nothing, a dev
     build or an unknown build), no `launcher_dev.txt` (next to the launcher or in the game
     folder: the update is only shown), no install running, this release not yet tried in this
     run (Check updates resets it), no countdown, the game not running, the folder writable (no
     administrator prompt by itself), and the dependency check not blocking.
   - Then the same download (`DownloadRelease`: host allow-list, HTTPS, size, the asset's
     SHA-256) and `InstallZip` with **`onlyNewer`**: refused unless the installed tag is a
     known version and the release's (the manifest's `tag:` if any, which must equal the
     release's) is newer by `CompareTags` (`NotNewerError`: no downgrade, no same version).
     The manifest must match the zip both ways (a listed file missing, or a file not listed,
     refuses). No message boxes: the banner line shows the progress, then "Updated to <tag>"
     or "Auto update <tag> failed: <why>" (the old install untouched or rolled back).
   - **Self-update**: as for the button, the installer moves the running exe into the dated
     backup (a rename, which Windows allows) only after every file matched the manifest, and
     moves the zip's TsushimaVR.exe in. `RestartAsNew` hashes the exe now on disk against the
     installed manifest's line for it before starting it with `--updated <tag>`; the new
     launcher shows "Updated to <tag>" on the mode line for that start only. On each start it
     deletes `TsushimaVR.exe.old` / `.new` next to it (`SelfUpdateLeftovers`), leftovers of
     any other way of swapping the exe. Tests: installer_selftest `TestAutoUpdate`.

**Administrator rights**: if the game folder cannot be written, the launcher keeps the
verified zip in `%LOCALAPPDATA%\TsushimaVR\download\` and starts itself again with
`runas` and `--install-zip <zip> --sha256 <hex> --tag <tag> --game <folder> --log <file>`:
that process checks the zip again and does the copy only.

**The log**: `%LOCALAPPDATA%\TsushimaVR\launcher.log` (each step, each file set aside or
installed, every warning; it starts again over 1 MB). The report names it.

**From the command line** (scripts and tests): `--install-zip <zip> --game <folder>`
installs a zip on disk, and `--install-latest --game <folder>` checks GitHub and installs
the latest if it is newer (exit 0 done or nothing to do, 1 failed, 2 no check, 3 needs
administrator rights). `--game <folder>` uses that folder in the window too, and
`--no-update-check` leaves GitHub out (pictures).

**The release** (`tools/dev_release.ps1 -Tag v0.1.0-alpha-rc2`): writes `tag: <tag>` into
the manifest, names the zip `TsushimaVR-<tag>.zip`, and puts the launcher next to it as
`TsushimaVR-<tag>.exe`: **upload it as a second asset named `TsushimaVR.exe`**, the one
file a new player downloads. The zip stays the asset the launcher installs.

## Skip launcher and the safe mode launcher (built, 2026-12-04)

**Skip launcher** (the owner: "it just picks the last good settings that were used and auto
plays after the exe is run"): a tick on Home and in Settings' bottom bar, saved as
`skip_launcher=1` in `tsushimavr_launcher.ini`. Opening `TsushimaVR.exe` then counts down
3 seconds on Home ("Starting in 3...", with **Stop**) and
plays as last set: the settings are the files in the game folder, as the last Play wrote
them. `DecideSkip` (`LauncherCore.h`, tested) only plays after a start that reached the
headset (`tsushimavr_progress.txt` at `first_xr_frame` or later; or flat), and opens the
launcher with the reason for: Shift held, no game, the game running, a failed last start
(safe mode is offered on Play as before), a safe mode start, a release not shown before
(`update_seen=`: shown once, never installed by itself), or anything that stops VR. It
waits (up to 15 s) for the game's version and the update check.

**The safe mode launcher** (the owner: "in case something goes wrong and the user gets stuck
in a loop, or in case they want to play the flat version"): `TsushimaVR-safe-mode.bat`
(next to the launcher, in the zip; it runs `TsushimaVR.exe --safe`), or Shift held while
the launcher opens. It never plays by itself, turns Skip launcher off (saved), says so on
Home, and offers **Safe start** (the mod's safe mode: the extras off for one start)
and **Play flat** under the Play button (`StartModeFrom`, tested). The installer makes no
shortcuts: the `.bat` is the second way in.
## The game's graphics at Play: the newest pick wins (2026-12-14)

The owner: "Double check that launcher settings actually take. I don't see my settings being set.
I just get the same Very High preset each time." Two causes:

- Every Play wrote the profile's values over the game's registry. The VR profile's Quality is
  Very High by default (and on every card but Performance), so what the player set in the
  game's own menu (AO 0, fog 0 at 09:58) came back as Very High at each start. "Keep my
  graphics" put back the `original.*` snapshot from the first start, which for the owner was
  nearly Very High too.
- A pick on the Graphics page lived only in the window until Play or Save: a launcher closed
  with its X lost it, and the next start (also a posted "play") wrote the old profile.

Now (`LauncherCore.h` `PlanGraphics`, `Launcher.cpp` `ApplyGraphics`, `KeepGraphicsPick`):

- Every graphics pick (cards, Quality, Resolution, No lens effects, Keep my graphics, Flat's
  rows) is saved to `tsushimavr_launcher.ini` at once, and again when the window closes.
- Each Play records what it left (`written.<Key>=`, `written_profile=`). At the next Play, with
  the same pick, a value the player changed in the game since is kept; a new pick in the
  launcher wins everywhere. The Default button always puts back the originals.
- Keep my graphics, VR: the game's values as they are now; Flat: the originals (the mod off).
- VR always gets Window, no V-Sync, no frame generation, no dynamic resolution, Reflex off on
  NVIDIA, and the VR upscaling (`vr_aa.txt` or Automatic).
- The launcher log (`%LOCALAPPDATA%\TsushimaVR\launcher.log`) has one `graphics at Play:` line
  (the pick, same or new, the key, the counts) and one `graphics:` line per value: its value,
  where it came from, and whether it was written (with the old value). Picks log
  `graphics pick:`.

## Later

- **A Start menu shortcut** for the launcher and the safe mode launcher (the installer makes none yet).
- **Per-setting descriptions** on hover or under each row (a `hint` per `Setting`).
- **Profiles of mod settings** (for example "comfort" with room scale off), as files in a
  folder, applied as a set. The file contract stays.
- **A render scale for the headset**, when the mod has one (LAUNCHER-SETTINGS.md).
- **Detect the headset** (the OpenXR system name, through a short `xrGetSystemProperties`
  call in a child process), to say "Quest 3 through Virtual Desktop".
- **Per-monitor DPI** (v2) so the window rescales when dragged to another screen.
- **Keyboard cues**: only show the focus ring after the keyboard is used.
- **The game build**: the version is the pinned hash's label; a table of known hashes
  would name an unsupported version too.
- **Translations**: the words are in two files (`LauncherCore.h` and `Launcher.cpp`);
  move them to a string table first.

## Testing

- `build\bin\launcher_selftest.exe`: the table, the files, the profiles, the presets, the
  checks and their fixes, the report (with the System page's lines), the pages players and
  developers see, the Debug presets, and that Default is exactly the nine tested files
  (1845 checks at the time of writing).
- **Pictures**, safely: copy `TsushimaVR.exe` into a folder with an empty
  `GhostOfTsushima.exe` (it then uses that folder as the game, and the hash is not the
  supported one; or pass `--game <folder>`), set `TSUSHIMAVR_TEST_GRAPHICS_KEY`, start it with `--page N`
  (0 Home, 1 Graphics, 2 Mod settings, 3 Help, 4 System, 5 Debug, 6 Comfort, 7 Controls, with `--controls-tab N` for its tab) and
  `--no-update-check`, and capture the window with
  `PrintWindow` from a DPI-aware process. An empty `launcher_dev.txt` in that folder shows
  Mod settings and Debug; without it, 2 and 5 open Play. Posting `WM_COMMAND` with a
  card's id (320 to 324) shows a card chosen, and a Debug preset's (360 to 363) ticks its
  switches. Nothing is written unless Save or Play is pressed (the first start in a folder
  with no settings writes the tested ones).
- `build\bin\installer_selftest.exe [zip]`: hashes, DEFLATE, the zip reader, JSON,
  versions, the release list, the manifest, the decision, the dependency check, and installs
  into a fake folder with fake network and files: fresh, over an old install (backups,
  stale files, settings kept, loaders), rollback after a failure at any step, and zips that
  must be refused. With a real release zip it installs that too.
- **End to end**: `TsushimaVR.exe --install-latest --game build\fakegame --log build\fake_install.log`
  (a folder with an empty `GhostOfTsushima.exe`; never the real game folder).
- **As a new player**: `tools/dev_release.ps1 -Install` (see [RELEASE.md](RELEASE.md)).
- **In the headset**: the Performance and Quality cards, then mark them tested.
