# Legends' world look in the overworld (research, 2026-12-08)

> **Status (2026-12-15):** shipped on; seen in the headset 2026-12-15; the softer "red sun" look (below) untested (README: a red tone near Oni-held camps, `legends_world.txt`).

**The owner (2026-12-08):** "Research how we can manipulate the overworld and start to merge some
of the Legends maps, or some of the Legends effects that are in those maps, into the main game.
Like, can we make places red, with the same tone Legends has? Things like that."

The beta direction is a new story, Oni in every camp, fortress systems ("overrun Tsushima",
docs/BIG-CRUNCH-0.2.md, docs/FORTRESS.md) and a more physical world. This page covers the
**world**: sky, fog, light, colour, ambient effects. The **enemies'** looks (masks, glow, aura)
are research/legends-looks (docs/LEGENDS-LOOKS.md on that branch) and are not repeated here.

Branch `research/legends-world` from `test/rolling-19`. Static work: pefile on the installed
`GhostOfTsushima.exe` (v1053.9.1110.1020) and the extracted package copies in `C:\Apps\_tools`
(read only). Nothing in the game folder was written. Clean room: the exe and data as the mod
already reads them, the repo, and public facts (cited). Tags: **[static]** read in code or data,
**[live]** seen in the game's logs, **[guess]** inferred.

## Short answer

Yes, and the cheapest good way is **the game's own post-process**, not a filter of ours. The
game blends 353 environment parameters every frame from the environment volumes round the
camera, and the mod **already writes into that blended set** at a proven hook (steady render,
the foliage layers and Mushin's storm all do). Among the 353 are the whole grading chain:
`WHITE_BALANCE` ("turns white into this color"), `OVERLAY_COLOR` / `OVERLAY_OPACITY`,
`DESATURATION`, `CONTRAST_LOW/HIGH/GREY_POINT`, the vignette, bloom, exposure, the sun's and the
fog's colours, the cloud cover. Written there, a red Legends-like tone comes out of the game's own
renderer: in both eyes, before the HUD (the UI has its own `DESATURATION_UI`), with the game's own
fog depth, and gone the frame we stop writing (the blend writes the set afresh each time, nothing
to restore). Tying the weight to the distance to an Oni-held camp (the fortress readings we
already make) gives "red where the Oni hold, normal where liberated".

Loading Legends' maps themselves into the overworld is not practical (section 3, option d). Most
Legends maps **are** the story's island; what makes them look different is data the Legends
missions carry, and the levers that data drives are the same parameters we can write.

## 1. How Legends' look is produced

### 1.1 The maps

- Public facts: Legends was announced on the PlayStation Blog in August 2020 as a co-op mode
  "inspired by Japanese mythology", with fantastical locations and enemies from folk tales
  ([Gematsu](https://www.gematsu.com/2020/08/ghost-of-tsushima-legends-online-co-op-multiplayer-mode-update-coming-this-fall),
  [GameSpot](https://gamespot.com/articles/ghost-of-tsushima-getting-legends-co-op-multiplaye/1100-6481016/)).
  The raid, *The Tale of Iyo* (October 30, 2020), is three chapters that take the players "into
  Iyo's realm" ([GamesRadar](https://www.gamesradar.com/first-ghost-of-tsushima-legends-raid-tale-of-iyo-opens-october-30),
  [GameSpot](https://www.gamespot.com/articles/ghost-of-tsushima-legends-raid-starts-today/1100-6483639/)).
- In the data [static, earlier research, docs/LEGENDS-ENEMIES.md and
  `captures/LEGENDS-ENEMIES-RESEARCH-2026-12-07.md`]: there is **no Legends-only archive**.
  Legends missions are **missions on the story's worlds `tsu` and `iki`**; only the raid is a
  world of its own (`raid_a`, `game_missions_raid_a.sprig`). Each Legends mission is a package
  `m_lm_*.sprig` (34 of them: survival 01..06, teamfight 01..04, trials_*, raid_a_01..03,
  menu, soul_link, ...), holding its rosters, scripts, set dressing and data, and loaded only
  with that mission. Single player already loads all 34 missions' **task trees** (live, 14,207
  tasks); only their packages are missing in story.
- So "the Legends maps" are mostly the island we already play on, re-dressed and re-lit by the
  mission package; the raid's realm is a separate world.

### 1.2 The atmosphere: what the engine has

The exe's environment parameter table [static, names at `+0x181E2D0`, the exe's notes at
`+0x181EE00`, one `const char*` each, same order]: 353 parameters, blended by `+0x61B5A0` into
owner+0x110 (0x20 bytes each: value at +0, number at +0x10, type at +0x14; types Float 0,
Vector 1, Oid 2, Bool 3, Rgb 4, Int 5; SteadyRender.h). Those that make a "look":

| Group | Parameters (number) | The exe's note, where it has one |
|---|---|---|
| Grade | `WHITE_BALANCE` (283) | "Applies a white balance chromatic adaptation transform that turns white into this color." |
| | `OVERLAY_COLOR` (44), `OVERLAY_OPACITY` (45) | (a colour laid over the image) |
| | `OVERLAY_COLOR_KUROSAWA` (294), `OVERLAY_OPACITY_KUROSAWA` (295) | Kurosawa mode's own overlay |
| | `DESATURATION` (37), `DESATURATION_UI` (296) | the world's and the UI's apart |
| | `CONTRAST_LOW/HIGH/GREY_POINT` (41..43), `CONTRAST_SCALE` (299) | "Scale on contrast low/high; Photo Mode only" |
| | `HDR_TONEMAP_*` (91..94, 191), `FILM_GRAIN` (57) | |
| | `VIGNETTE_SCALE_X/Y`, `VIGNETTE_WIDTH` (38..40) | |
| | `HALLUCINATION_STRENGTH/SPEED/DESATURATION/TURBIDITY/EDGE_TURBIDITY` (58..62) | the poison/hallucination screen effect |
| Light | `EXPOSURE`, `MID_GREY` (0, 1), `SKY_EXPOSURE_BIAS` (208) | |
| | `SUN_COLOR` (200) | "Color of solar radiation (in space). Affects sky, volfog, clouds, and directional light." |
| | `SUN_LIGHT_COLOR` (123), `MOON_LIGHT_COLOR` (119) | "Use with caution -- this doesn't affect the sky, volfog, or clouds." |
| | `SCALE_DIRECTIONAL_LIGHT_BRIGHTNESS`, `AMBIENT_LIGHT_BRIGHTNESS`, `SKY_BRIGHTNESS` (6..8), `SUN_BRIGHTNESS` (83, lux) | |
| | `RIM_LIGHT_RGB_1/2` (99, 100), `SUN_FLARE_TINT` (154) | |
| Fog | `VOLFOG_SCATTERING` (9) | "-10 means no haze at all; 0 very light haze; 10 relatively heavy haze." |
| | `VOLFOG_ALBEDO` (14, "Mie albedo"), `VOLFOG_RAYLEIGH_COLOR` (21), `VOLFOG_MIE_STRENGTH` (24), `VOLFOG_BRIGHTNESS` (158) | |
| | `VOLFOG_HEIGHT_Z/FADE/ABOVE/BELOW`, `VOLFOG_EXP_HEIGHT_*` (15..20) | height fog |
| Sky | `CLOUD_DENSITY` (244, "full coverage around 0.62"), `CLOUD_SHADOW_COLOR` (262), `CLOUD_BRIGHTNESS` (157), the cloud break (249..255) | |
| Bloom | `BLOOM_SCALE`, `BLOOM_THRESHOLD`, `BLOOM_MAX` (31..36, 274) | |
| Particles | `PARTICLE_WEATHER_COLOR` (293) | "Used by particle systems to add more variety to weather states" |

There is **no LUT parameter** among them (no Oid that names a grading texture). The exe has
`ldr_env_only_lut` and `hdr_env_only_lut` shader names [static], so a LUT stage exists inside
the renderer, but it is not driven through this set. Legends' tone is therefore most likely made
with these parameters (white balance, overlay, contrast, fog colour, sun colour) set by the
mission's environment volumes [guess, medium]: the same knobs we can turn.

### 1.3 Weather and time of day

- The weather maker (`CWeatherMaker`, `[+0x34D7A80]`) has only **8 kinds**: Clear, Fog,
  Fog_Heavy, SunBreak, Overcast, Precipitation, Precipitation_Heavy, Thunder (the exe's table at
  `+0x17BCD30`; Sunshine.h). **No "blood moon" or Legends weather kind exists.** The Legends
  packages all carry the hash of `weather` (all 34 `m_lm_*`, and core_common) [static, short
  name, medium]: very likely each mission picks one of these 8 kinds plus its volumes.
- Other weather components in the exe [static, names only]: `CWeatherPocket` /
  `WEATHER_POCKET_DATA` (a local weather area), `CWeatherOverride`, `CDisableWeather`,
  `CWeatherRequestThunk`. A weather pocket is the natural engine feature for "this area has its
  own weather"; how it is placed is not decoded.
- Time of day: one static state at `+0x14AD970` (MushinNight.h, Sunshine.h). The sun's override
  (state+0/+4) moves only the sun (visual), proven live by Mushin's night.

### 1.4 Effects in the Legends data

Hash matches of candidate names (the game's hash `h = h*101 + c`) against the packages
[static; names of 9+ letters trusted, shorter ones not]:

| Name | Where |
|---|---|
| `legends_red` | core_common (always loaded), 6+ records next to the float 1.0: a named colour or material parameter [static, medium; what reads it unknown] |
| `embers_01` | core_common; m_lm_raid_a_02/03, trials_boss, trials_obelisk |
| `mist_01` | m_lm_raid_a_01/01_nm/02/03 and others (12 packages) |
| `fog_large` | m_lm_boats, invisible_enemies, teamfight_03 |
| `falling_ash`, `smoke_column`, `fire_large`, `fire_small`, `campfire`, `brazier`, `leaves_red`, `fireflies` | core_common |
| `fx_legends_*` (vampsword, drain, smoke_heal, poison...) | core_common (EffectCatalogue.h; Chi-Homura) |

What kind of resource each name is (psys, prefab, material) is not known from the hash alone;
the game's prefab tables say it at run time (`psyslookup::IsPsys`, kind 0x3C8).

## 2. What the mod already controls

| Lever | Where | What it can do for this | Status |
|---|---|---|---|
| **The blended environment set** | `CameraProbe.cpp OnSteadyBlend` (hook `+0x61B8DB`, right after the copy); SteadyRender.h | Write any of the 353 each frame; the game's value comes back by itself | **Proven live** (steady render pins, foliage LOD, Mushin's storm writes CLOUD_*, DESATURATION, WETNESS, brightness) |
| **The weather maker** | Sunshine.h / SunshineGame.cpp, MushinStorm.h | Ask one of the 8 kinds at a priority (Clear 50, Thunder 100) and take it back | Proven live (Mushin's thunder, sunshine Clear) |
| **The clock and the sun** | Sunshine.h (`hour`, `hours`, `sun`), MushinNight.h | Hold an hour (dusk is the reddest real light), or move only the sun | Proven live |
| **Our per-eye pass** | `xr/HeadTracking.cpp` blit, `render/Upscale*` (RCAS sharpen), `render/TitleGrade.cpp` + `shaders/title_grade.hlsl` | A grade of our own on the game's image per eye; the title's **Legends red** grade (TitleBackground.h: black, deep red, Legends red, warm white along the luma) already exists. The game's depth is available (`render/MainDepth.h`, game_depth.txt) for distance fog | Title grade built (off by default); depth proven for gadget meshes |
| **Psys lookup** | `PsysLookupGame.cpp`, EffectCatalogue.h | Find a psys by name hash in an object's prefab table and instance it on that object (TRIGGER_PSYS path, `+0x747E30`). The holder bug is fixed: a row's second word is a holder whose first word is the resource (EffectCatalogue.h RowResource) | Built for Chi-Homura and grass touch |
| **Smoke at a point** | SmokeAtPoint.h | The game's smoke bomb made and set off at any world matrix | Built [static]; Kage-Kubi |
| **Fortresses and occupation** | Fortress.h / FortressGame.cpp (fortress.txt), Occupation.h (crunch_occupy.txt) | Once a second: every fortress-kind location within `radius`, its **position** and **OCCUPIED_STATE**, its garrison and alarm; re-occupation | Built; probe logs live |

Note: `MushinWind.h`'s `TriggerAt` (+0x5B5C70) uses the library at `+0x20B6818`, which the
effect-catalogue research showed is the **sound** registry, not particles. A visible effect at a
bare world point (no owner object) has no proven path yet; on an object it has (Chi-Homura).

## 3. The options, ranked

| Rank | Option | How | Feasibility | Risk |
|---|---|---|---|---|
| **1** | **(a)+(e) The game's grade, weighted by Oni-held camps** | In `OnSteadyBlend`, blend `WHITE_BALANCE`, `OVERLAY_COLOR/OPACITY`, `DESATURATION`, `CONTRAST_*`, `VOLFOG_SCATTERING/ALBEDO/RAYLEIGH_COLOR`, `SUN_COLOR`, `CLOUD_DENSITY` toward a "Legends" preset by a weight `w` = how close Jin is to the nearest occupied fortress (Fortress.h readings: position, `occupied == 1`) | **High**: the hook and the write pattern are proven (Mushin's storm: `Look{id, op, value}` and a weight); only the entries' types and normal values need the probe | **Low**: nothing persists, one frame without writing is the game's own look; the HUD is untouched; cutscenes can be skipped as steady render does |
| 2 | (b) Weather + clock | Ask Fog or Overcast (priority between the game's 2 and Mushin's 100) near Oni camps; optionally `sun` toward dusk | High (proven levers) | Low; but the weather is world-wide (one request for the whole island), so it fades in and out as Jin comes near, not as a place. Good as a companion to 1 |
| 3 | (a') Our own per-eye grade | `title_grade.hlsl`'s ramp (or a blended tint) in the eye blit, weighted the same way; depth-based red fog with MainDepth | Medium: the pipeline exists; needs the weight plumbed to the present thread and a softer, blended version of the ramp | Medium: out of a fight the game's UI is in the eyes' image (WorldUiShare), so our pass tints the HUD too; the window/recordings show the ungraded image; extra GPU per eye |
| 4 | (c) Legends ambient effects at camps | Embers, mist, smoke columns: find the psys in a camp object's prefab table (a garrison member, a brazier or banner prop) with PsysLookup and instance it there; or the smoke bomb at the camp's centre for a burst | Medium-low: needs a probe to learn which of `embers_01`, `mist_01`, `falling_ash`, `smoke_column` are psys **and** resident in some story object's table; a free-standing point effect has no path yet | Medium: instances must be stopped and counted (Chi-Homura's keep/stop logic) |
| 5 | (e') Per-area weather pockets | Use the engine's `CWeatherPocket` so a camp has its own weather | Low until decoded | Unknown |
| 6 | (d) Load Legends map chunks | Load an `m_lm_*` package (or `raid_a`) into the story session | **Not practical**: the packages are missions on the same world, so their dressing and volumes come with their scripts, rosters and Legends-mode logic (the mode byte `+0x1D865F8`, Legends sound package, Legends menu scripts). Loading one means a warp with a mission path (the title-scene probe showed the warp's states) **and** the Legends mission running on top of story; the raid is a different world (a warp away, not a merge). We would get their environment volumes only by running their mission | High: streaming cost, scripts and saves (task requests are saved), crashes. Better: read a Legends mission's values once (probe in a Legends match is not possible in single player) or match the look by eye |

So the plan: **1 first**, then 2 to thicken the air, then 4 for life (embers, ash) once the
probe names a resident effect. 3 only if a parameter we need is not in the set.

## 4. The first prototype: a Legends red near Oni-held camps

**What it does:** within `near` metres of an occupied fortress the world is in the Legends tone,
fading out to the game's own look by `far` metres; liberated camps are normal. Nothing else
changes.

**Built now (this branch), read only:** `legends_world.txt` with `probe [s]` logs the look's 43
parameters (names checked against the exe's table first), their **types** and **values**, every
`s` seconds (3 by default), on the game's thread after Mushin's storm's writes:

```
legends_world: on; probe on (every 3000 ms)
legends_world: probe 1.1: EXPOSURE=... ; MID_GREY=... ; ... OVERLAY_COLOR=(r g b a) rgb; ...
legends_world: probe 1.2: ...
```

Files: `src/game/LegendsWorld.h` (pure: the parameter list, the file's words, the entry's text),
`src/game/LegendsWorldGame.{h,cpp}` (the game's side), the call in `CameraProbe.cpp
OnSteadyBlend` and the file read beside sunshine.txt; `tests/legends_world_selftest.cpp`.
The launcher lists it as a dev switch and the uninstaller removes it.

**Next (the prototype proper, after the probe):** `legends_world.txt` words `red [0..1]`,
`near <m>`, `far <m>`, `fog [0..1]`, `weather fog|overcast|off`, `everywhere` (for the first
look, ignoring the camps). The look as a list of `{param, op, value}` like Mushin's storm
(MushinStorm.h `Look`), so it is tested offline and tuned from the file. A first preset to
start from, to be checked against the probe's normal values:

| Parameter | Legends preset (start) | Why |
|---|---|---|
| `WHITE_BALANCE` | (1.0, 0.55, 0.45) | white turns warm red: the whole image shifts, highlights stay bright |
| `OVERLAY_COLOR` / `OVERLAY_OPACITY` | (0.55, 0.04, 0.03) / 0.15 | the red wash in the shadows |
| `DESATURATION` | at least 0.35 | Legends' drained greens |
| `CONTRAST_LOW` / `CONTRAST_HIGH` | toward deeper blacks | the black-and-red split |
| `VOLFOG_SCATTERING` | +3 over the game's | red haze in the distance |
| `VOLFOG_ALBEDO` / `VOLFOG_RAYLEIGH_COLOR` | toward red | the haze itself red |
| `SUN_COLOR` | (1.0, 0.45, 0.30) | a low red sun that lights fog, clouds and ground together |
| `CLOUD_DENSITY` | at least 0.35 | a heavier sky (the storm uses up to 0.62) |

The weight: `w = smoothstep(far, near, distance to the nearest fortress with occupied == 1)`,
eased over ~2 s so walking in feels like entering it; 0 in cutscenes, menus and Mushin's storm
(the storm writes the same entries; it wins). Needs the fortress readings without fortress.txt
(a small shared "nearest occupied fortress" from FortressGame, or `legends_world.txt` reads
them itself through the same code).

### Owner steps (probe)

1. Put `legends_world.txt` in the game folder with one line: `probe`. (Leave `sunshine.txt` as
   it is; a daytime hour is fine.)
2. Start the game from the launcher, load the save, stand in the open for 10 s, then near a
   Mongol camp for 10 s, then at dusk or night if you can (or set `sunshine.txt` to `hour 19`
   for a minute).
3. If Kurosawa mode is in the settings, turn it on for 10 s and off again (it shows which
   overlay entries the game itself uses).
4. Quit. Nothing to report by hand: I read the `legends_world: probe` lines in the log. They
   give each entry's type (Float, Vector or Rgb) and its normal values, which the prototype's
   preset is written against.

### The prototype, built (feat/legends-red)

`legends_world.txt` words: `red` (or `red on`; `red off`; `red 0.6` = on at strength 0.6),
`near <m>` (80), `far <m>` (250), `strength <0..1>` (1; 0.7 since 2026-12-09), `saturation <0..1>` (0.75 since 2026-12-15), `ease <s>` (2), `everywhere` (ignore the
camps), `set <PARAM> <v> [g b]` (any of the probe's 43 names; a colour takes three values or one
for all three; replaces the preset's entry), `set <PARAM> off` (drop it from the preset), `probe`
as before (it now logs the game's values **before** the red is written).

The preset (LegendsWorld.h `kRedPreset`), set against the probe's neutral values from the owner's
session (2026-12-08 19:34; in the open world WHITE_BALANCE (0.787 0.903 1.0), VOLFOG_SCATTERING
6, CONTRAST_LOW 1.12, CLOUD_DENSITY 0, SUN_COLOR (1 0.949 0.934), RAYLEIGH (0.403 0.633 1.0),
overlay and desaturation 0):

| Parameter | Op | Value |
|---|---|---|
| WHITE_BALANCE | to | (1.0 0.55 0.45) (the game's own is cool, so set, not scaled) |
| OVERLAY_COLOR / OVERLAY_OPACITY | to / at least | (0.55 0.04 0.03) / 0.15 |
| DESATURATION | at least | 0.35 |
| CONTRAST_LOW | times | 1.10 (1.12 -> 1.23) |
| VOLFOG_SCATTERING | plus | 2 (6 -> 8; the game's is already hazy) |
| VOLFOG_ALBEDO | times | (1.0 0.60 0.50) |
| VOLFOG_RAYLEIGH_COLOR | to | (1.0 0.40 0.30) |
| SUN_COLOR | times | (1.0 0.47 0.32) (= (1 0.45 0.30) at noon) |
| CLOUD_DENSITY | at least | 0.35 |

The weight: the nearest map location of the fortress kinds (Town, Farmstead, Roadblock, Warcamp,
Castle) with OCCUPIED_STATE 1, read once a second through the same location reader as fortress.txt
(no fortress.txt needed); full within `near`, smoothstep to none at `far`, eased at 1 per `ease`.
None in a menu or a load (eased), none in a cutscene (at once), none while Mushin's storm writes
(eased; the storm wins). Log: `legends_world: red <w> (target ..; camp; nearest occupied camp
<kind> <m> m; n of 10 written)` once a second while above 0, and `red: 0 (<why>)` when it ends.

Owner test: `legends_world.txt` with `red` and `everywhere` for a first look anywhere; then only
`red` and ride to and from a Mongol-held camp.

### Since 2026-12-09: the red follows the live Oni (shipped on)

The owner: "Instead of everywhere, place it when we run into Oni enemies, and at Mongol camps
that have Oni", "lighten the red by 30%", and "When Oni are defeated, the red should shoot down to
0". The mod ships `legends_world.txt` as `red` + `strength 0.7`. The weight above (an occupied
camp) is replaced: it comes from the nearest **live Oni** (the spawn system's Oni members, or any
person of an Oni archetype near Jin), full within `near` or when an Oni is ahead of the head (a
45-degree cone up to `far`), or from an occupied camp with a live Oni within `camp` metres (120).
When the last Oni near is down it falls to 0 in `fall` seconds (0.5) and comes back over `ease`
(2). `strength` defaults to 0.7. `everywhere` and `camps` (any occupied camp) stay as test words.

The world look gate (`WorldLook.h`, 2026-12-09, after the intro's cutscene went white): the red
drops at once in a prologue mission, while the spirit start runs, on the title, in any cutscene
and in a load, and comes back 1 s after the gate opens. `sunshine.txt` acts as off there too and
gives the game its own clock and weather back.

### Since 2026-12-15: the sun turns red (softer, shipped `saturation 0.75`)

The owner, in the headset: "Awesome", but "We need to make the red slightly less saturated and
vibrant so it mixes with the environment more instead of looking like an overlay. It's the sun
turning red and shining red." The first look was mostly a grade over the image: WHITE_BALANCE set
to (1 0.55 0.45) ("turns white into this color": every surface turned red alike), an
OVERLAY_COLOR red wash at 0.15, DESATURATION 0.35 and a contrast push. All of that is gone or
milder; the red now comes from the light the game itself renders:

| Parameter | Op | Value (preset, before `saturation`) | Why |
|---|---|---|---|
| SUN_COLOR | times | (1.10 0.62 0.42) | the sun turns blood-orange red; lights sky, fog, clouds and the ground; its luminance stays near the game's |
| VOLFOG_RAYLEIGH_COLOR | to | (1.0 0.50 0.32) | the air scatters red, not blue |
| VOLFOG_ALBEDO | times | (1.0 0.70 0.55) | the haze lit red |
| VOLFOG_SCATTERING | plus | 1.5 | enough haze to carry the light |
| WHITE_BALANCE | to | (1.0 0.80 0.66) | a warm sunset grade, not a red one |
| DESATURATION | at least | 0.15 | the greens a little drained |
| CLOUD_DENSITY | at least | 0.20 | some sky; the sun shines through |
| OVERLAY_COLOR / OPACITY, CONTRAST_LOW | (dropped) | | no flat wash, the scene's own contrast |

`saturation <0..1>` (new word, shipped 0.75) pulls each preset colour toward its own grey of the
same luminance (Rec. 709 luma), so the red softens without darkening the scene; `set` overrides
are taken as given. `strength` (0.7), the Oni weight, the fade in, the fall when the last Oni is
down and the world-look gate are unchanged. Kanashibari's Shura realm (`kShuraLook`,
Kanashibari.h) shares only the writer (ApplyOne), not the preset, and keeps its own deeper,
deliberately unnatural red.

### What to check in the prototype's first test (later)

- Is the red visible and even in both eyes; is the HUD free of it; does the fog read as red in
  the distance.
- Does it fade in and out smoothly walking to and from an occupied camp; is a liberated camp
  normal again.
- Mushin's storm over it: the storm's sky wins, then the red returns.

## Code

- `src/game/LegendsWorld.h`, `src/game/LegendsWorldGame.h`, `src/game/LegendsWorldGame.cpp`
- `src/game/CameraProbe.cpp` (the call in `OnSteadyBlend`; the file read beside sunshine.txt)
- `tests/legends_world_selftest.cpp`; `CMakeLists.txt`
- `src/launcher/LauncherCore.h` (dev switch list), `tools/uninstall.ps1`
