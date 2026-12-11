# UI audit: every surface, every issue, the target, the plan (2026-12-10)

> **Status (2026-12-10):** Research and a ranked fix plan. Some P1 fixes are built and untested in the headset; the rest is open.

The owner (2026-12-10): "Can you spin up an agent to do deep research on fixing our UI? We need
to get it perfect. I mean, there's just issues all over the place with it."

This is that research. Sources: the code on `test/combined-2026-12-10c` (91f26c76), today's logs
(`tsushimavr.log` and `.1` to `.10`, sessions 14:48 to 17:36; the 13:17 session, rotated off
since, is cited by timestamp), the owner's recordings `bout270` to `bout281`, and public VR UI
guidance (section 4). Branch: `research/ui-audit`.

Tags: **[verified]** seen in code and in a log line or a frame; **[code]** read in the code, not
yet seen live; **[hypothesis]** a likely cause still to be confirmed.

**An important limit of the evidence.** The recordings are the game's *window* (the flat
2560 x 1440 image with the game's own UI, plus the recording-only controller overlay), not what
the headset shows. The HUD's quads, the item banner, the debug panel and the VR menu are not in
them. So the frames prove what the *game* draws (for example that a card stayed up all session);
where it then landed in the headset comes from the code and the log. Plan item P1-1 fixes this.

---

## 1. Inventory: every UI surface and how it reaches the headset

### 1.1 The pipeline in one paragraph

The game draws its 3D scene, its post-processing, and then its UI pass (about 138 instanced quads)
into a 2560 x 1440 target, then copies that into the backbuffer. The **HUD split**
(`src/render/HudSplit.*`, rules in `HudSplitRules.h`) copies that target just before and just
after the UI pass, from read-only command-list hooks. The eyes get the image from *before* the UI
(the clean world, `CleanWorld`). The **HUD layer** (`src/xr/HudLayer.cpp`, `shaders/hud.hlsl`)
draws the "after minus before" difference (only the UI's own pixels, with heuristics for washes,
the red hit tint, dark panels and see-through grey) into one swapchain, and the frame submits up to
9 OpenXR **quad layers** that each show a rectangle of that image (`HudLayout.h` Parts, PromptPart,
BannerPart, PopupPart, CardBox). Out of a fight, the UI pass's pixels that are *not* on a quad are
drawn back into each eye (`xr/WorldUi.h`: interact prompts, objective markers). Menus, the map,
loading screens and cutscenes put the whole game image on a world-fixed **cylinder** (the floating
screen, `xr/FloatingUi.h`). The mod's own panels are separate layers or eye-buffer draws.

### 1.2 The game's HUD elements

Positions are in the game image (u right, v down, 0 to 1). "Deg" is the size in the headset at
the shipped `hud.txt` (distance 1.4 m, size 46 degrees for the whole image).

| Element | Where in the image | How it reaches the headset | Where in the headset | Notes |
|---|---|---|---|---|
| Health, Resolve, tool icons, bow name | bottom left (0-0.32, 0.66-1) | quad "bottom left" | 15.6 deg left, 26.5 below, 14.7 deg wide | follows the head lazily |
| Prompts, arrows, tool count | bottom right (0.68-1, 0.72-1) | quad "bottom right" | 15.6 deg right, 26.5 below | |
| Objective / quest tracker, notices, "Pin (760 m)" | top left (0-0.32, 0-0.25) | quad "top left" | 15.6 deg left, 2 above | |
| Pick-ups, wind prompts | top right (0.68-1, 0-0.25) | quad "top right" | 15.6 deg right, 2 above | |
| Subtitles, area name | bottom middle (0.32-0.68, 0.8-1) | quad "subtitles" | 28.3 below | |
| "LOW HEALTH! PRESS (+) TO HEAL", "SPEND 3 RESOLVE TO REVIVE" | 0.35-0.65, 0.55-0.66 | quad "prompt line", only in a fight while low or downed; out of a fight in the eyes | 20.7 below | flapped, see I-4 |
| Notices sliding in at the right (map unlocked, NEW GHOST WEAPON card, bow/arrow names) | banner region 0.65-1, 0.36-0.72 | quad "banner" at `banner_scale` 0.25, never under `popup_min` 40 deg, 18 deg right | 14 deg wide | the stuck card, see I-1 |
| Area names, pop-ups at the top middle | 0.32-0.68, 0.14-0.32 | quad "pop-ups", shrunk towards the anchor | | |
| Level-up / new-technique / new-item cards | middle (0.14-0.86, 0.25-0.97) | detected by seam crossings, then its own quad at `card_scale` 0.55, held 1 s | | flicker and false hits, see I-5 |
| Interact prompts, objective marker, enemy awareness, wind | anywhere in the middle (world-space UI) | out of a fight: back into each eye (AER: each eye's own camera, so at the right depth); in a fight: removed | in the world | |
| Hit red flash, low-health vignette | whole image | kept off the quads by the tint guard and the red-only rule; the eyes show the clean world | | fixed 12-07/12-10 |
| Letterbox bars, cutscene subtitles | edges / bottom | dark UI dropped from the quads (`DarkOwn`); cutscenes are on the floating screen | | |
| Reticle, bow aim | middle | UI pass, so in the eyes out of a fight only | | |

### 1.3 The game's menus and screens

| Surface | Path | Placement |
|---|---|---|
| Pause menu (57), game menu tabs (31: Map, Journal, Gear, Techniques, Collections, Rewards, Options), World map (36) | the floating screen: the whole game image on a cylinder (`XR_KHR_composition_layer_cylinder`) | 2.4 m wide at 2.2 m (about 62 deg), its middle 10 deg below the eyes, world-fixed, glides back after 60 deg for 2 s; black around |
| Loading, cutscenes, dialogue, scripted shots | same screen | same |
| ToolUnlockFullscreen (85), RewardCelebration (83) | closed at once by `item_banner.txt` (Hide + SetActive(0)), a "Got: new tool" banner instead | see I-1 |
| MissionFail (77, the death screen) | shown, never "OPEN" in the log; stays in the play view | see I-3 |
| Title menu | the VR main menu realm (below) | |

### 1.4 The mod's own surfaces

| Surface | Code | Path | Placement, size | Text |
|---|---|---|---|---|
| VR main menu (boot, "Continue", "Start fresh") | `game/VrMainMenu*`, `xr/MainMenuXr.*`, `MenuRealmLayer`, `MenuPanelLayer` | its own layers (realm, panel, 2 lasers: up to 4) | 1.2 m ahead, 10 cm under the eyes | mod font |
| In-game VR menu (menu button: guide tabs, settings, "Game menu") | `game/InGameMenu*`, `render/VrMenuPanel.cpp` | in-game: layers via `mainmenuxr::InGameLayers` (panel + lasers); the older clap menu drew into the eye buffers, no depth | 0.8 m ahead, 0.68 x 0.6 m (46 deg) | 1024 x 896 page |
| Item banner "Got: new item" and Resolve pips "Resolve [##+-] 2.6" | `game/ItemBanner*`, `game/ResolveHud.h`, `xr/DebugPanelLayer.cpp` ShowBanner/UpdateBanner | a strip of the debug panel's swapchain on its own quad | 0.9 m, 20 deg left, 30 deg down, 26 x 2 cm; letters 12 mm (0.78 deg) | mod's 5x7 bitmap font at 3x |
| Debug panel (L3+R3) | `xr/DebugPanelLayer.*`, `debug/DebugPanel.h` | quad | 0.8 m, 25 x 18 cm; letters about 0.56 deg | 5x7 font at 2x |
| Alerts (ShowAlert: errors the player must read) | same layer | quad, straight ahead | | |
| Calibration prompt, skip ring | `render/CalibrationPanel.*`, `render/SkipRing.*` | drawn into each eye | | |
| Seamless boot's black / fade | `HeadTracking.cpp` BlackCoverLayer | one quad over everything | | |
| Controller overlay | `render/ControllerOverlay.h` | the window only, never the headset | both lower corners of the recordings | intended, for viewers |

---

## 2. Every issue found

Severity: **H** breaks play or is seen all the time; **M** clearly visible or wrong; **L** polish,
logs, tooling.

### I-1 (H) The "NEW GHOST WEAPON AVAILABLE" card stays up all session

- **Evidence [verified].** Recordings: the card is on screen in every gameplay frame sampled from
  bouts 270 to 281 (e.g. `bout275_part1.mp4` at its start and end: "NEW GHOST WEAPON AVAILABLE /
  OPEN THE MENU TO UNLOCK / PRESS (>) TO VIEW", at u 0.665-1.00, v 0.52-0.70). Log, every launch
  (16:36:34, 17:10:29, 17:37:11):
  `vr menu (in game): Game menu: START sent once` then 10 ms later
  `progression: the game put up a card: screen 85 ToolUnlockFullscreen (SHOWN, active, menu ACTIVE, ...): closed at once, no A, no pause (item_banner.txt on: a banner instead)`
  then `tutorial: the game stopped its time in play (slot 21 = 0, a prompt waiting for a button): put back to 1`.
  The player had to press "Game menu" a second time to reach the pause menu.
- **Root cause [hypothesis, strong].** The ghost weapon unlock is a queued "tool unlock" the game
  shows on the next START. The mod closes that screen with Hide/SetActive(0) and never confirms
  it, so the unlock stays pending in the save: the HUD's reminder ("Open the menu to unlock")
  stays, and the full-screen card comes back on every launch, eating the first START. The old
  path (prompt_stop pressing A, 13:17 session) also ended in
  `prompt stop: ... taken away, the game goes on and its card stays on the HUD`.
  The item banner hides a HUD card only when it pairs with a stop or a reward screen within 3 s,
  so this long-lived notice is never matched; it sits in the banner region, which is shown on the
  banner quad 18 deg right of the view.
- **Fix.** (a) Shipped on this branch: a generic "notice that never goes" rule
  (`HudLayout.h` NoticeHold, `hud.txt notice_max`, default 8 s): the same still picture in the
  banner region for 8 s is taken out of the quads and the eyes until it goes or changes [code,
  untested in the headset]. **It never fired live (2026-12-10 20:00 run: no `a notice in the
  banner's region` line)**: the probe counted only what the UI *brightened* (`Changed`), and the
  card is an opaque grey paper with a dark strip, so its cover rose and fell with whatever was
  behind it and the "same picture" never lasted 8 s. Fixed: the notice's points use `ChangedAny`
  (brighter or darker, past the fitted wash), and a line every 30 s logs what the probe sees.
  **2026-12-10 20:38 run: it fired once and bounced.** `20:39:46.441 ... taken out of the
  headset ... (cover 29.8, signature 0.417)`, then `20:39:46.692 ... went or changed (cover 28.0)`
  and never again in the 80 s left; the 30 s lines read "the same picture for 2.7 s" and "3.2 s"
  with the card up the whole time: one odd frame (a hit's red flash) started a new picture.
  Fixed (fix/notice-pixel): a reading must differ for `kNoticeChangeS` (0.5 s) to be a new
  picture, and the reference eases with slow drift; a picture with the card's measured size and
  place (`NoticeIsCard`: cover 24 to 36, signature 0.41 +- 0.025) is taken out after 2 s
  (`kNoticeCardS`) and only its rows (v 0.50 to 0.72, `NoticeCardPart`, shader bit 32), so the
  banner quad stays on for the rest; unknown pictures keep `notice_max` and the whole region.
  Both apply to the quads and the eyes (the eyes' pass gets the same held bits) [untested].
  (c) Shipped with it, at the source: `GameMenuGame.cpp` HideNotice looks through the shown
  non-menu screens' UI trees every second for a text box saying "ghost weapon" / "menu to
  unlock" (`GameMenu.h` StuckNoticeText), takes the notice's own widget (`NoticeTarget`: the
  highest CUi above it holding only the notice) and hides it with the game's Hide, again whenever
  the game shows it; with no widget of its own its words are faded. Logs `hud notice: the game's
  stuck notice (...) found on screen N ...` once; `keep_notice` in `game_menu.txt` keeps it.
  (b) Root fix (plan P2-1): confirm a ToolUnlockFullscreen card the
  game's way (its accept action, or let the VR menu's "Game menu" open the Gear tab once) so the
  unlock is acknowledged in the save; then stop treating the first START as "the pause menu".

### I-2 (H) `hud_trace.txt` left on: 211 trace files, 4.5 GB, on a nearly full C drive

- **Evidence [verified].** `hud split: hud_trace.txt ON: L3 writes the UI passes ...` at every
  start today; `.1:1981 hud split: hud_trace: ...hud_trace_14145812.log written, 193310 events`.
  8 traces in the 7-minute 17:10 session, 59 in the 13:17 session. L3 is also a game button.
- **Cause [verified].** A dev switch left in the game folder; nothing capped it.
- **Fix.** Shipped: at most 5 traces a session (`HudSplitRules.h` kMostTraces) with one log line
  saying to remove the file. The owner should delete `hud_trace.txt` and the `hud_trace_*.log`
  files from the game folder (this audit was not allowed to write there).

### I-3 (M) The death screen's time stop is lifted as if it were an item's

- **Evidence [verified].** `.1:7186 [17:12:05.368] game menu: screen 77 MissionFail: SHOWN ...`
  then `.1:7193 [17:12:05.436] itembanner: a script's time stop (dilation 3) taken away at once, no A pressed`,
  4 times in the 17:10 session, each followed 0.75 s later by
  `tutorial: ... slot 27 = 0 ... put back to 1`. MissionFail was SHOWN 20 times and never went
  onto the floating screen.
- **Cause [verified in code].** `PromptStopGame.cpp` treats any world stop of 0 lasting 1 s or
  more in play as a prompt's; the death screen keeps the gameplay camera, so it counts as play.
- **Fix (P1-4).** Leave stops alone while screen 77 (and any non-HUD screen) is shown; put
  MissionFail on the floating screen.

### I-4 (M) The prompt line flapped on and off while Jin was downed

- **Evidence [verified].** 13:17 session: 317 "needs" / 317 "past it" lines, up to 168 a minute,
  `[13:50:09.475] hud: Jin needs the game's prompt line ... life state 2` then
  `[13:50:09.502] hud: Jin is past it (health 1.0 ..., life state 0, not read)`; the quad itself
  `[14:10:59.281] on its quad` / `[14:10:59.294] off its quad`, 78 times.
- **Cause [verified in code].** `worldui::PromptLine::Update` took a frame where Jin's state was
  not read as "not needed".
- **Fix.** Shipped: a value not read keeps the last one read (`WorldUi.h`, world_ui_selftest).

### I-5 (M) Card detection: false hits blank the HUD, real cards outlast the hold

- **Evidence [verified].** False: `.1:10810 hud: a card held on its own quad (pop-ups' crossings 0.9, banner's 0.6)`
  (any faint crossing of both seams counts as a card: `Crossings()` sets kCrossCard when both are
  at least 0.5), and while held the bottom row, subtitles, banner and pop-ups are left out for 1 s.
  Late: `.3:2439` held (4.2 / 1.5), `.3:2535` "gone (held time over)" 1.2 s later while still up.
  The item banner kept a card off 0.5 s after it was seen (`[17:37:12.626]` vs 12.094).
- **Cause [code].** The card is found by heuristics on fixed rectangles (seam crossings), not by
  what the game says is shown; the hold is a fixed time, not "until it is gone".
- **Fix (P1-5, then P3).** Short term: require kCardCrossings on the pop-ups' seam for a card
  (drop the "both at 0.5" rule) and hold until the crossings stop, not 1 s. Long term: drive the
  card's quad from the game's screen state (`gamemenu` screen table: RewardCelebration 83,
  ToolUnlockFullscreen 85, HeroUpgrades 56) instead of pixels.

### I-6 (M) Some UI draws on a second command list fall outside the split's copies

- **Evidence [verified].** In `.1`, 224 seconds had every UI bind on "a frame's second list", 135
  none, 43 partial: `.1:9417 104 UI depth clears, 289 binds (81 on a frame's second list)`.
- **Cause [hypothesis].** The pair is taken from one list; UI drawn on the other is missing from
  the "after" copy on partial seconds, so those elements can blink between the quads and the eyes.
- **Fix (P2-4).** Pair per frame, not per list: take the "after" copy at the last UI-pass end of
  the frame across lists (a trace with `hud_trace.txt` on a partial second confirms first).

### I-7 (M) The floating screen flips between "menu" and "cutscene" on the map tab

- **Evidence [verified].** `.1:2318 game menu: screen 36 WorldMap: SHOWN`, then
  `.1:2324 floating ui: menu, map or loading ... -> cutscene or dialogue (the game's own camera)`,
  back at 2354; 10 and 8 such flips in one session with PauseMenu open throughout.
- **Cause [verified in code].** The map poses its own camera, which `FloatingUi.h` reads as a
  cutscene. Today both states show the same screen, so the flip is mostly log noise; it matters
  as soon as cutscenes and menus differ (cutscene POV, skip ring).
- **Fix (P2-5).** Any non-HUD game screen shown (gamemenu table) means "menu", whatever the camera.

### I-8 (M) The HUD is at the legibility floor, and sampled twice without mipmaps

- **Evidence [code + frames].** The whole game image is shown 46 deg wide: 2560 / 46 = 56 game
  pixels a degree. The game's small HUD text ("Pin (760 m)", "OPEN THE MENU TO UNLOCK") is about
  16-20 px tall at 1440p: 0.3-0.36 deg, at or under the 0.35-0.4 deg minimum and well under the
  0.6-0.75 deg comfortable size (Microsoft's measured values, section 4). The banner and pop-ups
  are shown at `popup_min` 40 deg (64 px a degree): their small text is about 0.25-0.3 deg.
  The HUD's swapchain is 1600 x 1714 (`HudLayer.cpp` Create: the eye's aspect, capped at 1600
  wide), so the 16:9 image is squeezed to 62 % across and stretched to 119 % down before the
  compositor resamples it again, with one mip level.
- **Fix (P2-2, P2-3).** Size by angle: a `text_deg` target (0.6 deg for the game's small text)
  that sets each part's scale, rather than one 46-deg image. A 16:9 HUD swapchain at the game's
  1:1 resolution with mipmaps (or `XR_FB_composition_layer_settings` supersampling where the
  runtime has it). Not done here: making the text bigger moves every part, which needs the owner's
  eyes in the headset.

### I-9 (M) The HUD floats at 1.4 m over everything, nearer things included

- **Evidence [code].** The quads are composition layers with no depth: they are always on top. In
  melee, enemies, Jin's hands and the sword are 0.3-1.4 m away, nearer than the quads, yet drawn
  behind them: a stereo conflict (OVROverlay docs, section 4). The bottom row at 27 deg down is
  where the hands and the hilt are.
- **Fix (P3-2).** Move combat-relevant status (health, Resolve, tool) to the left wrist / back of
  the glove (Half-Life: Alyx's lesson) and keep the floating HUD for out-of-fight notices;
  alternatively `XR_FB_composition_layer_depth_test` with submitted depth, if Virtual Desktop has
  it (unconfirmed).

### I-10 (M) The HUD anchor glides every few seconds in a fight

- **Evidence [verified].** `hud: anchor gliding (N)`: 40 in 7 min (`.1`), 15 under 4 s apart,
  e.g. `.1:3928 [17:11:32.797] hud: anchor gliding (3) head yaw=64 pitch=-59`; 271 in the 13:17
  session. Settings `reanchor=3.0 s threshold=30 deg`, `follow_pitch=1`.
- **Cause [code].** Fighting is looking around; with pitch followed and a 30-deg threshold the
  HUD chases the head. Moving UI is what VR guidance warns against.
- **Fix (P1-3).** Yaw only (`follow_pitch = 0`, the HUD at a fixed pitch below the horizon like
  a dashboard), threshold 45 deg, reanchor 6 s, and no glide while in a fight (worldui::FightHold).

### I-11 (L) The item banner's layer is made and destroyed for each banner

- **Evidence [verified].** `[17:37:11.932] debug panel: layer ready 512x368`,
  `first image (5411 us)`, `[17:37:15.972] off: its layer let go`, for every 4 s banner and for
  the Resolve pips.
- **Fix (P1-6).** Keep the swapchain once made (or make a small one of the banner's own): a 5.4 ms
  hitch on the XR thread at each new item or Resolve change.

### I-12 (L) "hud split" wrote two log lines a second for the whole session

- **Evidence [verified].** 843 lines in 7 minutes (`.1`), 9,169 in the 13:17 session.
- **Fix.** Shipped: written every second only while an image lacks the pair; otherwise every 10 s
  ("in the last S s ...", with its pairing line).

### I-13 (L) Corner clutter

- Top-left quest tracker and "Pin (760 m)", top-right pick-ups and region names, all at 2 deg
  above the line of sight, 15.6 deg out, in every frame [frames]. These are glance information,
  but the objective's text is permanent. Plan P2-6: show the objective for a few seconds when it
  changes and on a glance (look up past +10 deg, or a wrist turn), not always.
- The quest tracker (u 0.007-0.26, v 0.02-0.13), "Pin (880 m)" (v 0.075), "Saving..." (u 0.93-0.99,
  v 0.03) and the region name bottom right (v 0.93) are in the image's corners
  (`b278_1652s_region_quest.jpg`, `b270_3220s_topstrip.jpg`); in the headset they are on the
  corner quads, which keeps them off the lens rim, but they are always there.
- The controller overlay in the recordings' corners: I-16.

### I-14 (L) Inputs overloaded on the sticks

- L3 alone: a game button, and the hud_trace trigger. L3+R3: the debug panel toggle, and held 1 s
  the occupation and systemic dumps (`docs/DEBUG-TOOLS.md`). A player pressing both sticks in a
  fight can open the debug panel. Plan P2-7: debug chords only with `debug_panel.txt` present.

### I-15 (L) The seamless boot never takes its early path

- `seamless: early: not used (a warp is up already)` in all 11 sessions; in `.1` 14.0 s of black
  before Jin (`.1:1421`), `arrival: ... not played` (`.1:1382`). UI-adjacent (the black quad);
  belongs to the seamless boot's own owner.

### Already fixed today (on this integration branch; untested in the headset unless said)

- The red hit flash on the quads (`fix/hud-red-flash`, 488f4330): no red on the quads in today's
  logs (`red on the quads up to 0.00`).
- Card flicker (`b02f6086`): cards held on their own small quad.
- New items without a freeze (`ca3cd524`): the item banner.
- Resolve in real time and the pips (`031684a2`).

### From the recordings (frames under the worktree's `build/frames/`, not in git)

The game was on screen in: 270 (0:20-86:40), 271 (8:40-9:10), 272 (0:10-0:40, then the crash
dialog), 273 (0:20-5:45), 274, 275, 278 (11:50-13:30, 27:10-31:10), 279 (0:10-1:50, 15:50-19:30),
280 (0:10-4:15), 281 (0:10-6:50, then a crash). Sampled every 10-20 s, so brief elements (the red
hit flash, standoff prompts) may be missed; none of them showed in a sample.

#### I-16 (M) The controller overlay covers the game's HUD and prompts in every recording

- **Evidence [verified].** Left box u 0.012-0.086, right u 0.914-0.987, v 0.81-0.975: on top of
  the Resolve pips (v 0.95) and the health bar (v 0.97) (`b281_385s_BLcrop.jpg` vs the same HUD
  without it, `b278_016s_BLhud.jpg`), the stance icon (`b281_385s_BRcrop.jpg`), the map's
  "ESC EXIT" (`b281_260s_full.jpg`), the Display options' rows and "B BACK"
  (`b278_772s_displaymenu.jpg`); also drawn over black death and loading screens.
- **Cause [code].** By design it is window-only (`ControllerOverlay.h`), so not a headset issue,
  but it hides exactly the HUD the recordings are used to judge, and it is in every clip.
- **Fix (P1-7).** Place it outside the game's HUD: below the HUD's corners at a smaller size, or
  on a strip added under the image in the recording; hide it on black screens and in menus.

#### I-17 (M) "LOW HEALTH! PRESS (+) TO HEAL." runs into the stuck card, with a D-pad glyph

- **Evidence [verified].** `b280_063s_lowhealth_vs_card.jpg`: the prompt at u 0.40-0.60, v 0.61,
  70-170 px from the card, reading as one strip across the right half; also 281 at 385-409 s,
  279 at about 16:00. The glyph is the pad's D-pad: VR players have none.
- **Fix.** Goes with I-1. The glyph: P3 (the mod's own prompt text, "squeeze the left grip to heal",
  from `docs/CONTROLS.md`).

#### I-18 (M) Glyphs flip between keyboard and gamepad; the virtual pad drops

- **Evidence [verified].** The map with keyboard glyphs (Q/E, G, V, ESC: `b281_260s_full.jpg`) and
  with pad glyphs (270 at 820 s; 278 at 756 s); the card says "PRESS [TAB] TO VIEW" in 271-275,
  a pad button elsewhere; a Windows toast "Controller Disconnected - Xbox 360 controller" in 274 at
  0:36 (`b274_008-040_tile4s.jpg`).
- **Cause [hypothesis].** The emulated pad (ViGEm) goes away or idles and the game falls back to
  keyboard glyphs. Either set is wrong for VR; the drop also loses inputs.
- **Fix (P2-8).** Log the virtual pad's connect/disconnect and keep it alive (a heartbeat report);
  long term the OpenXR-only path (`docs/OPENXR-ONLY.md`) and the mod's own prompt text.

#### I-19 (M) The whole world turns red for tens of seconds at full health

- **Evidence [verified in frames, cause unknown].** 272 at 0:17-0:40, 274 at 0:12-0:40 and
  1:40-2:00, 275 at 0:00, 273 at about 3:00, 4:10, 5:30, 270 at about 88:30 and 102:40, with full
  health and 4 Resolve (`b272_008-056_tile4s.jpg`, `b274_098-130_tile4s.jpg`, `tile_275_iv46.jpg`).
  Mostly in the short sessions that ended in the crash dialog.
- **Cause [hypothesis].** The game's own grade (a red-sky region, a story grade) or a stuck tint.
  The log has `hud: a red image ... the UI pass changed 100%, as a tint 100%` at death and stop
  moments (`.1:7201`), so the guard saw a full-image tint. Not a quad issue (the eyes get the clean
  world before the UI pass, but a red grade drawn before the UI pass is in the eyes too).
- **Fix (P2-9).** Match the red spans to the log by time (the recording's `_start.txt`) and read
  which pass made the red: the post-process (game grade) or the UI pass (tint).

#### I-20 (L) Third-party overlays and the eye tag

- Discord's "Go Live" toast over the top left (274 at 0:08, 278 at 12:20 and 27:00); a Steam toast
  in 273. Whether they reach the headset is unknown (they draw into the window, after the copy for
  the eyes, most likely not). Recordings: close them before a bout.
- The eye tag (top-left 24 x 16) is black about 1 frame in 4 and white otherwise (281 at 195 s):
  with alternate-eye rendering it should alternate every other image. Worth a check against
  `eye_tag.txt` (it is how the one-eye GIFs are cut).


---

## 3. The target: a "perfect" VR UI for Genkō

### 3.1 Principles (with sources in section 4)

1. **Nothing head-locked except tiny, brief markers.** Body-locked or world-locked panels with a
   dead zone; yaw only; no glide in a fight. (Meta MR guidelines; Microsoft comfort; Meta IWSDK HUD.)
2. **Text by angle.** Small text at least 0.6 deg cap height (never under 0.4), headings 0.9-1.2
   deg; at Quest 3's about 25 pixels a degree, 15-19 display pixels. Bold or regular weights, light
   on a dark back plate. (Microsoft typography.)
3. **Distance 1-2 m** for anything read; nothing nearer than 0.5 m except what is on the body.
   (Microsoft comfort; Meta MR guideline: about 1 m, slightly below the line of sight.)
4. **Low and central.** Content 10-35 deg below the horizon and within about +/-30 deg across;
   nothing above +10 deg or in the lens corners. (Microsoft comfort; Meta FOV.)
5. **Compositor layers for text,** at about 1:1 texel to display pixel, with supersampling or
   mips; cylinders for wide menus. (Meta compositor layers; FB layer settings.)
6. **Brief notices, then gone.** Every notice has a lifetime; anything persistent lives on the
   body or behind a glance. (Meta compositor layers guidance on notifications; I-1.)
7. **No full-screen flashes.** Damage feedback as an edge vignette under about 20 % of the view,
   desaturated, 3 pulses a second at most. (WCAG 2.3.1; Xbox XAG 118.)
8. **Diegetic where the body can carry it.** Health and Resolve on the left forearm or the back of
   the hand, readable without lifting it to the face. (Half-Life: Alyx.)

### 3.2 Where each element goes

| Element | Target anchor | Size and place | Shown when |
|---|---|---|---|
| Health, Resolve | **left wrist / back of the hand** (diegetic), with a copy on the HUD's low row only while it changes | about 0.8 deg text at 40 cm on the wrist | always on the wrist; low row 3 s after a change, and while low |
| Tools and counts, arrow type | **right wrist**, or around the hand when the tool wheel is open | | on change, and on a glance |
| Prompts ("PRESS ... TO HEAL", "REVIVE", interact) | world-space in the eyes out of a fight (as now); in a fight a small body-locked line 18-20 deg down, centred | 0.7 deg text | only while actionable |
| Objective / quest tracker | body-locked, 15 deg down, left of centre | 0.6 deg text | 5 s after it changes, and on a glance down-left |
| Area names, pop-ups | body-locked, 10 deg below the horizon, centred | 1 deg heading | their own lifetime (game-driven) |
| Notices (new item, ghost weapon, map unlocked) | the item banner (mod-drawn, readable), 20 deg left, 30 deg down | 0.8 deg | 4 s; the game's card suppressed |
| Level-up / reward cards | world-fixed panel at 1.4 m, placed once in front | 1 deg headings | until the player looks at it for 1 s or 4 s pass |
| Subtitles | body-locked, 12-15 deg down, centred, yaw-only follow | 0.7 deg | while spoken |
| Menus, map, journal | the floating cylinder (as now: 62 deg at 2.2 m, world-fixed) | game text about 0.75 deg at 41 px/deg: fine | while open |
| Mod menus (VR main menu, in-game VR menu) | world-fixed panel 0.8-1.2 m, laser pointer | 0.8 deg text | while open |
| Debug panel | left hand | | dev only |
| Damage | an edge vignette in the eyes (the mod's `Vignette`), not the game's full-screen red | under 20 % of the view | on a hit |

### 3.3 Suppression list (the game's UI that should never reach the headset)

- Persistent notices (I-1): any static banner-region picture past `notice_max`.
- Tutorial cards and time stops (done: `tutorials.txt`, `prompt_stop.txt`, `item_banner.txt`).
- The game's full-screen red flash and low-health vignette (done on the quads; eyes are clean).
- In a fight: glints, enemy telegraphs, the objective marker (done: `fight_clean`).
- The ToolUnlockFullscreen / RewardCelebration cards (done: closed; but see I-1 for confirming).
- The "Pin (760 m)" line when the pin is far, the top-left tracker outside its moment (P2-6).

### 3.4 Comfort rules

- Nothing moves while the player is fighting (no anchor glides, no quads appearing in the middle).
- Every appearance fades over 0.15-0.3 s; nothing flips between the eyes and a quad (flicker).
- No UI at the rim of the lens: all quads within 35 deg of the view's centre.
- Never more than about 6 layers in play (Meta: each layer about 0.1 ms; 16 at most).

---

## 4. Sources (public guidance; facts only)

- Meta, Mixed reality design guidelines: about 1 m, slightly below the line of sight; avoid
  head-locked HUDs, follow loosely with smoothing. https://developers.meta.com/horizon/design/mr-design-guideline/
- Meta IWSDK, HUD: viewer-following UI only for compact global information, dead zone and smoothing,
  follow yaw only; example follower at 1 m, 30 deg. https://developers.meta.com/horizon/documentation/iwsdk/concepts/spatial-ui/hud/
- Meta, Typography: 14 px minimum, 18 px or more comfortable (panel units). https://developers.meta.com/horizon/design/styles_typography/
- Meta, Field of view: keep critical UI near the centre. https://developers.meta.com/horizon/essentials/field-of-view
- Meta, Compositor layers: sharper because sampled once; sharpening vs supersampling; 16 layers,
  about 0.1 ms each. https://developers.meta.com/horizon/resources/os-compositor-layers/
- Meta, OVROverlay: layers without depth test always draw on top (conflicting depth cues);
  supersampling reduces flicker on high-contrast edges. https://developers.meta.com/horizon/documentation/unity/unity-ovroverlay/
- Khronos, XrCompositionLayerCylinderKHR; XrCompositionLayerSettingsFlagBitsFB; XrCompositionLayerDepthTestFB.
  https://registry.khronos.org/OpenXR/specs/1.1/man/html/XrCompositionLayerCylinderKHR.html,
  https://registry.khronos.org/OpenXR/specs/1.1/man/html/XrCompositionLayerSettingsFlagBitsFB.html,
  https://registry.khronos.org/OpenXR/specs/1.1/man/html/XrCompositionLayerDepthTestFB.html
- Microsoft, Typography (mixed reality): minimum 0.35-0.4 deg at 2 m, comfortable 0.6-0.75 deg;
  no light weights; light text on dark plates. https://learn.microsoft.com/en-us/windows/mixed-reality/design/typography
- Microsoft, Comfort: 1.25-5 m optimal, never nearer than 40 cm; head-locked HUDs likely to cause
  discomfort, body-lock with a rotation threshold; content 0-35 deg below the horizon.
  https://learn.microsoft.com/en-us/windows/mixed-reality/design/comfort
- Google Daydream, dmm (distance-independent millimetres). https://developers.google.com/vr/design/sticker-sheet
- Half-Life: Alyx, health moved from a watch to the back of the glove because the watch was too
  small and players would not raise it under duress. https://www.techradar.com/news/half-life-alyx-is-a-watershed-moment-for-virtual-reality,
  https://combineoverwiki.net/wiki/Gravity_Gloves
- W3C, WCAG 2.3.1 Three flashes or below threshold (red flash definition, area limit).
  https://www.w3.org/WAI/WCAG22/Understanding/three-flashes-or-below-threshold.html
- Microsoft, Xbox Accessibility Guideline 118 (photosensitivity). https://learn.microsoft.com/en-us/gaming/accessibility/xbox-accessibility-guidelines/118
- UEVR's public README (UI projected into 3D, pointable menu): ideas only. https://github.com/praydog/UEVR

---

## 5. The ranked fix plan

Each item is one agent's task. P1 = quick wins (hours), P2 = days, P3 = the redesign.

### Done on `research/ui-audit` (untested in the headset)

- D-1 A notice that never goes is taken out after `notice_max` (8 s) (I-1a). `hud.txt notice_max = 0` keeps it.
- D-2 The prompt line keeps its last read state (I-4).
- D-3 hud_trace capped at 5 a session (I-2).
- D-4 The "hud split" line every 10 s while all is well (I-12).

### P1: quick wins

1. **See what the headset sees** (evidence for everything else). A `hud_preview.txt` dev switch
   that draws the HUD swapchain's quads (at their angles) into the window image next to the eye
   tag, or a once-a-second dump of the HUD image to `hud_preview.png`. Files: `render/FrameCapture.cpp`,
   `xr/HudLayer.cpp`. Without it the recordings cannot show quad problems.
2. **Delete `hud_trace.txt`** and the 4.5 GB of traces from the game folder (owner, 1 minute).
3. **Calm the anchor** (I-10): `follow_pitch 0`, `threshold 45`, `reanchor 6`, and no glide while
   `worldui::FightHold` is on. `HudLayout.h` Anchor, `HeadTracking.cpp` HudQuads; selftest.
4. **Leave the death screen's stop alone** (I-3): skip `itembanner::NoteStop` / the tutorial
   slot fix while a non-HUD screen (77 MissionFail) is shown; read the screen table even without
   `game_menu.txt probe` (check `GameMenuGame.cpp` reads it always). Put MissionFail on the screen.
5. **Card detection without false hits** (I-5): drop the "both seams at 0.5" rule, hold until the
   crossings stop (with a 0.3 s tail) rather than 1 s. `HudLayout.h` Crossings/CrossHold, selftest.
6. **Keep the banner's layer** (I-11): `DebugPanelLayer.cpp` keeps its swapchain after the first
   banner.
7. **Move the recordings' controller overlay off the HUD** (I-16): `ControllerOverlay.h` Place;
   hidden on black and in menus.

### P2: days

1. **Confirm the tool-unlock card the game's way** (I-1b). RE task: what acknowledges a
   ToolUnlockFullscreen (its accept action on the CMenu, or the Gear tab's "new" flag). Then the
   item banner confirms instead of Hide; the HUD reminder and the every-launch card go. Files:
   `Progression.h` `quick`, `ProgressionXpGame.cpp`, `docs/GAME-MENU.md`.
2. **Text by angle** (I-8): a `text_deg` setting; each part's scale from the game's measured text
   heights so small text is 0.6 deg; the rows re-laid so the wider parts do not meet in the middle.
   Needs a headset session to tune.
3. **A sharp HUD texture** (I-8): 16:9 swapchain at the game's own size, mip chain generated after
   the HUD pass (or FB supersampling where the runtime reports the extension). Measure the cost.
4. **One pair a frame across lists** (I-6). Trace a partial second first.
5. **Menus by screen, not by camera** (I-7): `FloatingUi.h` takes "a non-HUD screen is shown" as
   the menu state.
6. **Objective on a glance** (I-13): the top-left part shown for 5 s after it changes and when the
   head pitches up past +10 deg or the left wrist turns up.
7. **Debug chords only for developers** (I-14).
8. **Keep the virtual pad alive and log its drops** (I-18).
9. **Find the red world** (I-19): line the frames up with the log and the draw trace.

### P3: the redesign (section 3)

1. **The wrist HUD**: health, Resolve and the tool on the left forearm, drawn by the mod from the
   game's values (health and Resolve are already read: `realhit::JinState`, `InfiniteResolveGame`),
   as a small quad posed from the controller. The game's bottom-left HUD part then off in play.
2. **Diegetic or depth-tested floating HUD** for what remains (I-9).
3. **Cards from the game's screen state** (I-5 long term): the screen table says when a card is
   up; its quad placed world-fixed once, no pixel heuristics.
4. **A damage vignette of the mod's own** replacing the game's flash entirely (section 3.1 rule 7).
