# The VR menu

The owner (2026-12-04): "A toggle in the launcher's settings that says 'Motion controls
guide', so people can reference it. And something in game too. Maybe this is where we start
the VR menu: grip plus trigger on both hands, hands together in the centre of your chest, not
holding a sword (the prayer clap), opens the VR menu. In that VR menu go things like
Cyberpunk 2077 VR has: the settings for the game and for the mod. Pull all of the flat-screen
elements into the VR world."

Version 1 (branch `feat/vr-menu`) is the motion controls guide in the headset, opened by the
prayer clap, with the tab structure the settings pages will use. **Not tested in the headset
yet.**

## What v1 does

### The prayer clap

| Condition | Value | Where |
|---|---|---|
| Both grips and both triggers pressed | each at least half way (0.5) | `vrmenu::kPress` |
| The two controllers together | at most 12 cm apart | `kApart` |
| Side by side, not one over or in front of the other | the right controller at least 4 cm right of the left, and most (60%) of their gap across the body | `kSideMin`, `kSideShare` |
| In front of the chest | their middle 30 cm under the eyes (+15 / -20 cm), up to 30 cm ahead of the eyes' plane (about 25 cm from the chest) and 5 cm behind it, at most 15 cm to a side; the head's level heading, so looking down at the hands is fine | `kChestDown`, `kChestUp`, `kChestBelow`, `kChestAhead`, `kChestBehind`, `kChestSide` |
| Held | 0.3 s (a frame longer than 0.1 s counts as 0.1 s) | `kHoldS` |
| Nothing in the hands | no katana in the hand or on its way out or in (and the right hand not on the sheathed hilt), no bow up or drawn, no gadget held, no hand on the reins | `vrmenu::Busy` |
| Not busy otherwise | not in a standoff, no cutscene skip ring, the headset showing play from Jin's eyes (not a menu, the map or a cutscene) | `Busy`, `Input::inPlay` |

The "side by side" rule is what keeps a two-handed katana grip from being a clap even when the
sword's state is not known (`no_sword_draw.txt`): on a hilt the hands are about 10 cm apart
along it, one over or in front of the other, not across. After it fires, the clap waits until
every grip and trigger is let go before it can fire again, so holding it on does nothing more.

The same clap closes the menu (nothing in the hands is checked then: the game has a neutral
pad), and so does **B**. Leaving play (a cutscene, the map, a load) closes it too.

A haptic tick on both controllers when it opens (0.5, 40 ms) and closes (0.35, 30 ms); a
light one on the right controller for each tab (0.25, 15 ms).

### What the game gets

- **While a clap is being made** (all four pressed in the right place, less than 0.3 s): no
  grips and no triggers. Everything else goes through.
- **While the menu is open:** a neutral pad. Sticks centred, no buttons, **except the menu
  button**, which still reaches the game.
- **After it closes:** the grips and triggers stay kept from the game until all of them are
  let go; a B that closed it stays kept until it is let go.

**The pause:** v1 does not pause the game. Pressing START for the player is not safe: it opens
the game's own pause menu, which takes the floating screen, ends play, and so would close the
VR menu at once (and B in the game's menu means Back). Jin stands still instead, because the
pad is neutral. A player who wants the game paused presses the menu button, which still
reaches the game. A real pause (the game's clock held without its menu) is for a later
version, once the game's pause flag is found (as the cutscene skip found its clock).

### The panel

- **Where:** world-fixed where it was opened: 0.8 m ahead of the head on its level heading,
  its middle 5 cm under the eyes, upright, facing the player (`vrmenu::Menu::Place`). 0.68 m
  wide and 0.595 m tall (the pages' shape, 1024 x 896): about 46 degrees across. It fades in
  and out over 0.15 s.
- **How:** as the calibration prompt's panel: a quad whose four corners are put in each eye's
  clip space on the CPU (`prompt::Corners`), drawn last over each eye's image with its own
  pipeline (`render/VrMenuPanel.cpp`, `shaders/vr_menu.hlsl`), no depth. Only in play (in the
  game's menus the image is the floating screen, and the menu closes).
- **Its pipeline** is made the first time the menu opens, on the XR thread, not at the start:
  a player who never claps never has its shaders compiled (as the vignette). It is named in
  the progress file like the other overlays, so a crash in the driver's compiler while it is
  made writes `no_vr_menu_pipeline.txt` and the next start leaves it out (the clap still
  opens and closes the menu, with its buzzes; nothing is shown).

### The pages

Six tabs: **On foot, Sword, Riding, Bow, gadgets, Menus** (the launcher's Controls page's
contexts, `controls::Context`), then **Settings**. The right stick flicked left or right moves
one tab (round and round); it has to come back under 0.3 before the next. The menu opens on
the tab it was left on.

Each guide page is the launcher's Controls page in the headset: the rows of
`src/launcher/ControlsTable.h` of that context, a thin heading per group, the name in bold
and how in a dim line under it, in two columns. A dot marks "not tested in the headset yet",
a ring "changing soon", "Off" an option that is off until turned on; the marks a page uses
are named at its bottom. The Settings page says "Settings (coming)" and what will be there.

The text is baked offline, there is no font at run time: `tools/vr_menu_image.py` reads
`ControlsTable.h` and writes `src/render/VrMenuImage.h` (all six pages as one coverage mask,
1024 wide, 16 levels, run-length coded; about 0.5 MB of runs, 5.5 MB decoded into one upload
buffer the first time the menu opens). The chosen tab's amber box is drawn by the shader from
the tab boxes the tool writes. `--preview` writes `build/vr_menu_preview.png`.

**After `ControlsTable.h` changes, run `python tools/vr_menu_image.py`**: `vr_menu_selftest`
fails while the header's row counts differ from the table's.

The table has a row for the clap itself (Menus: "Motion guide", "Prayer clap at your chest").

### The launcher

- Settings, Hands tab: **"Motion controls guide in game: a prayer clap (both grips and
  triggers, hands together at your chest) opens it"**, on by default. `no_vr_menu.txt` is the
  Off file (read once a second: no restart needed).
- The Controls page says under its title: "In game: prayer clap (both grips and triggers,
  hands together at your chest) opens this guide."
- The uninstall script removes `no_vr_menu.txt` and `no_vr_menu_pipeline.txt`.

### The log

```
vr menu: ON (prayer clap: both grips and triggers, hands together at the chest, held 0.3 s)
vr menu: all four pressed, no clap: hands apart (hands 23 cm apart)
vr menu: OPEN on tab 0 (prayer clap); its panel is being made
pipeline: making vr_menu
vr menu: the panel is ready
vr menu: tab 1
vr menu: closed (B)
```

"all four pressed, no clap" comes once per squeeze, with the reason (`vrmenu::WhyName`): not
tracked, hands apart, hands stacked, not at the chest, sword in hand, bow up, gadget in hand,
on the reins, standoff, cutscene skip. It is the line to read when the clap does not open it.

### Files

| File | What |
|---|---|
| `src/game/VrMenu.h` | The clap, the menu's states and tabs, the panel's place (pure, tested) |
| `src/render/VrMenuPanel.h/.cpp`, `shaders/vr_menu.hlsl` | The panel's pipeline and drawing |
| `src/render/VrMenuImage.h` | The pages (generated) |
| `tools/vr_menu_image.py` | Makes the pages from `ControlsTable.h` |
| `src/xr/HeadTracking.cpp` | `UpdateVrMenu` in `PollActions` (before the reins, the sword, the bow and the gadgets see the grips), `DrawVrMenu`, the lazy pipeline in `MakePipelines` |
| `tests/vr_menu_selftest.cpp` | The clap's thresholds, its hold, the sword and two-handed grip, the menu, the tabs, the panel, the pages |

### Known risks for the headset test

- **The sticky bomb on the right chest** (`torso_gadgets.txt`): a right grip squeezed before
  the triggers, near the right chest, could take the bomb. Then "gadget in hand" keeps the clap
  from firing. If it happens, the clap's zone or the gadget's reach has to move.
- **The floating HUD** is its own composition layer, on top of the eye images: where its quads
  overlap the panel, they show over it.
- **12 cm:** the controllers' grip points with palms together may be further apart than that
  on some hands. The log line says how far apart they were.

## The plan for the settings pages

The VR menu becomes the in-headset form of the launcher, in the Cyberpunk 2077 VR port's
manner (docs/CYBERPUNK-PARITY-PLAN.md, "Settings overlay": a separate both-eye panel,
controller ray, drag and scroll, no input leaking to the world, never drawn into the game's
own colour or frame generation inputs).

1. **Pointing.** A ray from the right controller (its aim pose), a dot where it meets the
   panel, the trigger to choose; the left stick or a drag to scroll. Touching a tab with a
   fingertip (the hand's tip within 2 cm of the panel's plane, inside a tab's box) as a second
   way. The right stick keeps working.
2. **Text at run time.** Settings need values that change (numbers, on/off), so the panel
   moves from one baked image to a small atlas: the labels baked offline as now, the numbers
   and states from a baked glyph strip (digits, a few words), laid out on the CPU into quads.
   Still no font at run time.
3. **The mod's settings.** The launcher's `Settings()` table (`LauncherCore.h`) is the source:
   its tabs (Sword, Combat, Hands, Body, Movement, Picture) become the menu's tabs, each row a
   toggle (On / Off files), a choice (Choice files) or a slider (Numbers files, with
   `low`/`high`/`Rule`). Changes write the same files the launcher writes, through the same
   `FromFile`, `FileWanted` and `SaveText` rules, so the launcher and the menu never disagree. Most switches are read live
   (once a second); the ones read only at start are marked "after a restart". "Advanced"
   rows stay in the launcher.
4. **Comfort first.** Turning, snap fade and the vignette (the launcher's Comfort page) are
   the first settings page: they matter most in the headset and are read live.
5. **The game's graphics.** The launcher's Graphics page writes the game's own registry values
   (`tools/vr_graphics.ps1`, the VR and flat profiles). In the headset: pick a profile (VR
   quality, VR performance, the player's own) and show what it sets; the game reads most of
   them at start, so the page says "after a restart", and the launcher's `-RestoreDev` style
   backup rules apply (the player's own values are kept and can be put back).
6. **Calibration and recentring.** "Calibrate now" (writes `calibrate_now.txt`, the prompt
   appears) and "Recenter" as buttons.
7. **Flat-screen elements in VR.** The floating UI already moves the game's menus, map and
   HUD into the headset (docs/FLOATING-UI.md). The VR menu is the mod's own; later pages can
   show the mod's state (what is on, the build, the log's last problems) that only the
   launcher shows now.
8. **Pausing.** Find the game's pause flag (not its pause menu) so the world holds while the
   VR menu is open, as Cyberpunk VR's overlay does.

## Headset test (v1)

Start the game from TsushimaVR.exe with the default settings (the new setting is on).

1. In play, empty hands, sword sheathed: squeeze both grips and both triggers, controllers
   together in front of the chest, palms facing, for half a second. **Expect:** a buzz on both
   controllers, the panel 0.8 m ahead on the On foot tab; Jin stops moving.
2. Read the page. **Expect:** sharp, readable text in both eyes, the same in each (no
   doubling), not swimming when the head moves (world-fixed).
3. Flick the right stick right five times, then left once. **Expect:** Sword, Riding, Bow,
   gadgets, Menus, Settings, then Menus; a light buzz on each; the amber box follows.
4. Clap again (let go first). **Expect:** it closes with a buzz; the grips and triggers did
   nothing in the game.
5. Open it, press B. **Expect:** it closes; Jin does not dodge.
6. Draw the katana; clap with it in the right hand; then hold it in two hands at the chest
   with the triggers pressed. **Expect:** no menu either time; the log says "sword in hand" or
   "hands stacked".
7. Raise the bow; clap. **Expect:** no menu ("bow up").
8. Turn the setting off in the launcher (or write `no_vr_menu.txt`), clap. **Expect:** no
   menu; the log says "vr menu: OFF".
9. Open the menu and press the menu button. **Expect:** the game's pause menu, and the VR
   menu closes ("the game left play").

Send the log lines that start with `vr menu:` and `pipeline: making vr_menu`.
