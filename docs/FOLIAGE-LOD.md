# Foliage layers: the grass system's distances in the headset (`foliage.txt`)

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
| `blend <s>` | 3 | 0 to 30 | the ramp's length; 0 is a step |
| `battle <x>` | `steady_render.txt`'s grass cap (2) | 1 to 4 | the foliage layers' cap in a big battle |
| `align on/off` | on | | the shader's ranges in line with the CPU's |
| `centre on/off` | on | | both eyes' ring from the pair's centre |
| `off` | | | the game's own distances (no align, no centring) |

The launcher's Picture page has it as a choice: layered and aligned (no file), detailed grass only
as before (`flowers 1`, `align off`, `centre off`, `blend 0`), and the game's own (`off`).

## Logs

- `foliage: no foliage.txt (the defaults); grass 4.00, flowers 4.00, ...` when the file changes.
- `foliage: layer grass scale 4.00 -> 2.00 over 3.0 s (a big battle)` for each layer's change.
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
4. Still a band: `flowers 6`, `far 1.5` (more tiles: the counts are in the log), `align off` (the
   ring edge should come back), `centre off`.

## Known limits

- The second range's meaning is suspected, not read (the shader is not decompiled).
- `bushes` past `s`'s clamp of 2 cannot be fully taken out of the grass rules.
- The shadows ramp in 100 ms steps (about 30 for a 3 s blend).
- The cost of `flowers` and `far` above the defaults is not measured yet; the tile counts are
  logged for that.
