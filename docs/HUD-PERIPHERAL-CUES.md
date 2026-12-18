# A health-only HUD, and cues at the edge of the view (research, 2026-12-16)

> **Status:** research on `research/hud-peripheral` (from `test/beta` 46af06d3). Build steps 2, 3, 5
> and 6 are built on `feat/hud-health-only` (section 12) and step 4, the peripheral cues, on
> `feat/peripheral-cues` (section 6.8); both merged into test/beta 2026-12-16. The owner approved the cues' look.

The owner, 2026-12-16 ~09:20, in the headset, with the HUD now on one flat quad:

> "Let's do research on removing the gadget selection and the weapon style selection from the UI so
> it doesn't pop up anymore, because we don't really need that. The same with the hit indicator: we
> don't really need it there. What we need is more of an FPS-style blur around your peripheral to let
> you know you're being seen or targeted, or if you got hit, from which side. You'll see blood come
> from that side. Things like that."

Added at ~09:10: "Also get rid of the Resolve icons and the style symbol in the bottom-right corner
of the HUD, and just leave the health and our banners and stuff."

**The target HUD:** the game's health bar, the game's prompts (for example "LOW HEALTH! PRESS (+) TO
HEAL.", "STANDOFF"), subtitles and cards, and the mod's own banners. Everything else goes, and the
mod draws edge cues for "seen", "targeted" and "hit".

Tags: **[snap]** measured on the HUD snapshots of 2026-12-16 09:05 to 09:07
(`C:\Apps\tsushimavr-recordings\hud_snaps\2026-12-16`, 2688 x 2880, native stereo);
**[log]** the game log (`tsushimavr.log`, `.1.log`, `.9.log`); **[static]** this build's exe
(v1053.9.1110.1020), read from a read-only copy; **[code]** `test/beta` 46af06d3;
**[public]** a public source (section 11); **[guess]** not checked.

---

## 0. The short answer

| What | How it goes (or comes) | Effort | Ship as |
|---|---|---|---|
| Gadget (tool) selection pop-up | The game's own Hide on its screen, every image: `ToolSelect` (25), and the tool icons `HeroQuickFireIcon` (9) / `QuickFire` (4) if the probe shows that they are the pop-up | M (half a day, with the next row) | on |
| Stance (style) selection pop-up | The same: `StanceSelect` (24) | (above) | on |
| Stance symbol, bottom right | The same: `HeroStanceIcon` (10). The mod never changes the game's stance, so it tells the player nothing | (above) | on |
| Resolve pips over the health bar | Dropped from the HUD quad by a rectangle (they sit 28 rows above the bar). If they turn out to be a screen of their own, hidden like the rows above | M (with the next row) | on |
| Health only on the quad | `game_hud.txt health`: the single quad keeps only the health bar, the prompts, subtitles and cards. Dropped rectangles are kept out of the eyes too | M (half a day to a day) | on |
| Hit indicator | Three candidates (section 3.3). All three are covered: the screen hidden, the markers off the quad, and the game's Projectile Indicator turned off by a getter hook | S to M | on |
| Detection indicator (the meters over heads) | **Keep it for the beta.** With the health-only quad, the meters leave the quad and are drawn in the eyes over the heads, out of a fight, as before the single quad. The game's "Expert" HUD would remove them, but it also removes the text on every button prompt. Decide after the seen-glow is tested (A/B) | none, or S | kept |
| Seen: a soft glow at the edge, white to yellow | The mod's vignette pass (after frame generation, round in each eye), fed by the awareness-meter hook that sneaking already has | L (the cues together: 1.5 to 2 days) | on |
| Targeted: a red-orange pulse from that side | The same pass, fed by the game's queue of attackers on the samurai, the enemies' hit windows, and arrows in flight | (above) | on |
| Hit: blood from that side, about 1 s | The same pass, fed by the samurai's health dropping plus the attacker of the last hit | (above) | on |
| Low health | The game's own red low-health vignette is already in the view. Ours only as an A/B option | S | option |
| Resolve and stance shown in other ways | The mod's Resolve pips banner on every change, plus haptics. Stance: nothing needed today | S | on |

The probe that settles which screen is which uses a word that already exists (section 3.4). It
needs one short headset run and no build.

---

## 1. What is on the HUD today

### 1.1 Measured [snap]

The game draws its UI into the eye-shaped image (2688 x 2880). The HUD corners keep their 16:9 pixel
size and sit at the bottom corners (the game scales its UI by the width). Measured on
`hud_090600_187_0007_ui.png` and `hud_090640_190_0011_ui.png`:

| Element | u (of the width) | v (of the height) | Rows | From the bottom, in widths |
|---|---|---|---|---|
| Resolve pips (4 yellow discs) | 0.097 - 0.206 | 0.942 - 0.962 | 2713 - 2771 | 0.041 - 0.062 |
| **Health bar** (red) | 0.095 - 0.249 | 0.972 - 0.977 | 2799 - 2814 | 0.025 - 0.030 |
| Stance symbol (round, 4 arrows) and its red arc of 4 segments | 0.913 - 0.965 | 0.926 - 0.973 | 2666 - 2803 | 0.029 - 0.080 |
| "LOW HEALTH! PRESS (+) TO HEAL." | 0.33 - 0.67 | 0.56 - 0.62 | 1602 - 1792 | |
| "STANDOFF" prompt (glyph and word) | 0.41 - 0.59 | 0.855 - 0.884 | 2463 - 2546 | |

- The pips and the bar are 28 rows apart (2771 to 2799). A cut through that gap splits them cleanly.
- The UI map in the log agrees: `hud: the UI's full map` of 08:46:46 has `# ####` in the bottom-left
  rows (pips and bar) and `###` in the bottom right (the stance symbol) [log].
- The pop-ups and the hit indicator are not in any snapshot (one every 10 s; they come and go).

### 1.2 Why world markers show up "on the HUD"

With `hud_layout single` (the default since this morning), the one quad shows **the whole UI image**
(`hud: ... the single quad's source u 0.00-1.00 v 0.00-1.00` [log]). The game's UI image also has the
things it draws *in the world*: the awareness meters over heads, interact prompts, the hit and
off-screen markers. Before the single quad, they reached the eyes at their place in the world, out of a
fight (`xr/WorldUi.h`, `hudlayer::RecordEyes`, HeadTracking.cpp:9814-9847), because no quad covered
them. Now the quad covers the whole image, so they ride on the HUD quad, 1.4 m away, in the wrong
place. That is part of what the owner saw as "the hit indicator on the UI". The health-only quad
(section 4) fixes it as a side effect.

### 1.3 The game's HUD screens [static, code]

88 screens, named in `src/game/GameMenu.h:42-60` (from the game's table at `+0x17BB800`; the objects
at `+0x348F7F8`). The HUD's: 2 ArrowHudSelect, 3 BowHudSelect, 4 QuickFire, 6 HeroHealth, 7 HeroStatus,
8 HeroStatusIconList, 9 HeroQuickFireIcon, 10 HeroStanceIcon, **11 HitMarker**, 13 InterestTarget,
18 ScareLevel, 22 TouchSelect, **24 StanceSelect**, **25 ToolSelect**, 26 NavPainting, 27/28
Duel/FearEnemyHealth. Which screen draws which pixels is **not logged yet**: the probe's HUD lines are
quiet unless `game_menu.txt` has the word `hud` (GameMenuGame.cpp:1067), and no log has it (0 lines
in every log in the game folder and the archives).

---

## 2. The game's own settings

### 2.1 Where they live

- **The registry** (`HKCU\Software\Sucker Punch Productions\Ghost of Tsushima DIRECTOR'S CUT`) has
  only `Graphics`, `UI`, `Input` and `Audio`. HUD-related values there: `Graphics\HUDScaling = 1` (the
  widescreen scale), `Graphics\Vignette = 0`, `Graphics\ScreenEffects = 0` (the "Fullscreen Effects"
  option, `PCGraphicsSettings_FullscreenEffects` in the exe), `UI\LargeText`,
  `UI\SubtitleColor`, `UI\SubtitleBackground`. **No HUD style or indicator there.** The launcher
  writes only the graphics keys (`LauncherCore.h:2088 GraphicsKeys`, `Launcher.cpp:769-797`).
- **The gameplay and accessibility options** are fields of the profile block at image `+0x1CF52B0`
  (the same block as the save's inventory, RE-NOTES.md), saved with the game's save. Found by the
  game's own list of option names (the telemetry writer at `+0x554854`..`+0x554A82`) [static]:

| Name in the exe | Field | What it is | Getter / user |
|---|---|---|---|
| `hudstylek` | int at `+0x1CF52F8` | **HUD Style**. Its names (`+0x8325B0`, table `+0x17C3108`): 0 `Standard`, 1 `Minimal`. Public guides call the second "Expert" [public; the match is a guess, high: only two values] | `+0x98C620` (`mov eax,[+0x1CF52F8]; ret`), called only by the script native `+0xD0C220` |
| `show_arrow_indicator` | byte at `+0x1CF534E` | **Projectile Indicator**: a mark over archers about to shoot, and at the side of the view for archers off screen [public, Push Square] | getter `+0x98B0A0` (native `+0xD0E980`); setter `+0x9968E0`; read at `+0x693698`, `+0x6A509F` |
| `hide_health_bars` | getter `+0x51BB40` | hides health bars (probably the enemies') [guess] | |
| `large_cues` | byte `+0x1CF52F1` | Enhanced Combat Cues (larger weapon glints) [public] | |
| `show_blood`, `hide_bow_quiver`, `mask_in_poly`, `large_wind`, `low_intensity`, `toggle_hold`, `aim_assist`, `subtitle_*`, `large_text`, `kurosawa_mode` | | other options | |

- The UI's elements carry a `HIDE_ON_HUD_STYLES` property (exe string, read at `+0x11E8F6` and
  `+0x23DF63`) [static], and there is an event name `HudstylekRefreshed`, probably sent when the
  style changes [guess, from the name]. So the HUD style hides elements by a per-element list, and
  the scripts read the style through the native.

### 2.2 What "Expert" does [public]

It removes four things: the text on button prompts, the stagger bar, the low-health icon, and the
detection indicator. There is no per-element toggle and no "no HUD" option in the game.

**The catch for VR:** prompts without their text ("STANDOFF", "LOW HEALTH! PRESS (+) TO HEAL") leave
the player with a pad glyph only. VR players have no pad, so that text matters more here than on a
TV. So Expert is **not** a good default. It is an A/B word only (section 9).

### 2.3 Can the mod set them at start?

Not the way the launcher sets graphics values: these are not in the registry. Two ways:

1. **A getter hook (recommended where wanted):** an inline hook on `+0x98C620` (HUD style) or
   `+0x98B0A0` (Projectile Indicator) returns the mod's value. The scripts see it, and **the save is
   never written**: the player's own choice stays in the profile. It must be in place before the HUD
   is built (the scripts may cache the style until `HudstylekRefreshed`) [guess]: install it at
   start, with the other hooks. The functions are 7 and 8 bytes (a load and a `ret`), each called
   from one place, so the hook is simple. Check the bytes first, as the mod does for every hook.
2. A memory write to `+0x1CF52F8` / `+0x1CF534E`: this changes the save on its next write. AGENT-RULES
   says to back up the save folder first and to put it behind a switch. **Not recommended.**

**Projectile Indicator:** the getter hook returning 0 removes the game's arrow warnings. Our own
"targeted" cue replaces them (section 6). Players can also turn it off themselves under Options,
Accessibility.

`ScreenEffects = 0` is already set and the hit's red flash still shows (FLOATING-UI.md, 2026-12-07),
so that option is probably not the flash [guess].

---

## 3. Removing each element

### 3.1 The tools the mod already has

| | Method | Proven by | Hides it in |
|---|---|---|---|
| A | **The game's Hide (`+0x6F9220`) on a HUD screen, every image while it is open** | `CameraProbe.cpp:21776-21843` HideReticle (the bow's reticles, screens 16/17); the screens found at `CameraProbe.cpp:28307-28320` | everything: headset, flat window, recordings |
| B | The game's Hide on **one node** inside a screen | `GameMenuGame.cpp:665` HideNotice (the stuck "NEW GHOST WEAPON" notice, found by walking the screen's nodes) | everything |
| C | **The single quad's rectangles**: keep or drop parts of the UI image | `shaders/hud.hlsl` PartAlpha (the old parts' feathered rectangles), `xr/HudSingle.h` (the composite) | the headset only |
| D | The HUD style getter hook | section 2.3 | everything |

Hide is the game's own way to close these screens: `+0x6AFE26` hides `ToolSelect` and `StanceSelect`
together when the wheels close (GAME-MENU.md 1.2). The scripts may show a screen again each frame
while its button is held. That is why HideReticle hides on every image, and the log counts how often.

### 3.2 Element by element

| Element | Candidate | Method | If not that | Confidence |
|---|---|---|---|---|
| Gadget selection pop-up | 25 ToolSelect (the tool wheel), or the tool icon's change animation (9 HeroQuickFireIcon, 4 QuickFire). The mod makes a taken gadget the game's quick-fire tool (`HeadTracking.cpp:2018-2050`, `:2384-2432`), which can show the tool strip | A on all three | C: drop the bottom-right corner | medium: the screen is a guess until the probe |
| Stance (style) selection pop-up | 24 StanceSelect (the stance wheel, a held button) | A | C | medium |
| Stance symbol, bottom right | 10 HeroStanceIcon | A | C: drop u 0.88-1.00, v 0.90-0.99 | medium (the name); its place is measured [snap] |
| Resolve pips | part of 6 HeroHealth, or 7 HeroStatus / 8 HeroStatusIconList [guess] | C: drop the rows above the bar (from the bottom 0.036-0.075 widths, u 0.03-0.50). If they are a screen of their own: A | B: the pips' node (found by its place, +0x120/+0x124) | high for C |
| Hit indicator | see 3.3 | | | |
| Detection meters over heads | the `AwarenessMarker` markers (world), not a screen [static: the type name] | keep them, in the world (section 4) | D (Expert, which costs the prompt text) | high that they leave the quad |

**Why the mod never needs these screens:** gadgets are taken from the body (`torso_gadgets.txt`), and
the mod picks the game's quick-fire tool itself. The stance is not touched by the mod at all: no code
reads or sets it (searched `src/` for stance reads and writes; only the crouch's "stance" and the
seal stance exist). So both wheels can only open by accident, from a held pad button the game sees.
The probe's line tells which.

**The root cause, as well as the hiding:** if the probe shows a wheel opening while the mod holds RB
(a gadget's throw) or RT (the horse mount uses RT, `direct: ... RT instead` [log]), shorten that
press or send the action another way. Hiding is the fallback, so a wheel that opens still never shows.
Per "fix at the root", do both.

### 3.3 Which "hit indicator"

The exe has three things the owner could mean [static, public]:

1. **Screen 11 `HitMarker`**: a HUD screen. Covered by A.
2. **`HitIndicatorMarker`**: a marker type, listed with `OffscreenMarker`, `AwarenessMarker`,
   `InvestigateMarker`, `SharpshooterTarget`; also `OFFSCREEN_DIRECTION_METER` and `IS_OFFSCREEN`.
   These are drawn in the world. They are in the UI image, so today they ride on the quad (1.2). With
   the health-only quad they leave the quad. **In a fight the eyes show no game UI at all** (the clean
   world), so they are gone in every fight. Out of a fight they are drawn in the world at their place.
3. **The Projectile Indicator** (`show_arrow_indicator`): marks over archers about to shoot, and at
   the side of the view for archers off screen. D's getter hook returning 0 turns it off, and the
   targeted cue replaces it.

All three are covered by the plan. The probe tells which one was seen: a `HitMarker SHOWN` line at the
hit, or none.

### 3.4 The probe (no build)

`game_menu.txt` in the game folder: `probe hud` (now it says `probe`). Then play about 3 minutes:
take a kunai and a bomb from the body, hold the right trigger a moment (Chi-Homura's hold), get hit in
a fight, get shot at by an archer, crouch near an unaware camp. Read:

- `game menu: screen 25 ToolSelect: SHOWN ...`, `screen 24 StanceSelect: SHOWN`, `screen 9
  HeroQuickFireIcon`, `screen 11 HitMarker`, `screen 13 InterestTarget`, `screen 18 ScareLevel`,
  with the time. Check them against `gadgets: RG took the kunai`, `gadgets: RB down for the throw`,
  `real hit` and `jin buffs: a hit on Jin` lines at the same time.
- The probe reads every 100 ms (`every 50` makes it 50 ms). The probe costs a few hundred reads each
  time. Turn it back to `probe` after the run.
- `hud.txt`'s `snapshot` is already on (a PNG every 10 s). The build could add `snapshot_now` on each
  `SHOWN` of a HUD screen, so the pixels of each pop-up are on disk. S, optional.

### 3.5 What stays

The health bar; the prompt line and the HUD's own prompts (STANDOFF, the heal and revive prompts:
the owner asked for them, bout 174); subtitles; the cards (level-up, new item, tutorials that wait for
a button); every menu, the map, loading, cutscenes and the death screen (the floating screen, not
touched); and the mod's own layers (item banner, Resolve pips banner, Ki and ability banners, alerts).

---

## 4. The HUD quad with only the health bar

### 4.1 Three kinds of UI pixel

Today a UI pixel is on the quad, or (out of a fight) in the eyes. The health-only mode needs three:

| Kind | Where it goes | Which |
|---|---|---|
| **Keep** | the quad | the health bar, the prompt line, the bottom prompts, subtitles, a card |
| **Drop** | nowhere (not the quad, **not the eyes either**) | the Resolve pips, the stance symbol and its arc, the tools' corner |
| **World** | the eyes out of a fight, as before (WorldUi); nothing in a fight | everything else: the meters over heads, interact prompts, objective markers |

"Drop" must also leave the eyes' pass (`hud.hlsl`'s eyes pass draws `1 - where`). Otherwise a
dropped pip comes back in the eyes at the lens rim. Also, the UI map (`MapUi`) that builds the
composite must count only kept pixels. Otherwise the composite keeps rows for the dropped corner.

### 4.2 The rectangles, in widths from the bottom

The game lays the HUD out by the image's width. The corners keep their 16:9 pixel size at the bottom
corners [snap; VR-UI-SINGLE-QUAD.md section 3]. So the rectangles are given as shares of the
**width**, measured **up from the bottom edge**. Then they hold for any eye shape, 16:9 flat as well
(2688 x 2880 here; at 2560 x 1440 flat the bar would be at rows 1363 to 1376 [calc, assuming the
fit-width layout holds there too]):

| Rect | u | from the bottom (widths) | Why the margins |
|---|---|---|---|
| keep: health | 0.03 - 0.45 | 0.015 - 0.036 | the bar gets longer with upgrades; under the pips' gap |
| drop: Resolve | 0.03 - 0.50 | 0.036 - 0.075 | up to 7 pips with upgrades, to the right |
| drop: stance and tools | 0.85 - 1.00 | 0.010 - 0.100 | the symbol, its arc and the tool icon |
| keep: prompt line | 0.25 - 0.75 | v 0.54 - 0.64 (of the height: it is centred) | "LOW HEALTH..." |
| keep: bottom prompts | 0.30 - 0.70 | v 0.83 - 0.90 | "STANDOFF" |
| keep: card | 0.14 - 0.86 | v 0.25 - 0.97 | only while a card is up (the existing card rule) |

A soft edge (the old `kPartFeather` 0.012) on keep rects, none on drop rects. These numbers are from
one session. The build should log the UI map with the rects drawn in, so the first run shows whether
each element falls inside its rect.

### 4.3 Size and place

- **A (recommended for the beta): the same quad, only its alpha changes.** Size, follow, tilt and
  composite are unchanged, so nothing jumps. On today's quad (the whole 0.93:1 image within 35 deg
  corners, 51 x 54.5 deg, tilt -3) the health bar sits about **17 deg left and 26 to 29 deg down**
  [calc, from u 0.17, v 0.975, before the composite cuts rows; with cuts it is a little higher],
  where it has been all day. The view's middle is now empty of game
  UI except the centred prompts and cards.
- **B (later, if the owner wants the bar nearer): a compact strip.** Once the map counts only kept
  pixels, the composite (HudSingle.h:31-43) leaves out the dropped rows, and the quad becomes about
  60 x 12 deg (the prompt rows plus the bar's rows). With `hud_tilt -12` the bar comes to about 17 deg
  left and 17 deg down: a glance. **The caveat:** the composite only ever grows ("a row once seen
  stays"). The first card makes it tall again for the rest of the session. B needs cards to grow it
  for as long as they last only. Not for Friday.
- No wrist panel (the owner rejected it). Health stays on the one quad.

---

## 5. Resolve, stance and tools without the game's icons

- **Resolve.** The mod already draws its own pips banner, "Resolve [##+-] 2.6" (`ResolveHud.h:15-24`;
  `kYawDeg` 20, `kPitchDeg` -26, on the item banner's strip, `InfiniteResolveGame.cpp:243-271`). Today
  it shows only while Mushin or Chi-Homura runs, and for 2 s after a change the mod makes. Change: show
  it for 2 s on **every** change of Resolve (the setter hook `+0x8FB680` already sees the game's own
  changes: kills, parries, heals), and while an action is refused for lack of it. Haptics (`xr/Haptics.h`):
  one soft tick in the off hand when a whole pip is gained, one when spent, the existing dry double tick
  when refused. S.
- **Stance.** Nothing to show today: the mod never changes the stance (3.2). If physical styles come
  (COMBAT-DESIGN.md section 3: "readable from the hands ... without a HUD icon"), the change is
  shown by the guard pose and a one-line banner on change ("Water stance"), plus one tick. No icon.
- **Tools.** The gadget meshes on the body show what is carried (TORSO-GADGETS.md). A count of 0 can
  have a one-line banner when the hand reaches for it ("Kunai: none"), plus the dry tick
  (`GadgetCounts.h`). S, optional.
- **Ki** keeps its banners, as now.

---

## 6. The peripheral cues

### 6.1 Where they are drawn, and why that is safe with FG and native stereo

They go into the **comfort vignette's pass**: `shaders/vignette.hlsl`, `render/Vignette.cpp`, drawn
at `HeadTracking.cpp:9850-9853` for each eye with that eye's frustum (`ShownFrustum`), over the world
and before the HUD's quads, on the headset's thread. This is the same place as the combat sting
(`xr/CombatFx.h`, `UpdateCombatSting` HeadTracking.cpp:4377-4431, `VignetteShape` :4434-4458) and next
to the cutscene skip ring (`DrawSkipRing` :7575, drawn at :9857).

- **After frame generation:** the pass runs on the headset's thread over whichever image the eye shows,
  real or made. It is fixed to the view, so it needs no hold (`render/FgOverlayHold.h:16-17`: "the
  comfort vignette is fixed to the view ... it does not move"). The cue's state is worked out once a
  headset frame, so it fades smoothly at the headset's rate even when the game runs at half that.
- **Native stereo:** each eye uses its own asymmetric frustum, so the ring is round in the view and
  the same in both eyes (the vignette's own rule). One shape for both eyes.
- **Under the HUD:** the quad is a layer above the projection, so a cue never covers the health bar.

### 6.2 The look

A ring between **30 deg** (fully clear inside) and **55 deg** (full strength outside), the sting's
own ring (`CombatFx.h` kInner/kOuter, which the owner has seen). On the ring, up to **four lobes**,
each centred on the direction of its source:
`lobe = smoothstep(cos(width), 1, dot(pixelDir, lobeDir)) * smoothstep(inner, outer, r)`.

| Cue | Colour (linear RGB) | Peak alpha | Width (half) | In | Hold | Out |
|---|---|---|---|---|---|---|
| **Seen** (an enemy's meter for you filling) | white (0.95, 0.95, 0.95) at a meter of 0.25 to yellow (1.0, 0.78, 0.15) at 1.0 | 0.12 + 0.28 x meter | 40 deg | follows the meter (150 ms to a new level) | while it fills, plus 300 ms | 800 ms |
| Spotted (the meter reaches 1) | yellow to red-orange, once | 0.5 | 40 deg | 60 ms | 120 ms | 300 ms; then that enemy's seen cue ends (he is in the fight) |
| **Targeted** (an attack on you starting) | red-orange (1.0, 0.33, 0.08) | 0.45 | 30 deg | 100 ms | while the attack lasts (its ring entry or hit window), 700 ms at most | 200 ms |
| Targeted by an arrow in flight | the same | 0.45 x (1 - eta / 1 s) | 25 deg | grows over the last second | until it lands or is deflected | 150 ms |
| **Hit** (blood) | dark red (0.30, 0.0, 0.0) to (0.55, 0.03, 0.02), patchy | 0.55 x strength | 45 deg | 60 ms | 150 ms | to 0 at 1000 ms |
| Low health (A/B only) | dark red, the outermost band (45 to 60 deg) | 0.15 to 0.3 under 30 % health | all round | slow beat, 1 Hz at most | | |

- **The blood:** the lobe times a cheap noise of its direction and radius (a sin-hash, two octaves,
  written out with no loops, as the mod's shader rule asks, `render/ShaderSet.h`), so it reads as
  splatter, not a smooth arc. A random seed per hit makes each one different. Its edge creeps about
  3 deg inward as it fades. **Strength** = clamp(4 x damage / max health, 0.35, 1) x (1 + 0.5 x (1 -
  health share)): stronger as the samurai gets lower.
- **Behind you:** the lobe points the shorter way to turn (6.4). A source straight behind gives two
  half-strength lobes, low left and low right, so "behind" never reads as "above".
- **More than four sources:** merge any within 25 deg (the stronger's colour and the larger amount),
  then keep the strongest by priority: hit, then targeted, then seen.
- **Comfort:** nothing inside 30 deg; never full-screen; no flicker faster than 2 Hz (the targeted
  pulse is one rise and fall, not a strobe); alpha at most 0.55. The cues are fixed to the view, like
  the comfort vignette and the sting, and they slide round the rim as the head turns toward the source.
  That slide is the information. They are not world-locked (that would put them at the rim only when
  you look away). No haptics are added: the owner's call, as for the sting. The hit already has its
  thud, and the sneak tell already buzzes once at 0.25 (SNEAK.md "The tell").
- The game's own **full-screen red flash** on a hit stays as it is (it is in the game's image). If the
  owner finds it too much next to the blood, removing it is a separate research item (which pass draws
  it). Not for Friday.

### 6.3 The data, all of it already read by the mod

| Cue | Source | Where (file:line) | Thread | Note |
|---|---|---|---|---|
| Seen | Each update of an enemy's **awareness meter of the samurai**: hook at `+0x9541DA` / `+0x959461`, rbx the record (target `+0x70`, meter `+0xA8`), rdi + 8 the onlooker | `SneakNotice.cpp:22-28`, `:54-58`, `OnRate` `:136-194` (the sneak tell already takes who and the meter: `:185-193`) | the AI's | Fires only **while the meter fills** (a drain returns at `:155`), so the fade is the cue's own. The hook is installed by the feature table whatever `sneak.txt` says (`:364-366`): keep it that way |
| Seen: where | the onlooker's feet `+0x180` (plus 150 cm for the head) | `SneakNotice.cpp:58`, `:120-122` | camera | |
| Targeted (melee) | **The samurai's queue of incoming attacks**: melee component `+0x9C8`, ring `+0x18B0` first, `+0x18B4` count, 12 of 0x30 from `+0x18B8` (person first; `+0x2C` = 0x7FFFFFFF while he waits his turn) | `DebugTools.cpp:38-42`, `:301-310`; `NearFoes` `:772-794` (`attacking` = in the ring and not waiting; dx, dy from Jin) | any (guarded reads) | The earliest sign of an attack the mod has. The lead time to the hit is not measured yet: `probe` logs it |
| Targeted (melee, later) | an enemy weapon's **hit window opens** (`+0x87C470`) | `RealHit.cpp:303-312` -> `BlockHit.cpp:2017` WindowChanged, `TakeWindows` `:798-850` (owner and distance) | game | Later than the ring, exact. **Not** the parry grade: `parry grade: ... graded` comes in the same millisecond as the hit [log: 09:05:50.978, 13:20:35.415], so it is no warning |
| Targeted (arrows) | arrows in flight toward the samurai, with their place and time to land (`eta`) | `ArrowDeflect.cpp:434-520` (`Follow`, `arrow.landAt` `:501`) | camera | Only while `arrow_deflect.txt` is on (the default). An archer **drawing** (before the shot) is not read: the game's Projectile Indicator knows it (`show_arrow_indicator`), so the RE gap is known. Post-beta |
| Hit | **a hit on the samurai**: the damage function's hook, target = hero, attacker at hit `+0x48`, damage `+0x94` | `HitLog.cpp:243-306` (the haptics' thud, `xr::DamageTaken` at `HeadTracking.cpp:11171`) | game | The damage step can run every image for about 0.5 s with the same amount (`jin buffs: a hit on Jin: health damage 50.0 -> 46.1` 20 times from 09:05:50.978 to :51.523; the same at 13:20:35 in `.9.log` [log]): one hit, or damage over time. So the **trigger is the health dropping**, and the hook gives only the attacker and the amount |
| Hit: health | health `+0x1974`, max `+0x1970` | `DebugTools.cpp:36`; `realhit::JinState` (`JinState.h`) | camera | low health share |
| In play | the sting's `gameplay` flag; no cues in menus, the map or cutscenes | `HeadTracking.cpp:4377` | headset | |

### 6.4 The direction

On the **camera thread**, in `ProjectOverlays` (`CameraProbe.cpp:22791`), each image already has the
camera it is drawn with (rows forward, left, up, position; native stereo's second eye gets its own).
That camera is the head at that image. For each source: `d = source - camera position`;
`x = dot(d, -left)`, `y = dot(d, up)`, `z = dot(d, forward)` (head frame, x right). The lobe's
direction is `normalize(x, y)` (the way to turn). For a source behind (`z < 0`): `y *= 0.3` and
`|x| >= 0.3 |z|` (pushed to the side), and when `|x| < 0.1 |z|`, two lobes. The results ride with the
image in `capture::RenderedView` (a new `cues` field, a few floats each). The headset thread reads the
shown image's set. Made frames reuse the newer image's set: the cues are soft and 30 ms late at
most.

### 6.5 What gets built

- `src/xr/PeripheralCues.h` (pure; `tests/peripheral_cues_selftest.cpp`): the file's words, the
  timings above, the merge and priority, the behind rule, the strength formula, the colour ramp.
- `src/game/ThreatCues*.cpp`: a 16-slot table of sources (who, kind, amount, tick) filled from the
  AI and game threads with atomics only (seen from `OnRate`, hits from `HitLog`, the attacker of the
  last hit), resolved to directions on the camera thread with the ring and the arrows.
- `shaders/vignette.hlsl`: four lobes, written out, plus the noise. The root constants go from 16 to
  48 (4 lobes x 8: direction, width, amount, colour, kind). The root signature allows 64.
  `render/Vignette.h` `kConstants`.
- `comfort::Shape` gains the lobes; `VignetteShape()` adds them after the sting.
- The switch: `peripheral_cues.txt` (on by default) and `no_peripheral_cues.txt`. Both go into
  `ShippedDefaults.h`, the launcher (player-facing: "Edge cues: seen, targeted, hit") and
  `tools/uninstall.ps1`.

### 6.6 The log

- At start: `cues: peripheral_cues.txt ON: seen, targeted, hit (ring 30-55 deg, strength 1.00); low
  health off; the meter hook 2 of 2, the ring found, arrows followed`.
- On each start of a cue: `cues: SEEN by 2AF5... at 64 deg right, 12 deg below, 18.4 m (meter
  0.31)`; `cues: TARGETED by ... at 140 deg left (in the ring, waiting no)`; `cues: ARROW at 35 deg
  left, 0.62 s to land`; `cues: HIT from 120 deg left by ... (health 150 -> 103 of 200, blood
  strength 0.82)`.
- Every 10 s while any ran: counts by kind, the most lobes at once, merges, and with `probe` each
  attacker's ring-to-window and window-to-hit times.

### 6.7 The detection indicator, once the seen glow exists

Keep the game's meters over heads for the beta. Out of a fight, with the health-only quad, they are
in the world over the right head again, and they tell **which** enemy is noticing. The glow tells
**that** someone is, and from where, even behind you. SNEAK.md found that sneaking without the meters
felt like "detected as if not crouching". After the owner has played with both: `hud_style minimal`
(the getter hook) removes them, together with the prompt text. A cleaner removal of the meters alone
needs RE of `AwarenessMarker` (post-beta, L).

### 6.8 Built (2026-12-16, `feat/peripheral-cues`)

- **Pure logic:** `src/xr/PeripheralCues.h` (the words, the timings of 6.2, the behind rule, the
  hit from the health's drop, the merge and priority, the shape for the shader, and the shader on
  the CPU), tested by `tests/peripheral_cues_selftest.cpp`, which also draws the real shader on the
  software device and compares it pixel by pixel.
- **Sources:** `src/game/ThreatCues.cpp`: atomics filled by `SneakNotice.cpp` OnRate (seen),
  `RealHit.cpp` OnWindow (an enemy's hit window, allies left out), `HitLog.cpp` OnDamage (the
  attacker of a hit with damage), `ArrowDeflect.cpp` Follow (arrows); the samurai's ring of
  attacks, his health and every place are read on the headset's thread with guarded reads.
- **Direction:** worked out on the headset's thread from the camera of the image the headset shows
  (`capture::RenderedView::camera`), not in `ProjectOverlays`: the same camera, one set of lobes
  for both eyes, nothing added to the camera thread.
- **Drawn:** `shaders/vignette.hlsl` (60 root constants of the 64 allowed), `HeadTracking.cpp`
  `UpdatePeripheralCues` (once a poll) and `VignetteShape`.
- **Changes from 6.2:** the low-health beat ships on (`low 0` takes it out): the game's own
  low-health vignette is drawn in its UI pass, which the eyes leave out in a fight
  (`render/HudTint.h`), so in a fight there is none. A targeted pulse from the same enemy waits
  500 ms after the last one (2 Hz at most). A hit with no attacker read bleeds on both sides. The
  blood gets wider (not stronger than 0.55) at low health.
- **Switch:** `peripheral_cues.txt`, shipped empty (every kind, full strength), in the launcher's
  list; `no_peripheral_cues.txt` takes them all out. Both in `tools/uninstall.ps1`.
- **Previews:** `docs/peripheral-cues/` (`all_cues.png` and one PNG each), drawn by
  `peripheral_cues_selftest.exe --write-previews docs/peripheral-cues`.

---

## 7. Risks

| Risk | Where | What to do |
|---|---|---|
| Hiding a wheel while its button is held: it reopens every frame (a fade's flicker), or the game's time slow-down stays | 3.1 A | fix the held button at the root; the 10 s count line says how often it reopens; Hide is the game's own close (`+0x6AFE26`) |
| The probe shows the pop-up is not one of the guessed screens | 3.2 | C (the rectangles) covers any corner; B (a node) for a part of a screen |
| Rectangles from one session; other headsets; upgrades | 4.2 | widths from the bottom (fit-width); generous margins; the map with the rects drawn, logged in the first run |
| A dropped rect leaks into the eyes at the lens rim | 4.1 | "drop" leaves the eyes' pass too; the map counts only kept pixels |
| Seen glows from far enemies, all the time near a camp | 6.3 | only meters over 0.15, within 35 m, and the meter must be rising |
| The awareness hook goes if the sneak feature is ever taken out of the table | 6.3 | today it is always installed (`SneakNotice.cpp:364-366`); the cues' build logs "the meter hook 2 of 2" at start |
| The ring's lead time is too short to be a warning | 6.3 | `probe` measures it; then the hit window is the backup; the cue still says where |
| Red at the edge is strong in VR (motion and colour) | 6.2 | alpha at most 0.55, nothing inside 30 deg, one pulse per attack; `strength` word |
| The game's red flash and our blood at once feel like too much | 6.2 | A/B `hit 0`; the flash's removal as research later |
| The HUD style hook changes nothing until a HUD refresh | 2.3 | install at start, before the title; the log says whether the native was called |

---

## 8. The build tasks, in order

| # | Task | Effort | Needs |
|---|---|---|---|
| 1 | **The probe run**: `game_menu.txt` `probe hud`, 3 minutes as in 3.4; read the `screen N ... SHOWN` lines | S (an hour with the reading) | a headset run (the orchestrator starts it) |
| 2 | **`hud_hide.txt`**: HideReticle's pattern made general. A list of screen names hidden on every image in play (default after #1: `StanceSelect ToolSelect HeroStanceIcon HeroQuickFireIcon QuickFire HitMarker`, adjusted by #1). A line on each first hide, and every 10 s the counts. Pure parse plus selftest; the root cause of any held button | M, about 4 h | #1 for the list (it can ship with the guessed list) |
| 3 | **`game_hud.txt health`**: keep and drop rects for the single quad (4.1, 4.2), the eyes' pass without the drops, the map counting kept pixels, the rects drawn in the logged map. Default `health` | M, 4 to 6 h | none |
| 4 | **The peripheral cues** (6) | L, 1.5 to 2 days | none; #3 first so the test sees both |
| 5 | **Resolve pips on every change, plus ticks** (5) | S, 2 to 3 h | none |
| 6 | **`hud_style.txt`** (the getter hooks): `minimal` and `arrow_indicator 0`. Ship with `arrow_indicator 0` once #4's arrows are in, and without `minimal` | S, about 2 h | #4 for the arrow default |

Snowball: #2, #3, #5 and #6 are independent and can run in parallel. #4 is the long one. Test them
together.

---

## 9. A/B words

| File | Words | A / B |
|---|---|---|
| `game_hud.txt` | `health` (new, the default) / `on` / `minimal` / `off` | the health-only quad vs the whole UI image |
| `hud_hide.txt` | a list of screen names / `none` | the game's pop-ups and corner icons hidden at the source, or not |
| `peripheral_cues.txt` | `seen 0`, `targeted 0`, `hit 0` (each kind alone), `low 0` (our low-health beat, shipped; 6.8), `strength 0.5` (0 to 1), `inner 30`, `outer 55`, `probe` (log only, nothing drawn) | each cue on its own, its strength, the ring |
| `no_peripheral_cues.txt` | present / absent | all cues |
| `hud_style.txt` | `minimal` (the game's Expert HUD, the save untouched), `arrow_indicator 0` | the game's own detection meters and arrow warnings, or ours |
| `vr_ui.txt` | `hud_tilt -12` with `hud_compose auto` | option B's strip, later |

---

## 10. Headset test (after #2 to #5)

1. Start from the launcher, ride or walk to a camp, crouch in sight of a guard, take a kunai from the
   forearm and a bomb from the chest, fight, take a hit from the front and from behind, let an archer
   shoot at you, get low on health.
2. The HUD shows only the health bar (and "LOW HEALTH! PRESS (+) TO HEAL." when low); no pips, no
   stance symbol, no pop-up when a gadget is taken.
3. A white-to-yellow glow on the side the guard is; a red-orange pulse from an attacker's side as
   they swing; blood from the side of each hit, fading in about a second; a pulse toward an incoming
   arrow.
4. Log: `hud hide: ToolSelect (25) hidden` and the 10 s counts; `hud: game_hud.txt health: ...`;
   `cues: SEEN ...`, `cues: TARGETED ...`, `cues: HIT from ... deg ...`, `cues: ARROW ...`;
   `resolve hud: ...` banner lines on a kill or a heal.

---

## 11. Sources

Public (facts only; clean room: no other mod's code or assets were read):

- Game Rant, on the "Expert" HUD (removes the button-prompt text, the stagger bar, the low-health icon
  and the detection indicator; no full no-HUD option):
  https://gamerant.com/ghost-of-tsushima-2-no-hud-mode-good-expert/
- Push Square, all accessibility options (Projectile Indicator: a mark over archers about to shoot,
  and at the side of the screen for off-screen archers; Enhanced Combat Cues):
  https://www.pushsquare.com/guides/ghost-of-tsushima-all-accessibility-options
- Sportskeeda, PC settings ("HUD Style: Expert", "HUD Widescreen Scale"), as cited in
  `build/housekeeping/captures/UI-DISABLE-RESEARCH.md`:
  https://sportskeeda.com/gaming-tech/ghost-tsushima-pc-settings-need-change-playing
- Nexus Mods page descriptions only (evidence that the game has no built-in full HUD toggle; no code
  read): https://nexusmods.com/ghostoftsushima/mods/9

The game itself: its exe's strings and code (read-only copy; option names, the HUD style's enum and
getter, the marker type names), its registry keys, the mod's own logs and HUD snapshots.

Earlier research this builds on: `build/housekeeping/captures/UI-DISABLE-RESEARCH.md` (2026-12-11),
`docs/VR-UI-SINGLE-QUAD.md`, `docs/GAME-MENU.md`, `docs/UI-AUDIT.md`, `docs/COMBAT-ENTRY-FX.md`,
`docs/SNEAK.md`, `docs/FLOATING-UI.md` ("Jin hurt").

---

## 12. Built (feat/hud-health-only, 2026-12-16; not headset-tested)

- **Step 2, `hud_hide.txt`** (`game/HudHide.h`, `game/HudHideGame.cpp`): with no file, StanceSelect
  (24), ToolSelect (25), HeroStanceIcon (10), HeroQuickFireIcon (9), QuickFire (4) and HitMarker (11)
  are closed with the game's Hide on every image they are shown (the game's thread, CutsceneSkipGame
  NoteImage). Names or numbers in the file replace the list (`defaults` adds it back), `none` hides
  nothing, `off` also lifts the limits below. Each opening is logged with the screen's name and the
  mod's pad at that moment (`hud hide: StanceSelect (24) OPENED by the game: hidden ...; the mod's
  pad: RT down 320 ms ...`), and every 10 s the counts: the first headset run says which screen each
  pop-up is (3.4's probe, without the probe).
  **The root:** the player's own right trigger reached the game as RT whenever nothing took it (the
  sword's trigger: Chi-Homura's 0.5 s hold), and the mod holds RT 250 ms to mount and RB 90 ms for a
  throw. `PadInjectGame.cpp Submit` now lets the game see the mod's RT and RB held at most `hold_rt` /
  `hold_rb` ms (150 each): the press lands, the hold that opens the stance wheel (RT) or the tool wheel
  (RB) is let up until the mod lets go. Not while LT is down (the bow draws with RT) or a game menu is
  up. Logged: `hud hide: the mod's RT held 150 ms: let up for the game ...`.
- **Step 3, `game_hud.txt health`** (the default; `xr/HudHealth.h`, `shaders/hud.hlsl`): 4.2's
  rectangles, the bottom ones in widths up from the bottom edge. Kept: the bar (u 0.03-0.45, 0.015 to
  0.036), the subtitles and bottom prompts (u 0.30-0.70, 0.030 to 0.190; the subtitles' place is a
  guess), the prompt line (u 0.25-0.75, v 0.54-0.64). Dropped from every pass, the eyes too: the
  pips (u 0.03-0.30, 0.036 to 0.075) and the corner (u 0.85-1.00, 0.010 to 0.100). The rest goes to
  the eyes out of a fight. Cards are not kept on the quad: the ones that wait for the player are on
  the floating screen (`flat_ui.txt`), the others in the eyes out of a fight. The composite keeps only
  the keep rectangles' rows from the first frame (on the eye's 0.93:1 image: 0.36 of its height), the
  map's readings count only kept pixels (the HUD's presence, the linger), and the plan keeps the whole
  image's width and its bottom edge (`HudSingle.h keepBottom`): the bar stays where it was, about 30
  deg down, the quad shrinks to a strip above it (option B without its caveat: nothing grows back).
  Logged every 30 s: `hud: game_hud.txt health's rectangles on the UI's map ...` with the rectangles
  drawn in ('X' UI in a dropped one, '#' kept, ':' the eyes').
- **Step 5** (`game/ResolveHud.h`, `InfiniteResolveGame.cpp SyncHud`): the Resolve readout on every
  change (the game's own too), and "Resolve [----] 0.4: not enough to heal" with the dry double tick when
  the gourd is pressed at the mouth with under one; a soft tick in the left hand for each whole pip
  gained or spent. With Ki on it waits while Ki's readout has the strip.
- **Step 6, `hud_style.txt`** (`game/HudStyle.h`, `HudStyleGame.cpp`): the getters +0x98C620 and
  +0x98B0A0 hooked the first time a word asks (`minimal`, `standard`, `arrow_indicator 0|1`); no file:
  no hook. The native reads of the arrow byte (+0x693698, +0x6A509F) are not changed. Ship
  `arrow_indicator 0` once the edge cues are in.

## 13. The area's name and the pick-ups, lower and further in (fix/territory-banner, 2026-12-16; not headset-tested)

The owner, in the headset: "The UI that shows when you enter enemy territory, that says 'Mongol
Territory' for example, needs to move down a third of the draw screen - it's too high and cut off"
(about 13:00), and "The top-right UI is too top-right: it needs to be lowered and moved to the left
by a factor of three - just that element" (about 14:45).

- **Why they are cut.** Out of a fight the eyes get the game's UI pixels 1:1 where the game drew them
  (`xr/WorldUi.h`). The 2688 x 2880 image reaches 44 deg up (tan 0.966 of 2.394: the eye line is row
  v 0.40), and the lenses round its corners off.
- **Where they are.** The pick-ups ("26x Supplies" and its ring) [snap: six snapshots in a row,
  14:36:20 to 14:37:10]: the text u 0.74-0.85, the ring u 0.87-0.97, v 0.30-0.40; the UI map at 14:31:16
  has u 0.69-1.00, v 0.28-0.39. That is 30 to 53 deg right, 6 to 9 deg up for the text. Nothing else of
  the game's HUD was at the top right in the snapshots kept (14:34 to 15:10, 180 of them). The area's
  name was not in any of them (they come every 10 s and the name shows for a few). It was measured on 16:9 at u 0.39-0.61, v 0.22-0.27
  (`HudLayout.h PopupPart`). The game lays its HUD out by the width from the edges, so at 0.93:1 it is
  about v 0.12-0.14 [calc]: 32 to 35 deg up, at the lenses' top rim.
- **What was built** (`xr/HudMoves.h`, `shaders/hud.hlsl` moveOut/moveA/moveB, `HudLayer.cpp
  RecordEyes`). The eyes' own draw leaves each rectangle out where the game drew it. A draw of its own
  then shows the rectangle again, with the eyes' viewport narrowed to its new place (whole pixels, the
  same size) and `src` set to the rectangle. So it has the same pixels and the same mask, only placed
  elsewhere. This runs only where the eyes show them: the single quad in `health` mode, or the eyes
  with the whole image. It follows native stereo's and frame generation's moved viewport. It adds
  about 16% to the eyes' UI pass, out of a fight only. Anything else inside a rectangle moves with it,
  such as a marker in the world passing through. That is why the rectangles stay tight.
  - The top band: u 0.27-0.73, v 0.00-0.20 (the quest tracker at the top left ends at u 0.26 and
    stays). `top_band_down` (0.33 with no word) puts it 0.33 of the view lower, at v 0.33-0.53. The name
    comes to 6 to 9 deg under the eye line, above the prompt line's rectangle (v 0.54).
  - The pick-ups: u 0.62-1.00, v 0.25-0.43. `top_right_in` (3 with no word) brings the rectangle's
    middle three times nearer the view's middle: the image's middle column and the eye line's row
    (from the headset's tangents; Quest 3's v 0.40 until known). It comes down and in together. The
    ring goes from 46 deg right of the middle to 30. The text goes from 6 to 9 deg over the eye line to
    0 to 3. **Read differently from the brief:** "three times the distance from the top-right corner"
    does not fit this element. It is 0.15 widths in from the right edge but 0.35 heights down from
    the top, so three times that is past the image's bottom. The image's middle (v 0.5) as the target
    was rejected too: it puts "26x Supplies" on the moved name's rows (both can be up at once). With
    the eye line they stay apart (hud_moves_selftest).
  - `top_band_rect u0 v0 u1 v1` and `top_right_rect u0 v0 u1 v1` set the rectangles without a build,
    for when the log below shows an element outside its own.
- **The log.** At load and on each change: `game hud: in the eyes out of a fight (game_hud.txt
  top_band_down 0.33, top_right_in 3.0): the top band (...) 0.33 of the view lower, to v 0.33-0.53; the
  pick-ups at the right (...) 3.0 times nearer the view's middle (...)`. Once the headset is known:
  `game hud: the headset's eye line at v 0.403 ...`. Every 10 s while the eyes draw the game's UI: `hud:
  the eyes' game UI in the last 10 s: N draws, N with the top band moved, N with the pick-ups moved, 0
  not moved`. Every 30 s, with the UI map: `hud: the moved rectangles on the UI's map: the top band (...)
  UI in L of C cells (u .. v ..), spill S of R cells round it; ...`. A spill above 0 while the name or a
  pick-up is up means the element crosses its rectangle's edge, and the rectangle words fix it.

## 14. Tight cutouts, titles never cut, titles smaller and lower (fix/hud-cutouts, 2026-12-18; not headset-tested)

The owner: "The elements on the UI need tight cutouts because there is artifacts bleeding through. Some
titles also get cut off and all titles should be 'Further' away or smaller and lower."

- **The bleeding** [snap: `hud_092402_686_0199_swap.png`, 09:24:02, the linger's held image]: the quad
  showed "LOW HEALTH! PRESS (+) TO HEAL." with the grass behind it from u 0.44 to 0.72, and the bar's
  whole rectangle red with the world. The low-health look (redder, darker, greyer) is drawn by the UI pass,
  so every pixel of a keep rectangle changed, and the mask (any change past its threshold) kept the world.
  - The rectangles fit their elements (`xr/HudHealth.h`): the bar u 0.08-0.45, 0.020 to 0.035 widths up
    (measured red at u 0.095-0.251, 0.024-0.031 in `hud_092312_688_0194_ui.png`); the prompt line u
    0.27-0.73, v 0.55-0.63 (its text u 0.34-0.69). The subtitles' rectangle is still the 16:9 guess.
  - Inside them only the element's own pixels (`HudHealth.h GateShare`, `shaders/hud.hlsl` quadCut, the
    single quad's pass only): the text's rectangles keep a pixel where the UI's own colour at the least
    alpha that explains the change is light in every channel (`cut_ink`, 0.6): white text and its
    anti-aliased edges stay, a greyer, redder or darker world goes (one channel moves down, so its own
    colour has a channel near 0). The bar is red, so its rectangle keeps a pixel where the UI covers it at
    least `cut_bar` (0.4): its opaque red is about 0.7-0.9, the red look 0.25-0.4. 0 turns either off.
- **Titles cut off**: the top band (u 0.04-0.96, v 0.155-0.25) crossed the quest tracker. The UI's map
  at 09:30 has the tracker at u 0.00-0.47, v 0.00-0.17, and the band lit at u 0.03-0.44 v 0.17-0.25
  ("spill 30 of 70 cells"): its lower lines went down with the band, its upper lines stayed at the lenses'
  rim. The band is now the whole top quarter (u 0-1, v 0-0.25: the tracker, the area's name, the titles at
  the top, "Saving..."), moved as one piece. A place's name's rectangle starts at u 0.25 (was 0.39), so
  a name longer than the four measured is not cut. Every 30 s with the UI's map: `hud: a title may not fit
  its rectangle: ...` when UI lies just outside a moved rectangle, with the sides.
- **Smaller and lower**: in the eyes a title is part of each eye's own image, the same pixel in both:
  it is already at infinity, so "further" cannot be had there. Every moved title is drawn at `title_scale`
  (0.75) of its size about its new middle, and lower: `top_band_down` 0.29 puts the area's name 11.5 to 14
  deg under the eye line (was 5 to 9), the tracker from 44-29 deg up to 11 deg up-6 deg down, 0.125 in
  from the left; a place's name (`region_to 0.45 0.50`) on the area name's rows. The mod's own banners
  (`vr_ui.txt banner_distance`) go from 1.1 m to 1.6 m, at the same angle (they are angles at any
  distance), behind the HUD's 1.4 m.
- Words (`game_hud.txt`, read live): `title_scale`, `top_band_down`, `region_to`, `top_band_rect`,
  `cut_ink`, `cut_bar`; `vr_ui.txt banner_distance`. Logged at load and on each change: `game hud: in
  the eyes out of a fight (... title_scale 0.75): ...`, `game hud: a place's name ... drawn at ...`,
  `game hud: the quad's tight cutouts (game_hud.txt cut_ink 0.60, cut_bar 0.40; 0: none): ...`.
