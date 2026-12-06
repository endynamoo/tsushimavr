# The title menu

The owner (0.2 Big Crunch): "decode the main menu so we can just make it say Start, Load, Quit,
and settings off to a corner."

**Status (2026-12-05):** decoded statically; a first version is built behind `main_menu.txt`
(a dev switch, **off** with no file). **Not seen in the game yet.** It changes the labels only:
it renames, blanks and shrinks them. It cannot take a row out of the menu or move Options to a
corner yet (see "The gaps").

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
game goes through this hook. So the mod acts only while **the menu camera** is up (`View::SetPose`
returning to `+0xA38D31`, the title and pause menus [live, RE-NOTES.md]) or before the first
gameplay camera since the start (the title's labels are laid out before its camera's first
image).

## What `main_menu.txt` does

With the file there, the hook goes in. It goes in the first time the file is seen, and stays
in. Without the file it does nothing. While the menu is up, each label the rules name is
changed when it is laid out:

| Label (any case) | Default rule | Result |
|---|---|---|
| Continue | rename to Start | **Start** (continues the save: the Big Crunch goes on) |
| New Game | rename to Start, unless Continue is in the same menu | **Start** with no save; blanked when Continue is there |
| Legends, Enter Legends Mode, Iki Island, New Game+ | blank | the row shows no text |
| Options | small, 0.7 | its label at 70% of the font size |
| Load Game, Quit Game | none | kept |

Each label is logged once per menu (`mainmenu: label "..." (text id 0x..., box ...)
renamed/blanked/made small/kept`). The log gives the menu's real rows, their text ids and their
order, which is the decode this feature still needs. A menu counts as new once the menu camera
has been gone for 3 s. A blanked label is laid out as one space: the game itself never lays
out an empty one.

`main_menu.txt`, one rule a line (`#` comments; an empty file means the defaults):

```
rename Continue = Start
rename New Game = Start unless Continue
hide Legends            # blank the label
small Options 0.7       # its font size x 0.7 (0.3 to 1)
keep Options            # take a default rule away
defaults off            # start with no rules
log 0                   # log only the labels that were changed
```

The pure part is [`src/game/MainMenu.h`](../src/game/MainMenu.h), with
`main_menu_selftest` (36 checks). The hook is
[`src/game/MainMenuGame.cpp`](../src/game/MainMenuGame.cpp). The switch is in the launcher's
dev list (`LauncherCore.h`) and in `tools/uninstall.ps1`.

## The gaps (researched, not done)

1. **A blanked row is still a row.** Its highlight, its spacing and its handler stay. Picking
   the blank row where Legends was still enters Legends. To take a row out, the hook would
   have to reach the row object (the text box's owner) and set its visibility property
   (`IS_VISIBLE`-like, per object), or skip it in the screen's child list. Neither the owner
   link nor the visibility field is decoded. Next step, live: start with `skip_probe.txt` and
   `main_menu.txt`, sit on the title for 10 s, and read which natives and members the title
   script uses (`IS_VISIBLE_FOR_*`, `IS_SELECTED`, `ADD_IF_PLATFORM` and others). Then walk
   from a logged box pointer to its parent.
2. **Options in a corner.** The row's place comes from its layout in the screen's data
   (layout kinds `PlaceVert`, `PlaceHorz`, `CenterVert`, `GridByRow` and others at
   `+0x17BB7A8`). The text box only gets its own rectangle. Moving the label alone would leave
   its highlight behind, so the mod only draws the label smaller. Moving it to the end of the
   list is the same problem as removing a row.
3. **Order.** "New Game is blanked when Continue is there" works only if Continue is laid out
   first. On PS5 it is the top row [guess]. If New Game came first, both would read Start. The
   log shows the order.
4. **Other languages.** The rules match the English text. A text-id rule (from the log's ids)
   would work in every language. It is not built yet.
5. **The pause menu** is under the same camera. None of its rows has the default labels
   (Load Game and Quit Game are kept, and Options is only made smaller), so it looks the same
   apart from a smaller Options.

## What the owner should check (flat screen)

1. Put an empty `main_menu.txt` in the game folder, start the game from the launcher, and
   wait on the title menu.
2. Look: does the top row read **Start**? Are the Legends and Iki rows blank? Is Options
   smaller? Are Load Game and Quit Game unchanged?
3. Pick **Start**: it should continue the save (or start a new game with no save).
4. Send `tsushimavr.log`. The `mainmenu:` lines give the real rows, their text ids and their
   order, plus `hook ... ready` or `NOT available`.
5. Without the file (or with it deleted), the menu is the game's again from the next time it
   is opened.
