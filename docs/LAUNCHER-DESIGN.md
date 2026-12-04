# The launcher: design

`TsushimaVR.exe` is the first thing a player opens. It has one job before the open alpha
(Friday 2026-12-04): **get a new player from the zip to the headset without reading
anything else**, and give a tester a way to send what went wrong. This page is the plan:
the screens, the look, the words, and the code behind them. What is built is marked
**(built)**; the rest is **(later)**.

Screenshots of the built version: `build\shots\*.png` (not committed; see "Testing" below).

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

The window is 960 x 640 at 100% (it scales with Windows' DPI; at 150% it is 1440 x 960,
which fits a 1080p screen). A side bar on the left, the page on the right, and a bottom
bar with Save and Play that is always there.

```
+------------------+-------------------------------------------------------------+
| TsushimaVR       |  Ready to play in VR.                         [Check again] |
| alpha, 33cbe63   |  Game folder  D:\Steam\...\Ghost of Tsushima    [Browse...] |
|                  |                                                             |
| > Play           |  ✓ Game version  Supported (v1053.9.0623.1807)              |
|   Graphics       |  ✓ The mod       tsushimavr.asi is installed.               |
|   Mod settings   |  ✓ ASI loader    d3d12.dll loads the mod.                   |
|                  |  ✗ ViGEmBus      Missing: the controllers cannot... [Get ViGEmBus]
|                  |  ✓ Visual C++    The 2015-2022 runtime is installed.        |
|                  |  ✓ Headset       Windows' active runtime is Virtual Desktop.|
|                  |                                                             |
|                  |  How to play                                                |
|                  |  +-----------+ +-----------+ +---------+ +--------+ +------+ |
|                  |  |Recommended| |Performance| | Quality | | Custom | | Flat | |
|   System         |  |VR. Very   | |VR. Lighter| |VR. 3840 | |VR, your| |On the| |
|   Help and logs  |  |High, 1440p| |FSR Bal.   | |FSR Qual.| |own     | |screen| |
|                  |  |Tested     | |Not tested | |Not test.| |Graphics| |Tested| |
|                  |  +-----------+ +-----------+ +---------+ +--------+ +------+ |
|                  |  Headset software [Windows' active runtime (Virtual Des.. v]|
|                  |  The PC software your headset connects through...           |
|                  +-------------------------------------------------------------+
|                  |                                               [Save] [PLAY] |
+------------------+-------------------------------------------------------------+
```

### Who sees which page (built)

| Page | `--page` | Players | With `launcher_dev.txt` |
|---|---|---|---|
| Play | 0 | yes | yes |
| Graphics | 1 | yes | yes |
| Mod settings | 2 | no | yes |
| Help and logs | 3 | yes | yes |
| System | 4 | yes | yes |
| Debug | 5 | no | yes |

`launcher_dev.txt` next to `TsushimaVR.exe` (`DevLauncher()`) makes it a development
launcher. Without it (every player in the alpha) the side bar has Play and Graphics at the
top and System and Help and logs at the bottom; Mod settings and Debug are not in it, and
`ShowPage` and `--page` send a hidden page to Play (`PageShown`, `OpenPage` in
`LauncherCore.h`, tested). Both hidden pages are still built, so Save and Play write every
setting and diagnostic switch as the files had them: a player's Save changes none of them.
A first start in a folder with none of the mod's settings writes the tested ones
(`FirstStart`).

### Play (built)

- **The summary line**: "Ready to play in VR.", "Ready to play flat.", "2 things to fix
  before playing in VR.", "Find the game first." or "Checking...". Green when ready, red
  when not.
- **Game folder** with Browse, and **Check again** (after installing ViGEmBus, say).
- **The checks**, one row each: a mark (✓ ✗ ! …), what, what was found, and a fix:

  | Check | Problem when | Fix button |
  |---|---|---|
  | Game | not found through Steam or next to the launcher | Browse... |
  | Game version | the exe's SHA-256 is not the pinned build: the mod stays off | none: wait for an update |
  | The mod | `tsushimavr.asi` is missing | How to install (opens `TsushimaVR-INSTALL.md`) |
  | ASI loader | no ASI loader in the game folder | How to install |
  | ViGEmBus | the service is not installed | Get ViGEmBus (its releases page) |
  | Visual C++ | the 2015-2022 x64 runtime DLLs are missing | Get the runtime (`aka.ms/vs/17/release/vc_redist.x64.exe`) |
  | Headset | no OpenXR runtime is registered | none: "install your headset's PC software" |
  | Game running | a note, not a problem: graphics change after it closes | none |

  Flat only needs the game. VR needs everything. **Play** with something missing for VR
  asks "VR will not work yet: ... Start the game anyway?" (No is the default).
- **How to play**: five cards. One is lit.

  | Card | Mode | Game graphics | Tested |
  |---|---|---|---|
  | Recommended | VR | Very High, 2560 x 1440 borderless, no upscaling, FSR native AA, lens effects off (`tools/vr_graphics.ps1`) | yes |
  | Performance | VR | as Recommended, with FSR Balanced and the lighter effects (shadows, reflections, fog, particles) | not yet |
  | Quality | VR | 3840 x 2160, FSR Quality, Very High | not yet |
  | Custom | VR | what the Graphics page has; the card opens it | - |
  | Flat | flat (`flat_mode.txt`) | the player's own, as before the launcher | yes |

  A card is lit by `MatchPreset`: change a value on the Graphics page and Custom lights up.
  The untested cards say so in amber. **Test Performance and Quality in the headset before
  the beta** and mark them tested in `PresetText`.
- **Headset software**: Windows' active OpenXR runtime, or any installed one
  (`xr_runtime.txt`). Greyed out for Flat.

### Graphics (built, restyled)

As before: VR or Flat, "don't change my graphics", display mode, resolution, upscaler and
its quality, AA, quality (Don't change, Very High, Very High with lighter shadows and
effects), V-Sync and frame generation (flat only), lens effects, and "put back the graphics I
had before". After the owner's feedback the words are plain: no "recommended", "tested" or
"the game's preset" on this page; the cards on Play fill in the VR set. Graphics have no
Default button: the cards are their defaults.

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

1. Unzip into the game folder, open `TsushimaVR.exe`. It finds the game next to itself.
2. The summary says what is missing. Each row has its button: Get ViGEmBus, Get the
   runtime. Install, then **Check again**. The line turns green.
3. Pick the headset software if it is not Windows' active one.
4. The **Recommended** card is lit already, and the mod settings are the defaults (the
   owner's tested ones).
5. **Play**: the launcher writes the files and the graphics, starts Steam's
   `steam://rungameid/2215430`, and closes.

**Returning player** (built): the launcher opens on Play with everything as it was saved.
The line is green, the card is lit: one click on Play. To go flat, click **Flat**, Play.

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

## Updates of the mod (later)

Not for the alpha: the alpha is a zip, and a new zip is unzipped over the old one. For the
beta:

1. The launcher reads `TsushimaVR\manifest.txt` (built: the commit in the side bar and the
   report).
2. **Check for an update** (later): one HTTPS GET (WinHTTP) of a small `latest.txt` from
   the project's GitHub releases: the commit, the zip's URL and its SHA-256. Only when the
   player presses the button, or once a day if they turn that on. No telemetry.
3. **Update** (later): download the zip to `%TEMP%`, check its SHA-256, close if the game
   runs, unzip over the game folder (keeping the setting files, which the zip only adds
   when they are missing), and restart the launcher. The files that it replaces are the
   ones in the manifest, so an update can also remove a file that a release dropped.
4. The game build check already guards against a Steam update of the game: the mod stays
   off, and the line says so.

## Later

- **Updates** (above).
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
  supported one), set `TSUSHIMAVR_TEST_GRAPHICS_KEY`, start it with `--page N` (0 Play,
  1 Graphics, 2 Mod settings, 3 Help, 4 System, 5 Debug), and capture the window with
  `PrintWindow` from a DPI-aware process. An empty `launcher_dev.txt` in that folder shows
  Mod settings and Debug; without it, 2 and 5 open Play. Posting `WM_COMMAND` with a
  card's id (320 to 324) shows a card chosen, and a Debug preset's (360 to 363) ticks its
  switches. Nothing is written unless Save or Play is pressed (the first start in a folder
  with no settings writes the tested ones).
- **As a new player**: `tools/dev_release.ps1 -Install` (see [RELEASE.md](RELEASE.md)).
- **In the headset**: the Performance and Quality cards, then mark them tested.
