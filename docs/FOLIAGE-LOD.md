# Foliage layers: the grass system's distances in the headset (`foliage.txt`)

> **Status (2026-12-10):** ✅ confirmed in the headset (README: grass and flowers aligned for VR, blends over 3 s). The "not tested" note below is from 2026-12-07. Riding: [RIDE-POPIN.md](RIDE-POPIN.md).

Built 2026-12-07 after bout 227 ("the flower fields ... popping up and also a graphical artifact
in the distance"). **Not tested in the headset yet.** Research, the marks and the frames:
`build/housekeeping/captures/FOLIAGE-LOD-RESEARCH-2026-12-07.md`.

Code: `src/game/FoliageLayers.h` (the pure rules, `tests/foliage_layers_selftest.cpp`), and in
`src/game/CameraProbe.cpp` the hooks `OnGrassTiles`, `OnGrassDraw`, `FoliageBlend` (in the
environment blend, SteadyRender.h), `FoliageLatch` and `FoliageEye` (in the pose hook), and the
control thread's `foliage.txt` block and `FoliageProbe`.

## Why

The game's grass has four distances, made to agree at a 51.6 degree vertical FOV [static, build
v1053.9.1110.1020]:

| Distance | Where | Nominal | Rule |
|---|---|---|---|
| Detail ring (15-point to 7-point blades, a whole tile at once) | tile pass `+0x798903`, `xmm13` | 12.5 m | CPU: times the view's LOD scale `s` |
| Morph ramp (near blades into the simple shape) | draw pass `+0x79A162`, `xmm14`/`xmm13` | 10 to 12.5 m | shader: divided by `tanV * 2.0702` |
| Second range (not scaled by the mod before; flower heads are the suspect) | draw pass, `xmm12`/`xmm11` | 5 to 25 m | shader: divided by `tanV * 2.0702` |
| Far end (tiles no longer drawn) | tile pass `+0x798A06` | 210 m | CPU: times `s` |

`s` is `View+0x688` (clamped 0..2): the LOD quality's row, a FOV term (`0.9/x` past 1.1x the
reference FOV), and `LOD_ADJUST` (environment id 4), which world volumes blend as Jin moves; it
is also every mesh's LOD. In flat play `tanV * 2.0702` and `s` are both about 1. In the headset
(tanV about 1.43) the shader's ranges end at about a third of their distance while `s` follows
the FOV term, and the mod's 4x moved only two of the four. The field shows bands whose edges pop
as tiles switch while Jin runs. The steady governor's battle cap also snapped the grass and the
shadows in one frame.

## What it does

- Every layer has its own scale, in one file. The shader's ranges are **aligned** (multiplied by
  `tanV * 2.0702 * s`) so each ends at the same true distance as the CPU rule it goes with.
- Every change ramps over `blend` seconds (smoothstep), the shadows' too (in the control
  thread's 100 ms steps). A big battle's cap comes at once and is lifted 5 s after the battle.
- The ramps run on **the view's pace** (`MaskClock`): `blend` is the length while the head turns
  fast (120 deg/s or more), `still` (20 s) while the view holds still (30 deg/s or less), linear
  between; a cut (the view jumps 3 m or 45 degrees in one pair) finishes a change at once, and
  with no view (menus, the map) the ramps run in real time. Riding is not turning: the ring moves
  at most about 1.5 cm a frame with the view still. Bout 229 (below) is why.
- `edge` (default 1) ends the morph at a share of the ring, for the test of the view-depth guess
  (below).
- The scales are latched once per stereo pair (the left eye's pose), so both eyes of a pair get
  the same ones. The tile pass measures the ring from the pair's centre instead of each eye, once
  the camera it reads is found to be the eye the mod posed (within 0.5 cm; otherwise untouched).

## `foliage.txt`

Words, in any order (`#` starts a comment). No file: the defaults.

| Word | Default | Range | What |
|---|---|---|---|
| `grass <x>` | `grass_detail.txt`'s number, else 4 | 1 to 4 | the detail ring and its morph ramp |
| `flowers <x>` | the grass's | 1 to 8 | the second shader range |
| `far <x>` | 1 | 0.5 to 3 | the far end, and the terrain's grass sheen fade (`TERRAIN_GRASS_SPEC_FADE_*`) with it |
| `bushes <x>` | 1 | 0.5 to 3 | `LOD_ADJUST`: every mesh's LOD; the grass layers take it back out |
| `blend <s>` | 3 | 0 to 30 | the ramp's length while the head turns; 0 is a step |
| `still <s>` | 20 | 0 to 120 | the ramp's length while the view holds still; 0 (or not over `blend`): no masking |
| `edge <x>` | 1 | 0.4 to 1 | where the morph ends, as a share of the ring (1: at the ring) |
| `battle <x>` | `steady_render.txt`'s grass cap (3; files from before say 2) | 1 to 4 | the foliage layers' cap in a big battle; 4 caps only the shadows |
| `align on/off` | on | | the shader's ranges in line with the CPU's |
| `centre on/off` | on | | both eyes' ring from the pair's centre |
| `off` | | | the game's own distances (no align, no centring) |
| `ride ...`, `ride_far`, `ride_bushes`, `ride_shadows`, `ride_speed`, `probe` | | | riding: the distances further on a moving horse, and the ride probe ([RIDE-POPIN.md](RIDE-POPIN.md)) |

The launcher's Picture page has it as a choice: layered and aligned (no file), detailed grass only
as before (`flowers 1`, `align off`, `centre off`, `blend 0`), and the game's own (`off`).

## Logs

- `foliage: no foliage.txt (the defaults); grass 4.00, flowers 4.00, ...` when the file changes.
- `foliage: layer grass scale 4.00 -> 3.00 over 3.0 s of the view's pace (a big battle)` for each
  layer's change (3 s while turning, up to `still` s with the view still).
- `foliage: pace: the view turns N deg/s; the ramps' clock ran at X of real time since the last
  probe; N cuts; moving: grass 4.00->3.00 ...` after each probe line.
- At an L3 press while riding (`miss mark N: ... not a mark; the foliage probe logs now`), the
  probe and pace lines come at once, marked `(at an L3 mark while riding)`.
- `grass: scale 4.00 -> 2.00 (hooks 1), and N tile and N draw calls (N tiles) since the last
  change`.
- `foliage: probe: view fov ..., tanV ..., LOD scales ..., LOD_ADJUST ...; the game's: ring, morph
  end, second range end, far end; with the layers: ...; N tiles a call; eyes centred N, not N`
  at most every 5 s when something moved by 2%, and once a minute. With stereo off (mono) every
  call counts as "not" (there is no pair to centre).
- `grass: hooked; the shader's factor 2.070157 as known` at start (else align stays off).

## Headset A/B

1. `foliage.txt` with the line `off`: run through a flower field; note the bands and the pops.
2. No `foliage.txt` (the defaults): run the same way. Compare. The probe's lines give the
   distances in metres.
3. Enter and leave a fight: `foliage: layer grass scale 4.00 -> 2.00 over 3.0 s` when it starts,
   back 5 s after it ends; the field and the shadows should change gradually.
4. Bout 229's ride again, into the story battle, with no `foliage.txt` and `steady_render.txt`
   `1 3` (or `battle 3`): the cap should not be seen (`foliage: pace` lines: the clock's share
   and `moving:`). Press L3 at any pop: the probe now logs the foliage state at that moment.
5. Pops at the sides of the view while riding: `edge 0.6`; gone means the shader measures view
   depth (then a better rule: push the ring out at the sides instead).
6. Still a band: `flowers 6`, `far 1.5` (more tiles: the counts are in the log), `align off` (the
   ring edge should come back), `centre off`.

## Bout 229 (2026-12-07, v0.1.430): the battle cap seen, and riding

The owner rode through a flower field and pressed L3 at each glitch: 17:29:31, 38.49, 38.70,
38.89, 39.07, 39.27, 39.46, 39.61, 39.79, 40.93, 41.16, 41.37, 41.54.

- **The cap (certain to be seen):** at 17:29:38.96 the horde's big battle (38.68) capped grass and
  flowers 4 -> 2 and shadows 2 -> 1 over 3 s: the ring went from 35.2 to 17.6 m and the second
  range's end from 70 to 35 m, up to 9 and 18 m/s at the smoothstep's middle, in plain sight; and
  the shadow distance 400 -> 200 m refits every cascade in 30 steps. Nine marks (39.07 to 41.54) fall in the ramp.
  Fixed by the view's pace (above) and a gentler cap (3: the ring moves 9 m, not 18).
- **Before the cap (17:29:31, 38.49, 38.70, 38.89):** no foliage value moved (the probe logs any
  2% change; none from 17:29:17 to 39.47: s 0.703, tanV 1.428, LOD_ADJUST 1.00). The horse was at
  about 4.7 m/s, and L3 while riding is also the gallop (the game's FOV 0.850 -> 0.930 at 31.4,
  speed to 9.7 m/s): the speed-up follows the press, it did not cause it. What did change just
  before: the game's own people. 30.84 an `OnRoad` pool ran and the pawns went 23 -> 19 (four
  gone at once); 37.98, 38.00, 38.31 (and 38.51) `SPAWN`s 132 to 145 m away (just inside the
  grass's far end, 148 m); then the story battle's people, 25 -> 39 pawns by 41.5, with the mod's
  enemy pools spawning every 0.5 s (`enemies: pool ... next in 0.5 s, not 4.7`). So the marks
  before the cap are most likely **people appearing and vanishing at the edge of the world at
  130-150 m** [log, not seen: no recording of bout 229]. Not the grass system; the next marks
  log the foliage state at once to tell them apart.
- **A grass suspect left (a guess, not read):** the tile switch measures distance, the morph
  ramp the shader's `z`. If `z` is view depth, a blade 54 degrees to the side (the headset's
  outer half FOV, tanH 1.376) is at 0.59 of its distance in depth, so it is still detailed when
  its tile switches at the ring, and pops at the sides of the view while riding. `edge 0.6` ends
  the morph at 0.6 of the ring, which hides that switch whichever it is, at the cost of detail
  between 21 and 35 m. The headset A/B decides.

## Known limits

- The second range's meaning is suspected, not read (the shader is not decompiled).
- `bushes` past `s`'s clamp of 2 cannot be fully taken out of the grass rules.
- The shadows ramp in 100 ms steps (about 30 for a 3 s blend; with the view still, about 200
  smaller ones).
- The pace follows the head, not the eyes: a change made while the head turns is hard to see
  because the whole view moves, but the ring is all around Jin.
- The cost of `flowers` and `far` above the defaults is not measured yet; the tile counts are
  logged for that.
