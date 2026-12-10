# The game's menus in VR: every screen, how it opens and closes, what is inside (research, 2026-12-09)

The owner (2026-12-09): "Research how to make the game menu compliant with our VR systems. We need
to know how to get into every single tab, open it, close it, and everything inside each tab too."

Branch `research/game-menu-vr` (from `test/rolling-25`). This page is the research and a
**read-only probe** (`game_menu.txt` with the word `probe`); section 5 says what one run must do
to fill the gaps.

**Built since (2026-12-09, shipped in 0.2):**

- **Which menu is up is decided by the screens** (`GameMenu.h` `IsMenuScreen`, `MenuScreenUp`,
  `GameMenuDecision`; bout 254, `0df0a161`). The 88 screens of section 1 are read on the game's
  thread every image, probe or not. A game menu is up when one of the menu screens (31 GameMenu,
  32 ItemsPage, 33 GearUpgrades, 34 Journal, 35 Settings, 36 WorldMap, 37 and 49 the Legends
  menus, 55 MeditationMenu, 56 HeroUpgrades, 57 PauseMenu, 58 SimplePauseMenu, 59 to 62 the
  shops, 63 StartupMenu, 64 TitleMenu, 79 PhotoMode, 82 ConfirmationPopup) is shown and active,
  or its menu is active. The options pause count is the sign only when the screens cannot be
  read; never the menu camera (the New game's opening cutscene poses from its site) or the time
  scale. While a menu is up the headset shows the floating screen and the player's buttons go to
  the game ([VR-MAIN-MENU.md](VR-MAIN-MENU.md) 4.6).
- **The full-screen cards count too** (83 RewardCelebration, 85 ToolUnlockFullscreen, 86, 87)
  while their menu is active: they pause the game and take input (bout 266: the owner stuck
  behind 85 for two minutes).
- **The flat game's progression cards are stamped out** (`progression.txt`, `off` by default
  and shipped; `src/game/Progression.h`): when such a card is up the mod confirms it (A) if it
  pauses, then closes it with the game's own Hide (`+0x6F9220`) and, if its menu is still
  active, the menu's `SetActive(menu, 0)` (`+0x7D7D10`). `on` keeps the game's cards (on the
  floating screen, the buttons to the game); `probe` only logs them.
- **The menu button** opens the mod's VR menu, whose **Game menu** row sends START for the
  game's own menus (`menu_button.txt`, VR-MAIN-MENU.md 4.6).

Build: v1053.9.1110.1020 (`GhostOfTsushima.exe`, 29,413,840 bytes). Static work used pefile and
capstone on a copy of the exe; names of script properties come from replaying the registrar
(`+0xE7070..+0x32ADF1`, the method of CUTSCENE-SKIP.md). Live facts come from the mod's own logs
(bouts 188 to 199, 249, 250 and **252**: the owner walked every page of the title's Options).
Clean room: no other mod's code or data. Tags: **[static]** read from the code, **[live]** seen
in the game, **[guess]** inferred.

Related: [MAIN-MENU.md](MAIN-MENU.md) (the title and the pause menu, sixth pass),
[ITEMS-AND-INVENTORY.md](ITEMS-AND-INVENTORY.md) (the new-item cards), [VR-MENU.md](VR-MENU.md)
(our panel), [FLOATING-UI.md](FLOATING-UI.md) (the floating screen), [CONTROLS.md](CONTROLS.md).

## Short answer

1. **Every screen of the game is one of 88 "UI maps"**, an enum (`OverlayTitleE3` 0 ..
   `LegendsInvite` 87). The scripts register one UI object per screen in an array of 88 pointers
   at **`+0x348F7F8`**. Each object has a **shown** byte (`+0x75E`) and an **active** byte
   (`+0x75F`); a menu (CMenu) also has its own **active** byte (`+0x810`), its "options menu"
   flag that pauses the game (`+0x7FB`) and its input context (`+0x800`). So **which screens
   are open is a plain read of 88 pointers and a few bytes**: no hooks needed [static, high].
2. **What is inside a screen (the tabs, rows, grids, the cursor) is script, not native code.**
   There is no native list, grid, tab or cursor class; the exe has CUi, CMenu, CMenuPageUi,
   CScrollBox, CDialogBox, CTextBox and CUiTable, and the scripts build every list out of them.
   The title's cursor was looked for in bout 190 and is not a native field (MAIN-MENU.md). The
   **selection shows as a text colour**: the lit row's text box has its own colour (`+0x1FC`).
   That is what the probe reads [static + live].
3. **Opening and closing:** the game's own primitives are **Show `+0x6F7D80`** and **Hide
   `+0x6F9220`** (48 and 65 callers; the scripts' `TRIGGER_UI` / `UNTRIGGER_UI`). The mod already
   uses Hide safely on HUD screens (the bow's reticle, CameraProbe.cpp). For the **menus** the
   safe way stays the buttons: START opens the game menu (the tabbed one), B backs out one level,
   LB / RB change tabs [live]. Calling Show on a menu skips its script's set-up (camera, tab
   state, pause) [guess, high risk]: not recommended.
4. **Pausing:** a menu whose `IS_OPTIONS_MENU` is set (the default for every CMenu) calls
   **`Pause(game, 4)`** when it becomes active and `Unpause(game, 4)` when it goes. The first
   pause of any kind takes the gameplay's input away (an input context at game `+0x80F28`), and
   the time scale goes to 0 within 10 ms [static + live]. Our VR panel can read the count, and
   (with care) **use the same pause**: `Pause(game, 4)` / `Unpause(game, 4)` from the game's
   thread, paired (section 3).
5. **What our VR menu can replace:** the Options pages (they are settings the mod can already
   read or write elsewhere, or that do not matter in VR), the pause list (save, load, quit: the
   game's own functions are known), and later the gear loadout. **What should stay the game's
   screen on the floating panel:** the map, the journal, techniques, collections, rewards, the
   vendors, photo mode, the haiku and choice prompts. The best way to drive those from VR is
   **the laser as the mouse**: the PC port's menus follow the mouse (hover selects, click
   confirms), and the game reads the cursor with `GetPhysicalCursorPos` and clicks through raw
   input, so a ray on the floating panel can move the real cursor and click (section 4).
6. **The probe** (`game_menu.txt`: `probe`) logs every screen that opens or closes, the menus'
   active state, the pause counts, the focus (the newest active menu), the lit tab, the lit
   Options page and every lit row with its text and its row's other texts (values, counts), as
   they change; **Ctrl+F10** writes the whole tree of every open screen to
   `game_menu_dump_N.log`. One flat run through every tab fills in the table in section 1.3.

**For the coordinator: what the current build already logs in-game, and what needs the probe.**
The mod's label hook (`main_menu.txt`, MainMenuGame.cpp) logs labels **only while the title is
up** (`OnTitle`), each label once, **at most 256** (bout 252 reached the cap: the Accessibility
page was cut short). In the in-game pause menu the current build logs only the time scale
(`slow motion: the game's time scale is 0.00`), the menu camera, the options pause count when
`boot_menu.txt` is on, and the boot menu's own session. **Which screen opened, which tab is lit,
which row is lit, and the rows' texts in-game all need this probe.**

## 1. The screens

### 1.1 The table [static, high]

- The names: 88 pointers at `+0x17BB800`, named by `+0x832530` (`cmp ecx, -1` ... `lea rcx,
  [table]; mov rax, [rcx + rax*8]`).
- The objects: **88 pointers at `+0x348F7F8`**, read by `+0x99A600` (`cmp edx, 57h; ja; ...`),
  whose only caller is a script native (`+0xD13020`). They are written by **REGISTER_UI**
  (`+0xCF2F60` -> `+0x6596B0(id, ui)`, which takes only UI objects whose class data's `+0xB8` is
  4) and by `+0x659650` (the hashed native at `+0xD00430`). `REGISTER_UI_PROXY` (`+0xD003A0` ->
  `+0x6592E0`) fills a second slot, `+0x3495E38`: the UI that `Pause(game, 1)` shows.
- A slot is empty until its script registers it; the probe logs how many are registered.

| Id | Name | What it is in the game [guess unless marked] |
|---|---|---|
| 0, 1 | OverlayTitleE3, OverlaySonypresentsE3 | old show overlays |
| 2, 3 | ArrowHudSelect, BowHudSelect | the arrow and bow wheels (hold L2? the probe says) |
| 4 | QuickFire | the quick-fire tool (R1) |
| 5 | GrappleTarget | the grapple prompt |
| 6..10 | HeroHealth, HeroStatus, HeroStatusIconList, HeroQuickFireIcon, HeroStanceIcon | the HUD |
| 11 | HitMarker | HUD |
| 12 | Hwacha | the hwacha's HUD |
| 13 | InterestTarget | HUD |
| 14, 15 | Letterbox, LetterboxMenu | cutscene bars |
| 16, 17 | Reticle, ReticleBow | the aim reticles **[live: hidden by the mod's vr_bow.txt]** |
| 18 | ScareLevel | the terrify meter |
| 19 | Showdown | the standoff's HUD |
| 20, 21 | ThrowAimArc, ThrowAimArcNew | the throw arc |
| 22 | TouchSelect | the touchpad gestures (swipes) |
| 23 | Ultimate | Ghost stance / Dance of Wrath |
| 24 | StanceSelect | the stance wheel (hold L1) |
| 25 | ToolSelect | the tool wheel (the quick-fire tools) |
| 26 | NavPainting | the guiding wind |
| 27, 28 | DuelEnemyHealth, FearEnemyHealth | HUD |
| 29 | SaveNotification | the saving icon |
| 30 | BokkenDuel | the bokken duels' HUD |
| **31** | **GameMenu** | **the tabbed game menu (START): the tab bar** |
| **32** | **ItemsPage** | **Gear** |
| **33** | **GearUpgrades** | gear upgrades (the smith, the armourer) |
| **34** | **Journal** | **Journal** (tales) |
| **35** | **Settings** | **Options** (the pages of section 2.6) |
| **36** | **WorldMap** | **Map** |
| 37..54 | Legends* | Legends' screens (not used in the story) |
| 55 | MeditationMenu | the hot springs / the meditation |
| **56** | **HeroUpgrades** | **Techniques** |
| **57** | **PauseMenu** | the pause list (save, load, quit) [MAIN-MENU.md: "the scripts' screen"] |
| 58 | SimplePauseMenu | a pause without the full menu (photo mode, cutscenes) |
| **59, 60** | **PurchaseItemMenu, PurchaseItemPage** | **the vendors' shops** |
| 61, 62 | DonationItemMenu, DonationItemPage | the shrines' donations |
| 63 | StartupMenu | the boot ("press any button") |
| 64, 65 | TitleMenu, TitleBasePage | the title **[live: MAIN-MENU.md]** |
| 66 | ObeliskMeter | Legends |
| 67, 68 | Party, Recap | Legends |
| 69..72 | Legends* | Legends |
| 73 | HaikuMenu | the haiku's three choices |
| 74 | PlayerChoiceMenu | dialogue choices (CPlayerChoiceMenu: `CHOICES`, `CHOICE`, `IS_NONE_SELECTED` +0x834) |
| 75 | StartMissionMenu | "start the tale?" (CStartMissionMenu: `MISSION_TO_START`) |
| 76 | SurveyLandscapeMenu | the vistas |
| 77 | MissionFail | "Desynchronised" / retry |
| 78 | PlaceholderCutscene | |
| **79** | **PhotoMode** | **photo mode** |
| 80 | MovieText | subtitles of movies |
| 81 | SkipCutscene | the skip prompt |
| **82** | **ConfirmationPopup** | yes / no questions |
| **83** | **RewardCelebration** | the new-item card (ITEMS-AND-INVENTORY.md) |
| 84 | BlackScreen | fades |
| **85** | **ToolUnlockFullscreen** | the new-tool card |
| 86 | UpsellNotification | |
| 87 | LegendsInvite | |

Where a tab has no screen of its own (**Collections, Rewards**), it is a page (CMenuPageUi) of
the game menu [guess]: the probe's `tab` line then names it from the lit tab label.

### 1.2 A screen's object [static, high]

```
CUi (vtable +0x1142260, constructor +0x6DF580; base +0x585B30 -> +0x9390E0, the node)
  +0x38 parent, +0x40 next sibling, +0x48 previous sibling   [live, bout 190]
  +0x120 / +0x124 local x / y (1920 x 1080 canvas, origin at the centre, y up)  [live]
  +0x6C0 its data's id, +0x6D8 load state, +0x6E0 the loaded data
  +0x75E SHOWN    (Show +0x6F7D80 sets it, Hide +0x6F9220 clears it and fades)
  +0x75F ACTIVE   (set when shown and loaded; then vtable +0x230 runs)
  +0x76C fade-in time
CMenu (vtable +0x11502A8, constructor +0x7D6750), a CUi
  +0x7E0 / +0x7E8 its trigger actions (ADD_TRIGGER_ACTION: 0x18-byte rows, the action id first)
  +0x7F8 JOYSTICK, +0x7F9 SOUND_PAUSE_KIND, +0x7FA REMOVE_ACTIONS (bools)
  +0x7FB IS_OPTIONS_MENU (bool, 1 by default: pauses the game)
  +0x7FC IS_PAUSE_MENU (an enum, 9 by default)
  +0x800 its input context (made by SetActive; holds the actions it takes from play)
  +0x810 ACTIVE   (SetActive +0x7D7D10)
CTextBox (vtable +0x121E728, constructor +0x97A5D0; a node, not a CUi)
  +0x1B8 text id (-1: its own string at +0x1C0, refcounted, UTF-8 from +4)
  +0x1FC text colour (ARGB): the lit row's differs   [live, bout 190]
```

- **Opening a screen:** `Show(ui)`: does nothing if `+0x75E` is set; else sets it, runs vtable
  `+0x220`, starts the fade, loads its data (`+0x6EF990`) and, once loaded, sets `+0x75F` and runs
  vtable `+0x230`. For a CMenu, `+0x230` (`+0x7D6FB0`) is `SetActive(menu, 1)`; `+0x238`
  (`+0x7D7120`) is `SetActive(menu, 0)`.
- **SetActive(menu, on)** `+0x7D7D10`: stores `+0x810`; on: `Pause(game, 4)` if `+0x7FB`, makes
  the input context `+0x800` (`+0x539D90` with set 0x16), registers its trigger actions
  (`+0x7D8630`: a bit set of the actions, plus bits 2, 3, 8 from REMOVE_ACTIONS and the action
  groups), and sends UI event `0xA0`; off: event `0xA1`, `Unpause(game, 4)`, releases the
  context.
- **The scripts drive it.** Show's 48 callers include the trigger component `+0xBC7360` (a task's
  `TRIGGER_UI` with a screen id: it fetches the slot and calls Show). Hide's 65 callers include
  `+0x6AFE26` (hides `ToolSelect` and `StanceSelect` together: the wheels close as one) and
  `+0x59AEE3` (the pause's UI on Unpause).
- `+0x538C50` checks whether one of `LegendsMenu` (37), `LegendsCompleteMenu` (70) or
  `StartupMenu` (63) is active (`+0x75F`): "a blocking menu is up" for the options-menu sound.

### 1.3 Which screen each tab is: what is known, what the probe must say

| Tab / screen | Screen id | How it opens | How it closes | Known |
|---|---|---|---|---|
| Game menu (tab bar) | 31 GameMenu [guess] | START in play | B (from the tab's top level) or START | START / B [live, bouts 189, 197] |
| Map | 36 WorldMap | START (opens on the last tab; bout 189 opened on Map); the pad's View (touchpad) [guess] | B | [live: Map's labels laid out at opening, bout 189] |
| Journal | 34 Journal | START, LB / RB to it | B | tab label [live] |
| Gear | 32 ItemsPage | START, LB / RB | B | tab label [live] |
| Techniques | 56 HeroUpgrades | START, LB / RB | B | tab label [live] |
| Collections | a page of 31 [guess] | START, LB / RB | B | tab label [live] |
| Rewards | a page of 31 [guess] | START, LB / RB | B | tab label [live] |
| Options | 35 Settings | the last tab; on the title, the Options row | B (one level per press) | [live, bout 252 on the title] |
| Pause list (Save, Load, Quit) | 57 PauseMenu [guess] | inside the game menu (which tab: not seen) | B | labels [static, MAIN-MENU.md] |
| Photo mode | 79 PhotoMode | hold the touchpad and press... (the game's hint: "Hold [] and press [] to access Photo Mode") | B / Circle | hint text [live, bout 252] |
| Stance wheel | 24 StanceSelect | hold L1 [guess] | let go | |
| Tool wheel | 25 ToolSelect | the quick-fire button held [guess] | let go | |
| Arrow / bow wheels | 2, 3 | hold L2 / switch arrows [guess] | let go | |
| Gestures | 22 TouchSelect | touchpad swipes [guess] | | |
| Vendors | 59, 60 | the vendor's prompt in the world | B | |
| Gear upgrades | 33 | the smith's / armourer's prompt | B | |
| Choices, haiku | 74, 73 | the story | a choice | |
| Confirmation | 82 | any yes / no | A / B | |
| New item / tool cards | 83 / 85 | the story; time stops (ITEMS-AND-INVENTORY.md) | A | [live: A, bout 250] |

**The probe's run fills the "Screen id" column for certain** (each `game menu: screen N ... SHOWN`
line names the screen as it opens) and the tab-to-page rule (the `tab` lines).

### 1.4 The focus [static, medium]

No native stack of menus was found. What exists: each **active** CMenu (`+0x810`) holds its own
input context (`+0x800`) with the actions it listens to, and `REMOVE_ACTIONS` takes them from
play. The newest active menu answers first [guess, medium: input contexts are pushed as they are
made]. The probe keeps that order itself (`FocusOrder`, GameMenu.h): **the focus is the newest
active menu**; a ConfirmationPopup over the game menu takes the focus and gives it back when it
goes. The game object's `+0x207F8` tables that SetActive clears on the way out (`+0x7D8`, `+0x7DC`)
are the game's general handle tables (40-odd users), not a menu stack.

## 2. Inside each tab

### 2.1 The model: rows are text boxes, the cursor is a colour [live + static]

- **The rows:** a list is a CUi whose children are rows (CUi), each with one or more text boxes
  (CTextBox): its label, and its values (a count, a setting's value, a description). On the title:
  box -> row -> list -> group -> menu (MAIN-MENU.md, "The objects").
- **The cursor:** not a native field (MAIN-MENU.md, "The cursor's own field: not found"). The
  script sets the lit row's text colour through the text box's `HIGHLIGHT_COLOR` / `DIM_COLOR`
  properties. On the title: `FFD4D9D2` normal, `FF000000` on the white brush, `FFFFFFFF` on a dim
  row. **The probe's rule:** in a list of 3 or more boxes, the one box whose colour no other box
  of the list has, while another colour is shared, is lit (`Lit`, GameMenu.h; checked in the
  selftest). The tab bar is a list too: its lit label names the open tab.
- **A row's data:** the row's other text boxes. The probe logs them with the lit row ("its row:
  On | Show blood effects during combat.").
- **Text:** a text box shows a text id (`+0x1B8`) from the language package, or its own string
  (`+0x1C0`: values like "100", "2560 x 1440"). The probe reads the id's text read only, as the
  game's lookup does (`+0x4F1C50`: each loaded package's rows `{id, text}` sorted by a signed id,
  at package `+0x18`, count `+0x20`; the dictionary at `+0x149BE08`). The PC remap of
  `+0x4F1EF0` (a few ids swapped for PC variants) is not applied: a handful of ids may print the
  console's word.
- **Index:** a row's place in its list is counted along its siblings (`+0x48` back to the head).

### 2.2 Driving it

| Want | Directly (no buttons) | Buttons (the game's own) |
|---|---|---|
| Open the game menu | not recommended (Show skips the script) | START [live] |
| Close it | not recommended | B (each level), START from the top [live] |
| Next / previous tab | no native tab index (script) | RB / LB [live: "LB through its tabs", bout 249] |
| Move the cursor | no native cursor (script); **the mouse** (hover) [guess, high: the PC menus follow the mouse] | D-pad / left stick Up / Down (Left / Right on a setting changes its value) |
| Confirm | **a mouse click** on the row [guess, high] | A [live] |
| Back | right mouse button? [guess] | B [live] |
| Read the current tab | **yes**: the lit tab label (probe) | |
| Read the current row and its values | **yes**: the lit box and its row's texts (probe) | |
| Read which screen is open | **yes**: the 88 slots (probe) | |
| Hide a HUD screen | **yes**: Hide `+0x6F9220` (the mod does it for the reticles) | |
| Save, load, quit | **yes**: the game's own functions (MAIN-MENU.md: `UserLoadSlot`, `QuitGame` `+0xD116F0`, the save request of kind 2..6) | |

**Why the mouse is the way to drive the floating panel.** The exe imports
`GetPhysicalCursorPos`, `ScreenToClient`, `SetCursorPos`, `ShowCursor`, `ClipCursor` and the
raw-input calls (`RegisterRawInputDevices`, `GetRawInputData`) [static]. The UI has mouse
listeners (`IS_MOUSE_LISTENER`, `MOUSE_LISTENER_ID`, `MOUSE_LISTENER_PRIORITY`,
`SHOW_MOUSE_CURSOR`) [static]. MAIN-MENU.md found that rows moved off the screen cannot be
hovered and that a hovering mouse holds the selection [live]. So the floating panel's ray, mapped
to the game window's pixel, moved with `SetCursorPos` and clicked with `SendInput` (which raw
input sees), drives every list, grid, slider and tab of the game's own screens without knowing
their scripts. Cost: the game window must have the focus (it has, in VR), and the real cursor
moves.

**Where only buttons work** (no mouse target): the wheels (hold a button, flick the stick), the
map's pan and zoom (stick or mouse drag and wheel), photo mode's camera, the haiku and choice
prompts (the stick or a click [guess]).

### 2.3 Button sequences, per tab (the game's own controls on the pad)

From play:

- **Map:** START, then LB / RB until Map is lit (or it opens there). Left stick: the cursor;
  right stick or L2 / R2: zoom [guess]; A: set a marker / fast travel on a point; B: back to play.
- **Journal, Gear, Techniques, Collections, Rewards:** START, then RB / LB to the tab. In the tab:
  D-pad / stick moves, A picks, B backs one level; B at the top closes the menu.
- **Gear's sub-screens** (swords, armour, bow, charms, dyes, masks, hats): inside Gear, the stick
  to the slot, A opens its list, A picks, B back [guess, the console layout; the probe's lit-row
  lines will list them].
- **Options:** the last tab (in play) / the Options row (title). The page list: Down / Up, **A
  opens a page, B back to the list, B again leaves Options** [live, bout 252: A, B per page].
- **Photo mode:** the game's hint "Hold [] and press [] to access Photo Mode" (the two buttons are
  drawn as icons) [live]; B leaves.
- **Wheels:** hold the button and flick the right stick; let go [guess].

### 2.4 The Options pages [live, bout 252, the title]

The page list, top to bottom: **Gamepad, Game, Audio, Display, Graphics, Mouse & Keyboard,
Accessibility**. The prompts at the bottom: Select, Back, and per page Reset Defaults / Apply /
Show Graphics Options (Display) / Show Display Options (Graphics) / Key Mapping (Mouse &
Keyboard) / Privacy Settings. A page's rows are laid out only when it opens (the first label is
a clean "this page is open" signal).

| Page | Rows (in order of layout) |
|---|---|
| Gamepad | Control Scheme, Invert Camera (Horizontal), Invert Camera (Vertical), Camera Speed, Gamepad Orientation, Swap Left and Right Stick While Aiming, Vibration Intensity, Trigger Effect Intensity, Gamepad Audio, Gamepad Audio Volume; the control diagram (Aim, Block, Standoff, Call Horse, Heal, Show Gestures, Focused Hearing, Menu, Fire, Quickfire Weapons, Heavy Attack, Dash, Jump, Quick Attack, Player Movement, Camera Movement) |
| Game | Difficulty, Low Intensity Combat, Photo Mode, Photo Mode (Archery), Enable Armor Loadouts, Target Lock, Aim Assist; Visuals: Kurosawa Mode, Enemy Status Bars, Show Mask in Cutscenes, Hide Bow and Quiver, Show Blood, Hint Screen, HUD Style, HUD Widescreen Scale; System: Show Launcher, Reset Training Tips |
| Audio | Audio Output, Audio Language, Text Language, Subtitles, Dialogue Volume, Music Volume, SFX Volume, Cutscene Volume |
| Display | Monitor, Window Mode, Display Resolution, Aspect Ratio, Refresh Rate, VSync, Brightness, Contrast, HDR, HDR Max Luminance, UI Brightness (HDR), Upscale Method, Upscale Quality, Dynamic Resolution Scaling, Anti-Aliasing, NVIDIA Reflex Low Latency, AMD Radeon Anti-Lag 2, Frame Generation (Apply) |
| Graphics | Preset, Motion Blur Strength, Field of View, Texture Quality, Texture Filtering, Shadow Quality, Level of Detail, Terrain Detail, Volumetric Fog, Depth of Field, Screen Space Reflections, Screen Space Shadows, Ambient Occlusion (SSAO Quality), Bloom, Vignette, Water Caustics |
| Mouse & Keyboard | Key Mapping, Camera Sensitivity (H / V), Invert Aim (H / V), Aim Sensitivity (H / V) |
| Accessibility | Subtitle Backdrop, Subtitle Names, Subtitle Text Color, Large Text, Enhanced Combat Cues, Enhanced Wind Visibility, Mini-Game Controls, Projectile Indicator, Dark Flash Bomb Effect, Toggle Button Holds, Hold Actions Preset, Run / Walk / Gallop / Aim / Shoot / Select Mode, Menu Actions, Other Actions (the log hit its 256-label cap here: the end of the page was not logged) |

The page labels' text ids are in GameMenu.h (`kKnownLabels`). The in-game Options (from the pause
menu) is "slightly different" (the owner): the probe's walk will list it.

### 2.5 The vendors and the gear screens

Not seen in any bout. Their screens: PurchaseItemMenu / PurchaseItemPage (59 / 60),
DonationItemMenu / Page (61 / 62), GearUpgrades (33), ItemsPage (32). The probe's lit-row lines
give each item's name and its row's numbers (cost, count) as the cursor moves.

## 3. Pausing [static + live]

- **`Pause(game, reasons)` `+0x59B390`**, `Unpause` `+0x59AE50`, on the game object `+0x1ED1FD0`:
  - every call counts at game **`+0x80F24`**; the first one makes an input context
    (`+0x539D90`, set 0x10) at game `+0x80F28`: **play's input stops**;
  - reason bit 1: count `+0x80F38`; the first shows the UI registered by `REGISTER_UI_PROXY`
    (`+0x3495E38`; the "paused" screen [guess]);
  - reason bit 2: count `+0x80F3C`; the first calls `+0x69C140` (the sound's pause groups
    0xE..0x11 [guess, medium]);
  - reason bit 4: count **`+0x80F40`** (an options menu).
- Callers: CMenu SetActive (reason 4, `+0x7D7D6E`), another CMenu path (`+0x7D81AB`, reason 4),
  `+0x53B80B` (a system event: the window or the platform overlay [guess]), `+0x91A86F` (reasons
  from a state's `+0x218`) and `+0xB68DDA` (reasons 1 and 2 together).
- **Time:** in bouts 189 and 197 the time scale was 0.00 within 10 ms of START and back at 1.00
  0.8 s after B [live]. The pause's own clock slot is 9 (CutsceneSkipGame.cpp leaves it alone).
- **Audio:** a menu with `SOUND_PAUSE_KIND` (`+0x7F9`) set pauses the game's sound with it
  (`+0x7D6EB0`) [static, medium].

**How our VR panel can use it.** Today the VR panel (VR-MENU.md) does not pause; the world runs.
Two ways, both on the game's thread:

1. **Open the game's own menu** (START) behind the panel: the game pauses itself, and B closes it.
   Simple, proven, but the game's menu is then open too (drawn on the floating screen).
2. **Call `Pause(game, 4)` while our panel is open and `Unpause(game, 4)` when it closes**, once
   each, paired; check the bytes of `+0x59B4CF` and `+0x7D7D56` first (MainMenuGame.cpp already
   checks both). This is the game's own "an options menu is open" pause: time stops, play's input
   stops. Unverified: whether the time scale follows the count alone or needs the menu too
   (bout 197 says the time came back 0.8 s after B, the menu's close) [guess, medium]; a probe
   step (the count while our panel is open) would settle it. Never leave a pause unpaired: the
   game would stay stopped.

## 4. What our VR menu replaces, and what stays the game's

| Screen | Our VR panel (its own pages) | The game's screen on the floating panel |
|---|---|---|
| Pause list: Save, Load, Quit | **ours**: the game's own load (`UserLoadSlot`), the save request (kind 2..6), `QuitGame` (MAIN-MENU.md, VR-MAIN-MENU.md 3.4) | |
| Options: Game, Audio, Accessibility | **ours** for what matters in VR (difficulty, subtitles, volumes): the values are the game's settings, read from its settings; written through the game's menu until their fields are found [open] | the rest, through the laser-mouse |
| Options: Display, Graphics | **ours already** (the launcher's VR settings); the game's are mostly flat-only | if wanted, the laser-mouse |
| Options: Gamepad, Mouse & Keyboard | not needed in VR (the mod maps the controllers) | |
| Map | | **the game's** (the panel, the laser-mouse to pan and click; the wind instead for travel) |
| Journal, Techniques, Collections, Rewards | later, read only (names, counts from the probe's texts) | **the game's** |
| Gear (and charms, dyes, masks) | **ours later** for a loadout swap (feat/equipment-persist reads the gear) | the game's for browsing |
| Vendors, upgrades, donations | | **the game's** |
| Wheels (stance, tools, arrows) | **ours** (the mod's gestures already replace most: CONTROLS.md) | |
| Photo mode | | the game's |
| Cards, confirmations, choices, haiku | the cards are already confirmed by the mod (prompt_stop.txt) | the game's, with a click |

The rule: **anything that is a value the mod can read and set itself becomes our page; anything
that is a browsing screen with the game's own art and logic stays the game's, on the floating
panel, driven by the laser as the mouse.** The probe gives the data for the first and the screen
ids that tell the floating panel when to come up for the second.

## 5. The probe: `game_menu.txt`

Read only: nothing of the game's is written or called. On the game's thread (each image, at most
every 100 ms), flat and VR.

```
probe          # on (no file, or `off`: nothing)
every 100      # ms between reads (50 to 2000)
nodes 4000     # the most UI nodes walked under one screen (100 to 20000)
text 0         # ids only, no language lookup
hud            # the HUD screens' changes logged too (off: the reticle etc. are quiet)
```

What it logs (`tsushimavr.log`, lines `game menu: ...`):

- once: `probe: the game's 88 screens ... found` (every name and the code checked, else it does
  nothing), `N of 88 screens registered; shown now: ...`, and `a node's first child is at +0x..`
  (found on the first shown screen: the walk needs it);
- `screen 31 GameMenu: SHOWN, active, menu ACTIVE, options pause, takes input, pause kind 9 (was
  hidden; object ...)`: every screen that opens, closes or changes its menu state;
- `pauses 1 (reason 1: 0, reason 2: 0, options menus: 1) (was ...)`;
- `focus GameMenu (active menus, newest first: ...)`;
- `GameMenu (31): tab Gear, options page none lit, legends tab none lit (N text boxes, M nodes)`;
- `GameMenu (31): lit "Sword Kit" (text id 0x..., colour FF000000, box ..., row ... 3 of 12 in list
  ...); its row: 2 | Equipped`.

**Ctrl+F10** (the game window in front) writes `game_menu_dump_N.log` in the game folder: all 88
slots, the pause counts, the focus, and for every shown screen its whole tree (each node's
address, class, shown / active, place, and for text boxes the id, colour and text). Ctrl+F10 is
also `systemic_dump.txt`'s key (dev): keep that one off for this run.

### The owner's run (flat is enough; about 10 minutes)

1. Put **`game_menu.txt`** with the one word `probe` in the game folder (the launcher's Debug tab,
   or by hand). Start the game from the launcher; load a save in the open world.
2. In play, **press Ctrl+F10 once** (the HUD only: the baseline).
3. **START** (Escape flat). Wait 2 s. **Ctrl+F10.**
4. **RB through every tab, one at a time**, about 2 s each, to the end and round once (Map,
   Journal, Gear, Techniques, Collections, Rewards, Options, whatever else is there). On each tab:
   **Down 3 times** (1 s apart), **Ctrl+F10**, then next tab.
5. **Gear:** A on the sword slot, Down twice, Ctrl+F10, B; the same on the armour, the charms and
   the dyes if they are there.
6. **Options:** Down through the pages; A on each page, Down 3 times, B. Ctrl+F10 on one page.
7. **Find the Save / Load / Quit list** (whichever tab has it): Down over its rows, Ctrl+F10. Do
   not pick them.
8. **B** until play (count the presses).
9. In play: **hold L1** 2 s (the stance wheel), let go; **hold the quick-fire / tool button** 2 s,
   let go; **hold L2** (the bow) 2 s. Swipe the touchpad (or its key) once.
10. If a vendor or the smith is near: talk to them, move over two items, Ctrl+F10, B out.
11. Photo mode: open it, Ctrl+F10, leave.
12. Quit. Send `tsushimavr.log` and every `game_menu_dump_N.log`.

The lines to read: every `game menu: screen` line (which screen each tab is), the `tab` lines
(the open tab by name), the `lit` lines (the rows and their values), `focus` and `pauses`.
Then table 1.3 can be filled in for certain, and the floating panel's "a game screen is up"
becomes a read of the slots.

## 6. Risks and open questions

1. **The child pointer** is found at run time (a pointer whose `+0x38` is the node). If none is
   found in the first 0x130 bytes, the lit rows are not read (the screens and pauses still are);
   the log says so.
2. **Lit by colour** fails where a screen marks the selection another way (a frame, a brush, an
   icon): the grids (Gear, vendors) may. The dump shows the colours; a run tells.
3. **The focus** is the probe's order of activation, not a game field.
4. **Show / Hide on menus** were not tried; Hide on HUD screens is proven (the reticles).
5. **The laser-mouse** is not built; the PC menus' hover is [live] on the title (MAIN-MENU.md),
   not yet on the in-game tabs.
6. **The in-game Options** differ a little from the title's (the owner); the run lists them.

## Sources

Static: the pinned exe (a copy in a scratch folder): the screen table and its users, CUi and
CMenu's constructors and vtables, Show, Hide, SetActive, Pause and Unpause, the language lookup;
the registrar replay for the property names and offsets (`JOYSTICK` +0x7F8, `SOUND_PAUSE_KIND`
+0x7F9, `REMOVE_ACTIONS` +0x7FA, `IS_OPTIONS_MENU` +0x7FB, `IS_PAUSE_MENU` +0x7FC,
`IS_NONE_SELECTED` +0x834). Live: `tsushimavr.log` of bouts 188 to 199, 249, 250 and 252
(`C:/Apps/tsushimavr-recordings/logs-bout252/tsushimavr.title-options.log`). The mod's own code:
MainMenuGame.cpp (the label hook, the pause count), CameraProbe.cpp (the HUD maps). No other mod's
code.
