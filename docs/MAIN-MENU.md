# The title menu

The owner (0.2 Big Crunch): "decode the main menu so we can just make it say Start, Load, Quit,
and settings off to a corner."

**Where it stands at 0.2 (2026-12-09):** in VR the title is no longer the player's menu. The
mod ships `main_menu.txt` with `vr on`: the **VR main menu** in the boot's realm (Continue, Load,
New game, Auto load; [VR-MAIN-MENU.md](VR-MAIN-MENU.md)) calls the game's own loads, and in play
the controller's menu button opens the mod's VR menu, whose Game menu row reaches the game's
pause menu (`menu_button.txt`). Whether one of the game's menus is up is now decided by its menu
screens ([GAME-MENU.md](GAME-MENU.md)), not the menu camera or the pause count. The boot menu
below (`boot_menu.txt`) stays a developer switch, off with no file. The passes below are the
history of the title's decoding; their "NOT run in the game yet" lines are as they were then.

**Status (2026-12-05, third pass, branch `feat/main-menu-3`, NOT run in the game yet):** the
probe's run (bout 190, flat) decoded the rows: the row objects, the list that holds them, their
places, and how the highlight shows. No cursor field was found (see "The cursor"). The third
pass uses what was found:

- **Rows taken out:** the kept rows move up into the blanked rows' places (Start, Load Game,
  Quit Game one under the other, no gaps); the blanked rows move off the screen.
- **The cursor skips them:** when the highlight lands on a blanked row, the mod presses Down or
  Up once more, the way the player went.
- **Options in a corner:** its row moves to the bottom right; the cursor still reaches it (it
  stays between Load Game and Quit Game in the menu's order).
- **Auto-continue calls the game's own load** of the newest save (UserLoadSlot's function), on
  the game's thread, once. The input press stays as the fallback and no longer presses twice.

Every write is behind byte and shape checks, and the game's own places are given back if the
game keeps moving a row back. Confidence: the structure is [live] (bout 190); that writing the
rows' places moves them on screen is [guess, medium]; the load call is [static, high] for the
call itself and [guess, medium] for "Continue = the newest save".

**Fourth pass (2026-12-05, branch `feat/main-menu-4`, NOT run in the game yet):** bout 193
(VR, the controller) showed the collapse and the Options corner working ("the menu looks
great"), but the cursor still stopped on the hidden rows: none of the mod's five presses moved
it. The cause and the new skip are in "The skip, fourth pass (bout 193)" below: the press now
waits until the player's stick is let go, is checked against the highlight, and is repeated
once for each blanked row in a row.

**Fifth pass (2026-12-05, branch `feat/main-menu-5`, NOT run in the game yet):** bout 195 (VR)
showed the fourth pass's skip working, every press checked. The owner: "it's moving 1 time too
many from my count": Options, drawn in the corner, was still between Load Game and Quit Game in
the cursor's order. The owner's decision, built here (see "Options in the corner: Right and
Left, fifth pass (bout 195)"): Up and Down visit only Start, Load Game and Quit Game; **Right**
jumps the cursor to Options; **Left** (or Up, Down) on Options brings it back to the row it
came from; A there opens it.

**Sixth pass (2026-12-06, branch `feat/pause-main-menu`, NOT run in the game yet):** the
owner's "menu scene": auto-continue loads a save at the fallen katana on Komoda beach, and the
**pause menu** opens by itself over the live scene as the main menu, cut down to Start (Save
Game renamed), Load Game, Options and Quit Game; Start closes it, with no cut. The pause menu
is decoded as far as the logs and the exe go (it opens with START, closes with B; an options
menu pauses the game through a count at game `+0x80F40`; its tab labels are laid out once, on
the title), and the boot menu (`boot_menu.txt`) is built on it. Its rows' tab and order were
never on screen in a bout: its probe logs them on the first run. See "The pause menu, decoded"
and "The boot menu".

The first pass (bout 188) and the second (`feat/main-menu-2`, bout 190) are described below
where they still hold. The owner also asked for the beach as the background: see "The
background".

**Straight to the title (2026-12-06):** the 24 s boot movie (Sony, the blue PlayStation montage,
PlayStation Studios, Sucker Punch, Nixxes) is skipped in the boot itself, on with no file
(`skip_splash.txt`, `off` plays it). See "Straight to the title".

**The Legends background (2026-12-06, NOT run in the game yet):** Legends' red menu is the
island with its own menu mission (`m_lm_menu`), entered through the Legends session, so it
cannot be the title's backdrop. The mod draws the title in a red-and-black grade of its own in
the Legends style instead, in the headset only, while the title world is loaded; off by
default since 2026-12-06 (`legends` in `title_background.txt` turns it on; no file, an empty one
or `game` keeps the katana in the grass). See the last section.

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

## The rows, decoded from bout 190 [live, flat, English]

The owner's run with `probe`: on the title, Down 7 times, Up 7 times, about one a second, 5 s
wait, then Start. The log has 924 `mainmenu: probe` lines (the boxes, their parents, and what
changed every 100 ms). The video (`bout190_part1.mp4`, starting 21:44:35.16) shows the menu.
The work files (`parse.py`, `cmp.py` over the dumps) were scratch; the numbers are below.

### The objects

```
text box (CTextBox, type 0xFD, vtable +0x121E728)
  +0x38 -> row (type 0x2D, vtable +0x1142260), one a row
    +0x38 -> list (type 0x2D, same vtable), the same for all eight rows
      +0x38 -> menu (type 0x46, vtable +0x11602F0)
        +0x38 -> page (type 0x2E, vtable +0x11502A8)
```

- **The rows:** each box's parent. All eight are children of one **list** (in bout 190
  `000004967ADE3000`). The pause menu's Options boxes have other chains (no type 0x46), so the
  shape tells the title's list apart.
- **Siblings:** a row's next sibling is at **+0x40** and the previous at **+0x48** (also +0x50 /
  +0x58 and +0x70 / +0x78, other lists). In bout 190: Continue -> New Game -> Legends -> Load
  -> Sign in -> **`7160D000`** -> Credits -> Quit -> 0. `7160D000` is the title's **Options**
  row: its box was never laid out through the hook on the title (no probe dump, and the video
  shows Options at full size, not 70%). Its order number fits: +0x138 runs 3B, 3C, 3D, 3E,
  3F, (40), 41, 42. Before Continue is another sibling (`7ADE4000`), not a row the mod touches.
- **Places:** the local transform is +0x100 (scale, 1 1 1 1), +0x110 (rotation, 0 0 0 1),
  **+0x120 (x), +0x124 (y, up)**. The rows' y: **287, 205, 123, 41, -41, (-123), -205, -287**,
  a step of 82, centered on the list. The world translation is +0x180 / +0x184 (also +0x1C0 /
  +0x1C4, the previous one): list (-332, 151), rows (-332, 438 - 82 k). `+0x93B370` makes the
  world matrix from the local one (vtable +0x148, `+0x6E9110`, reads +0x110 on) and the
  parent's joint matrices (`[parent + 0x278]`).
- **The screen:** the UI canvas is 1920 x 1080 with its origin at the centre, y up. A box is
  1024 wide (+0x234..+0x240: -512, -16, 512, 16) and its text is left-aligned, so a row at
  world (-332, 438) has its text at pixel (116, 102). The video agrees: START at (78, 67) of
  1280 x 720, LOAD GAME at 231, OPTIONS at 340, QUIT GAME at 449.
- **The box's text colour** is +0x1FC (ARGB): `FFD4D9D2` normal, `FF000000` (black, on the
  white brush) for the highlighted row, `FFFFFFFF` on Legends (a dim row's highlight). +0x200
  and +0x204 are the other colours (white, `FF5D8A9E`). +0x190 / +0x194 hold the laid-out
  text's size (Start 77.9, Load Game 163.6, a blank 7.2).

### The cursor (what moves with each press)

| Press (log time) | Highlight moves to | Seen as |
|---|---|---|
| Down 1 (45.744) | New Game | Continue +0x1FC -> D4D9D2, New Game -> 000000 |
| Down 2 (46.511) | Enter Legends Mode | New Game -> D4D9D2, Legends -> FFFFFF |
| Down 3 (47.494) | Load Game | Legends -> D4D9D2, Load -> 000000 |
| Down 4 (48.590) | Sign in | Load -> D4D9D2, Sign in -> 000000 |
| Down 5 (49.683) | Options | Sign in -> D4D9D2 (Options' box not watched) |
| Down 6 (50.775) | Play Credits | Credits -> 000000 |
| Down 7 (51.871) | Quit Game | Credits -> D4D9D2, Quit -> 000000 |
| Up 1..7 (53.841 .. 01.494) | back, row by row, to Continue | the same, mirrored |

- **The only bytes that step with the presses are the boxes' text colours.** Nothing in the
  first 0x300 bytes of the rows or of the list changes with a press. The other changes are
  animation and bookkeeping: +0x1D4 / +0x2E4 (a frame stamp, all rows together), +0x2DA (0/1
  while the menu animates in), +0x138, +0x298, +0x2C0 (order numbers renumbered together at
  45.5 s). The probe drops a byte after 4 changes, so later colour changes were not all
  logged; the first four of each row were clean jumps (no fades in between).
- **So the cursor index is not in these objects.** It is the menu script's state (or in the
  type 0x46 menu object, which was not dumped). The rows have no native "visible", "enabled" or
  "selectable" field in their first 0x300 bytes either: a blanked row and a kept row differ only
  in their text (and Sign in has extra bytes at +0x60..+0xFC: its PlayStation icon [guess]).
- At 05.869 the highlight jumped from Continue to Quit and back at 06.088: an Up press that
  wrapped, then Down [guess; the menu wraps].

### What the mod does with it (`main_menu.txt`, on by default with the file)

Option (a) of the plan (a visibility field the layout honours) does not exist in what was
seen, so the mod does (b) and (c), all on the game's thread (the main view's SetPose):

1. **The plan, once a title:** after the title's rows are laid out (0.3 s after the last), the
   mod checks the shape: box -> row -> list -> menu by the vtables above, each box's text id,
   the siblings (+0x40 / +0x48) holding every row seen in the decoded order, and the rows' y on
   evenly spaced slots. Options' row is found as the one sibling between Sign in's row (or the
   row before) and Credits'. If any check fails, nothing is written for that title and the log
   says which (`mainmenu: rows: ...; the rows are left where the game put them`).
2. **Collapse** (`collapse`, on): the rows that stay take the slots from the top, in order:
   Start 287, Load Game 205, Quit Game 123. The blanked rows (New Game, Enter Legends Mode,
   Sign in to PlayStation, Play Credits) move 4000 to the right, off the screen, so the mouse
   cannot hover them.
3. **Options to a corner** (`options corner`, on): its row moves so that its text starts at
   pixel (1690, 1020) of 1920 x 1080 (`options at X Y`), the bottom right. It is still a row of
   the menu's order (between Sign in and Play Credits), but since the fifth pass Up and Down
   pass over it and Right goes to it ("Options in the corner: Right and Left").
4. **The writes:** each image, a row is written only while it is where the game put it or where
   the mod put it. A row the game moves somewhere else is left alone (logged). If the game puts
   a row back more than 40 times, the layout owns the places: the mod gives all rows back and
   stops (logged).
5. **The skip** (`skip`, on): each image, the boxes' colours give the highlighted row (the
   one whose colour differs from the others'; none differing means Options, whose box is not
   known). When it lands on a blanked row, the mod presses the way it went (+1 from the row
   above, -1 from the row below, wrapping) until the highlight reaches a row that is shown:
   one press a blanked row, each one checked. The third pass pressed once, at once, under the
   player's own push, and it did nothing (bout 193); the fourth pass's timing and checks are in
   "The skip, fourth pass (bout 193)". With Options in the corner, the skip passes over Options
   too (fifth pass).

`main_menu.txt` lines for the rows: `collapse 0`, `skip 0`, `options in place`, `options at
1690 1020`. Taking the file away gives the rows back at the next image.

**What is still not exact:**

- The skip is presses, not a field: the highlight sits on a blanked row (off the screen, so
  nothing is lit) until the player lets go of the stick and the presses go through, about
  0.1 to 0.3 s after a flick. In VR the game's A is held back meanwhile; flat, Enter or a click
  in that moment would still pick the hidden row. Offscreen rows cannot be clicked.
- Options' place in the cursor's order is still the game's (Load Game -> Sign in -> Options ->
  Play Credits -> Quit Game). The fifth pass does not change the order (the script's cursor
  was not found); it walks the cursor through it with checked presses: Up and Down pass over
  Options, and Right goes to it. While the presses go through, the highlight lights the rows it
  passes for a moment, about 0.2 s each (Right from Start passes Load Game; Down from Load Game
  to Quit Game passes Options in the corner). The blanked rows are off the screen, so nothing
  is lit while the cursor is on them.
- Whether the game recomputes the world transforms from +0x120 / +0x124 after the layout is
  [guess, medium]: the rows' world places were written once at layout in bout 190, and the
  probe's noise filter hid whether they are rewritten every frame. If they are not, the rows do
  not move (nothing else breaks); if the layout writes +0x124 every frame, the mod sees it and
  gives up (step 4).
- A player on a real gamepad in flat gets arrow-key presses for the skip; the game's button
  prompts may switch to the keyboard's for a moment.

## The skip, fourth pass (bout 193)

### What bout 193 shows [live, VR, the controller's stick]

The owner pressed Down 4 times, then Up 4 times. The log (`bout193_log.txt`) has the player's
stick (`input: move stick`, logged at most once a second, so each line is the first image of a
push past 0.5), the mod's skip line, and the virtual pad's D-pad going down:

| Player's push (stick) | Skip line (highlight on a blank) | Mod's D-pad down | Highlight after |
|---|---|---|---|
| 52.871 down (-0.62) | 52.886 New Game | 52.899 (+28 ms) | stays on New Game |
| 54.231 down (-0.70) | 54.246 Enter Legends Mode | 54.259 (+28 ms) | stays on Legends |
| 55.587 down (-1.00) | none (Load Game, shown) | none | Load Game |
| 56.917 down (-0.67) | 56.936 Sign in to PlayStation | 56.945 (+28 ms) | stays on Sign in |
| 59.112 up (0.73) | none (Load Game) | none | Load Game |
| 00.389 up (1.00) | 00.392 Enter Legends Mode | 00.403 (+14 ms) | stays on Legends |
| 01.684 up (0.78) | 01.689 New Game | 01.698 (+14 ms) | stays on New Game |
| 02.907 up (0.68) | none (Start) | none | Start |

- **None of the five presses moved the cursor.** Had the press at 52.899 worked, the highlight
  would have gone on to Legends at once and logged a second skip line within a few ms. That
  line came 1.35 s later, 15 ms after the owner's own next push. Each skip line follows a push
  of the player's, never a press of the mod's. The Up rows agree: from Sign in, the owner's Up
  at 59.112 reached Load Game. If the press at 56.945 had moved the cursor on to Options, that
  Up would have landed on Sign in and logged it.
- **The video agrees** (`bout193_part1.mp4`, start 22:17:21.746, the brush on the shown rows):
  START's brush goes at about 52.8, and no shown row is lit until LOAD GAME at 55.6. From
  00.35 to 02.9 nothing is lit (the cursor on Legends, then New Game), then START.
- **How fast the highlight follows:** 3 to 19 ms after the first image of a push past 0.5
  (52.871 -> 52.886, 54.231 -> 54.246, 56.917 -> 56.936, 00.389 -> 00.392, 01.684 -> 01.689).
  The menu reads the pad each frame (the game ran at 160 to 190 images a second here).
- **Was the press long enough?** Yes: 90 ms, about 6 updates of the virtual pad (the input
  loop runs at 72 Hz) and about 15 of the game's frames. **Was it a new push?** No: each press
  went out 14 to 28 ms after the player's push started, while the stick was still pushed the
  same way (a flick is held for about 0.1 to 0.3 s; the stick's log does not show when it was
  let go). The menu moves on a new push of a direction: the stick past its threshold and the
  D-pad count as one "down" (the registrar names a script native
  `MAP_MENU_MOVE_STICK_TO_BUTTON_MOVEMENT`). D-pad down while the stick is already down is no
  new push, so nothing happened. [The cause: high for "the press did not register", from the
  log and the video; medium for "because the stick was still pushed", by elimination: the
  D-pad itself reaches the game (the standoff's D-pad up works in play).]
- One extra press could never clear New Game and Enter Legends Mode, two blanked rows in a row.

### What the mod does now (`SkipMachine`, MainMenu.h)

1. **Landed:** the highlight comes to a blanked row one row from the last; the way it went
   (+1 / -1) and the next shown row that way are worked out from the sibling order (New Game
   down: 2 presses to Load Game; Legends up: 2 to Start; Sign in down: 1 to Options).
2. **Wait for the player:** no press until the player's own stick (past 0.2) and D-pad have
   been let go for **60 ms** (the virtual pad notes the player's input apart from the mod's,
   `input::LastPlayerNav`; flat, the arrow keys). A stick that stays past 0.2 for 1.5 s without
   moving the menu is resting off centre: the press goes out then anyway.
3. **Press:** the D-pad that way, held **100 ms** (at least 3 frames even at 30 fps).
4. **Check:** the highlight must move one row that way within **300 ms** (seen: under 20 ms).
   If it lands on another blanked row, the next press goes out once this one is let go (100 ms
   held + 80 ms up). If it lands on a shown row: done.
5. **A press that did not move it** is sent again: the D-pad twice, then the left stick pushed
   full (in case the menu reads only the stick in VR). After 4 misses on one row it stops and
   says so in the log.
6. **The player moved it** (the highlight somewhere the press does not go): the skip starts
   over from there (a blanked row: the new way; a shown row: done).
7. **The confirm held back (VR):** while the highlight is on a blanked row, the game's A is kept
   up; an A pressed then stays up until it is let go, so it never picks the row the cursor goes
   on to either.

The log, a title, up to 160 lines (the skip's and the corner's together):

```
mainmenu: rows: the cursor came to blanked "New Game" (down): 2 presses to "Load Game", once the player's stick and D-pad are let go
mainmenu: rows: press 1: the D-pad Down, 212 ms after it came to "New Game"
mainmenu: rows: the press moved it to blanked "Enter Legends Mode" in 9 ms
mainmenu: rows: press 2: the D-pad Down, 171 ms after it came to "Enter Legends Mode"
mainmenu: rows: the press moved it to "Load Game" in 8 ms: done
```

The "ms after it came" is how long the player's push was held (plus 60 ms); "in N ms" is the
menu's reaction. A `did not move it` line means the menu does not take the press even with the
stick let go: then the next step is the script's cursor.

### The cursor's own field: not found [static]

- The "menu" (type 0x46, vtable `+0x11602F0`) is not a menu class. Its vtable is the rows' and
  the list's (`+0x1142260`) slot for slot, except the two type-id slots (+0x18, +0x20): a plain
  UI group node with no state of its own for a selection.
- The box's text colour +0x1FC: among the text box's own code (`+0x97A5D0..+0x97C5xx`) the
  only store is the constructor's (`+0x97A5D0`: 0x14 bytes of default colours copied to +0x1FC
  at `+0x97A741`); the layout reads them (`+0x97BD3F`). The text box's script properties sit
  together in the registrar (`FONT_SIZE`, `SET_TEXT_DIRECT`, `HIGHLIGHT_COLOR`, `DIM_COLOR`,
  ...), each with a getter and a setter; the colour is most likely set through one of those by
  the title script [guess, medium; the setters were not traced].
- So the selected index is most likely a variable of the title's script, not a native field
  [static, medium]. Setting it needs the script VM's variables (not decoded); a live hardware
  watch on one box's +0x1FC during a press would name the setter and its caller. The presses
  stay, checked as above.

## Options in the corner: Right and Left, fifth pass (bout 195)

### What bout 195 shows [live, VR, the controller's stick]

The owner pushed Down, Down, Up, Up, Down, Up, Down, Down, Down (`bout195_log.txt`, 22:38:22 to
22:38:35). Each push the skip had to finish ended in `done`, with every press checked (0 to
16 ms to move, no `did not move it`):

| Push | The skip | The cursor ends on |
|---|---|---|
| Down | New Game -> Legends -> Load Game (2 presses) | Load Game |
| Down | Sign in -> Options (1) | **Options** (corner) |
| Up | Sign in -> Load Game (1) | Load Game |
| Up | Legends -> New Game -> Start (2) | Start |
| Down, Up, Down | as the first and the fourth | Load, Start, Load |
| Down | Sign in -> Options (1) | **Options** |
| Down | Play Credits -> Quit Game (1) | Quit Game |

From Load Game, Quit Game took two pushes: Options, in the corner, was a stop between them.
That is the "1 time too many from my count".

### The owner's decision, and what the mod does (`CornerMachine`, `MenuNav`, MainMenu.h)

1. **Up and Down visit only Start, Load Game and Quit Game.** The skip passes over Options as
   it does the blanked rows, both ways: Load Game Down lands on Sign in, then 3 checked
   presses (Options, Play Credits, Quit Game); Quit Game Up, 3 back. While the skip passes it,
   A is held back on Options too.
2. **Right** (the D-pad, or the left stick pushed mostly right past 0.5) from any of the three
   rows jumps the cursor to Options: presses through the menu's order, the skip's way (each
   one checked against the highlight, held 100 ms, 80 ms apart, again on a miss, the D-pad
   twice then the stick, 4 misses and it lets go). It goes the way that does not wrap (the wrap
   is only a guess from bout 190): **Start 5 presses down, Load Game 2 down, Quit Game 2 up**.
   The skip waits while it runs (it would otherwise press on past the blanks and Options).
3. **On Options** the cursor stays. **Left, Up or Down** brings it back to the row Right was
   pushed on, the same way back (Start 5 up, Load Game 2 up, Quit Game 2 down). Right there
   does nothing. **A opens Options**, as the game does (A is not held back there).
4. **A Right during the skip** (the cursor on a blank row) waits up to 1.5 s for the skip to
   finish, then goes from the row it arrived on.
5. **Nothing lands on a blank row:** the presses go through blank rows only on the way (A held
   back the whole jump and return), and never stop there.

**What Right and Left do on the title without the mod:** not known. The title's handling is
its script (no native code to read), and no bout pushed Right or Left on the title (bouts 188
to 195 have none). So the mod keeps them from the game in VR, whatever they do:

- **On the three rows:** the player's D-pad Left and Right, and the left stick when it is
  pushed more sideways than up or down, are kept from the game (the virtual pad;
  `input::HoldBackNav`, renewed every image while the title's list is up). A sideways push
  that started then stays from the game until it is let go.
- **While the cursor goes to Options, stays there, or comes back:** every way of the player's
  stick and D-pad is kept from the game, so his push is never a second mover; the mod's own
  presses go through. A push still held when the cursor is back stays from the game until it
  is let go (so it does not then move the cursor on).
- **After A on Options:** nothing is kept (the Options screen has the pad: its sliders use
  Left and Right). The title's list has the pad again when a row next to Options lights: the
  player is back on the title and moved the cursor (Down: Play Credits, then the skip on to
  Quit Game; Up: Sign in, then Load Game). Left from Options after coming back from the
  Options screen is the game's own (the mod does not know the screen is closed until a row
  lights).
- **Flat:** the arrow keys reach the game as well (a key cannot be held back). Right goes to
  Options with arrow presses; Left on Options comes back; Up and Down on Options are the game's
  own (the skip then carries the cursor past the blanks). Enter, Space, E or a click on
  Options counts as opening it.

**Off:** `options in place` (Options stays in its row and order: Up and Down visit it, Right
and Left are the game's) or `skip 0` (no skip and no corner).

The log (up to 160 lines a title with the skip's):

```
mainmenu: rows: Right on "Load Game": 2 presses through the menu's order to Options in the corner
mainmenu: rows: corner press 1: the D-pad Down from "Load Game" (to "Options")
mainmenu: rows: the corner press moved it to "Sign in to PlayStation" in 9 ms
mainmenu: rows: corner press 2: the D-pad Down from "Sign in to PlayStation" (to "Options")
mainmenu: rows: the corner press moved it to Options in 8 ms: on Options (A opens it; Left, Up or Down back to "Load Game")
mainmenu: rows: back from Options: 2 presses to "Load Game"
...
mainmenu: rows: the corner press moved it back to "Load Game" in 8 ms: done
```

and from the virtual pad `input: the player's Right kept from the game (the title menu: the
mod moves the cursor)` and `input: the player's stick and D-pad kept from the game (the title
menu's cursor goes to or from Options)`.

**A bug fixed on the way:** the highlight on Options (whose box is not known) was found only
in the image the cursor came there; the next image it was "not clear". The fourth pass never
pressed on from Options, so it did not matter; the fifth does (Options is passed over), so
the cursor now stays known on Options until another row lights.

**Risks:** the Options screen's own rows may change the title's box colours in a way that reads
as a row next to Options lit; then Left and Right in the Options screen would be kept from the
game (a slider would not move) until the player leaves it. Nothing in the logs shows the
Options screen open on the title yet; the first headset check settles it.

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
collapse 0              # blanked rows stay in place (default 1: taken out, the rest moved up)
skip 0                  # the cursor may land on blanked rows (default 1: stepped past)
options in place        # Options stays in its row (default: options corner)
options at 1690 1020    # Options' text start, pixels of 1920 x 1080 from the top left
```

The pure part is [`src/game/MainMenu.h`](../src/game/MainMenu.h), with `main_menu_selftest`
(268 checks, with bout 195's pushes replayed on a simulated title, Right and Left from each
row, and the boot menu's settings, plan and steps). The hooks are in
[`src/game/MainMenuGame.cpp`](../src/game/MainMenuGame.cpp). The three switches
(`main_menu.txt`, `auto_continue.txt`, `boot_menu.txt`) are in the launcher's dev list
(`LauncherCore.h`) and in `tools/uninstall.ps1`.

## What the title looks like now

With the defaults and a save (seen in bouts 193 and 195), top to bottom:

```
START
LOAD GAME
QUIT GAME
                                                   OPTIONS   (small, bottom right)
```

- The four blanked rows (New Game, Enter Legends Mode, Sign in to PlayStation, Play Credits)
  are off the screen, and the cursor steps past them, and past Options: Down goes Start ->
  Load Game -> Quit Game -> (wraps) Start (fifth pass).
- **Right** from Start, Load Game or Quit Game goes to OPTIONS in the corner; **Left** (or Up,
  Down) goes back to the row it came from; A on Options opens it.
- With no save, Start is New Game (renamed) at the top, and Continue is not there.
- The pause menu is untouched (the title world only).
- What is not exact is listed in "The rows, decoded from bout 190", at its end.

## Taking rows out and Options to a corner: the static research (second pass)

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

The next step, once the probe's log was in (done in the third pass, "The rows, decoded from
bout 190"):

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
how auto         # the game's own load of the newest save; else the press (native: only the
                 # load, input: only the press)
delay 2.5        # s after Continue shows (0.5 to 20)
presses 2        # tries while the title is still up (1 to 5); a queued load ends them
gap 3            # s between tries (1 to 20)
key enter        # flat: enter, space or e
```

**Third pass:** the press is now the fallback. First the mod queues the game's own load (next
section). Bout 191 pressed A twice, at 2.5 s and 5.5 s, because the title world stays loaded
while the save loads. A second try now waits for the game's queue: a load there ends it.

The log: `mainmenu: auto-continue: the title shows Continue ...`, `... confirm the Enter key
(try 1 of 2)`, then `... done (the title is gone: loading; 1 press)`.

**Risk:** a mouse hovering over another row may hold the selection there. GoT's menus follow
the mouse only when it moves [guess], and any move cancels the press. If Enter is not the confirm key
on this build, `key space` or `key e` changes it.

## The game's load, called directly [static]

The owner (after bout 191): auto-continue "pressed A twice; find it at the actual address and
turn it inside out for the exact behaviour". Found on a copy of the exe (pefile and capstone):

### The natives

The script natives table (rows `{0, -1, ptr, hash, function}` at `+0x1991xxx`, the name hash
`+0x4E0870`) has, next to NewGame, these names, matched by hash:

| Native | Function | Calls | Does |
|---|---|---|---|
| `UserLoadSlot(slot)` | `+0xD091C0` | `+0x99A790` -> `+0x525BB0(flow, slot)` | queues a load of `slot` (request kind 5) |
| `UserSaveSlot(slot)` | `+0xD090B0` | `+0x99A7B0` | the save side |
| `UserLoad`, `UserSave` | `+0xD09050` | `+0x3A3F40` (an empty function) | nothing on PC |
| `NewGame` | `+0xD09060` | `+0x9933C0` -> `+0x525C40` | request kind 2, slot -1 |
| `NewGamePlus` | `+0xD090A0` | `+0x9933D0` -> `+0x525CB0` | kind 3 |
| `AutoSaveGameState` | `+0xD08F40` | `+0x987250` | |
| `WarpToCheckpoint` | `+0xD14910` | | |
| `QuitGame` | `+0xD116F0` | | |
| (unnamed) | `+0xD092B0` | `+0x525BE0(flow, slot)` | kind 6 with a slot |
| (unnamed) | `+0xD092E0` | `+0x525C10(flow, slot)` | kind 2 with a slot |
| (unnamed) | `+0xD093E0` | `+0x525C70(flow, slot)` | kind 3 with a slot |
| (unnamed) | `+0xD10C80` | `+0x525CF0(flow, slot)` | kind 0xA with a slot |
| (unnamed) | `+0xD09500` | `+0x51BB00(flow)` | "a request of kind 2..6 is queued" |

- **The flow** is the game-wide object at `+0x1CF52B0` (the one NewGame used, "a game-wide
  state object"). Its requests are at `+0x91300` (an array of pointers) and `+0x91308` (the
  count). `+0x523630(flow, kind, &existed)` returns a queued request of that kind (state
  `+0x2C` = 0) or makes a new one (0x70 bytes, kind at `+0x28`, slot at `+0x68` = -1): asking
  twice queues one request.
- **`+0x525BB0` QueueLoadSlot(flow, slot):** `if (slot != -1) +0x523630(flow, 5)->slot = slot`.
  That is all the native does; the flow's update (`+0x531xxx`) then loads it.
- **The slot number** (`+0x531060` makes the file name, `+0x517BC0` maps names back): **0 =
  `auto`**, 1..10 = `backup_00..09`, **11 + N = `manual_NNNN`**, then `debug_N`; + `.sav`, in
  `Documents\Ghost of Tsushima DIRECTOR'S CUT\<steam id>\` (Documents may be OneDrive's).
- **The title's Continue** is a script handler (its name is not in the table's matched names).
  The only native that queues a load is UserLoadSlot, so Continue is UserLoadSlot(the newest
  slot) [guess, medium: which slot the script picks is not in native code]. The mod's new log
  line shows the game's own pick: a hook on `+0x525BB0`'s entry logs every load the game
  queues: `mainmenu: the game queues a load: slot 0 (auto.sav), the game's own (the title's
  Continue or Load Game)`. One manual Start with `main_menu.txt` or `auto_continue.txt` there
  confirms it.

### What auto-continue does now (`auto_continue.txt`, `how auto` by default)

1. Install checks (both switches): the native's bytes (`8B 12 48 8D 0D .. E9 ..`, its jump to
   `+0x99A790`), the thunk's (`48 8D 0D <flow> E9 <+0x525BB0>`), the same flow from NewGame's
   thunk, and the exact bytes of `+0x525BB0` (38), `+0x523630` (48) and `+0x51BB00` (61). If any
   differs, the log says which and auto-continue presses the confirm as before.
2. When the title shows Continue and the delay is over (2.5 s), on the game's thread, **once a
   launch**: the queue is read (no request of kind 2..6 there, else nothing is queued), the
   newest of `auto.sav` / `manual_NNNN.sav` (by last write; backups and copies are not slots)
   of the one player folder with saves is found, and `+0x525BB0(flow, slot)` is called. The
   queue is read again: the kind 5 request must be there. Log: `auto-continue: ... the game's
   load of slot 0 (auto.sav, the newest save of player 7656...) is queued (how auto)`.
3. If anything is missing (checks, more than one player folder, no save, the request not
   there), it says why and **presses the confirm instead** (`how native`: nothing pressed).
4. **The double press is fixed:** after a press, the next try waits for the queue. A load
   request there means the press was taken: `done (the game took it: a load is queued)`. In
   bout 191 the title world stayed loaded 6.5 s after the first press while the save loaded,
   so the second try pressed into the loading screen.

`auto_continue.txt`: `how auto|native|input` (new), with `delay`, `presses`, `gap`, `key` as
before.

**Risk:** the game thread. The call is made from the main view's SetPose, the thread the
cutscene skip already writes the game's clock from; the script calls natives from the game's
update [guess, medium that they are the same thread]. The request is a push to a small array
that the flow reads on its update; calling it from another thread could race with the game's
own push (none is made while the title waits).

### A black-screen boot straight into the world as Jin (the owner's next step)

What it would need, from the above:

- **The load itself is solved:** `+0x525BB0(flow, slot)` with the newest slot loads the save
  with no menu input. It can be queued as soon as the flow takes requests: the title world must
  be loaded (`+0x59BF11` queues kind 7 when the title world is up and nothing is queued; the
  load should come after that, so the mod's precondition stays "the title world is loaded and
  the queue holds no kind 2..6").
- **Hiding the title:** the title world (`ghost_title`) still loads and draws for the 2.5 s
  plus the load. Options: (1) black the main view while the title world is loaded (the mod
  already knows it, `+0x1E9C8`), e.g. by the floating screen's own fade or a black quad in the
  compositor; (2) queue the load the first image the title world is up, without waiting for
  the menu's intro (the delay to 0, gated on the queue being empty); (3) skip loading the title
  world at all by having `+0x50FB20` (WarpForTitleWorld) not run: not safe, the boot set-up
  (user profile, kind 7) happens there.
- **The splash and logos** before the title are a movie (`SplashMovie`, `splash_pc`); skipping
  them is separate.
- So: (2) + (1) gives "black from the launcher until Jin": the mod's black view from the first
  title image, the load queued then, and the black lifted at the first gameplay image (the
  mod's `NoteImage(gameplay)`).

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
- The owner approved the design (2026-12-05). The "pause menu as title" step is built as the
  boot menu (`boot_menu.txt`, branch `feat/pause-main-menu`): see "The boot menu" below.

## The pause menu, decoded (sixth pass)

What was found from the logs of bouts 188, 189 and 197 to 199, the language package and the exe.
No bout had the pause menu's Options tab (or whichever tab holds Load Game) on the screen, so
its rows and their order are **not seen yet**; the boot menu's probe logs them on its first run.

### How it opens and closes [live]

- **START opens it** in play (bouts 189, 197, 198, 199). Within 10 ms the game's time scale is
  0.00 (`slow motion: the game's time scale is 0.00`), and within about 120 ms the menu camera is
  up: SetPose returning to **`+0xA38D31`**, the title's own menu camera site, scripted, fov 1.92
  (the title's has fov 1.0). The floating screen goes in front of the head.
- **B closes it** (bout 197: B at 22:55:19.625, the time scale back at 1.00 0.8 s later: the
  menu's close plays first). START twice in a second (bout 197, 23:13:49) is open, then close
  [guess, from the log alone].
- **No native opens it.** The script natives named by hash (the table at `+0x1991xxx`, 359 rows)
  were tested against over 100,000 made-up names (Open, Show, Push, Toggle ... with PauseMenu,
  Menu, Pause, Options ...): only the 11 names already known matched (NewGame, UserLoadSlot,
  QuitGame, SetPhotoModeEnabled, ...). The pause menu is the scripts' screen `PauseMenu` (57 in
  the screens' enum); the mod opens it as the player does, with START.

### What tells it apart from the title [static, high]

- **The world:** the title is the `ghost_title` world (`+0x1E9C8` of the game object); the pause
  menu opens over the loaded open world. Both use the menu camera, so the camera alone does not
  tell them apart (the first version's test).
- **The game's options pause:** CMenu's `SetActive(menu, on)` is **`+0x7D7D10`** (it stores
  `+0x810`, sends the UI events 0xA0 / 0xA1). When the menu's `IS_OPTIONS_MENU` (`+0x7FB`, the
  registrar's descriptor at `+0x1389CB`) is set, it calls **`Pause(game, 4)` `+0x59B390`** on
  showing and **`Unpause(game, 4)` `+0x59AE50`** on hiding, on the game object `+0x1ED1FD0` (the
  call site `+0x7D7D56`). Pause counts every pause at game `+0x80F24`, and reason 4 (an options
  menu) at **game `+0x80F40`** (reason 1 at `+0x80F38`, reason 2 at `+0x80F3C`). So "an options
  menu is open" is `[game + 0x80F40] > 0`.
- The CMenu flags next to it, from the registrar: `JOYSTICK` `+0x7F8`, `SOUND_PAUSE_KIND`
  `+0x7F9`, `REMOVE_ACTIONS` `+0x7FA`, `IS_OPTIONS_MENU` `+0x7FB`, **`IS_PAUSE_MENU` `+0x7FC`**
  (descriptor `+0x1386C6`, a bool). `IS_PAUSE_MENU` is set from the screen's data; no native
  code reads it in a way that was found, so the mod uses the pause count and the world.
- That the story's pause menu is an `IS_OPTIONS_MENU` menu is [guess, medium]: the time scale
  goes to 0 at START, which is what reason 4 does. If the count stays 0 in the first run, the
  boot menu falls back to the menu camera outside the title world (the log says which it saw).

### Its tabs and rows

- **The tab bar [live, bout 188]:** its labels are laid out **once, at boot, on the title**
  (21:24:18.68), and not again when the menu opens. The boxes are in one block, 0x600 apart:
  Legend `0x1FDE31EF928F2DCE`, Social `0xCDFC7200E8E5DA70`, Stats `0x8817E24295D48521` (the
  Legends ones), **Map `0x493A7ABD1845E903`, Journal `0xC83EE0348AC55DD8`, Gear
  `0xFD3923112661BFF4`, Techniques `0x113439B29E483399`, Collections `0xCB06802232AB2FD8`**,
  then Rewards `0xD4B4D13338C497EE`. A second group, Play `0x105B1A3C2ECCF631`, Feats
  `0xD88FC7A84A16A3C1` and Options `0x2DC8A40FEEBA5FF2` (the title's Options id), sits under
  box -> row -> list -> page (type 0x2E), with no type 0x46 menu (bout 190's probe). Play and
  Feats are Legends' words [guess]; there is **no "Resume" row** in the package (only
  "Resume tale" and "Resume "), so the pause menu closes with B or START, not a row.
- **The shown tab's labels are laid out when it opens** (bout 189, 21:30:08.59: the Map tab's
  "Track Location", "Recenter", "Zoom Map", "Pan Map", the journal's quests, the regions).
  Bout 189 opened on Map.
- **The rows the owner wants, in the language package [static]** (`lang_english_text`: a sorted
  table of {text id, offset} rows, the text at 0x1E4 + offset):

  | Label | Text id | Note |
  |---|---|---|
  | Save Game | `0xEC0B512B66B3B6D1` | the boot menu shows it as **Start** |
  | Load Game | `0x898B69045E7B4ED8` | the title's own id: one row for both menus [guess] |
  | Quit Game | `0xEC0AA155D92562F9` | the pause's (close to Save Game's id); the title's is `0x91801F22B4022E71` |
  | Options | `0x2DC8A40FEEBA5FF2`, `0xB42A3D41145F4794`, `0x138B5C20B39C7C69`, `0x30DBC18E65034FB1` | four texts "Options" |
  | Restart From Last Checkpoint | `0xD2F3B957738403D9` | taken out |
  | Exit to Title Screen | `0x2C63B5DAB4AFAE93` | taken out |
  | Paused | `0x6971ABDA90033AAC` | a heading [guess] |

  Save Game and the pause's Quit Game ids differ by about 101^7: the hash of two names of the
  same length that differ only in a few letters (`..._save_game`, `..._quit_game`) [guess], so
  they are most likely rows of one list. Which tab holds that list is not known [guess: the
  last tab, Options, as on the PS4].

## The boot menu: the pause menu as the main menu (`boot_menu.txt`, off with no file)

The owner's design: auto-continue loads a save standing at the fallen katana on Komoda beach;
the pause menu opens over the live scene as the main menu, cut down to **Start, Load Game,
Options, Quit Game**; Start just closes it, with no cut.

### What it does (`BootMachine`, `PlanBootRows` in MainMenu.h; MainMenuGame.cpp)

1. **Once a launch, after auto-continue's load.** When auto-continue queued the game's load or
   pressed Continue, the first gameplay image (the player camera) arms it. Gameplay without that
   load ends it for the launch (`after any` opens it after any first gameplay, for a manual
   Continue). The title world loaded cancels it.
2. **Opens the pause menu** 0.4 s after that image (`delay`): the virtual pad's START (VR), the
   Escape key flat (into the game's window only). It is open when the options pause count (game
   `+0x80F40`) is above 0, or the menu camera is up. Not open after 1.5 s: START again, up to 3
   tries (`tries`). That Escape opens the pause menu flat is [guess, the PC default]. Never a press while a menu is already up: one that came up after the first
   image is the player's (left alone); one up from the first image on is waited out (10 s).
3. **While it is open (the session),** every label laid out goes through the hook:
   - the tab bar's labels (Map, Journal, Gear, Techniques, Collections, Rewards and the Legends
     ones; not an Options tab's) are blanked (`tabs keep` to keep them): their boxes, kept since the
     title, are marked for a new layout (the box's `+0x269`) when the menu opens, so their text
     goes through the hook again;
   - **Save Game is renamed Start** (`start <label>` names another row, `start none` none);
   - the labels laid out are noted with their row and list (box -> row -> list, the title's
     shape). 0.3 s after the last one, the list holding the most of Start, Load Game, Options
     and Quit Game is planned (its siblings by `+0x40` / `+0x48`): the other rows of that list
     are **taken out** (blanked, moved 4000 to the right), and the kept ones **move up** into the
     free slots when every row of the list was seen on even slots (else nothing moves: a row
     never laid out may be anything). A list with none of the four is not touched: the menu
     opened on another tab.
   - **the skip:** the highlight is the box whose colour differs (`+0x1FC`, as on the title);
     landing on a row taken out presses on past it the way it went (the title's `SkipMachine`,
     each press checked, A held back meanwhile).
4. **Start:** while Start is lit, the game's A is kept up (VR), so the game's Save Game never
   runs. The player's A there closes the menu: START, then B if START did not (each after
   2.5 s: the menu's close plays 0.8 s). Flat, Enter, Space or E on Start does the same with
   Escape (flat keys cannot be kept from the game: the game also sees the confirm). Closed is
   the pause count back at 0 and the menu camera gone for 0.3 s.
5. **The end:** closed in any way (Start, B, START, a row of the game's), the session ends: the
   rows go back to their places and the tabs' and rows' labels are marked for a new layout with
   the game's text. **Later pauses are the game's**, untouched.

Every write is behind checks: the hook's bytes (as for the title), `+0x7D7D56` (29 bytes, with
its lea naming the game object the title check found and its call going to `+0x59B390`) and
`+0x59B4CF` (20 bytes) for the pause count, the vtables of the box, row and list, the box's
text id before each new-layout mark, and the title's rules for row places (a row the game moved
elsewhere is left alone; one put back 40 times gives all back).

`boot_menu.txt` (empty is the defaults):

```
after auto              # after auto-continue's load only (default); "after any": any first gameplay
delay 0.4               # s after the first gameplay image (0 to 10)
tries 3                 # START presses while it does not open (1 to 5)
trim 0                  # it opens, but rows and tabs are the game's
tabs keep               # the tab bar's labels stay (default: tabs hide, all but Options)
start Save Game         # the row shown as Start; A on it closes the menu ("start none")
show Quit Game          # a row kept (defaults: Load Game, Options, Quit Game); "show none" first
probe                   # the boxes, their parents, the tabs' colours and the highlight in the log
log 0                   # only the labels that were changed
```

The log, a launch (up to 200 lines):

```
mainmenu: the options pause count (game +0x80F40) is read (SetActive's pause +0x7D7D56 matches, ...)
mainmenu: boot: the first gameplay image after auto-continue's load: the pause menu in 0.4 s
mainmenu: boot: open: the virtual pad's START (try 1 of 3)
mainmenu: boot: the pause menu is open, 118 ms after the press (options pauses 1, the menu camera up): the boot menu (...)
mainmenu: boot: 9 of 11 tab labels blanked at their next layout
mainmenu: boot: label "Save Game" (text id 0xEC0B512B66B3B6D1, box ..., row ..., list ...) renamed "Start" (the row shown as Start)
mainmenu: boot: rows: 6 under list ... (the kept rows moved up): "Start" (Start) (0, 205) -> (0, 205); ...
mainmenu: boot: Start picked (A, kept from the game): the menu is closed, the game goes on
mainmenu: boot: close: the virtual pad's START (try 1)
mainmenu: boot: closed 905 ms after Start: Jin plays on, no cut
mainmenu: boot: the pause menu is the game's again (14 labels given back; later pauses are untouched)
```

**Not known until the first run, and what the log then shows:**

- **Which tab the menu opens on.** Bout 189 opened on Map. If the list of Save Game, Load Game
  and Quit Game is on another tab, the boot menu has nothing to cut until the player goes there
  (`rows: no list holds Start, ...`), and the map shows with the tab labels blanked. The probe's
  `tab "..." ... colour` lines (the lit tab's colour differs) give the tab bar's order; the next
  step is then pressing the tab button (LB / RB in GoT [guess]) that many times after opening, or
  `tabs keep` meanwhile. This is the largest open point.
- **Whether `Save Game`, `Load Game`, `Quit Game` are one list** (box -> row -> list) and on even
  slots: the `rows:` line shows it. If not, they are left where they are (`a row was not seen` /
  `not on even slots`), only the others are taken out.
- **Whether the pause menu is an options menu** (`options pauses 1` in the `open` line); else
  the menu camera does the work (`options pauses 0, the menu camera up`).
- **Whether the tabs re-lay out when marked.** If the tab labels stay, `tabs keep` is the
  fallback; nothing else depends on it.
- Flat, Enter on Start reaches the game too, so its Save Game may start (a save list or a save):
  Escape then closes that first, and the second close (B / Escape after 2.5 s) the menu.

### Starting it over the beach (the 0.2a start point)

What the boot menu needs to show the owner's scene, in order:

1. **A save standing at the fallen katana on Komoda beach**, as the newest save, so that
   auto-continue's "the newest of auto.sav / manual_NNNN.sav" loads it. Today that save has to
   come from a real play to that moment (after the intro's duel, Jin wakes on the beach), copied
   in as the newest manual save. The clean way is the 0.2a start point (branch
   `research/crunch-start`, `docs/CRUNCH-START-RESEARCH.md`): complete the intro's tasks in the
   task graph (`+0x6C2520`, state 2, as the game's own tester loadouts do) on a new game, so the
   game itself stands Jin on the beach and saves it as ordinary progress. That is task-graph
   work, separate from this branch: which tasks to complete is not known yet (the research's
   "First experiment", a read-only task-graph dump at several points of the owner's saves).
2. **`auto_continue.txt`** (its load of the newest save, `how auto`).
3. **`boot_menu.txt`**: the pause menu over the beach on the first gameplay image.
4. **`main_menu.txt`** is not needed for this (the title is passed by auto-continue), but it does
   no harm.

### The black-screen hand-off (not built here)

The owner's look: black from the launcher until the beach, then the beach fades in with the menu
already open over it. What it needs, from the pieces above:

1. **Black from the first title image:** the title world (`IsTitleWorld`, `+0x1E9C8`) is known
   from its first image; the mod's VR compositor (or the floating screen's own fade) draws black
   instead of the main view while it is loaded, and through the load (no player camera yet).
   Auto-continue with `delay 0.5` queues the load as soon as the title's Continue is laid out
   (see "A black-screen boot ...").
2. **Hold the black past the first gameplay image:** that image is the boot menu's cue; keep the
   view black through the delay and the START press, until the boot menu's `Opened` (the pause
   count up and the menu camera's first image). The menu camera is a scripted camera at the same
   place as the gameplay camera (the pause menu draws over the live scene), so nothing jumps.
3. **Fade in** (0.5 to 1 s) from `Opened`, onto the open, cut-down menu: the first thing seen is
   the beach behind START / LOAD GAME / OPTIONS / QUIT GAME. If the menu does not open (`GaveUp`,
   `MenuBusy`, `NotArmed`), fade in anyway at once, so the player is never left in black.
4. A time limit on the whole black (for example 60 s from the launch) that fades in whatever is
   there, logged.

The black itself (a compositor layer or a full-view quad, held by a flag the boot menu clears) is
not in this branch; the boot menu's events are where it hooks in.

### Checking the boot menu (flat, about two minutes)

1. Put `boot_menu.txt` with the one line `probe` in the game folder, and an empty
   `auto_continue.txt`. Keep a save to continue. Start the game from the launcher; keep the mouse
   and keyboard still and the game's window in front.
2. The title comes, the save loads by itself, and Jin is on screen. **0.4 s later the pause
   menu opens by itself** (once).
3. **Look:** the tab names (Map, Journal, Gear ...) are blank. If the menu shows the map
   (another tab), note it: press the tab keys (the shoulder buttons on a pad; on the keyboard, the keys the game's
   prompts show) to the tab with
   Load Game. On that tab: START (where Save Game was), LOAD GAME, OPTIONS, QUIT GAME, the
   other rows gone (or blank where they were).
4. Move Up and Down over the rows a few times: the cursor never stays on an empty place.
5. Pick **Start** (Enter): the menu closes and Jin plays on where he stood, no load, no cut.
6. Press Escape: the pause menu opens as the game's own, with all its tabs and rows.
7. Send the log. The lines to read: the `options pause count ... is read` line; `boot: open:`
   and `boot: the pause menu is open ... (options pauses N, ...)`; the `boot: probe: tab` lines
   (which tab is lit); every `boot: label` line; the `boot: rows:` line (the list and its rows,
   or why it was not cut); `Start picked`, `closed ... ms after Start`; and `the pause menu is
   the game's again`.
8. Without `auto_continue.txt` (or with `after any` in `boot_menu.txt` and a manual Continue) the
   same steps check it without the auto load. Without `boot_menu.txt` nothing of this happens.

## What the owner should check (VR or flat, about a minute)

1. Put `main_menu.txt` (empty) in the game folder, and no `auto_continue.txt` yet. Start the
   game from the launcher and wait on the title.
2. **Look:** START, LOAD GAME, QUIT GAME one under the other at the top left, no gaps, and a
   small OPTIONS at the bottom right.
3. **Down** 3 times, slowly, with short flicks of the stick (bout 195's way): Load Game, Quit
   Game, Start. **One flick, one row**: Options is not a stop any more. **Up** 3 times: Quit
   Game, Load Game, Start. Each flick lights the next shown row a moment (about 0.2 to 0.6 s)
   after the stick is let go; Load Game to Quit Game lights OPTIONS in the corner for a moment
   on the way. The highlight never stays on an empty place or on OPTIONS. Then once with the
   D-pad (the right stick click held, VR), and once holding the stick down (the menu's own
   repeat). Flat: move the mouse over where the blank rows were: nothing lights up.
4. **Right and Left**, from each row (about 1 s each way):
   - On **Start**, push the stick (or the D-pad) **Right**: the cursor goes to OPTIONS in the
     corner (it lights LOAD GAME a moment on the way) and stays there. Push **Left**: back on
     START.
   - On **Load Game**, Right: OPTIONS. Then **Down** (not Left): back on LOAD GAME.
   - On **Quit Game**, Right: OPTIONS. Then **Up**: back on QUIT GAME.
   - On OPTIONS, Right again: nothing. On any row, Left: nothing.
   - Right, then **A** on OPTIONS: the Options screen opens. Move around in it, change a
     setting with Left and Right (a slider or a switch must move), then back out (B) to the
     title, and push Down: the cursor goes to QUIT GAME.
   - A pressed while the cursor is still moving does nothing (it is held back).
5. Pick **Start**: it continues the save. The log lines to read:
   - `mainmenu: rows: 8 rows under list ... (step 82): Continue (0, 287) -> (0, 287); New Game
     (0, 205) -> (4000, 205); ...` (the plan), and no `left where the game put them` or `given
     back` line;
   - `mainmenu: rows: the cursor came to blanked "..." (down): N presses to "..."`, then
     `press 1: the D-pad Down ...` and `the press moved it to ... in N ms`, ending in `done`
     (no `did not move it` line); Load Game Down: `came to blanked "Sign in to PlayStation"
     (down): 3 presses to "Quit Game"`, through `passed-over "Options"`;
   - for Right: `Right on "...": N presses through the menu's order to Options in the corner`,
     `corner press ...`, `the corner press moved it to Options ...: on Options`, then for Left
     `back from Options: N presses to "..."` and `moved it back to "..." ...: done`; after A
     on Options, `A on Options: the Options screen has the pad`, and after backing out and
     Down, `"Play Credits" lit after Options`;
   - `input: the player's Right kept from the game ...` once a push;
   - `mainmenu: the game's load is there: ...`, then `mainmenu: the game queues a load: slot 0
     (auto.sav), the game's own ...`: **the slot the title's Start (Continue) loads**.
6. **Auto-continue:** add an empty `auto_continue.txt`, keep the mouse still, start from the
   launcher. About 2.5 s after the menu shows, the save loads with no press. The log:
   `auto-continue: ... the game's load of slot N (name, the newest save of player ...) is
   queued (how auto)`, then `the game queues a load: slot N ..., the mod's auto-continue`. N
   should be the slot step 5 showed for Start.
7. If a row did not move, or the log says `the game puts "..." back`, send the log: then the
   layout writes the places every frame, and the next step is the layout's own slots. If in
   the Options screen Left or Right did not change a setting, send the log too (the risk in
   "Options in the corner").
8. Without the files, the title is the game's again (the rows go back at the next image).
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
1. Put `main_menu.txt` (empty) in the game folder, and no `auto_continue.txt` yet. Start the
   game from the launcher and wait on the title.
2. **Look:** START, LOAD GAME, QUIT GAME one under the other at the top left, no gaps, and a
   small OPTIONS at the bottom right.
3. **Down** 3 times, slowly, with short flicks of the stick (bout 195's way): Load Game, Quit
   Game, Start. **One flick, one row**: Options is not a stop any more. **Up** 3 times: Quit
   Game, Load Game, Start. Each flick lights the next shown row a moment (about 0.2 to 0.6 s)
   after the stick is let go; Load Game to Quit Game lights OPTIONS in the corner for a moment
   on the way. The highlight never stays on an empty place or on OPTIONS. Then once with the
   D-pad (the right stick click held, VR), and once holding the stick down (the menu's own
   repeat). Flat: move the mouse over where the blank rows were: nothing lights up.
4. **Right and Left**, from each row (about 1 s each way):
   - On **Start**, push the stick (or the D-pad) **Right**: the cursor goes to OPTIONS in the
     corner (it lights LOAD GAME a moment on the way) and stays there. Push **Left**: back on
     START.
   - On **Load Game**, Right: OPTIONS. Then **Down** (not Left): back on LOAD GAME.
   - On **Quit Game**, Right: OPTIONS. Then **Up**: back on QUIT GAME.
   - On OPTIONS, Right again: nothing. On any row, Left: nothing.
   - Right, then **A** on OPTIONS: the Options screen opens. Move around in it, change a
     setting with Left and Right (a slider or a switch must move), then back out (B) to the
     title, and push Down: the cursor goes to QUIT GAME.
   - A pressed while the cursor is still moving does nothing (it is held back).
5. Pick **Start**: it continues the save. The log lines to read:
   - `mainmenu: rows: 8 rows under list ... (step 82): Continue (0, 287) -> (0, 287); New Game
     (0, 205) -> (4000, 205); ...` (the plan), and no `left where the game put them` or `given
     back` line;
   - `mainmenu: rows: the cursor came to blanked "..." (down): N presses to "..."`, then
     `press 1: the D-pad Down ...` and `the press moved it to ... in N ms`, ending in `done`
     (no `did not move it` line); Load Game Down: `came to blanked "Sign in to PlayStation"
     (down): 3 presses to "Quit Game"`, through `passed-over "Options"`;
   - for Right: `Right on "...": N presses through the menu's order to Options in the corner`,
     `corner press ...`, `the corner press moved it to Options ...: on Options`, then for Left
     `back from Options: N presses to "..."` and `moved it back to "..." ...: done`; after A
     on Options, `A on Options: the Options screen has the pad`, and after backing out and
     Down, `"Play Credits" lit after Options`;
   - `input: the player's Right kept from the game ...` once a push;
   - `mainmenu: the game's load is there: ...`, then `mainmenu: the game queues a load: slot 0
     (auto.sav), the game's own ...`: **the slot the title's Start (Continue) loads**.
6. **Auto-continue:** add an empty `auto_continue.txt`, keep the mouse still, start from the
   launcher. About 2.5 s after the menu shows, the save loads with no press. The log:
   `auto-continue: ... the game's load of slot N (name, the newest save of player ...) is
   queued (how auto)`, then `the game queues a load: slot N ..., the mod's auto-continue`. N
   should be the slot step 5 showed for Start.
7. If a row did not move, or the log says `the game puts "..." back`, send the log: then the
   layout writes the places every frame, and the next step is the layout's own slots. If in
   the Options screen Left or Right did not change a setting, send the log too (the risk in
   "Options in the corner").
8. Without the files, the title is the game's again (the rows go back at the next image).

## The Legends background (`title_background.txt`: `legends`; the game's with no file)

The owner (2026-12-06): "Where we at with changing the background of the main menu? Even just
red, to the Legends background, is good for now." Build v1053.9.1110.1020. The work was static
(pefile and capstone on a copy of the exe; the names of the packages unpacked earlier). The
game was not run.

### How the title picks its background [static]

- **The world's name is a global**, `+0x1CF5280`: a refcounted string that a static
  constructor (`+0x2DA50`) makes from the literal `"ghost_title"` (`+0x112D2A8`). Nothing else
  writes it. WarpForTitleWorld (`+0x50FB20`) builds a warp request (`+0x9239B0`), gives it the
  package (`+0x924A50`: the game object's `+0x1E948` if set, else `+0x7B7170`'s pick by the
  platform value `[+0x149C770 + 0x5C]`: `game.sprig`, or `game_e3.sprig` / `beta.sprig`), the
  world name from `+0x1CF5280` and the flags `0x200303`, and warps (`+0x918350`).
- **The time of day, the weather and the camera shot are the world's own data**
  (`ghost_title.xpps` and its cell `ghost_title_0_0_0.xpps`, in `gapack_misc_g`). The warp
  passes nothing else, and no native code sets a time, weather or shot for the title. The
  script descriptors `SET_TIME_OF_DAY` and `SET_WEATHER` have no native function in the
  registrar's table.
- `IsTitleWorld` (`+0x50FD50`) compares the game object's `+0x1E9C8` with the name hash of
  `ghost_title`, as before.

### How Legends gets its red background [static]

- **Legends' menu is not a title world.** It is the main island, world `"tsu"`, with two
  missions: **`m_lm_menu`** (hash `0x1085E9F04A374F5D`) and **`t_menu`** (`0x11E30490D44`).
  `+0x864B30` builds that warp: the package from `+0x7B7170`, the world `"tsu"` (`+0x112ED28`),
  the two missions' hashes pushed into the request's mission list, flags `0x6622011` (`| 0x40`
  when `m_lm_training` is loaded), then the same warp `+0x918350`. The hashes were matched with
  the name hash `+0x4E0870` (`title_background_selftest` checks them). `+0x914940` asks whether
  `m_lm_menu` or `m_lm_training` is loaded, and the Legends session's warp (`UpdateConnection`,
  `+0x709850`) sets extra flags (`0x2000001`) when its mission is `m_lm_menu`.
- **It is reached through the Legends session.** The script native `WARP_TO_LOBBY`
  (`+0xCFA340` -> `+0x86C6E0`) sets the session object's (`+0x3496160`) state to 5
  (`+0x706B50`, `[+0x1228]`); `REQUEST_ENTER_LEGENDS_MODE` (`+0xCFA250` -> `+0x86B9E0`) sets
  a flag (`[+0x145]`) on the object it is given. "Legends mode unavailable for the current
  user, boot to title in an attempt to recover" is the way back.
- **`m_lm_menu`'s package** (`m_lm_menu.sprig.xpps`, 588 KB, in `gapack_misc_m`) holds
  "Camera Placer Editor: Multiplayer Menu", the classes' videos (`v_l_warrior_flurry`,
  `v_l_hunter_sharpshooter`, `v_l_strategist_breathofyakushi`, `v_l_assassin_shadowstrike`),
  curves and shaders. The red look comes with that mission, in the island [guess, medium: its
  data is hashed and compressed, the colours were not read].
- **No UI layer or movie.** `movies/uifullscreen` has five gadget tutorials (`v_t_*`), and the
  65 `v_l_*` movies in `movies/tutorial` are the classes' skill videos. None is a menu
  background.

### What could be done, and what the mod does

1. **Warp the title to Legends' world** (the best option, asked for first): not safe. It would
   load the whole island instead of the 3 s title world, start Legends' own menu mission
   (its scripts, cameras and the session), and leave the Ghost title's script and menu
   behind (the title's rows are its script's; see "The background"). It needs the Legends
   manager and is the Legends mode itself, not a backdrop. Not built.
2. **Apply Legends' grade or sky** to the title: its grade is data in `m_lm_menu`'s package,
   loaded only with that mission, and the mod ships no game-derived files. So the mod makes a
   grade of its own in the Legends style. **This is what is built.**
3. **A fullscreen UI background:** there is none to play (above).

**What it does:** while the title world is loaded (`[+0x1ED1FD0 + 0x1E9C8]` is
`ghost_title`'s hash) and the image is on the floating screen (not shown from the head), the
game's image in the headset is drawn again through a red-and-black grade
(`shaders/title_grade.hlsl`, `render/TitleGrade.cpp`): its luma, stretched between 0.04 and
0.85, is mapped along near black, a deep red, the Legends red and a warm white. The dark
clouds turn to ink and deep red, the grass and the light to Legends red, and the menu's white
text and its brush-stroke highlight stay near white. Only the headset is changed; the window
on the monitor keeps the game's image. Nothing is hooked or written in the game: the world's
hash is read once a headset frame.

- **Checks** at start: IsTitleWorld's 21 bytes (`+0x50FD50`) and its caller's `lea rcx,
  [game]; call +0x50FD50` (`+0x659EF9`, the call's target checked too). If either differs, the
  log says `title background: NOT available ...` and the title is the game's.
- **The pipeline** is made right after the blit (the title is the first thing shown), once,
  named `title_grade` in the progress file. `no_title_grade_pipeline.txt` leaves it out, as the
  other overlays, and the mod writes that file itself after a crash in the driver's shader
  compiler while making it. Safe mode leaves it out.
- **`title_background.txt`** (a development switch, in the launcher's dev list and the
  uninstall script): **`legends`** is the Legends red; no file, an empty one, or `game` keeps
  the katana in the grass (the owner, 2026-12-06: off until the real Legends scene is in; it
  was legends with no file before). `#` starts a comment; the last word wins. Read once at start.
- **The log:** `title background: LEGENDS (title_background.txt ...)` at
  start, `title background: the Legends red's pipeline is ready`, then `title background: the
  title world is up: its image in the headset in the Legends red at N s since the launch` and
  `... the Legends red is off ...` when the title goes.
- **Also red:** the loading screen after Start while the title world is still loaded (about
  6 s in bout 191), and the title again after Quit to title. The pause menu is never red (the
  island is loaded).
- The pure part is [`src/game/TitleBackground.h`](../src/game/TitleBackground.h) (the file,
  the hashes, the grade, when it is drawn); the game side is
  [`src/game/TitleBackgroundGame.cpp`](../src/game/TitleBackgroundGame.cpp).
  `title_background_selftest` checks them and draws the grade on the software device (DXIL and
  DXBC) against the CPU's.

### What the owner should check (headset, about a minute)

1. Write `legends` in `title_background.txt` in the game folder (off by default since
   2026-12-06). Start the game from the launcher, in the headset.
2. **Expected:** on the floating screen, the title in red and black: the storm clouds dark red
   and black, the katana and the grass Legends red, START, LOAD GAME and QUIT GAME still white
   and readable, the highlight's brush stroke white. The monitor's window shows the game's
   own grey-green title.
3. Pick **Start**: the loading screen may be red for a few seconds, then the game is in its
   own colours. Open the pause menu: its own colours.
4. In `tsushimavr.log`: `title background: LEGENDS ...`, `pipeline: title_grade made`,
   `title background: the title world is up ...` and, after Start, `... the Legends red is
   off ...`.
5. The way back: delete `title_background.txt` (or write `game` in it) and start again:
   the katana in the grass as before (`title background: the game's (title_background.txt
   ...)`). Then delete the file.

## The Legends scene behind the title (`title_scene.txt`; off with no file)

The owner rejected the red grade ("we need an actual wiring"): the real Legends menu scene, the
island with Legends' menu mission, behind the Ghost title. Built 2026-12-07 on
`feat/title-and-crunch` (from the WIP `feat/title-legends-scene`); **not run yet**.

### The two warps [static, build v1053.9.1110.1020; every address byte-checked at start]

- Every warp goes through **RequestWarp** `+0x918350` (game `+0x1ED1FD0`, the request, the
  params). The request (built by `+0x9239B0`) holds the package `+0x100`, the world `+0x108`
  and the mission paths `+0x118` (0x38 each: up to five hashes, a count at `+0x28`, a value at
  `+0x30`, added by `+0x923B70`); the params hold the flags at `+0x20`.
- **The Ghost title:** `WarpForTitleWorld` `+0x50FB20` sends the string at `+0x1CF5280` (set at
  boot to the literal `ghost_title` `+0x112D2A8`, refcount 0), no mission paths, flags
  0x200303; its call returns to `+0x50FC9B`.
- **Legends' menu:** `+0x864B30` sends world `tsu` (`+0x112ED28`) with the mission path
  {`m_lm_menu` 0x1085E9F04A374F5D, `t_menu` 0x11E30490D44} (`+0x923B70(request, path, 1)`) and
  flags `| 0x6622011` (bit 8 queued unless a session check says otherwise; `| 0x40` when the
  training mission is the one asked). Same game object and package lookup as the title's.
- A loaded world's hash goes to game `+0x1E9C8` at `+0x59C275` (in `+0x59C210`, called only by
  the warp's LoadWorld `+0x91ABF0`); `IsTitleWorld` `+0x50FD50` compares it with
  0x0362F519A3D60AEA. The warp's states (44, `Pending` to `Done`, names at `+0x180BD00`) change
  through `+0x91A3A0` (state at `+0x208`).

### What the switch does

- **`probe`**: logs every warp request (who asked, world, package, mission paths, flags), each
  world loaded, and each warp's state path, plus three clean-room facts beside each line: the
  world-mode byte (game `+0x80F09`: 0 none, 1 loading, 2 a 3D world), the full-screen fade's
  alpha (`+0x14AFF80` `+0xC`) and the skippable-scene slot (`+0x34EE7E0`). Changes nothing.
- **`legends`**: the title's warp goes to `tsu` with Legends' menu mission path; while that island
  is the title, its hash is stored as `ghost_title`'s, so the game's 17 title checks still say
  "title"; the first other warp gives it its own hash back at its LoadWorld. Also `flags
  title|legends|0x...`, `tries N` (3), `bounce S` (20 s: a title asked again that soon after the
  island loaded means its scripts sent it back; then `ghost_title` for the rest of the launch).
- **`mission`**: the title keeps `ghost_title` and gets Legends' menu mission path added.
- The log: `title scene: the game's code (probe): RequestWarp +0x918350 found, ...` (each piece
  found / NOT found), `title scene: N of 4 pieces of the game's code found` (the facts), then
  `title scene: PROBE ...`. With any piece missing nothing is hooked and the title is the game's.

### What the owner should run (flat, a throwaway save, about 3 minutes)

1. Write `probe` in `title_scene.txt` in the game folder. Start the game from the launcher,
   flat. Wait at the title 10 s, Continue into a throwaway save, wait for the island, pause,
   quit to the title, wait 10 s, quit the game. Send `tsushimavr.log`.
2. Expected lines: `title scene: warp asked by +0x50FC9B (WarpForTitleWorld) ... world
   "ghost_title" (+0x112D2A8, refcount 0) ... flags 0x200303`, the world loaded lines, and one
   `title scene: warp ... Pending > ... > Done in N s` per warp, each with `world mode`, `fade
   alpha` and `skippable scene`.
3. Then (only after the probe looks as expected) `legends` in the same file, the same steps; the
   way back is deleting the file.
