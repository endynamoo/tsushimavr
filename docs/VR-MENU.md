# The VR menu

> **Status (2026-12-10):** ✅ confirmed in the headset (README: the VR menu, its pointer, and the menu button that opens it).

The owner (2026-12-04): "A toggle in the launcher's settings that says 'Motion controls
guide', so people can reference it. And something in game too. Maybe this is where we start
the VR menu: grip plus trigger on both hands, hands together in the centre of your chest, not
holding a sword (the prayer clap), opens the VR menu. In that VR menu go things like
Cyberpunk 2077 VR has: the settings for the game and for the mod. Pull all of the flat-screen
elements into the VR world."

Version 1 (branch `feat/vr-menu`) is the motion controls guide in the headset, opened by the
prayer clap, with the tab structure the settings pages will use. **Not tested in the headset
yet.**

## Since the hand signs (2026-12-07): the clap no longer opens it

The prayer clap is now the **seal stance**'s (`game/HandSigns.h`, `hand_signs.txt`; see
`build/housekeeping/captures/HAND-SIGN-SPELLS-RESEARCH.md`). The game's input sets
`vrmenu::Input::clapOpens` false, so:

- the clap never opens the menu, and the menu keeps nothing from the game for it (the seal
  stance keeps the grips and triggers itself while it builds and runs);
- the guide still **opens by itself once** (the first opening below), and on a sign's ask:
  a `spell guide ...` line in `hand_signs.txt` opens it (`Input::openAsk`, no strip);
- while it is open, the clap, B and the Close button still close it;
- the prayer pose only came with a clap's opening, so it no longer shows;
- the texts were changed: the Controls row "Motion guide" ("Opens by itself once"), the
  Controls page's line, the Settings row of `no_vr_menu.txt`, and the first opening's strip
  ("This guide opens by itself once. The launcher's Controls page has it any time.").

- **The quick clap opens it again** (shipped `hand_signs.txt` has `menutap 1`): a clap let go
  within 1 s with no sign made opens the guide (`hand signs: the clap let go after ... the VR
  menu opens`).

## Since 0.2 (2026-12-09): the menu button opens the mod's in-game VR menu

The controller's menu button no longer reaches the game as START in play: it opens the mod's
in-game VR menu (Resume, Game, Map, Equipment, Settings, Quit; one word a button since
2026-12-16, VR-MAIN-MENU.md 4.7), and that menu's **Game** row is the way to the game's own pause menu (`menu_button.txt`: `vr`, `pause on`,
`screen on` shipped; `game` gives the old START). Its Settings page opens this controls guide.
See [VR-MAIN-MENU.md](VR-MAIN-MENU.md) 4.6. So "the menu button still reaches the game" below
(the pause, test step 9) holds only with `menu_button.txt` `game`.

What follows is v1 as it was built; read "the clap opens it" as history.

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
pad), and so does **B**, and the **Close** button pointed at with either hand (see Pointing).
Leaving play (a cutscene, the map, a load) closes it too.

A haptic tick on both controllers when it opens (0.5, 40 ms) and closes (0.35, 30 ms); a
light one on the right controller for each tab (0.25, 15 ms).

### What the game gets

- **While a clap is being made** (all four pressed in the right place, less than 0.3 s): no
  grips and no triggers. Everything else goes through.
- **While the menu is open:** a neutral pad. Sticks centred, no buttons, **except the menu
  button**, which still reaches the game.
- **After it closes:** the grips and triggers stay kept from the game until all of them are
  let go; a B that closed it stays kept until it is let go; so does the trigger that clicked
  Close.

**The pause:** v1 does not pause the game. Pressing START for the player is not safe: it opens
the game's own pause menu, which takes the floating screen, ends play, and so would close the
VR menu at once (and B in the game's menu means Back). Jin stands still instead, because the
pad is neutral. A player who wants the game paused presses the menu button, which still
reaches the game. A real pause (the game's clock held without its menu) is for a later
version, once the game's pause flag is found (as the cutscene skip found its clock).

### The prayer pose

The owner (2026-12-04, after testing the menu): "Prayer hands: very good start. Let's get an
animation, something we can key into in the same style. There's already a prayer animation
somewhere, I believe. If not, we could patch it together."

**Patched together** (branch `feat/prayer-anim`, `src/game/PrayerPose.h`). **Not tested in
the headset yet.** While the menu is open, Jin's hands are held together at his chest, palms
joined, fingers up and leaned 15 degrees forward, thumbs toward the chest (gassho), instead of
following the controllers. The pose eases in over 0.3 s when the menu opens and back out to
the controllers over 0.3 s when it closes (a smoothstep: the hands start and stop gently).

| What | Value |
|---|---|
| The hands' middle | 30 cm under the eyes, 22 cm ahead of them, on the head's level heading **when the menu opened** (turning the head while reading does not swing his hands); it follows the head's position (crouching, leaning) |
| Between the two grips | 5 cm, palms together (the clap fires at 12 cm or less) |
| Fingers | up, leaned 15 degrees forward |
| Ease | 0.3 s in, 0.3 s out |

**How:** the hands' poses that everything on Jin's body follows (`xr::HandPose`, stage space,
after `reach.txt`'s scale, which the pose gets too) are moved toward the pose by its share. So
his arms are posed by the same arm IK as always (`NativeArms.h`), to targets at his chest; no
code of the arms changes. The grips' axes follow the mod's hand mapping (`TargetFromGrip`:
fingers are the grip's -Y, the thumb its -Z, the palm +X on the left hand and -X on the right),
so both grips get the same turn: +X to the player's right. The clap and the menu read the real
controllers (`g_handRaw`), so the closing clap still works where the player's hands are.

**No head bow.** The view is the player's own head, and Jin's head is hidden in first person:
a bow of his head bone would only show in his shadow. Left for later.

**The game's own gesture** (what was looked for first, in the game's executable, build
v1053.9.0623.1807):

- The story game has a **bow gesture**, not a prayer: an input action named `BowGesture`
  (in the action names next to `GuidingWind`, `SelectKunai`, ...; the keyboard binding
  `u_action_bowgesture`, action id 0x3f in its table). On a DualSense it is the touchpad swipe
  down; on the Xbox pad the mod sends (ViGEm) it goes through the game's touchpad emulation
  (`ActivateTouchPadEmulation`, `TriggerTouchpadAction`), which needs View held. Not tried.
- `RespectfulBow`, `Kneeling`, `HallucinateKneeling` are names in a big table of the game's
  state names (shrines, the Honor the fallen moments); no ability or move id the mod could ask
  for, as it asks for the finisher's moves, was found for them.
- The emotes (`EmoteMeditate`, `EmoteKata1`, `EmotePlease`, ..., `HeroEmote`) are Legends'
  (online), not the story game's.
- Haiku and shrines are places with their own interaction scripts (`HaikuMenu`,
  `HonorShrine`, `CompleteHaiku`), not gestures that can be started anywhere.

Why not the bow gesture: it is a bow, not a prayer; a game move takes Jin's whole body (he
bends forward, so the view's anchor moves) while the menu stands in front of the player; the
arms are the mod's in play, so its arms would be overridden anyway; and sending View to start
it opens the map when it is not held right. Confidence that the story game has no prayer
gesture to start: medium (strings and tables only, nothing tried in the game). The bow gesture
stays a candidate for a later "bow to someone" motion.

**Switches:** behind the menu's own (`no_vr_menu.txt`: no menu, no pose). `no_prayer_pose.txt`
turns the pose off only (the launcher's Hands tab: "While the motion controls guide is open,
Jin's hands are held together in prayer", on by default); the word `off` in `prayer_pose.txt`
does the same. `prayer_pose.txt` (a development switch) takes words, in any order: `down <cm>`
(10 to 60; 30), `ahead <cm>` (5 to 50; 22), `apart <cm>` (0 to 20; 5), `tilt <deg>` (-30 to
60; 15), `ease <s>` (0.05 to 2; 0.3). Both are read once a second: no restart needed.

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

Six tabs: **Movement, Sword, Riding, Gear, Menus** (the launcher's Controls page's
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
buffer the first time the menu opens). The chosen tab's vermilion box (amber before the ink look, 2026-12-16) is drawn by the shader from
the tab boxes the tool writes. `--preview` writes `build/vr_menu_preview.png`.

Each page has a **Close** button at its top right (a frame, a cross and "Close", baked into the
image like the rest; its box is `kCloseLeft`/`kCloseRight`/`kCloseTop`/`kCloseBottom` in
`VrMenuImage.h`), and the hint left of it says "Point a finger, pull its trigger" and "Right
stick: tabs    B or clap: close".

**After `ControlsTable.h` changes, run `python tools/vr_menu_image.py`**: `vr_menu_selftest`
fails while the header's row counts differ from the table's.

The table has a row for the clap itself (Menus: "Motion guide", "Prayer clap at your chest").

### Pointing

The owner (2026-12-04, after testing the menu): "The sticks are good, but also let me point
from the index finger with either hand, so someone can click a button or close it more
easily."

**Branch `feat/vr-menu-pointer`. Not tested in the headset yet.**

While the menu is open, **each controller casts a ray from the index fingertip** along where
the index points:

| What | Value | Where |
|---|---|---|
| The ray | the controller's **aim pose** (a new pose action, `/input/aim/pose`), its -Z; its origin moved 4 cm ahead, to about the fingertip. If the aim pose is not tracked, the grip pose's -Z (OpenXR: "parallel to the index finger pointing forward"), its origin moved 10 cm ahead | `vrmenu::RayFromPose`, `kAimTip`, `kGripTip`; `PointerRay` in HeadTracking.cpp |
| Where it meets the panel | the panel's plane, inside its edges, at most 3 m along the ray, not behind the fingertip | `HitPanel`, `kRayMost` |
| What is under it | the six tabs (Settings (coming) is one) and the Close button; nothing else on the page | `TargetAt`, `Layout` (from `VrMenuImage.h`, `vrmenupanel::MakeLayout`) |
| The click | that hand's trigger pulled (0.5 or more) **after it was let go** (under 0.3) since the menu opened or since its last click: the triggers still held from the clap that opened it never click, nor a trigger held on | `vrmenu::Click` |

- **Drawn:** a dot where each ray meets the panel (a warm white disc with a dark rim, about
  5 mm), the tab or Close under it lit (dark red on a dim tab or Close, brighter vermilion on the
  chosen tab), and a thin ray (4 mm, see-through, fading toward the hand) from the fingertip
  to the dot, as a second quad with the panel's pipeline (`vrmenupanel::DrawRay`,
  `vrmenu::RayStrip`). A ray that misses the panel is not drawn.
- **Either hand,** both at once: each has its own ray, dot and click; a trigger clicks only
  what its own ray is on.
- **A tab** clicked: that page. **Close** clicked: the menu closes, and the trigger that did it
  is kept from the game until it is let go (Jin does not attack). A pull on the page's text or
  off the panel does nothing.
- **Feel:** a light tick (0.15, 10 ms) on a hand whose ray comes onto a tab or button it was
  not on; a firmer one (0.6, 30 ms) on that hand when it clicks. A click replaces the menu's own
  tab and close buzzes.
- **The stick and B** work as before, with or without a ray on the panel.
- **While closed:** the aim poses are not even read.

Known risk: the closing clap with a ray on a tab clicks that tab before the clap's 0.3 s
(the triggers are pulled first). With the hands together at the chest the rays meet the
panel's lower half, the page's text, so it should not happen; a tab changed then is harmless.

### The first opening

[FIRST-RUN-PLAN.md](FIRST-RUN-PLAN.md) step 2, with the owner's "Don't show again"
(2026-12-04). Built on `feat/first-open`, **not tested in the headset yet.**

- **Not during the prologue** (2026-12-04, the owner: "it should pop up after the whole
  tutorial"): it waits until the player has had **20 minutes of play in all**
  (`vrmenu::kPrologueS`), the same play as below (cutscenes, loading and menus not counted),
  added up over game starts in `tsushimavr_state.txt` as `played_s=<seconds>` (saved every
  minute of play, `vrmenu::kSaveEveryS`, and as it opens). Why a time: the mod reads no
  mission, quest or save state of the game, and the game saves during the prologue too, so
  neither its first save nor a mission flag is there to read. The intro mission (Komoda beach
  to the duel and Jin's waking) is about 10 to 15 minutes of such play, so 20 minutes is past
  it for a new player; a player who is already past the prologue waits 20 minutes once.
- **When:** at each game start while `tsushimavr_state.txt` (the game folder, the mod's own
  state: `key=value` lines) has no `guide_seen=1`, past the prologue (above). After 5 s of
  continuous play in this start (`vrmenu::kFirstWaitS`): the headset shows Jin's eyes (`ShowingGameplay`, so not the loading
  or menu camera), no cutscene (`CutsceneDetected`), no standoff, no cutscene skip ring; any of
  them starts the 5 s again, and a frame longer than 0.1 s counts 0.1 s. Then it opens as soon
  as the hands are free (no sword, bow, gadget or reins, the menu closed, not all four
  pressed). Once a start (`vrmenu::FirstOpen`); a clap opening before it counts.
- **What:** the guide on the Movement tab (was On foot), and a strip over the panel's top edge (the panel's
  width, 96 px of the image, 12 px gap; `vrmenu::BannerOf`): "Prayer clap at your chest (both
  grips and triggers) / opens this guide any time." and an **Understood** button (was Don't show
  again; one word a button, VR-MAIN-MENU.md 4.7). The
  strip is a band of the image under the pages (`vrmenuimage::kBannerTop`, made by
  `tools/vr_menu_image.py`), drawn as its own quad (`vrmenupanel::DrawBanner`, the same
  shader: it reads the band as page `kBannerTop / kBannerHeight` of 96 rows).
- **Closing:** Close (pointed), B or a clap, as always: it opens again at the next game start.
  **Understood** (pointed, the trigger pulled; its own dot, lit box and click on the
  strip) closes it and writes `guide_seen=1` (the file's other lines kept): it never opens by
  itself again. The clap opens it any time, without the strip.
- The uninstall script removes `tsushimavr_state.txt`.
- Log: `vr menu: first opening waits until the prologue is behind the player: N of 20 min of
  play so far (played_s= in tsushimavr_state.txt), then 5 s of play` (or `first opening off
  (guide_seen=1 in tsushimavr_state.txt)`), `vr menu: N s of play saved in
  tsushimavr_state.txt (each minute from here, logged once)`, `vr menu: 20 min of play in all:
  past the prologue, the guide opens by itself once the hands are free`, `vr menu: OPEN on tab 0 (by itself, the first
  opening)`, `vr menu: closed (Don't show again)`, `vr menu: guide_seen=1 saved in
  tsushimavr_state.txt`.

### The launcher

- Settings, Hands tab: **"Motion controls guide in game: a prayer clap (both grips and
  triggers, hands together at your chest) opens it"**, on by default. `no_vr_menu.txt` is the
  Off file (read once a second: no restart needed).
- The Controls page says under its title: "In game: prayer clap (both grips and triggers,
  hands together at your chest) opens this guide."
- Settings, Hands tab: **"While the motion controls guide is open, Jin's hands are held
  together in prayer"**, on by default. `no_prayer_pose.txt` is the Off file.
- The uninstall script removes `no_vr_menu.txt`, `no_vr_menu_pipeline.txt`,
  `no_prayer_pose.txt` and `prayer_pose.txt`.

### The log

```
vr menu: ON (prayer clap: both grips and triggers, hands together at the chest, held 0.3 s)
vr menu: all four pressed, no clap: hands apart (hands 23 cm apart)
prayer pose: ON (patched together: Jin's hands held in prayer while the VR menu is open, 30 cm under the eyes, 22 cm ahead, 5 cm apart, fingers 15 deg forward, eased over 0.30 s; the game's own gesture is not used)
vr menu: OPEN on tab 0 (prayer clap); its panel is being made
prayer pose: in (0.30 s)
pipeline: making vr_menu
vr menu: the panel is ready
vr menu: tab 1
vr menu: the right hand points at the panel (0.61 m)
vr menu: tab 3 (pointed, right hand)
vr menu: closed (Close, pointed at with the left hand)
vr menu: closed (B)
prayer pose: out, the hands follow the controllers again
```

With the pose off: `prayer pose: OFF (no_prayer_pose.txt): his hands follow the controllers
while the menu is open`.

"all four pressed, no clap" comes once per squeeze, with the reason (`vrmenu::WhyName`): not
tracked, hands apart, hands stacked, not at the chest, sword in hand, bow up, gadget in hand,
on the reins, standoff, cutscene skip. It is the line to read when the clap does not open it.

### Files

| File | What |
|---|---|
| `src/game/VrMenu.h` | The clap, the menu's states and tabs, the panel's place, pointing (the ray, the hit, the targets, the click) (pure, tested) |
| `src/game/PrayerPose.h` | The prayer pose: its words, its ease, where the hands go, the blend (pure, tested) |
| `src/render/VrMenuPanel.h/.cpp`, `shaders/vr_menu.hlsl` | The panel's pipeline and drawing: the page, the dots, the lit target, the rays |
| `src/render/VrMenuImage.h` | The pages (generated) |
| `tools/vr_menu_image.py` | Makes the pages from `ControlsTable.h` |
| `src/xr/HeadTracking.cpp` | `UpdateVrMenu` in `PollActions` (before the reins, the sword, the bow and the gadgets see the grips), `PointerRay` (the aim pose action and spaces), `DrawVrMenu`, the lazy pipeline in `MakePipelines` |
| `tests/vr_menu_selftest.cpp` | The clap's thresholds, its hold, the sword and two-handed grip, the menu, the tabs, the panel, the pages; pointing: the ray-panel hit (middle, corners, slanted, turned panel, misses), the pose's ray, the ray's strip, the tabs and Close under a hit, the click edge (let go first), both hands, the hover tick, Close keeping its trigger from the game, the stick and B while pointing |
| `tests/vr_menu_selftest.cpp` (`TestFirstOpening`) | The first opening: not before 20 minutes of play in all (over starts, `played_s=` in the state file, bad numbers 0), the 5 s wait (cut by a cutscene, hitches, busy hands), once a start, `guide_seen` in the state file, the strip's place and image, opened by itself on On foot, closed by B, a clap, Close, and Don't show again; closed without it it opens every start, with it once |
| `tests/prayer_pose_selftest.cpp` | The prayer pose's words, its ease in and out (0.3 s, gentle, hitches), the hands' place and turn through the mod's hand mapping, the blend |

`src/xr/HeadTracking.cpp` also has the prayer pose's glue: `ReadPrayerPose`,
`UpdatePrayerPose` (after the menu, in `UpdateVrMenu`) and `ApplyPrayerPose` (where the hands'
poses are stored in `PollActions`).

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

1. **Pointing.** Done for the tabs and Close (see Pointing above): a ray from either hand,
   a dot, the trigger to choose. Still to come: the left stick or a drag to scroll, and
   touching a tab with a fingertip (the hand's tip within 2 cm of the panel's plane, inside a
   tab's box) as a second way.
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
   gadgets, Menus, Settings, then Menus; a light buzz on each; the vermilion box follows.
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

## Headset test (the prayer pose)

Start the game from TsushimaVR.exe with the default settings. Record it (the eye tag on).

1. In play, empty hands: open the menu with the clap, then let go and drop both hands to your
   sides. **Expect:** over about 0.3 s Jin's hands glide (no snap) to his chest, palms
   together, fingers up, and stay there while yours hang. Look down at them, and at his shadow.
2. With the menu open, turn your head 45 degrees left and right. **Expect:** his hands stay in
   front of his chest, facing where the menu opened; they do not swing with the head.
3. Crouch a little, and lean forward. **Expect:** the hands come along with the chest.
4. Close the menu with B, hands at your sides. **Expect:** his hands glide back to yours over
   about 0.3 s; nothing is grabbed on the way (bomb at the chest, sword hilt).
5. Open it, then close it with the clap. **Expect:** the closing clap still works (it reads
   your controllers, not his hands).
6. Say how the pose looks: hands too high, low, near or far; palms through each other or apart;
   fingers too straight. `prayer_pose.txt` with `down`, `ahead`, `apart`, `tilt` changes it
   live (once a second), e.g. `down 34 ahead 18 apart 4 tilt 20`.
7. Turn "While the motion controls guide is open, Jin's hands are held together in prayer"
   off in the launcher (or write `no_prayer_pose.txt`), open the menu. **Expect:** his hands
   follow yours as in v1; the log says "prayer pose: OFF".

Send the log lines that start with `prayer pose:` and `vr menu:`.

## Headset test (pointing)

Start the game from TsushimaVR.exe with the default settings. Record it (the eye tag on).

1. Open the menu with the clap and keep the triggers pulled. **Expect:** a ray from each
   index fingertip to a dot on the panel; nothing clicks while the clap's triggers are held.
2. Let go. Point the right hand at the Sword tab. **Expect:** the tab lights grey, a light tick
   on the right controller. Move along the tabs: a tick on each new one, none while staying on
   one, none on the page's text.
3. Pull the right trigger on Sword. **Expect:** a firmer tick, the Sword page. Hold the
   trigger and move to Riding: nothing more until it is let go and pulled again.
4. Do the same with the left hand, on Bow, gadgets and on Settings. **Expect:** the same.
5. Point both hands at once at different tabs. **Expect:** two dots, two rays, both tabs lit;
   each trigger picks its own hand's tab.
6. Pull a trigger on the page's text. **Expect:** nothing.
7. Point at Close (top right) and pull. **Expect:** the menu closes, a firm tick; keep the
   trigger held: Jin does not attack until it is let go and pulled again.
8. Open it again; the right stick and B. **Expect:** as before (tabs; B closes).
9. Say where the dot lands against where the index points: too high or low, too far left or
   right. The fingertip's offset (`kAimTip`, 4 cm) and the aim pose are the knobs.

Send the log lines that start with `vr menu:`.

## Headset test (the first opening)

Start the game from TsushimaVR.exe with the default settings. To skip the 20 minutes, put a
`tsushimavr_state.txt` in the game folder with the one line `played_s=1200` (no `guide_seen`).
Record it (the eye tag on).

0. (Once, optional.) With no `tsushimavr_state.txt`, play a few minutes. **Expect:** no guide;
   `played_s=` in the file grows by about 60 each minute of play.
1. Load a save. **Expect:** nothing during the loading screen, the menus or a cutscene; about
   5 s after Jin is yours, the guide opens by itself on On foot, with the strip over it
   ("Prayer clap at your chest ... any time." and Don't show again).
2. Close it with B. Quit the game and start it again. **Expect:** it opens again, 5 s into play.
3. This time point at **Don't show again** and pull the trigger. **Expect:** its box lights
   and a tick when pointed at; the guide closes; `tsushimavr_state.txt` has `guide_seen=1`.
4. Clap. **Expect:** the guide, without the strip.
5. Start the game again. **Expect:** it does not open by itself.
6. Say whether the strip is easy to read and the button easy to hit, and whether 5 s is right.

Send the log lines that start with `vr menu:`.
