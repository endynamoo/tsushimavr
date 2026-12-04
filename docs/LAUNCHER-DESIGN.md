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
|                  |  |VR. Very   | |VR. Lighter| |VR. 3840 | |VR, your| |On the| |
|   Help and logs  |  |High, 1440p| |FSR Bal.   | |FSR Qual.| |own     | |screen| |
|                  |  |Tested     | |Not tested | |Not test.| |Graphics| |Tested| |
|                  |  +-----------+ +-----------+ +---------+ +--------+ +------+ |
|                  |  Headset software [Windows' active runtime (Virtual Des.. v]|
|                  |  The PC software your headset connects through...           |
|                  +-------------------------------------------------------------+
|                  |                                               [Save] [PLAY] |
+------------------+-------------------------------------------------------------+
```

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

```n+------------------+-------------------------------------------------------------+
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
the keyboard scroll it (Tab keeps the focused row in view).

**Default** is the owner's tested settings: the nine switches marked `tested` in
`LauncherCore.h` (anchors, open hands, fingers, hand touch, self touch, room scale, real
hits, physical blocks, stereo in pairs) are on, and everything else is at the mod's own
default. That is `Default()`, so the button, a fresh install (no
`tsushimavr_launcher.ini` yet: the page shows the defaults, and Play writes them) and the
release zip (`--write-tested-settings`) are all the same, and every player starts as the
owner plays. Default does not touch graphics.


The 42 settings of `Settings()`, one row each. Numbers show their range on the right.
**Show advanced** (the few rows that are mostly for fixing how things look) and **Default**
are in the bottom bar only on this page.

### Help and logs (built)

```
Help and logs
When something goes wrong, the log says what the mod did in the last game.
[Open the log      ]  tsushimavr.log in the game folder, from the last time the game ran.
[Copy a report     ]  Copies the text below, to paste into a bug report.
[Open game folder  ]  Where the mod, its settings and its older logs are.
[Install guide     ]  What the mod needs, and how to install it.
+---------------------------------------------------------------------------+
| TsushimaVR report                                                         |
| release: 33cbe63          mode: VR        headset runtime: ...            |
| VR graphics: Recommended (0 0 2560 1440 0 3 5 1 0 0 1)                    |
| checks:  ok Game version: ...   PROBLEM ViGEmBus: Missing ...             |
| setting files: real_hits.txt room_scale.txt ...                           |
| end of tsushimavr.log: (the last 40 lines)                                |
+---------------------------------------------------------------------------+
[Uninstall...]  Removes the mod and puts back your own graphics settings.
```

The report is what a tester pastes into an issue: the release commit (from
`TsushimaVR\manifest.txt`), the mode, the runtime, the VR graphics, every check, the
setting files that are present, and the end of the log. It holds no user name: only the
game folder's settings and the runtime's path.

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

**After a crash or a bug** (built): Help and logs, **Copy a report**, paste it with what
happened.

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
LastLines, ReleaseCommit, Report             <--  the Help page and the clipboard
TabHint                                      <--  the pages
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
  checks and their fixes, the report, and that Default is exactly the nine tested files (673 checks at the time of writing).
- **Pictures**, safely: copy `TsushimaVR.exe` into a folder with an empty
  `GhostOfTsushima.exe` (it then uses that folder as the game, and the hash is not the
  supported one), set `TSUSHIMAVR_TEST_GRAPHICS_KEY`, start it with `--page N` (0 Play,
  1 Graphics, 2 Mod settings, 3 Help), and capture the window with `PrintWindow` from
  a DPI-aware process. Posting `WM_COMMAND` with a card's id (320 to 324) shows a card
  chosen. Nothing is written unless Save or Play is pressed.
- **As a new player**: `tools/dev_release.ps1 -Install` (see [RELEASE.md](RELEASE.md)).
- **In the headset**: the Performance and Quality cards, then mark them tested.
