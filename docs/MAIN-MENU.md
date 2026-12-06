# The title menu

The owner (0.2 Big Crunch): "decode the main menu so we can just make it say Start, Load, Quit,
and settings off to a corner."

**Status (2026-12-05, second pass):** the first version ran in bout 188 (flat): Start showed, and
New Game and Legends were blank. The real rows are in "The title's rows (bout 188)" below. The
second pass (branch `feat/main-menu-2`) acts on the **title world only**, so the pause menu is
never touched. It also blanks Sign in to PlayStation and Play Credits, and adds a **probe** to
find the row objects. `auto_continue.txt` (its own switch, off) goes from launch straight to
Jin. **Still a fallback:** blanked rows are still rows (gaps you can land on), and Options is
smaller but not in a corner. Taking rows out needs the row object's visibility. That is in the
menu's **scripts**, not in native code, so it needs the probe's run (see "Taking rows out").
The owner also asked for the beach as the background: see "The background".

**Straight to the title (2026-12-06):** the 24 s boot movie (Sony, the blue PlayStation montage,
PlayStation Studios, Sucker Punch, Nixxes) is skipped in the boot itself, on with no file
(`skip_splash.txt`, `off` plays it). See the last section.

Build: v1053.9.1110.1020 (`GhostOfTsushima.exe`, 29,413,840 bytes). Static work used pefile
and capstone on a copy of the exe. The game was not run. Confidence tags: **[static]** means
read from the code, **[live]** means seen in the game, **[guess]** means inferred.

## How the menu is built

### The UI is Sucker Punch's, driven by scripts

- There is no Scaleform or Flash. The exe has no `GFx` or `Scaleform` string. The UI is Sucker
  Punch's own object system: classes `CUi`, `CMenu`, `CMenuPageUi`, `CTextBox`, `CScrollBox`,
  `CDialogBox`, ... (class names at `+0x17BD608` on) with data types `UI_DATA`,
  `MENU_PAGE_UI_DATA`, `TEXT_BOX` ... (`+0x17B9960` on). Screens are drawn with the game's own
  passes (`UiDrawBox`, `UiDrawRing`, `UiIcon`) [static].
- The screens are an enum. Its names start at `+0x17BB800` (`OverlayTitleE3` is 0).
  `GameMenu` is 31, `Settings` 35, `PauseMenu` 57, **`StartupMenu` 63, `TitleMenu` 64,
  `TitleBasePage` 65** and `ConfirmationPopup` 82. The enum-to-name function is `+0x832530`
  [static; the numbers come from each name's place in the table, as in CUTSCENE-SKIP.md].
- What the title menu holds, and how its rows are picked, laid out and handled, is in the
  screens' **data and scripts** in the game's packages. It is not in native code. No native
  function builds a list of title rows. The words "New Game", "Continue" and "Legends" are
  not in the exe [static].
- The game's scripts call natives by descriptor (see CUTSCENE-SKIP.md, "The skip probe").
  Replaying the registrar (`+0xE7070..+0x32ADF1`) offline names 2606 natives and members. The
  UI ones include `IS_VISIBLE_FOR_GAMEPAD`, `IS_VISIBLE_FOR_MKB`, `ADD_IF_PLATFORM`,
  `SET_TEXT_DIRECT` (`CTextBox`, method `+0x97C570`), `IS_SELECTED`, `IS_OPTIONS_MENU`,
  `CAN_TRIGGER_AS_OPTIONS_MENU` and `LEGENDS_AVAILABILITY_STATE`. No `ADD_ITEM`- or
  `HIDE_ROW`-like native exists: the rows are objects in the screen's data, and their
  visibility is a property of each one [static, medium].

### The handlers

A second table of natives, named by a 64-bit hash, sits at `+0x1991xxx..+0x199Bxxx`. Its rows
are `{0, -1, ptr, hash, function}`, 0x28 bytes each. The hash is `+0x4E0870`: lower case, then
`h = h * 101 + c`, with `"nil"` giving -1. These names were matched by hash [static, high for
the names]:

| Name | Native | Calls |
|---|---|---|
| `NewGame` | `+0xD09060` | `+0x9933C0` -> `+0x525C40(+0x1CF52B0)` |
| `NewGamePlus` | `+0xD090A0` | `+0x9933D0` -> `+0x525CB0(+0x1CF52B0)` |
| `QuitGame` | `+0xD116F0` | `+0x994ED0` -> the platform layer's (Nixxes') quit, vtable `+0x90` |
| `LangText` | `+0xD0ADE0` | the text language (`[+0x149C778]`) |

`+0x1CF52B0` is a game-wide state object, also read for the large-font option [guess].
Continue, Load and Options were not matched: their names are not known, and these hashes need
a name to test. Reaching them from the mod is not needed for this feature. The title script
calls them when a row is picked.

The window's own quit (Alt+F4, "Quit request confirmed by user") is Nixxes' at `+0x4255B0`.
It is not the menu's Quit Game.

### The text: text ids and the language package

- Every text in the UI is a **text id** (tbid, 64-bit). It is looked up in the language
  package `lang_<language>_text`. The name is formatted at `+0x4E18E0` from the language
  number `[+0x149C778]` (`+0x1128C90` holds the language names), and the package is loaded at
  `+0x50FFF0` [static].
- **The lookup is `+0x4F1EF0`** (`GetText(out, tbid, dict, flag)`) [static, high]:
  - A platform remap comes first. Rows of 0x20 bytes run from `+0x149BE20` to `+0x149C760`:
    `{tbid, alt, alt, alt}`. The alt is picked by flags `+0x149D218` and `+0x1DD4C6C`
    (PC/Steam Deck variants [guess]).
  - Then the entry is found with `+0x4F1C50(+0x149BE08, tbid)`; the text is `[entry + 8]`.
  - It returns a refcounted string (count at `+0`, UTF-8 from `+4`).
  - 19 places call it.
- The English package has these labels (each a separate text) [static, read from the
  package]: "New Game", "Continue", "Load Game", "Quit Game", "Options", "Legends",
  "Enter Legends Mode", "Iki Island", "New Game+". The package has no "Settings" or "Credits".
  Which of them the title menu shows, and in what order, is not known until the log below
  shows it. Continue shows only with a save [guess, as on PS5].

### Where the text is laid out (the hook)

`+0x97AA30` is **`CTextBox::Layout(box)`** [static, high]:

- It takes the box's text id `[box + 0x1B8]` (-1 means none). With an id, the text comes from
  `+0x4F1EF0(out, tbid, [box + 0x248], 1)`. Without one, the box's own string
  `[box + 0x1C0]` is used.
- An empty text skips the layout (`+0x97AB66`).
- Otherwise the text, as UTF-8 in `r8` (`lea r8, [rbx + 4]` at `+0x97AC21`), goes to the glyph
  layout `+0x5A8610` (the call at `+0x97AC57`). The other arguments: the box's rectangle
  `[box + 0x234..0x240]` (x0, y0, x1, y1), `[box + 0x1F0]`, `[box + 0x250]`, and the **font
  size** in `xmm6`. The size is the font's (`[[box + 0x28] + 0x98]`, or a per-language one at
  `[[box + 0x28] + 0xD8]`) times the large-font factor `[box + 0x298]` (`+0x29C` on a Steam
  Deck). It is stored to the stack at `+0x97AC4B`.
- The layout runs again only when the box is marked dirty (`[box + 0x269]`, set by
  `+0x97AE00` and `SET_TEXT_DIRECT`). It does not run every frame.

**The mod's hook** is a mid hook at `+0x97AC41`. That is after `r8` is set and before `xmm6`
is stored, so both can be changed there; `rdi` is the box. Two checks guard it:

- the 82 bytes `+0x97AC0A..+0x97AC5B` (up to and including the layout call);
- `mov rbp, [rcx + 0x1B8]` at `+0x97AA3D`, which confirms the text id's offset.

If either check differs, no hook goes in and the menu stays the game's. Every text box in the
game goes through this hook, so the mod acts only on **the title** (next section).

### Which screen is the title: the title world

- The title menu's background (the katana in the pampas grass under storm clouds) is **a world
  of its own, `ghost_title`** [static, high]. `+0x50FB20` logs "WarpForTitleWorld" and loads
  it through the warp at `+0x918350`. The game object is a global at **`+0x1ED1FD0`**.
  `+0x1E948` holds a world name to load instead (a refcounted string, emptied at `+0x59A6E0`
  and `+0x598B30`). When it is empty, the name comes from a lookup at `+0x7B7170(+0x14B44E0)`.
- **`+0x50FD50` is IsTitleWorld(game)**: `[game + 0x1E9C8] == 0x0362F519A3D60AEA`. That
  value is the name hash of `ghost_title` (`+0x4E0870`, checked in the selftest). The warp
  sets `+0x1E9C8` at `+0x59C276` and clears it to -1 at `+0x59C25B`. Its callers use it to
  skip game settings while on the title (for example `+0x659EF0`, `+0x7FF770`).
- The mod checks the 21 bytes of `+0x50FD50`, and the `lea rcx, [rip + ...]; call +0x50FD50`
  at `+0x659EF9`. It takes the game object from that lea and reads the hash. **The rules act
  only while the title world is loaded.** The pause menu's labels (Play, Feats, Map, Journal,
  Gear, Options and the rest) are never changed in the game.
- If the check fails, or a title-only row (Continue, New Game, Legends, Sign in, Credits) is
  laid out outside the title world before any gameplay, the log says so. The mod then falls back
  to the first version's test: the menu camera (`View::SetPose` returning to `+0xA38D31`
  [live]), or no gameplay camera yet since the start.
- The pause menu's tabs are laid out once while the title is up (bout 188, at 18.67 s: Play,
  Feats, Options ...). Layout runs only when a box is dirty, so the pause menu's own Options
  box may still come out small until something re-lays it out. Only the size is affected.

## The title's rows (bout 188, flat, English) [live]

| Row (top to bottom) | Text id | Default now |
|---|---|---|
| Continue (only with a save) | `0xFE3E47F90C9918E1` | renamed **Start** |
| New Game | `0xFE426F039473C467` | blanked (Start is Continue), else **Start** |
| Enter Legends Mode | `0xD82C163F416324FF` | blanked |
| Load Game | `0x898B69045E7B4ED8` | kept |
| Sign in to PlayStation | `0x0A6145634473DCF3` | **blanked (new)** |
| Options | `0x2DC8A40FEEBA5FF2` | small, x0.7 |
| Play Credits | `0x6C24860C73B6803F` | **blanked (new)** |
| Quit Game | `0x91801F22B4022E71` | kept |

The ids are in `MainMenu.h` (`IsTitleRow`, `IsTitleOnlyRow`). The notice "Sign in to
PlayStation to start earning Trophies ..." (top right) is a separate text, not a row; it is kept.

## What `main_menu.txt` does

With the file there, the hook goes in. It goes in the first time the file (or
`auto_continue.txt`) is seen, and stays in. Without the file the labels are the game's. On the
title, each label the rules name is changed when it is laid out:

| Label (any case) | Default rule | Result |
|---|---|---|
| Continue | rename to Start | **Start** (continues the save: the Big Crunch goes on) |
| New Game | rename to Start, unless Continue is in the same menu | **Start** with no save; blanked when Continue is there |
| Legends, Enter Legends Mode, Iki Island, New Game+, Sign in to PlayStation, Play Credits | blank | the row shows no text |
| Options | small, 0.7 | its label at 70% of the font size |
| Load Game, Quit Game | none | kept |

Each label is logged once per menu (`mainmenu: label "..." (text id 0x..., box ...)
renamed/blanked/made small/kept`). A blanked label is laid out as one space, because the game
never lays out an empty one.

`main_menu.txt`, one rule a line (`#` comments; an empty file means the defaults):

```
rename Continue = Start
rename New Game = Start unless Continue
hide Legends            # blank the label
small Options 0.7       # its font size x 0.7 (0.3 to 1)
keep Options            # take a default rule away
defaults off            # start with no rules
log 0                   # log only the labels that were changed
probe                   # the title rows' memory in the log (see "Taking rows out")
```

The pure part is [`src/game/MainMenu.h`](../src/game/MainMenu.h), with `main_menu_selftest`
(73 checks). The hook is [`src/game/MainMenuGame.cpp`](../src/game/MainMenuGame.cpp). Both
switches are in the launcher's dev list (`LauncherCore.h`) and in `tools/uninstall.ps1`.

## What the title looks like now, and what is still a fallback

With the defaults and a save, the title reads, top to bottom:

```
START
(blank)            New Game: picking it starts a new game
(blank)            Enter Legends Mode: picking it enters Legends
LOAD GAME
(blank)            Sign in to PlayStation: picking it opens the PSN sign-in
OPTIONS            (small)
(blank)            Play Credits: picking it plays the credits
QUIT GAME
```

- **Done as asked:** the words. Only Start, Load Game, Quit Game and a small Options are shown.
  The pause menu is untouched.
- **Fallback:** the four blank rows are still rows. Their spacing stays, the cursor can land on
  them (the highlight brush shows on an empty row), and picking one does what the row did.
  Options is smaller but in its place, not in a corner.
- **Not done: cursor skipping.** The cursor is the title script's own state. No native
  function moves it, and the rows have no native "enabled" flag (next section). Skipping rows
  needs the field the probe finds. Faking it with extra Down presses would need to know where
  the cursor is, which is the same field.

## Taking rows out and Options to a corner (researched; the probe finds the rest)

What the static work found [static]:

- Every UI object is a scene object. **Its parent is at `+0x38`**: `+0x93B370` composes the
  world transform from `[obj + 0x38]` when `[obj + 0xF4]` is set, with the parent's joint at
  `+0xF0`. The local transform is `+0x100..+0x12F` (rotation, position, scale), set from the
  object's data at `+0x93A3B0`. The world transform is `+0x150..+0x18F` (translation at
  `+0x180`), with the previous one at `+0x190..+0x1CF`. The text box's data is at `+0x28`, and
  its rectangle is local (`+0x97ACD0` sets `+0x234..+0x240` from the data's size).
- The vtable slot `+0x20` returns the type id. CTextBox (vtable `+0x121E728`) is `0xFD`. Types
  `0x0A..0xDB` take the fast path in `+0x93C190`.
- **The UI virtuals call the scripts.** CUi's slots `+0x80..+0x128` are thin stubs. Each calls
  `+0x7E0A60` with an event index (`0x08`, `0x09`, `0x10`..`0x15`, `0x19`, `0x28`, `0x30`
  ...), which runs the screen script's handler. Selection, the highlight and the row list are
  script state. The layout kinds (`PlaceVert`, `GridByRow` ... at `+0x17BB7A8`) are only read
  by index from data. No native function takes a row out.

So a row is removed by changing what the script lays out, which is not reachable statically. The
**probe** (`probe` in `main_menu.txt`) gets the live structure from one flat run:

1. When a title row is laid out, it logs the box's first 0x300 bytes, its vtable and type id,
   and its parent chain through `+0x38` (8 levels, each with vtable and type id). It also dumps
   the first two parents in full (0x300 bytes each). The row object and the menu list are
   expected among them.
2. It then **watches** those objects (up to 24) every 100 ms while the title is up. It logs each
   byte range that changes (`changed "Load Game" box's parent 1 +0D0..+0D4: 00 00 00 00 -> 01
   00 00 00`). Bytes that change more than 4 times (animations) are dropped as noise. There are
   at most 800 lines a launch.
3. Moving the cursor down and up shows which bytes follow the selection, either a per-row
   "selected" flag or a menu index. A shown/visible flag is found the same way, by comparing a
   blank row's object with a kept one.

The next step, once the probe's log is in:

- **remove a row:** set its visibility flag, or its "skip" flag if the layout honours one, then
  re-dirty the layout;
- **skip blank rows:** watch the selection field and move it past a blank row in the direction
  the player went;
- **Options to a corner:** offset the Options row object's local position (`+0x110`) after the
  layout places it. The highlight moves with the row object, not with the label.

## Auto-continue (`auto_continue.txt`, off with no file)

The owner's next request: from launch straight to Jin. It is separate from the alpha and from
`main_menu.txt`; either file installs the hook.

- When the **title world** shows a **Continue** row (text id `0xFE3E47F90C9918E1`, so there
  is a save), the mod waits 2.5 s for the menu's intro, then confirms once. Continue is the top
  row and has the cursor when the title opens.
- **The confirm:** in VR, the virtual pad's A (`input::PressA`). Flat, the **Enter** key
  through `SendInput`, only while the game's window is in front.
  No native Continue handler was matched: its name is not known (see "The handlers").
- **Once a launch**, and **never after gameplay** has been seen. A player back at the title
  from the pause menu picks for himself. If the title is still up 3 s later, there is one more
  try. Keyboard or mouse input of the player's own **cancels** it: before the first press he is
  using the menu himself. A gamepad is not seen by `GetLastInputInfo`.
- **No Continue row** (no save): nothing is pressed, and the simplified menu shows.

`auto_continue.txt` (empty is the defaults):

```
delay 2.5        # s after Continue shows (0.5 to 20)
presses 2        # tries while the title is still up (1 to 5)
gap 3            # s between tries (1 to 20)
key enter        # flat: enter, space or e
```

The log: `mainmenu: auto-continue: the title shows Continue ...`, `... confirm the Enter key
(try 1 of 2)`, then `... done (the title is gone: loading; 1 press)`.

**Risk:** a mouse hovering over another row may hold the selection there. GoT's menus follow
the mouse only when it moves [guess], and any move cancels the press. If Enter is not the confirm key
on this build, `key space` or `key e` changes it.

## The background: the beach instead of the katana in the grass

The owner wants the title's background to be "the fallen katana at the beach after his uncle is
knocked out", with Start flowing from there into play with no cut. What was found [static]:

- **The background is a world, not a video or a camera shot:** `ghost_title`, loaded by
  WarpForTitleWorld (`+0x50FB20`). It has its own scene, camera and menu script [scene and
  script: guess, from the warp]. The exe names one movie, the splash (`SplashMovie`,
  `splash_pc`); nothing ties a video (`%s.webm`) to the title.
- The game object's `+0x1E948` names a world to load instead of the default. Pointing the title
  at the open world (Komoda beach is in the main world) would load the whole island **with no
  title script**. That means no menu, no menu camera, and the first warp's set-up skipped. That
  is not a safe patch. A beach shot inside `ghost_title` would need a **new world package**,
  which is game-derived data the mod cannot ship (no-unshippable-dependencies rule).
- **What would work:** go around the title instead of re-dressing it. Boot, load the Big
  Crunch save that stands on the beach (0.2a: `docs/CRUNCH-START-RESEARCH.md` on
  `feat/task-dump`, "a save just after the intro ... on the beach"), and open the **pause
  menu** over the live scene, cut down to Resume (= Start), Load, Quit and Options in a corner.
  Start then is "close the menu": the same scene, no load and no cut. `auto_continue.txt` is the
  first half, from the title straight into the save. The second half (pressing START once Jin's
  first gameplay image is in, and cutting the pause menu down) uses the same hook, scoped to
  the pause menu by its own text ids (the bout 188 log has them).
- **How the two connect:** the 0.2a start-point is the task-graph work that puts a new game at
  the beach moment (Jin wakes on Komoda beach, his katana in the sand). With that save in place,
  auto-continue plus "pause menu as title" gives the requested look: the beach behind the
  menu, and Start flows into play. Without the task-graph work, the save has to come from a
  real play to that moment. The task completion is not built here.
- Not built in this pass: the "pause menu as title" step (START press after the first gameplay
  image, and the pause menu's rows cut down). It needs the probe's run first (the pause menu is
  a tab bar of Play, Feats, Map ..., with rows of its own), and the owner's yes on the design.

## What the owner should check (flat screen)

1. Put `main_menu.txt` in the game folder with one line, `probe`. Start the game from the
   launcher and wait on the title menu.
2. Look: the rows read **START**, a gap, a gap, **LOAD GAME**, a gap, **OPTIONS** (small), a
   gap, **QUIT GAME**. The "Sign in to PlayStation" and "Play Credits" rows are blank now.
3. For the probe: press **Down** slowly 7 times, then **Up** 7 times (about one press a second),
   then wait 5 s. Do not pick a blank row.
4. Pick **Start**: it continues the save. Open the pause menu: its tabs and Options are the
   game's (unchanged; at worst Options is small).
5. Send `tsushimavr.log`. The lines to read:
   - `mainmenu: the title world check is there (game object +0x1ED1FD0 ...)` and `hook ...
     ready`;
   - `mainmenu: probe: "<row>" box ... parents (+0x38): -> [1] ... -> [2] ...`, the chain
     with vtables and type ids;
   - `mainmenu: probe:   +000 ...` dump lines (the boxes and the first two parents);
   - `mainmenu: probe: changed ... +XXX..+YYY: old -> new` while the cursor moves. These are
     the selection field.
6. Auto-continue (separately): put an empty `auto_continue.txt` in the game folder, keep the
   mouse still, and start from the launcher. With a save, the game should go from the title to
   the loading screen by itself about 2.5 s after the menu shows. The log has `auto-continue:
   ... confirm the Enter key (try 1 of 2)` and `... done (the title is gone: loading ...)`.
   Return to the title from the pause menu: nothing is pressed (`gameplay came first`).
7. Without the files, the title is the game's again from the next time it is opened.

## Straight to the title (`skip_splash.txt`, on with no file)

The owner: "I wanna get rid of first blue splash, sony splash, and any intro video. I want it to
load straight to the main menu." Build v1053.9.1110.1020. The work was static (pefile and
capstone on a copy of the exe, ffprobe on a copy of the movie). The game was not run.

### What plays at boot, in order

Everything from the first image to the title is **one movie**,
`movies/cutscene/splash_pc.webm`. It is VP9, 1920x1080, 29.97 fps and **24.0 s** long
[static, ffprobe and its frames]:

| Time in the movie | What shows | The owner's name for it |
|---|---|---|
| 0 to 5 s | "Sony Interactive Entertainment presents", white on black | |
| 5 to 10 s | a blue montage (Jin, a Mongol, the PlayStation shapes in blue light) | "the first blue splash" |
| 10 to 12 s | the PlayStation Studios logo | "the Sony splash" |
| 12 to 17 s | Sucker Punch | |
| 18 to 24 s | Nixxes | |

- **No health or epilepsy notice** exists on PC. The boot's states have none (below). The
  English text package has no "photosensitive", "epilep" or "seizure" text, and the exe has
  none either [static].
- **No intro or attract video** plays before the title. The title's background is a world
  (`ghost_title`), not a video (see "The background"). The other movies are cutscenes,
  tutorials and Legends videos, played in the game:
  `movies/cinematic2d/` (14 `.webm`), `movies/cutscene/` (`splash_pc.webm`, `v_credits.webm`
  and 29 story movies), `movies/tutorial/` (202), `movies/uifullscreen/` (5). All are
  `.webm`. There are no `.bk2`, `.bik` or `.usm` files.
- **No splash window before D3D.** The exe has three bitmaps: a 790x445 picture of Jin on
  white and gold (resource 105) and two strips, which are used by the MFC dialogs (Nixxes'
  settings and error boxes). None is blue, and none is drawn at a normal boot [static, guess
  for when the dialogs show]. Before the movie the game draws about 1 s of black (the boot's
  Start and BeginSound states, logged below). In the headset the launcher's pre-game shows
  black until the game takes the headset.

### The boot's state machine

`SetState(boot, state)` is **`+0x5A2230`** and the per-frame update is **`+0x5A24F0`**. The
state is `[boot + 0x30]`. The names are in a table at `+0x14A2810` [static, high]:

| # | State | What it does |
|---|---|---|
| 0 | Pending | goes to Start |
| 1 | Start | picks the movie's name in `[boot + 0x38]`. That is `"splash_pc"`, or `"v_sp_logo"` when `[+0x149C770 + 0x5C] == 2` (a platform value; the file is not on PC). It also covers the screen in black (`+0x7281F0` [guess]). Its update waits for the user (`[+0x149C824] != -1`) and starts the trophies and KickStarter steps (`+0x5A2450` on `boot + 0x48`) |
| 2 | BeginSound | loads the sound banks (`+0x5B77A0`). Its update waits for them (`[+0x20B6C2C] == 3`), then **`mov edx, 3; call SetState`** at `+0x5A257C` |
| 3 | SplashMovie | entry `+0x5A1FD0`: makes the movie (`+0x7A24B0`) into `[boot + 0x40]` and plays it (`+0x7A2880`), and makes an input context into `[boot + 0x58]`. Its update ends it when the movie is over (`+0xABCD60`), or on the game's own skip (input `0x33`, only when the byte `+0x1CF5359` is set) |
| 4 | WaitAllSound | waits for the sound banks again (the same `[+0x20B6C2C] == 3`) |
| 5 | WaitTrophies | waits for `[boot + 0x48] > 1` |
| 6 | WaitKickStarter | waits for `[boot + 0x48] == 5` |
| 7 | Finalize | removes the black cover (`+0x728150` [guess]), frees `[boot + 0x58]` (null is fine), then **WarpForTitleWorld** (`+0x50FB20`, the title) |
| 8 | Done | |

GoTFix ("Skip intro video", the only PC skip found besides replacing the file) turns
Start's `je` at `+0x5A22D8` into a `jmp`. The name then becomes `"v_sp_logo"`, a movie that is
not on PC, so the movie fails to load and the boot goes on [guess, from its patch]. "Fast Launch (Skip Startup
Videos)" on GamePressure is a replacement `splash_pc.webm`. The game has no launch argument
or config key for the intro. The exe's arguments are `-benchmark`, `-nolauncher`,
`-noStreamline`, `-allowDRSVsync`, `-fsrDebugDraw`, `-pixelAspectRatio`,
`-enablesteamoverlay`, `-disablesteamoverlay`, `-unlockReflexOptions` and
`-disallowDLSSGOffInMenu`, and no string names a skip [static]. (`DISABLE_CAN_SKIP_INTRO`
and `DisableSkipMovie` are script natives for the story's movies, not the boot.)
Replacing the game's file is ruled out (no game-derived files, and the game's own files are
never touched).

### What the mod does

**One redirect in the boot.** A mid hook on SetState's first instruction (`push rbx; sub
rsp, 0x20`) changes the state asked for from **SplashMovie (3)** to **WaitAllSound (4)**. The
movie is never made: no file is opened, nothing is decoded, and no input context is made.
WaitAllSound, the trophies and KickStarter waits, and Finalize's title warp run as the game
has them. Only BeginSound's update asks for state 3 (`+0x5A257C`). The other calls into
SetState are Start, or "the next state" from 3, 5, 6 and 7.

- **Checks** before the hook goes in: SetState's 68 bytes up to its jump (`+0x5A2230`), the
  entries' jump table (`+0x5A2424`, state 3 at `+0x5A23BB` and 4 at `+0x5A2274`), state 3's
  entry (`jmp +0x5A1FD0`), BeginSound's `mov edx, 3; call SetState`, and the name table's
  fourth entry (`"SplashMovie"`). If one differs, no hook goes in and the log says
  `splash: NOT available ...`. The splash then plays.
- **The log** of every boot (on or off): a second mid hook on the update (`+0x5A24F0`, with
  its own 58-byte check) logs each state as the boot reaches it, with the seconds since the
  game's process started: `splash: boot state Finalize at 6.9 s since the launch (the title
  world loads next)`. With the skip, there is also `splash: the boot asked for SplashMovie
  after BeginSound: sent to WaitAllSound instead at ...`.
- **`skip_splash.txt`** (a development switch; the launcher never writes it): no file, an empty
  one, or `on` skips. **`off`** plays the splash. `#` starts a comment, and the last word wins.
  The file is read once at start (the boot runs once). In **safe mode** the splash plays.
- The pure part is [`src/game/SplashSkip.h`](../src/game/SplashSkip.h) (the file, the state
  names, the redirect), with `splash_skip_selftest`. The hooks are
  [`src/game/SplashSkipGame.cpp`](../src/game/SplashSkipGame.cpp). The switch is in the
  launcher's dev list (`LauncherCore.h`, checked by `launcher_selftest`) and in
  `tools/uninstall.ps1`.

**With the rest of the mod at boot:** nothing else changes. The floating screen is placed in
front at the start as before ("menu, map or loading"), and it shows the black, then the title.
`main_menu.txt` acts on the title as before. `auto_continue.txt` waits 2.5 s from when
Continue shows, which is now earlier. The movie hook (`patterns: movie player running`,
used by the cutscene POV) no longer fires at boot.

**What cannot be skipped:** nothing on the list. What is left is the boot's own waits
(sound banks, the trophies and KickStarter steps) and the title world's load. These ran
under the movie before; now they run on black.

**Timing.** Bout of 2026-12-06 01:09 (the splash played): the ASI was in at 0.0 s, the game's
first image at 4.2 s, the movie started at 5.2 s, and the title's labels were laid out at
32.4 s. That is the movie's 24 s plus 3.2 s for the title world. With the skip, the title
should show at about **8 to 12 s** after the ASI is in, about 10 to 14 s from the launch.
This is a guess: the trophies and KickStarter waits ran hidden under the movie, so their own
length is not known. The `splash: boot state ...` lines give the real numbers.

### What the owner should check

1. No file needed (on by default). Start the game from the launcher, flat or in the headset.
2. **Expected:** black for a few seconds, then the title (the katana in the grass, the menu).
   No Sony, no blue PlayStation montage, no Sucker Punch and no Nixxes logo. The sound of the
   title plays as before.
3. In `tsushimavr.log`:
   - `splash: straight to the title: ON (no skip_splash.txt: the default) ...; the boot's
     states logged: yes`;
   - `splash: the boot asked for SplashMovie after BeginSound: sent to WaitAllSound instead at
     N s since the launch`;
   - `splash: boot state Finalize at N s ...` and `boot state Done at N s ...`;
   - no `patterns: movie player running` line before the title.
4. Pick Start: the game loads the save as before, and the pause menu, Options and Quit work.
5. To check the way back: write `off` in `skip_splash.txt` in the game folder and start
   again. The 24 s splash plays (`splash: straight to the title: off (skip_splash.txt says
   off) ...` and `boot state SplashMovie ... (the boot movie plays: 24 s)`). Then delete the
   file.
