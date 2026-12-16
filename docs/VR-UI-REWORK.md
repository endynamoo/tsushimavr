# VR UI rework: what the player gets today, the target, the ranked plan (2026-12-15)

> **Status (2026-12-15):** Research done. R1 to R5 are built on `feat/vr-ui-rework` (merged into
> `test/beta`), R6 to R11 on `feat/vr-ui-rework-2` (section 3b), all behind `vr_ui.txt` (shipped
> on). They are **untested in the headset**.

The owner (2026-12-15): "UI rework to make it good in VR." The beta is on Friday 2026-12-18.

This builds on the UI audit (`docs/UI-AUDIT.md`, 2026-12-10). The audit lists every surface and
issue. This document records what has changed since then, what today's logs show, and which
items are worth doing before Friday. Sources: the code on `test/beta` (c5b7e0e4), today's logs
(`tsushimavr.log` and `.1` to `.4`, sessions 07:48 to 09:44), and public VR UI guidance
(section 4).

## 1. What the player gets today (from the logs)

| Surface | Where it is in the headset | How it moves | Evidence |
|---|---|---|---|
| The game's HUD, split into up to 9 quads (four corners, subtitles, prompt line, banner, pop-ups, card) | 1.4 m away. The whole image is 46 deg wide. The bottom row is 27 deg under the anchor and the top row 2 deg over it. The pop-ups are **12 deg up** and the banner is 18 deg right. | Follows the head in **yaw and pitch**. It glides back after 30 deg or 3 s looked away, **even in a fight**. | `hud: settings distance=1.40 m size=46 deg ... reanchor=3.0 s threshold=30 deg ... follow_pitch=1`; `hud: banner ... pitch -1.8; pop-ups ... yaw 0.0 pitch 12.0`; **80 `anchor gliding` lines in the 08:56 session (24 min)**, 47 at 08:22, 43 at 07:48 |
| The game's menus, map, loading, cutscenes, and "the game waits" screens (flat ui: RewardCelebration, GameMenu) | The floating screen: a cylinder 2.4 m wide at 2.2 m (57 deg), 10 deg under the eyes | World-fixed. It glides back after 2 s past 60 deg or after 0.75 m of movement. 13 to 15 glides a session. | `floating ui: screen 2.40 m wide at 2.20 m (57 deg), curved, 10 deg below the eyes`; `flat ui: SHOWN: ... (a modal screen (RewardCelebration))` |
| The in-game VR menu (menu button: Resume, Game menu, Map, War table, Equipment, Make your samurai, Settings, Quit) | Its own panel: 0.96 x 0.64 m at 1.2 m, 10 cm under the eyes, with lasers. The world is replaced by the floating screen while it is paused. | World-locked. It snaps round after 60 deg for 1 s. | `xr: endFrame ... [ingame 3 screen 1]`; `game/VrMainMenuPanel.h` kDistance 1.2 |
| The mod's banners (Ki and Resolve pips, the fortress line, Chi-Homura, Genjutsu, Kanashibari, the coach's strip; the item banner is off) | A strip of the debug panel's swapchain, 26 x 2 cm at **0.9 m**. It sits 20 deg left and 26 deg under **the head's pitch**. | Chases the head in yaw and pitch with a 0.35 s ease, so it moves with every head motion. Because it is held at 26 deg under the head, looking down at it pushes it lower. | `debug panel: the banner is in the layer: Ki [###--] 3/5`; `DebugPanel.h` BannerSettings; `FortressReactGame.cpp` kBannerPitchDeg -26 |
| The debug panel (dev, L3+R3) | 25 x 18 cm at 0.8 m, 35 deg left, 20 deg down | Lazily follows the head | `debug panel: ON, hidden (L3+R3 shows it) (yaw 35 deg, pitch -20 deg, 0.80 m ...)` |
| The controls guide (clap/first open, `VrMenu.h`) | 0.68 m wide at **0.8 m**, 5 cm under the eyes | World-locked | `VrMenu.h` kDistance 0.80 |
| The calibration prompt | 0.8 m wide at 1.6 m | World-locked | `CalibrationPrompt.h` |
| The UI window (`ui_window.txt`, experimental) | Not used: no `ui_window.txt` in the game folder | | `ui window: no ui_window.txt: the UI capture is not used` |

The **HUD anchor's glides** are what the player sees most: about one every 18 s in normal play.
Looking down at the hands or the sword (a pitch change past 30 deg) moves the whole HUD. In a
fight, looking around moves it as well. The audit's fix for this (I-10, P1-3) was never applied:
`follow_pitch=1 threshold=30` are still the defaults.

## 2. Issues, ranked for Friday

| Rank | Issue | Why it matters | Fix | Size |
|---|---|---|---|---|
| **R1** | The HUD follows the head's pitch and re-anchors every 30 deg or 3 s, in fights too (80 glides in 24 min) | Moving UI is the main comfort complaint in VR guidance, and it is constant here | Body-lock the HUD: yaw only, a dashboard at a fixed height under the horizon; a dead zone of 45 deg; settle after 6 s; in a fight only past 70 deg, never on a timer | Small: **built** |
| **R2** | The mod's banners chase the head (0.35 s ease on yaw and pitch), and are held 26 deg under the head's pitch, so they cannot be looked at | Jitter, plus a "can't look at it" UI. Banners are read all the time (Ki, Resolve, fortress) | Body-lock them: yaw-only dead zone (25 deg), pitch fixed under the horizon, so a glance down reads them | Small: **built** |
| **R3** | The banners are at 0.9 m and the debug/guide panels at 0.8 m, nearer than the comfortable 1 to 1.5 m (vergence-accommodation) | Eye strain on the surfaces read most often | Banners at 1.1 m, sized to the same angle (`banner_distance`, `banner_scale`) | Small: **built** (the guide: R8) |
| **R4** | The game's small HUD text is under the legibility floor: about 0.3 to 0.36 deg at 46 deg for the whole image (audit I-8). The pop-ups sit 12 deg above the eye line | Unreadable text. UI above +10 deg is in the lens's top rim | The image is 52 deg wide (text about 13 % larger, the bottom corners' outer edge 26 deg out); quads no higher than 6 deg above the horizon (`hud_size`, `hud_up`) | Small: **built**, needs the owner's eyes |
| **R5** | Panels look different (banners in a gold-bar strip, menus in red lacquer) | Inconsistent look | One palette and size scale (`debugpanel::style`), used by the menus and, with `style shared`, the banners | Small: **built** |
| R6 (**built**) | The HUD's swapchain is 1600 x 1714 for a 16:9 image (62 % across, 119 % down), resampled twice, one mip (audit I-8) | Soft, shimmering HUD text | A 16:9 swapchain at the game's width with a mip chain, or `XR_FB_composition_layer_settings` supersampling | Medium: needs a headset A/B for cost and look |
| R7 (**dropped**, the owner 2026-12-15) | Health and Resolve live on the bottom-left quad, 27 deg down, behind the hands and sword in melee (no depth on quads; audit I-9) | A stereo conflict: the UI floats over nearer hands | Draw health and Resolve on the left wrist from the values the mod already reads (`realhit::JinState`, Resolve); then `game_hud.txt minimal` drops the corner | Dropped (the owner, 2026-12-15: "Remove the wrist panel, we're not building that."): health and Resolve stay on the HUD's bottom left |
| R8 (**built**) | The controls guide sits at 0.8 m | Too near | 1.0 to 1.2 m at the same angle (`VrMenu.h` kDistance, kWidth) | Small, but the guide's lasers and click areas need a headset check |
| R9 (**built**) | The in-game menu snaps (re-placed at once) after 60 deg for 1 s | A jump, not a glide | Glide it with `bodyfollow::Follower` | Small |
| R10 (**built**) | Subtitles are on the bottom row (-30 deg), the same quad row as health | Low for long reading. Guidance says 12 to 15 deg down | Their own quad at -15 deg, centred (a `subtitle_pitch` word) | Small, but it breaks the row's edge-to-edge alignment that the owner asked for (bout 153), so it needs a look first |
| R11 (**built**, the prompt line) | Glyphs and the game's own prompts name pad buttons ("PRESS (+) TO HEAL") | Wrong for VR players | The mod's own prompt text (audit I-17/I-18) | Medium |

Not changed: the floating screen (world-fixed, 57 deg at 2.2 m, about 45 game pixels a degree,
so the menu text is about 0.6 to 0.75 deg: fine), the in-game VR menu's place (1.2 m, world-locked;
its smallest text is 0.67 deg), and the Equipment page (being reworked on `feat/vr-inventory-page`).
The Equipment page only takes the shared colours through `VrMainMenuPanel.h`, and they have the
same values as before.

## 3. What is built (`vr_ui.txt`, shipped on)

One switch file, `vr_ui.txt` (`src/xr/VrUi.h`). With no file, or with `off`, everything is as before.

- **The HUD (R1, R4).** `vrui::HudBase` gives `hud::Parse` its base, and `hud.txt` still has the
  last word. The base is `follow_pitch 0`, `threshold 45`, `reanchor 6`, `fight_turn 70`,
  `size 52` and `up_max 6`. `hud::Anchor::Update` takes the fight flag (from
  `worldui::FightHold` in `HeadTracking.cpp` WorldUiShare, through `hudlayer::SetFight`). In a
  fight only a turn past `fight_turn` brings the HUD round. `PlacePart` and `PlacePopup` cap a
  quad's middle at `up_max` over the anchor.
- **The banners (R2, R3, R5).** `debugpanel::BannerPlace` comes from `vr_ui.txt` (read once a
  second with `debug_panel.txt`). `Follow` has a body-locked mode, `bodyfollow::Follower`, which
  is yaw only with a dead zone (`banner_turn` 25 deg) and a pitch fixed under the horizon.
  `PlaceBanner` scales the strip by `distance / 0.9 m x banner_scale`, so it keeps its angle at
  1.1 m. With `style shared`, `DrawBanner` uses the menus' back, edge, note bar and paper text.
- **One panel look.** `debugpanel::style`: the colours and the text scales. `vrmainmenu::kBack`
  and the rest now alias it, with the same values.
- **Words:** `on|off`, `follow body|head`, `hud_turn`, `hud_settle`, `hud_fight_turn`, `hud_size`,
  `hud_up`, `banner_distance`, `banner_scale`, `banner_turn`, `style ink|shared|old` (ink: section 3d)
  (see `docs/MOD-SETTINGS.md`).
- **Log lines:** `hud: vr_ui.txt ON: the HUD follows the body ...`; `hud: settings ... fight_turn=70 deg up_max=6 deg`;
  `hud: anchor gliding (N) ... (in a fight: past the fight turn)`; `debug panel: vr_ui.txt ON: the banners body-locked ...`.
- **Self-tests:** `vr_ui_selftest` covers the words; the base, and `hud.txt` over it; the
  anchor (pitch never moves it, 30 deg for 3 s holds, 6 s comes round, 45 deg at once, a fight
  holds at 50 deg for 20 s and moves at 75); every HUD quad inside 35 deg across and from -40 to
  +6 deg up; the follower (jitter, the dead zone, the seam, a bad dt); the banners (the old ones
  unchanged, the new ones at the same angle, 1.1 m away, letters at least 0.6 deg, still while
  the head moves a little, round after a big turn); the menus' letters (notes at least 0.6 deg,
  rows at least 0.9 deg, 1 to 1.5 m away); and the shared look.

## 3b. What is built in part 2 (`feat/vr-ui-rework-2`, the same `vr_ui.txt`)

With no file, or `off`, every one of these is as before (`vr_ui_selftest` checks each). Each has its
own word, so the owner can turn one back alone.

- **R6, a sharper HUD (`hud_texture sharp|old`).** The HUD's swapchain is the game's own image size
  and shape (2560 x 1440 at 1440p; at most 3840 wide), one HUD pixel for each of the game's, with a
  mip chain down to 16 pixels (at most 6 levels: `vrui::SharpHudImage`). Each level is drawn from
  the one above after the HUD pass (`shaders/hud_mip.hlsl`, a linear sample at the four pixels'
  corner; the image is premultiplied, so the mean keeps clean edges). The swapchain is made once
  the game's first image size is known (`hudlayer::SetGameSize`, from `RecordHud`), and made again
  only if that size changes. A runtime that refuses a mip chain gets one level (logged). The old
  image was 1600 x 1714 for a 16:9 picture (62 % across, 119 % down). Cost: about 3.7 M pixels for
  the HUD pass instead of 2.7 M, plus a third more for the levels; the headset frame rate is not
  touched (no caps). `XR_FB_composition_layer_settings` supersampling was not used: it is one
  vendor's, and the mips work on every runtime.
  **Changed after the headset (2026-12-15, Virtual Desktop, native stereo):** with a 2688 x 2880
  swapchain of 6 levels handed to the runtime, the HUD showed "split in half and flipped" (the
  same layout with `hud_texture old` was right; the shape was the same, so the runtime's handling
  of a multi-level quad swapchain is the difference). Now the runtime never gets a mip chain: the
  HUD is drawn into a texture of the mod's own at the game's size (the eye's own portrait size
  under native stereo), its levels made there, and a last pass samples the chain trilinearly
  (`lod` = log2 of the ratio, `vrui::SharpHudImage`) into a one-level swapchain in the game's
  shape, as wide as the old one (the eye's width, at most 1600). Self-tested with a 2688 x 2880
  source (vr_ui_selftest: same size and shape as the old image, no half, no flip).
- **R7, health and Resolve on the left wrist: dropped (the owner, 2026-12-15: "Remove the
  wrist panel, we're not building that.").** It was built in part 2 (a panel on the back of the
  left wrist, read with a glance, and the HUD's bottom left cut above its health and Resolve rows)
  and taken out again: the wrist layer and its code are gone, and the HUD shows its own health
  and Resolve as before. An old `vr_ui.txt` with `wrist`, `wrist_hud`, `wrist_glance` or
  `wrist_cut` still reads: those words are skipped with one log line (`vr ui: vr_ui.txt has the
  wrist words ... ignored`), never counted as not understood.
- **R8, the controls guide (`guide_distance`).** 1.1 m ahead instead of 0.8, its width, height and
  drop under the eyes grown by 1.1 / 0.8, so it fills the same angle. The lasers and the tabs'
  boxes are in the panel's uv, so they follow (a laser a quarter across still hits u 0.75).
- **R9, the in-game menu glides (`menu_glide <s>`).** When it comes round (60 degrees away for a
  second, as before), its heading glides there with a time constant of 0.25 s
  (`vrmainmenu::HeadingGlide`; about 1.5 s for 90 degrees, most of it in the first half second)
  instead of jumping. `menu_glide 0` is the old jump.
- **R10, the subtitles on their own (`subtitles own|row`, `subtitle_pitch`, `subtitle_turn`).**
  The subtitles' quad, at its own size, centred and 15 degrees under the horizon (it was about 27
  in the bottom row), following the head's yaw gently (`bodyfollow::Follower`: a dead zone of 20
  degrees, 3 s looked away, a 0.6 s glide). This breaks the bottom row's edge-to-edge line the
  owner asked for in bout 153 (an area's name drawn across it): `subtitles row` brings it back if
  that shows.
- **R11, the prompt line in VR words (`prompts vr|game`).** Where the mod puts the game's prompt
  line on its own quad (a fight, Jin low on health or downed: `worldui::PromptLine`), it now shows
  its own rows on the banners' strip instead: "LOW HEALTH / Gourd to your mouth, trigger: heal"
  or "DOWNED / Gourd to your mouth, trigger: get up (Resolve)" (the heal in VR, docs/CONTROLS.md),
  and leaves the game's line (with its D-pad glyph) off its quad. The prompt holds the strip while
  it is needed (section 3c). The mod's other prompts (the banners, the guide, the training yard,
  the calibration) already name VR actions, not pad buttons.

## 3c. The mod's own text: fit, queue, bands (`fix/vrui-swarm-text`, 2026-12-15)

From the logs of 2026-12-15 (`debug panel: the banner is in the layer: ...`):

- **Cut text.** The item strip holds 27 letters; "Town: stronghold (level 3): +6 Mongols, 2 Oni, a
  counter wave, the fallen around it" (84), "The war: Resistance, a village is free: raids begin"
  (51), "Hachiman's Fury: 3.8 Ki, you have 1 (+0.8)" (42) and "Ki [###--] 3/5, next 25%  +1 Ki"
  (31) were cut. Now every banner but the coach's uses one wrapped strip (36 letters, 1 to 3 rows,
  0.75 degree letters, its height by its rows): a short title (up to the last ": " that fits a
  row), then the detail wrapped at words, "..." only past three rows (logged once:
  `debug panel: a banner's text did not fit`). `xr/BannerLayout.h` FitText.
- **A flicker.** At low health the prompt words (4 a second) and the Ki readout took the one strip
  from each other every 100 to 250 ms (13:21:12.9 to 13:21:16.2: 26 swaps in 3 s), each placed
  afresh. Now a queue decides (`BannerLayout.h` Queue): a prompt holds the strip while asked; a
  one-shot (an item, a fortress level, a quest, an ability) waits its turn (at most 4 waiting, the
  same text once, dropped after 20 s), is up at least 1.5 s when others wait, and comes back after
  a prompt with the time it had left; a readout (Ki, Resolve, a cooldown, the coach) takes only a
  free strip. Nothing is up longer than 8 s in one go. Before, a second one-shot replaced the first
  at once (two fortress levels in a row showed only the second).
- **Banners over the HUD.** They sat 20 degrees left and 26 (the item 30) down: on the HUD's bottom
  left quad, over health, Resolve and the tools (that corner's content is from 21 to 36 degrees
  down at Quest 3's image aspect, 1.11). With `vr_ui.txt` on (body-locked), the banners go to the
  left band: its bottom 0.6 degree above the corner's content (20.1 down), growing up with its rows
  (to 16.6 down), pushed out left of the subtitles' quad (10 to 31 degrees left), under the top-left
  corner. The coach's strip keeps its own place. Without `vr_ui.txt`, the callers' places as before.
- **The debug panel.** At its default place (35 left, 20 down, head-followed) it covered the band's
  outer end; with `vr_ui.txt` on it is raised just clear (to about 9.6 down). A place set in
  `debug_panel.txt` is kept.

Log lines: `debug panel: the banners' left band: 20.5 deg left, from 20.1 to ...`, `debug panel: a
banner queued`, `debug panel: the next waiting banner is up`, `debug panel: a prompt took the
strip`, `debug panel: at 35 deg left, 9.6 deg down (debug_panel.txt's default place, ...)`.
Self-test: `banner_layout_selftest`.

### 3d. The banners' ink look and the picked tale (`feat/banner-design`, 2026-12-16)

The owner, in the headset: "We need prettier banners. We need a better design for them, but it's
working", and "I didn't see a real good visual feedback that a Tale was selected". Pictures:
`docs/banners/` (`python tools/banner_image.py` makes them from the mod's own drawing code).

- **The look (`vr_ui.txt style ink`, the default; `xr/BannerArt.h`).** Every banner of the left band
  is a dark ink-wash stroke with soft, brushed edges and a frayed right end (no rectangle), a
  vermilion seal with the kind's kanji (砦 fortress or camp, 襲 raid, 任 tale, 気 Ki, 決 Resolve,
  技 technique, 品 item, 危 warning, 報 anything else), the title in tracked serif capitals over a
  thin gold brush rule (vermilion for raids and warnings), the detail under it (up to three rows,
  wrapped by the letters' real widths). Ki's and Resolve's `[###--]` become gold diamonds with the
  numbers on the same line. The kind comes from the words (`Classify`) unless the caller names it.
- **Sizes (angles, any `banner_distance`).** 23 degrees wide at 32 pixels a degree; the title's
  capitals 1.22 degrees (capitals only, so that is its x-height), a long title shrinks to 1.0; the
  detail's capitals 0.86 (x-height about 0.61, over the 0.6 comfort line). The strip grows up from
  the same bottom edge as before, 21.5 degrees left (10 to 33), clear of the HUD's corners and the
  subtitles at every height (`banner_art_selftest`).
- **Letters.** From the system's fonts through GDI (`debug/WideGlyphs.cpp`): Palatino Linotype
  bold (else Georgia, Constantia, ...) for the title, Segoe UI Semibold for the detail, Yu Mincho
  or Yu Gothic bold for the seal. No font is shipped; with none, the panels' 5x8 font.
- **Motion.** It slides in 1.4 degrees from the outside and fades in over 250 ms, and fades out
  (drifting 0.7 degrees out) over its last 220 ms. The strip is drawn once at full strength and
  sent again at 12 steps of its fade; a readout refreshed with the same words is not drawn again.
  A readout refreshed every 300 ms of its 600 never reaches its fade-out (no flicker).
- **Under the in-game menu.** Banners are not shown while the in-game VR menu is up (it covers
  the left band); one asked from the menu starts its time when the menu closes.
- **The picked tale (war table, Tales).** The tracked tale's row is drawn chosen: a gold bar at its
  left, a brush check in its box, a warmer red and a gold edge, and a "TRACKED" tag at its right;
  the line above says "Tracking: <tale>". A pick is confirmed at the panel's foot in the banners'
  look for 3 s ("TRACKING / <tale>", `ingamemenu::Confirm`), with a light second haptic tick
  110 ms after the click's; the pin's order follows at once (`quests: pin: follow ...`), and the
  left band shows "Tracking: <tale>" when the menu closes. The loadouts page marks the worn class
  the same way ("WORN").

Log lines: `banner letters: title Palatino Linotype ..., detail Segoe UI Semibold ..., seal ...`,
`debug panel: vr_ui.txt ON: ... the ink-wash (...) look`, `debug panel: the banner is in the layer:
(tale, 1 row(s), title 40 px) Tracking: Town`, `vr menu (in game): confirmed: "Tracking: Town"`,
`quests: journal: fortress Town picked: tracked`, `quests: pin: follow ...`.

### 3e. The VR menus in the ink look (`feat/menu-ink`, 2026-12-16)

The owner, in the headset: "The entire VR menu needs the same makeover as our banners so it makes
sense." Pictures, before and after: `docs/menus/` (`python tools/menu_ink_image.py`).

- **One kit (`game/MenuInk.h`)** for the in-game VR menu (`InGameMenuPanel.h`) and the VR main menu
  at boot (`VrMainMenuPanel.h`): the panel an ink-wash surface with soft brushed edges (no frame);
  a header with the page's seal (戦 War, 侍 Samurai, 品 Inventory, 装 Equipment, 術 Jutsu, 設
  Settings, 練 Training, 休 the paused first page, 元 the home page, 記 Load, 新 New, 終 Quit), the
  title in spaced serif capitals and a gold brush rule; every button an ink stroke (lacquer red;
  lit: vermilion with a gold brush line; chosen: the gold bar and brush check of the tracked tale;
  greyed: dull brown). One-word buttons and links in Palatino Linotype (mixed case), the rows that
  name the player's things or a value ("Fort L3: Town ...", "Hair: game's") and the lines in Segoe
  UI Semibold, through the banners' glyph path (drawn ahead off the XR thread).
- **Only the picture.** Every button keeps its box, every page its rows, words and actions; the
  one-word rule (`InGameMenu.h OneWord`) and its self-test are unchanged.
- **Sizes at 1.2 m (22 px a degree).** Title capitals 1.22 deg, a button's word 1.1 deg capitals,
  a row's x-height 0.67 deg, a line's 0.5 (the 5x8 lines were 0.45); a word too long shrinks
  (to 0.8 / 0.7 / 0.62 deg capitals), then is cut with "...".
- **Cost.** The picture is composed once per state (page, rows, lit and chosen, lines, status,
  confirmation: `menuink::Painter`, keyed) and kept; a frame where only a pointer moved copies it
  and draws the dots (0.1 ms in `menu_ink_selftest`).
- **The controls guide** (its own mask and shader): the same look in `shaders/vr_menu.hlsl` (ink
  panel with brushed edges, vermilion chosen tab, the 操 seal's box, the gold rule) and
  `tools/vr_menu_image.py` (the title "CONTROLS GUIDE" in spaced Palatino capitals, the seal's kanji,
  the brush rule); `src/render/VrMenuImage.h` made again.
- **The old picture:** `vr_ui.txt style shared` (or `old`) draws the menus as before (`DrawOld`).

Log lines: `vr menu (in game): drawn in the ink look (vr_ui.txt style)`, `vr main menu: drawn in
the ink look (vr_ui.txt style)`, `banner letters: N drawn ahead in X ms`.

### R11 research: can the game's own glyphs be swapped?

What is known (static, docs/OPENXR-ONLY.md, docs/SIGNATURES.md `InputGlyphFamily`, `InputGlyph`,
docs/MAIN-MENU.md): the game picks a glyph family from its main pad (`+0x538FF0`); the last family
is kept at `+0x149D21C` (2, Xbox One, at the start). With no pad (the OpenXR-only input path) it
shows the cached family, Xbox One; with ViGEm it was Xbox 360. The prompts' words come from text
ids laid out by `CTextBox::Layout` (`+0x97AA30`), which the mod already hooks mid-way (`+0x97AC41`,
the main menu's font) with the box's UTF-8 text in `r8`.

The options, from cheapest:

1. **The family value.** Writing `+0x149D21C` picks one of the game's own sets (a PlayStation set
   reads as shapes, not letters). It is one write, but none of the sets is a VR controller, and it
   still names buttons.
2. **The text, at the layout hook (recommended next).** A probe at `+0x97AC41` logging each laid-out
   text that holds a glyph token (their form in the UTF-8 is not known yet: an inline tag or a
   private-use code point) would show how a prompt names its button. With that, the hook can
   rewrite a known prompt's text to the mod's VR words before the layout, in the game's own font
   and place. Only the text changes; no game file is touched.
3. **The glyph textures.** Swapping the glyph atlas means finding it among the UI pass's textures
   (the HUD split's trace) and uploading pictures the mod draws itself over its cells at run time.
   It is possible in principle but the largest: the atlas, its cells and their buttons are all
   unknown, and a VR action is often not one button (the heal is the gourd and the trigger). The
   mod must never ship the game's own glyph images (no game-derived files).

So for the beta the mod draws its own words where it shows a prompt (above); the next step is the
probe in option 2.

## 3c. HUD parts audit (VR UI swarm, 2026-12-15, `fix/vrui-swarm-hud`)

The owner, 14:50: with `hud_texture sharp` the UI "shows up split in half and flipped". The 14:41 log
has native stereo's UI target at 2688 x 2880 (`hud split: backbuffer ... 2688x2880`). The sharp layer
was made at 2688 x 2880 with 6 levels. At 14:42:58 it switched to `old`, 1600 x 1714 with 1 level.

- **Source rectangles: the same in both images.** The HUD pass draws the game's image onto the HUD
  image whole, with one full-screen triangle (u to x, v to y, row 0 at the top in both). Both images
  have the eye's shape (0.933), so each part is the same fraction of either image and keeps its
  shape. Nothing in the parts' path flips rows or splits a rectangle. `hud::SourceRect` (used by
  `HudLayer.cpp Layers`) is now tested for every part at both sizes: inside the image, not empty,
  y0 < y1, the bottom row under the top row, the bottom right right of the bottom left
  (`hud_layout_selftest` TestSourceRects).
- **So the sharp-only symptom is in the sharp image itself, not in the parts.** The only
  differences are the size and the mip chain (`hud_mip.hlsl`, levels 1 to 5). The quads are 52 deg
  across an image 2688 wide, so the compositor (Virtual Desktop's VDXR here) samples the small
  levels. If VDXR mishandles a quad swapchain with mips, the result would look like this. That
  path belongs to the R6 owner (`fix/banner-and-hud-sharp`). A check: `hud_texture sharp` with
  mips 1 (same size, no chain) tells the two apart.
- **The rectangles were measured on 16:9 images** (bouts 202 and 257, 2560 x 1440). At 2688 x 2880
  the game lays its HUD out for a 0.93:1 frame (docs/VR-UI-WINDOW.md 1.2), and where it puts its
  elements there was never measured. If its corners stay at the image's edges with the scale set by
  the width, each element is about half as tall in v. The corner parts then still hold their
  elements, but anything placed by a distance from the top or the middle moves. One example: the
  area's name moves from v 0.22-0.27 to about v 0.12-0.14, across the pop-ups' top edge (v 0.14), so
  half of it would be on the pop-up quad and half in the eyes, "split in half". This is a hypothesis.
- **Evidence for next time: the UI's map** (`hud.txt ui_map`, on by default). Once a second the
  probe draws a 32 x 36 map of where the UI pass drew. Every 30 s the log has the map as text, the
  rows with UI in the left, middle and right bands, and every part whose edge has UI on both sides.
  The rectangles for the eye's shape will be set from that map, not guessed.
- **Placement** (shipped `vr_ui.txt`: 52 deg, bottom -27, top +2, up_max 6, eye tan 1.376 x 1.428),
  tested in TestPartPlaces: every part's far edge is within 40 deg down and 15 up, and within 35 deg
  left or right. The bottom row is below -10 and the top row above -5. No quad is upside down.

## 4. Public guidance used (facts only)

- Microsoft, mixed reality comfort: content 1.25 to 5 m (never nearer than 0.4 m), 0 to 35 deg
  under the horizon; head-locked HUDs cause discomfort, so body-lock with a rotation threshold.
  https://learn.microsoft.com/en-us/windows/mixed-reality/design/comfort
- Microsoft, typography: 0.35 to 0.4 deg is the smallest legible text; 0.6 to 0.75 deg is
  comfortable. https://learn.microsoft.com/en-us/windows/mixed-reality/design/typography
- Meta, mixed reality design guidelines: about 1 m, slightly under the line of sight; follow
  loosely with smoothing. https://developers.meta.com/horizon/design/mr-design-guideline/
- Meta IWSDK, HUD: viewer-following UI only for compact information, with a dead zone and
  smoothing, yaw only. https://developers.meta.com/horizon/documentation/iwsdk/concepts/spatial-ui/hud/
- Meta, compositor layers and OVROverlay: layers draw on top with no depth (a conflict with
  nearer objects); supersampling and mips reduce shimmer.
  https://developers.meta.com/horizon/resources/os-compositor-layers/
- Half-Life: Alyx: health on the back of the glove (cited in `docs/UI-AUDIT.md`).

## 5. Headset test (short)

Part 2 (R6 to R11):

1. Play: is the HUD's small text sharper and still when the head moves a little? Log:
   `hud: layer ready 2560x1440 ... levels=6 (vr_ui.txt hud_texture sharp ...)`.
2. (R7 dropped.) The HUD's bottom left shows health and Resolve as before; no panel on the left
   wrist, and no `wrist:` lines in the log.
3. Clap for the controls guide: it is 1.1 m away, as big to the eye; the lasers hit the tabs.
   Log: `vr menu: the controls guide opens 1.10 m ahead`.
4. Open the in-game menu, turn away 90 degrees for a second: it glides round. Log:
   `vr menu (in game): the panel glides round`.
5. A cutscene or talk with subtitles: they sit centred, 15 degrees down, and follow slowly. Log:
   `hud: subtitles placed`, `hud: subtitles gliding`.
6. Low health in a fight: the banner says "LOW HEALTH / Gourd to your mouth, trigger: heal", and no
   D-pad glyph line. Log: `hud: the prompt line in the mod's words: LOW HEALTH`.

Part 1 (R1 to R5):

1. Play with the shipped `vr_ui.txt`. Look down at the hands and up at the sky: the HUD stays
   put. Turn 30 deg and hold for 3 s: it stays. Turn 60 deg: it glides round once.
   Log: `hud: vr_ui.txt ON`, `hud: settings ... follow_pitch=0 ... fight_turn=70 deg up_max=6 deg`,
   and far fewer `hud: anchor gliding` lines (there were 80 in 24 min).
2. Get into a fight and look around (under 70 deg): the HUD holds still. Log: no `anchor gliding`
   while `world ui: a FIGHT` is up.
3. Use Ki or Resolve, or free a fortress: the banner is at 1.1 m, lower left, in the menus'
   red-and-paper look. Glance down at it: it stays (it no longer slides away).
   Log: `debug panel: vr_ui.txt ON: the banners body-locked`.
4. Is the HUD's small text readable at 52 deg? If the corners feel too far out:
   `hud_size 48` in `vr_ui.txt`. If something feels wrong: `off` in `vr_ui.txt` brings back the old UI.
