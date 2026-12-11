# Steady render

> **Status (2026-12-10):** Built and on by default (`steady_render.txt`). No separate headset confirmation is recorded.

`steady_render.txt` (on in the launcher's tested settings; `no_steady_render.txt` turns it off):

1. While a cutscene is shown **in Jin's eyes**, the game's cutscene quality boost is
   held at the gameplay values. On the floating screen (the theater, the game's own camera),
   the boost is allowed.
2. In a **big story battle** (the intro horde's "big battle", `MoreEnemies.h`
   `HordeBigBattle()`), the mod's own distance boosts are capped: sun shadows at 1x (the
   game's own) and detailed grass at 3x (2x before bout 229: the shrink was seen). The file's
   text is the two caps, `1 3`, each 1 to 4. The change ramps at the view's pace
   ([FOLIAGE-LOD.md](FOLIAGE-LOD.md)).

Code: `src/game/SteadyRender.h` (the pure decisions, `tests/steady_render_selftest.cpp`),
the hook and the control-thread part in `src/game/CameraProbe.cpp` (`OnSteadyBlend`, and
the block before `grass_detail.txt`).

Status: built and selftested; **not headset-tested**.

## What the cutscene quality switch is

Short answer: the game's cutscenes ("polycuts", Sucker Punch's word) bring their own
**environment volumes**, and some of the volumes' values raise the quality. There is no
single "cinematic" flag; the cinematic flags at `+0x82C240` (HandsOff, Letterbox, HideHud
...) have no quality bit.

The evidence [static, 1110.1020]:

- A table of 353 environment values: names at `+0x181E2D0` (`EXPOSURE` first), notes at
  `+0x181EE00`, types at `+0x1261B30` (float, Vector, OID, bool, Rgb, int), defaults at
  `+0x181F9F0` (24 bytes each). Their notes name polycuts: `LOD_ADJUST_ACTORS` is "LOD
  multiplier for polycut actors"; `TERRAIN_POM_QUALITY` "Controls how many samples POM on the
  terrain does. 0 is the expected value during gameplay"; `LOD_DISTANCE_MIN_IN_SHADOW_MAP`
  "Does not apply during polycuts"; and the wind and cloud values "In polycuts, ...".
- The quality ones: `DOF_HIGH_QUALITY` (320, a different DOF for a big bokeh),
  `TERRAIN_POM_QUALITY` (290), `FUR_SHELL_COUNT_MAX` (291, default 16),
  `TERRAIN_CLOSEUP_MODE` (292), `LOD_ADJUST_ACTORS` (297) and `LOD_ADJUST_LIGHTS` (298).
- `+0x61B5A0(owner)` blends the volumes in the owner's list (`+8`, count at `+0x108`) into a
  set on its stack, one 0x20-byte entry per value (`+0x61A6F0` and `+0xAFF5F0` fill the
  defaults; the value at `+0`, its number at `+0x10`, its type at `+0x14`), and then copies
  the set to **`owner + 0x110 + number * 0x20`** (the loop at `+0x61B8B0`).
- The **shading change** the owner saw has the same root: the cutscene's volumes (exposure,
  rim lights, fog ...) and the strings `POLYCUT_LIGHTING_RIG` / `CPolycutLightingRig` (each
  cutscene's own lights). The volumes are blended for the game's camera, so a shot whose
  camera is far from Jin changes the light around him too. The recording of bout 164 shows
  it at about 18 s into the opening (the shot moved 29 m away from Jin's head and the scene
  went darker and bluer while the view stayed in his eyes).

Confidence:

- That the cutscene boost is these environment values: **medium-high** (the notes say so;
  which ones a given cutscene raises is not seen live yet: the new log line below says).
- That the hook's place and the set's layout are right: **high** (read from the code; the
  hook checks its seven bytes, and every set it touches must have the right number at
  `+0x10` in six spots across it, and each pinned entry its own number and type).
- That forcing the values saves frames: **unmeasured**. DOF high quality and POM samples
  cost GPU time in close shots; the LOD multipliers' direction is not known (they are set
  to 1, the gameplay value, either way).
- The cutscene lighting rigs (actual lights) are not touched.

## What it changes

`OnSteadyBlend` is a mid hook at `+0x61B8DB` (`cmp byte ptr [rdi+0x1CC], 0`, right after
the copy; `rdi` is the owner). Each blend:

- In play, nothing is written (no cutscene volume is there to undo). The first owner's set
  is kept as "the last set in play", for the log.
- In a cutscene **in Jin's eyes** (`g_povRunActive` and `CutscenePovActive()`), these are
  written (`kPins`): `DOF_HIGH_QUALITY` off, `TERRAIN_POM_QUALITY` at most 0,
  `TERRAIN_CLOSEUP_MODE` off, `FUR_SHELL_COUNT_MAX` at most 16, `LOD_ADJUST_ACTORS` 1,
  `LOD_ADJUST_LIGHTS` 1 (the exe's defaults).
- In a cutscene on the screen: nothing; the game's boost.
- Separately, and whether or not steady render is on: in Jin's eyes `DOF_RADIUS` is held at 0
  (`kEyePins`; `cutscene_dof.txt` keeps the game's), and the eye view's near plane is the
  mod's (`ViewNear.h`). See [CUTSCENE-FLICKER.md](CUTSCENE-FLICKER.md).
- Left alone on purpose: `LOD_ADJUST` (world volumes use it in play), `LOD_IGNORE_PC`
  ("to ensure that all expected assets are on screen in missions").

The view's switches between his eyes and the screen still change the quality at that moment
(the owner's rule: the boost only where the game's own camera is shown).

Big battles: the control thread caps the scales it reads from `shadow_distance.txt` and
`grass_detail.txt` while `enemies::HordeBigBattle()` (needs `intro_horde.txt`; it stays
true through the battle's cutscenes, until the fight is quiet for long or the horde is off).
Each change is logged by the shadow and grass lines as before. Since 2026-12-07 the caps ramp
over `foliage.txt`'s blend (3 s) and are lifted 5 s after the battle ([FOLIAGE-LOD.md](FOLIAGE-LOD.md));
`foliage.txt`'s `battle <x>` overrides the grass cap.

### The log

- `steady: hooked (the volumes' blend)` at start, or `NOT hooked (other bytes)`.
- `steady: ON (hook 1); big battle caps: shadows 1.00, grass 2.00`.
- `steady: the cutscene's volumes change N of 353 values from play: NAME ...` (once a second
  at most, when N changes): what a cutscene changes against the last set seen in play,
  **before** the pins. This is the list to choose from if the lighting should be held too.
- `steady: gameplay quality in Jin's eyes: F of B blends forced, W values written in all,
  S not as expected; lately: NAME ...` (every 5 s at most, when something was written).
- `steady: a big battle: the shadow and grass distances capped` / `no big battle`.

## The opening's jittering ceiling (bout 164, about 20:34:37 to 20:34:43)

What the log and the recording show, not fixed here:

- At 17 to 18 s into the opening cutscene (20:34:37), the game's shot cut from 7 m to 29 m
  away from Jin's head; the view stayed in his eyes (the owner's `cutscene_pov.txt` allows
  shots up to 40 m). At that moment the game posed four extra views at `+0x642CF0`
  (`camlock: site ret=+0x642CF0`, the loop that poses extra views), the game's frame rate
  fell from 105 to 82 and 63 presents a second, and 8 of 65 images had no pose for Jin's
  arms. The light changed with the shot (above).
- At 21 to 22 s (20:34:41, the owner's L3 mark 2 at 20:34:41.5) the game moved Jin and the
  scene **34 m** in one go (eye (-151675, -272127) to (-155021, -272965)); the cut was snapped
  (`CutscenePov.h` treats a jump over 60 cm in one image as a cut). So "the game moving
  everything around" is real: the polycut places its actors anew for the next shot.
- The "ceiling" is the storm sky over the beach. Its jitter is most likely the game's
  temporal passes (clouds and TAA are reprojected with the game's own camera, which is the
  far shot camera, not Jin's eyes) seeing a big camera change; the mod's eye anchor and POV
  only follow his head (shake 26 to 68 cm/s, under the 150 cm/s limit). This is a
  hypothesis: no frame-level camera log exists for those seconds.
- What would settle it: a recording with `eye_tag.txt` (one eye; the window alternates the
  eyes, so a raw recording always looks jittery) of the first 25 s, and a lower `distance`
  in `cutscene_pov.txt` (the default 12 m would have put the 29 m shot on the screen). With
  steady render on, the new `steady: the cutscene's volumes change` line shows which of the
  game's values change at that cut.

## Next

- Headset: the intro's opening with `steady_render.txt` and without it, same spots; compare
  `xr: loop frame` and the look of close dialogue shots (the 94 to 110 s dialogue fell to
  26 to 38 ms per XR frame in bout 164).
- If the shading should be one shading too: hold the lighting values the new log line names
  at their last play values while in his eyes (a second list next to `kPins`).
