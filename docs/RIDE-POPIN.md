# Pop-in on horseback (`foliage.txt`'s ride words)

> **Status (2026-12-10):** 🟡 built, being tested (README: a riding tune for pop-in).

The owner, in the headset on 2026-12-10, testing test/combined-2026-12-10 (59897539): "Look over
grass, flowers while walking is fine. Riding the horse, you're going to see a lot of pop in, so we
need to tune it for both. ... It has to be something with the draw distance and maybe the shadow
maps. Like it looks similar to the issue we were having with the sun, and you fixed that with the
shadow maps."

Branch research/ride-popin. Status: **research written down; a riding tune and a ride probe
built and selftested; NOT tested in the headset.** On foot nothing changes.

Tags: **[log]** today's tsushimavr.log (13:17 to 13:30), **[static]** read in the exe (build
v1053.9.1110.1020, capstone), **[derived]** worked out from the two, **[guess]** not checked.

## 1. What the log rules out

- **The mod's own ramps (`blend`, `still`) are not the cause on these rides.** [log] Every foliage
  probe while riding (13:19:20, 13:19:21 at an L3 mark in the saddle, 13:21:05, 13:22:05,
  13:24:06, 13:26:27, 13:28:04, 13:28:34 at an L3 mark in the saddle, 13:29:35, 13:29:38 at an L3
  mark in the saddle) says the same: `LOD scales 0.703 0.469 0.703, LOD_ADJUST 1.00 ... ring 35.2
  m, morph end 35.2 m, second range end 105.5 m, far end 222 m` and `moving: none`. No layer moved,
  no big-battle cap, no world-volume LOD_ADJUST change. The 3 s / 20 s blend only runs when a
  target changes; on these rides nothing changed, so a galloping rider cannot be "outrunning a
  blend".
- **The shadows did not change while riding** [log]: two `shadows:` lines in the whole session,
  both at load (25000 -> 50000 cm at 13:17:30, 20000 -> 40000 at 13:17:42). The sun's shadow
  distance is 400 m throughout.
- The eyes alternate (`native_stereo.txt` `off`, `stereo_on.txt` there) [log], so the
  native-stereo cascade fix (f47a8f48, `cascades=left`) does not apply: with AER each eye's frame
  fits its own cascades, which the owner found steady (NATIVE-STEREO.md B10).

So the pops come from the game's own fixed distances being crossed faster, from loading, or from
the picture's temporal history, not from anything the mod animates.

## 2. What pops, and why riding makes it worse

At a fixed LOD distance R, the number of objects crossing it per second grows with speed: on
foot 1.5 to 5 m/s, on the horse 5 to 13 m/s (bout 229: trot about 4.7 m/s, gallop 9.7 m/s; today
the eye moved about 10 m a second, 13:18:39 to 13:18:46 [log]). Each tile or mesh that switches is
a pop; at a gallop 2 to 7 times as many happen per second as on foot, and they happen further
ahead, where the eye is looking on a horse. The distances in the headset today [log, derived]:

| What | Rule | In the headset now | Flat play (derived) |
|---|---|---|---|
| Grass detail ring (15 -> 7-point blades, a whole tile at once) | CPU, `s` x 12.5 m x grass | 35.2 m | 75 m with grass 4 |
| Grass morph end | shader, aligned to the ring | 35.2 m | |
| Flowers (second shader range) end | shader | 105.5 m | |
| Grass far end (tiles not drawn past it; a hard cut per tile) | CPU, `s` x 210 m x far | 222 m (far 1.5) | 315 m |
| Every mesh's LOD (bushes, trees, rocks, houses) | `s` = View+0x688 | x0.703 | x1.5 |
| Sun shadows | CSM2_SHADOW_DISTANCE x 2 | 400 m | 200 to 250 m |

**`s` in the headset is 0.703; in flat play it is 1.5** [static + log, derived]. `+0x808C90`
makes `s` = the quality row's `a` x a FOV term x LOD_ADJUST, the FOV term being `0.9 / x` once
`x` = FOV / reference passes 1.1 (FOLIAGE-LOD research, section 1). The probe: FOV 1.920 rad,
reference 1.000, so the term is 0.9 / 1.92 = 0.469, and the row's `a` = 0.703 / 0.469 = 1.5 (row
3). In flat play the game's FOV is about 0.93 rad (`native fov=0.930`), under 1.1, so the term
is 1 and `s` is 1.5. So **in the headset every mesh's LOD switch and the grass far end are at 47%
of their flat-play distance**: the game assumes a wide FOV means a small picture per object. The
grass layers make up for it (grass 4, far 1.5); the meshes do not (`bushes` 1).

Ranked causes:

1. **Mesh LODs at 0.47 of flat play (bushes, trees, rocks, flower meshes)** [derived, likely].
   Nothing in the mod moves it unless `bushes` is set. A pop where a bush or tree changes shape
   tens of metres ahead is this. On foot the switches are rare and to the side; on the horse they
   stream past ahead. Knob: `bushes` (LOD_ADJUST; the grass hooks take it back out of the grass,
   so it changes meshes only).
2. **Grass tiles not loaded yet ahead of a fast rider** [static, hypothesis]. The tile pass
   (`+0x7987CD`) only draws a listed tile whose resource is loaded: `+0x626F90` (resource + 0x98 ->
   `+0x7E10C0`, the sign bit of the dword at +0x9C); a tile without it is skipped (or put on the
   pass's second list) [static]. Grass is streamed per tile, and the exe has a horse prefetch
   (`SUPPRESS_HORSE_PREFETCH`, `REGION_PREFETCH`, `MeshStreaming`, `TextureStreaming`, `FADE_IN_TIME`,
   `SET_FADE_IN_ON_TEXTURE_LOAD_FOR_GEOM`: objects fade in when their textures arrive) [static,
   strings]. If the loads lag at a gallop, grass appears late, at whatever distance it is ready
   (and meshes fade in late). The game's tiles a call already swing 165 to 313 [log]. The new
   ride probe settles it (section 4): the nearest tile not loaded, ahead of the horse, each second.
   No knob yet (if this is it, the next step is the prefetch radius: research).
3. **The grass far end (222 m) and the detail ring (35 m)** [static, certain they exist; how
   visible on the horse is not known]. Each tile switches whole at both. The morph hides the ring
   if the shader measures distance; if it measures view depth, the sides of the view still pop
   (the `edge 0.6` test of FOLIAGE-LOD.md, never run). Knobs: `far`, `edge`.
4. **The picture's one temporal history** [log + docs/UPSCALE.md, hypothesis for this]. The owner's
   game AA is FSR native AA with the eyes alternating: `upscale: the game's picture is temporal
   while the eyes alternate (stereo_on.txt): its one history mixes the two eyes, which softens and
   ghosts near edges` [log 13:17:30.830]. Thin blades are the worst case for a temporal resolve,
   and the history is worse the more the camera moves between frames, so grass at speed can
   shimmer, ghost or "pop" as the history is rejected. The game's LOD and fade-in stipple
   (`TemporalDither`, `STIPPLE_*`) also relies on the temporal resolve. Knob: the game's AA (SMAA
   has no history; the launcher's default).
5. **Shadows** [hypothesis, weakest]. Nothing in the log moved them while riding. The grass draws
   its own shadow tiles (`high_lod_shadow`, `low_lod_shadow`, `INCLUDE_GRASS_IN_SHADOW_MAP`) under
   the same tile rules, and meshes draw coarser LODs into the shadow maps
   (`LOD_DISTANCE_MIN_IN_SHADOW_MAP`), so a mesh or tile pop also pops its shadow; and the sun's
   shadows end at 400 m (shadows beyond the doubled distance appear as you near them: the "sun"
   issue the owner remembers was the shadow distance, fixed by doubling it, 1744b943). A longer
   distance spreads the same cascades over more ground (blurrier near shadows), so it is a knob to
   try, not a default.

The owner's analogy fits causes 1 to 3: as with the sun's shadows, a distance that is fine at
walking pace is too short for the horse, and the fix is to push it out while riding.

## 3. What was built: the riding tune (untested)

`src/game/RideFoliage.h` (pure logic, `tests/ride_foliage_selftest.cpp`), the ride words in
`FoliageLayers.h` Parse, and in `src/game/CameraProbe.cpp` the control thread's foliage block,
the shadow block, `RideProbe` and the tile hook's `RideCensus`.

- The horse's speed comes from its root (`ReadMountPosition`), smoothed over 0.5 s, horizontal
  only; a jump over 50 m or a gap over 1 s starts it again.
- **On** when Jin is mounted and the horse moves at `ride_speed` (4 m/s, a trot) or more; **off**
  at once when he gets off, or after 4 s under 0.6 of `ride_speed` (a turn or a short stop keeps
  the distances).
- While on: `far` x `ride_far` (1.33: 222 -> 296 m), `bushes` x `ride_bushes` (1.5: every mesh's
  `s` 0.703 -> 1.05), shadows x `ride_shadows` (1: unchanged), each clamped to its layer's range.
  The grass ring, morph and flowers stay as on foot. The change is a normal layer ramp: `blend`
  s while the head turns, up to `still` s with the view still (FoliageLayers.h MaskClock), so the
  distances move out slowly while he rides, not in one frame. A big battle's cap still applies
  after it.
- **On foot nothing changes**: the targets are exactly `Resolve`'s (selftest "on foot nothing
  changes").

### `foliage.txt` words (new)

| Word | Default | Range | What |
|---|---|---|---|
| `ride on/off` | on | | the riding tune (`off` in the file, the whole foliage `off`, also ends it) |
| `ride_speed <m/s>` | 4 | 2 to 30 | the horse's speed that turns it on |
| `ride_far <x>` | 1.33 | 1 to 2 | the grass far end, on top of `far` |
| `ride_bushes <x>` | 1.5 | 1 to 2 | every mesh's LOD (LOD_ADJUST), on top of `bushes` |
| `ride_shadows <x>` | 1 | 1 to 2 | the sun's shadow distance, on top of shadow_distance.txt |
| `probe on/off` | on | | the ride probe line, once a second in the saddle |

Cost: `ride_bushes 1.5` draws higher mesh LODs 1.5 times as far, and `ride_far 1.33` about 1.8
times the grass tiles' area; neither is measured. `xr: loop frame` lines give the frame time.

### Logs

- `foliage: riding: ON; at 4.0 m/s or more in the saddle: far x1.33, bushes x1.50, shadows x1.00;
  ride probe on ...` when foliage.txt changes.
- `foliage: ride: the riding distances ON at 6.2 m/s ...` / `the walking distances back`, then the
  usual `foliage: layer far scale 1.50 -> 2.00 over 3.0 s of the view's pace` lines.
- `foliage: ride probe: 9.8 m/s, tune ON; s 1.055, LOD_ADJUST 1.00, far x2.00 bushes x1.50 (ring
  35.2 m, flowers end 105.5 m, far end 296 m), sun shadows 400 m; tiles: 300 listed, 280 looked
  at, 270 loaded, 10 not loaded (6 ahead), nearest not loaded 120.0 m, ahead 130.0 m (worst ahead
  this second 95.0 m), loaded reach 300 m, nearest 0.0 m; 4 censuses` once a second in the
  saddle. -1 means none. `s` is the view's (with the bushes layer in it); `LOD_ADJUST` the volumes' value before it.

## 4. The next live ride (what settles it)

Same field, same path, the same pace, L3 at each pop (in the saddle L3 logs the foliage probe at
once). Deploy this branch's DLL; foliage.txt as now (`flowers 6`, `far 1.5`, `battle 4`,
`still 20`): the ride tune is on by default.

1. **Ride with the tune** (the defaults). Look for `foliage: ride: the riding distances ON` and
   the layer lines. Do bushes, trees and the far grass still pop?
2. **`ride off`** in foliage.txt (live; no restart), same ride. If 1 was clearly better: cause 1
   or 3, and the factors are the tuning (try `ride_bushes 2`, `ride_far 1.6`).
3. **The census**: in the ride probe lines at the marks, `nearest not loaded ... ahead` under the
   far end (296 m) or under the flowers end (105 m) at a gallop, and near 0 walking, means grass
   is drawn late because it is not loaded yet (cause 2): then research the horse prefetch next.
   `0 not loaded` all ride means streaming is not it. Check `nearest 0.0 m` in a field: if the
   nearest listed tile is not near 0 where there is grass, the tile layout is read wrong.
4. **The AA**: the game's anti-aliasing to SMAA (the launcher's default for alternating eyes),
   same ride. Grass shimmer or "boiling" gone at a gallop: cause 4, and a per-eye history (FSR per
   eye, docs/UPSCALE.md) is the fix; it is independent of the distances.
5. Only if shadows are seen to pop: `ride_shadows 1.5`.

## 5. Known limits

- The tile layout (cells at +0x10, the flag at +0x20, the loaded dword at the resource's +0x9C,
  the 39.0625 cm cell) is read from the tile pass's code, not checked live; the census is read only
  and stops at the first unreadable tile.
- The flat-play `s` of 1.5 is derived from the probe's numbers and the formula, not logged in flat
  play.
- Mesh streaming may also score by `s`; raising it on the horse may ask for more loads.
- The game renders 2560x1440 for each eye image (`swapchain: 2560x1440` [log]), shown at 2688x2880,
  so a far LOD switch covers fewer game pixels than it does on a monitor; the distances, not the
  resolution, are what this tunes.

## Sources

- Sucker Punch's public talk: Eric Wohllaib, "Procedural Grass in 'Ghost of Tsushima'", GDC 2021
  Advanced Graphics Summit (GDC Vault, https://gdcvault.com/play/1027214): grass generated per area
  within memory limits, individual blades rendered and animated. Used for background only; the
  distances and offsets above are from our own reading of the exe and logs.
- docs/FOLIAGE-LOD.md and build/housekeeping/captures/FOLIAGE-LOD-RESEARCH-2026-12-07.md (the
  grass system's rules and `s`), docs/STEADY-RENDER.md, docs/UPSCALE.md, docs/NATIVE-STEREO.md
  (B10, f47a8f48), 1744b943 (the sun shadow distance).
