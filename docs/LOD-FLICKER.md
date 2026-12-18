# LOD flicker at every distance: causes, fixes, and the probe (2026-12-18)

The owner, beta day: "Also research how we can eliminate the LOD flickering that is happening at
all ranges." The setup is native stereo (`on`, `lod_eye=right`, `occlusion_off=0`), FSR 4 per
eye, the game's frame generation per eye, and `stereo_profile.txt` `lod 3` (grass, flowers and
far 1, bushes 1.5, near 1). Branch `research/lod-flicker`. The history is in
[NATIVE-STEREO.md](NATIVE-STEREO.md): B12-E, B12-F, B13-radius, "Far flicker: FG or LOD",
"Pop-in at every distance", "One set of radii" and "The floor's holes at lod 6".

Tags: [log] is read in a log, [static] is read in the exe (build v1053.9.1110.1020), and
[guess] is not shown either way.

## What the live log says now (tsushimavr.log, 2026-12-18 08:50-09:35)

- **The LOD scale stands still.** Every `far flicker 10 s:` line: `+0x688 1.055 (lod_steady=1:
  scaled from 1.055, the game's own held up in 0 renders) -> 3.164`, `range reads (+0x688) ours
  1322433, the game's 0`, and `right renders given the left render's scales 159 (their own
  differed in 0 ...)`. So the scale is the same in every render and in both eyes. The blend of
  the world volumes, our scale arriving late and the eyes' scales differing are all **ruled out
  as live causes**. They were the causes on 12-15/16 and are fixed.
- **Occlusion: one verdict for both eyes.** `B12-F 10 s: lod_eye=right: ... left 297 right 297
  (297 reading p), 0 pair renders without it` (09:20-09:22). The verdict is the same in both
  eyes, but it can change from tick to tick (see 2).
- **Pairs:** 26-30 a second while playing, and the game's FG per eye (`made pairs shown left 299
  right 299`, 09:21:07).
- **Ticks without a pair come in bursts** every minute or two (menus, dialogue, the map): 25
  windows of 10 s mixed pairs with no-pair ticks between 08:51 and 09:35 (`WARNING: N of M 3D
  ticks ... had no pair`). In bouts 380-382 the scale in those ticks was `-> 6.750` (the flat
  game's 2.25 x 3), against `3.164` while pairs ran.

So whatever still flickers changes from tick to tick **with the same scale in both eyes**. That
leaves the mechanisms below.

## The mechanisms

### 1. No hysteresis: a boundary sits still, but the headset never does (likely; the probe decides)

[static] Every range test we read is one compare per render, against the distance from the
camera's culling position. None of them has a band or remembers its last verdict:
- **The proxy walk** `+0x785320`, the far field: it loads `movups xmm6, [camera+0x8C0]` at
  `+0x78579A` and gets the scale vector from `+0x809FE0`. Per set, it takes the nearest and the
  farthest corner of the set's box (`+0x7857B1..+0x78582E`). Per entry, `dil` is computed by two
  `comiss` tests: outside `(b^2 x k)` (`+0x7859C4`) or inside `b^4 x k2` (`+0x7859F8`). It is the
  only one with memory, and that memory is the fade stamp. While an entry is in range its stamp
  is the frame counter (`+0x785A22`). After it leaves, it is still drawn while `counter - stamp <=
  n`, with `n = (125 + [+0x34B78B0]) / [+0x34B78B0]` (`+0x785A02..+0x785A58`), about 125 ms.
- **The mesh cull job** (set up at `+0x9E6330`, run as `+0xB009C0`): it takes `[camera+0x880]` as
  its origin (`+0x9E6388`), plus the two scale vectors (`+0x9E6432`, `+0x9E6446`) and a size
  threshold `(row x camera+0x680)^2` (`+0x9E652C..+0x9E6550`). Per object it makes three tests:
  - a screen-size cull: the box size squared against `[job+0x80]`, then against the distance
    times `[job+0x84]` (`+0xB00FEE`, `+0xB01086`, again at `+0xB012B8`/`+0xB01345`);
  - the frustum planes;
  - the occlusion (`+0xB02150`).

  Per instance it chooses a LOD byte from `b^4 x k` against the distance from the same origin
  (`+0xB014FC..+0xB01581`). No earlier LOD is read in these tests [static, the part read; the
  rest of the 0x1C20-byte job was not read].

In flat play the camera glides on a spring, and while it is still nothing switches. Under native
stereo the culling position is the **left eye** in both renders (the fold, B12-E). It moves with
every small sway of the head. A head turn alone swings it on an arc about 8-10 cm across, because
the eyes sit in front of the neck's pivot [guess: typical head geometry]. Any mesh, proxy or
small object whose LOD boundary falls within those few centimetres switches back and forth with
the head. There is a boundary at every distance (each LOD byte b gives one), so this looks like
**flicker at all ranges, worse when looking around, gone when the head is perfectly still**. The
proxies' 125 ms linger hides only sway faster than that.

**Confidence:** the mechanism [static] is certain. That it is what the owner sees is likely but
**not measured**. The probe below measures it.

### 2. Occlusion verdicts that change every tick (likely, for small objects at 15 m and beyond)

[static, B12-E/B13-radius] The CPU occlusion tests boxes against a low-resolution depth read-back,
one render old. Under `lod_eye=right` both eyes use the last right render's read-back with its
camera. That gives one verdict for both eyes, but a fresh one every tick. Small boxes on the
ground (rocks, bushes, proxy sets, grass) are marginal: they sit a few texels from the terrain's
depth, so as the head moves the verdict flips. An occluded proxy set is skipped before its stamp
(`+0x78575D`, then the 125 ms linger). A mesh in the cull job has no linger: it is simply not drawn
that tick. **Confidence:** medium. On 12-16, `occlusion_off=1` made the floor holes worse, so the
occlusion is not innocent, but nobody has counted its flips yet. The probe counts them per set.

### 3. Pops when pairs start and stop (medium, once per menu)

[log] In bouts 380-382 the base scale was 2.25 in the ticks without a pair (the flat FOV term)
and 1.055 while pairs ran. At every resume after a menu, dialogue or the map, every LOD distance
drops by 2.1x in one tick: a pop at all ranges, once. `lod_steady` starts over at each menu by
design. [guess] If the owner sees a burst right after dialogue, this is it.

### 4. Streaming: a LOD that is not resident (possible at lod 3; not in any log)

[log, 12-16] At lod 4-6 whole ground patches went missing "after a while". The leading reading
was that we asked for more detail than the game streams or budgets for. `lod 3` is 3.0x the
game's own headset scale and 1.4x the flat game's (3.16 against 2.25). [guess] Where the budget
is short, a requested LOD streams in, is evicted and streams in again. That looks like LOD
flicker **while standing perfectly still**, which 1 and 2 cannot cause. No log line counts
residency, so the A/B is `lod 2` or `lod 1` against `lod 3`, standing still in the same spot.

### 5. Frame generation per eye (it amplifies, it does not start)

[static, UPSCALE.md] Each eye's made frame interpolates between that eye's own two real images,
so a single switch becomes a one-frame cross-fade. An object that flips every tick (1 or 2) shows
as a half-transparent ghost, twice as often. [log] `far_hold=1` takes everything at 50 m or more
from the newer real image, and `body_hold=1` takes what is near. Only the band between is
interpolated, and a seam can shimmer at the 50 m line where depth crosses it [guess]. The A/B
words exist: `real_only=1` (game_fg.txt).

### 6. FSR's history settling a switch (low; it softens)

Each eye has its own FSR 4 context, the same jitter phase per pair, and all eight phases
(UPSCALE.md). A switched mesh changes depth and shape, so FSR rejects its history there and
shows the raw jittered samples for a few frames: at ~29 frames a second per eye, that is about
100-170 ms of shimmer per switch. The game sends no reactive or transparency mask (`masks 10 s:
reactive 0`), and both sharpenings (`the game's 0.60` + `sharpen 0.30`) raise that shimmer.
Sub-pixel detail (fence tips, flower heads, shoji lattice) shimmers this way with no LOD change
at all. Existing A/B words: upscale.txt `game_sharpen 0`, then `sharpen 0`.

### 7. Ruled out or fixed (for the record)

| Mechanism | Status | Evidence |
|---|---|---|
| The two eyes choose LOD from different cameras | fixed: one origin (the fold), `PinToLeft` | `their own differed in 0` [log] |
| The world volumes' LOD_ADJUST blending the scale as you walk | fixed: `lod_steady=1` | `held up in 0 renders`, base 1.055 constant [log] |
| Our scale applied partway through a render | fixed: `lod_at=write` | `the game's 0` range reads [log] |
| One eye's occlusion verdict against the other's | fixed: `lod_eye=right` | `left 297 right 297` [log] |
| The ride tune moving every band | fixed: held off under the profile | "One set of radii" |
| The per-eye off-axis frustum | `eye_frustum=0` | B12-F |
| A shared fade stamp advancing twice a tick | ruled out | the stamp is the counter, once a tick (B12-B.4) |
| Far billboards or impostors as their own system | none found apart from the proxy walk | the proxies are the far field [static] |

## The ranked fixes

| # | What | Where | Effort | Risk | The headset A/B |
|---|---|---|---|---|---|
| 1 | **A lazy LOD origin: hysteresis for every distance test (`lod_hold=`)** | the walk's `+0x8C0` at `+0x7857A1`; the cull job's `+0x880` at `+0x9E638F` | **built** | low: decisions are made from a point at most N cm from the eye; the drawing, frustum and occlusion are untouched | stand, turn the head slowly over a forest or village; `lod_hold=25` against none |
| 2 | Occlusion with a memory: once visible, kept for ~250 ms (a mesh's linger, like the proxies') | the cull job's `+0xB02150` result (`+0xB0114A`, `+0xB01409`), keyed by object | M | low-med: a few more draws | `occlusion_off=1` first (exists): if it ends the flicker, build this |
| 3 | Keep the scale across short no-pair bursts | `SteadyBase` restart rule (StereoGeometry.h) | S | low | open the map and close it: the pop at resume gone |
| 4 | `lod 3` -> `lod 2` while standing still | stereo_profile.txt | none | GPU time goes down | the still-standing flicker gone = streaming |
| 5 | Sub-pixel shimmer: `game_sharpen 0`, `sharpen 0` | upscale.txt | none | softer image | fence tips, flowers, windows |
| 6 | Frame generation: `real_only=1` to compare | game_fg.txt | none | none (an A/B) | flicker only with made frames shown = FG |
| 7 | True per-object LOD hysteresis (to coarser only past 1.1x, to finer only inside 0.9x) | the cull job's LOD byte, with a per-instance record | L | medium: the job's records are not fully read | only if 1 leaves a residue |
| 8 | The grass's detail ring from the lazy origin too | FoliageLayers' tile hook | S-M | low | the 25 m ring of blades steady while looking around |

Not on the list: "the LOD from a centre eye camera" (the fold already gives both eyes one origin,
and a centre eye sways like the left one) and "one scale written per frame" (done, see 7).

## What is built: the probe and `lod_hold=` (native_stereo.txt, live within half a second)

Code: `src/game/LodFlicker.h` (pure, `tests/lod_flicker_selftest.cpp`), `src/game/LodFlickerGame.cpp`
(the hooks), the call in StereoGeometryGame.cpp's fade hook (`+0x7857A1`, where xmm6 holds the
walk's position), and the wiring in SyncStereoGame.cpp. Hooked only with native stereo `on`. The
bytes are checked at start (`CheckPlaces`: 13 pieces, the two occlusion calls, the counter).

- **`lod_probe=1`** (OFF by default since the orchestrator's inspection: it runs for every proxy entry, with a lock, on the render thread; turn it on only for the A/B), read only. It counts:
  - per proxy entry (set, index), its range verdict `dil` where both stamp paths join (`+0x785A47`,
    the main view's walk, the camera checked through the view the walk keeps at `[rsp+0x50]`);
  - per proxy set, its occlusion verdict (`+0x78575B`, `al`).

  A change of a verdict that comes back within 1 s of its last change is a **flip**. Something not
  looked at for more than 2 ticks (culled or out of the frustum) starts over without counting. It
  also measures how far the LOD origin (the eye) moved, how much of that was back and forth, and
  how far apart the two culling positions (`+0x8C0`, `+0x880`) were.
- **`lod_hold=<cm>`** (0 or no line: the game's; up to 100). The origin of the walk's and the cull
  job's distance tests stays put while the eye is within <cm> of it, and is dragged along by the
  part beyond when the eye goes further. A jump of 3 m or more (a cut, fast travel) is taken at
  once. Both renders of a pair get the same origin: the same eye position gives the same answer.
  Sway and head turns smaller than <cm> no longer move any boundary. Walking moves them as before,
  <cm> behind, which is invisible at the distances involved. It costs nothing on the GPU.

**The log.** At start: `sync stereo: LOD flicker: the proxy walk's entry verdict (+0x785A47), its
sets' occlusion (+0x78575B) and the cull job's origin (+0x9E638F) found and hooked ...`. At each
change: `sync stereo: LOD flicker words: lod_hold=25.0 (...), lod_probe=1 (...)`. Every 10 s:

`sync stereo: LOD flicker 10 s: lod_hold=H cm; the LOD origin (the eye) moved P cm in S steps (net
N cm, back and forth B cm), the origin handed on O cm (at most G cm from the eye; walk renders held
W, cull jobs held J, X on other cameras; the two culling positions at most D cm apart) | proxy
entries: V looked at, C range changes (c/s), F of them back within 1 s (f/s), E of L entries
flipped twice or more (the most M) | proxy sets' occlusion: ... the same ...`

Reading it: standing still and looking around, **B** is the sway. With `lod_hold=0`, **f/s** of the
entries is the range flicker caused by the head (mechanism 1), and the sets' **f/s** is the
occlusion flicker (mechanism 2). With `lod_hold=25`, the entries' f/s should fall to near 0 while
the sets' does not. If both are near 0 and the owner still sees flicker standing still, the cause
is 4, 5 or 6, not a distance test.

`lod_flicker_selftest` (74 checks): the words (off and on by default, any case, clamps, an odd
value, no file, the switch still read), the lazy origin (sway held, walking dragged 10 cm behind,
the same eye twice, a step back inside the band, a jump, 0 and turning it on), the flip table (first
look, the same verdict in the second render, a change, flips, a stale start-over, the window
summary, the clock's and the counter's wraps, a full table), the sway tally, the places on a made
image (another position, another origin, another call, another counter and another view slot are
each refused) and on the pinned exe.

## Headset test (5 minutes, native stereo as shipped, outdoors with trees, rocks or a village 10-500 m away)

1. **As now** (the probe runs by default). Stand still for 30 s and look at one spot. Then look
   around slowly for 30 s. Note where it flickers (near, mid, far). Log: `LOD flicker 10 s:` for
   both halves.
2. **native_stereo.txt: add `lod_hold=25`** and save. Do the same 30 s + 30 s. Less flicker
   while looking around? Log: `walk renders held` and `cull jobs held` > 0; the entries' `back
   within 1 s` per second down against step 1.
3. **`lod_hold=10`**: the same. Then take the line out.
4. If flicker is left while standing perfectly still: **stereo_profile.txt `lod 2`**, 30 s in the
   same spot (streaming), then back to `lod 3`.
5. If only the sets' occlusion flips stay high: **`occlusion_off=1`** for 30 s (more GPU; note
   `second render 10 s:` pairs/s), then `occlusion_off=0`.

Send the log. The lines: `LOD flicker 10 s:`, `LOD flicker words`, `far flicker 10 s:`, `B12-F 10
s:`, `second render 10 s:`.

## Sources

- This repo: docs/NATIVE-STEREO.md (B12-B.4 the fade stamps, B12-E/F, B13-radius, the far
  flicker and pop-in sections), docs/FOLIAGE-LOD.md, docs/UPSCALE.md; the exe read with
  capstone from a read-only copy (the walk `+0x785320`, the cull job `+0x9E6330`/`+0xB009C0`).
- AMD GPUOpen, FidelityFX Super Resolution (history rejection, reactive mask, RCAS) and frame
  interpolation: https://gpuopen.com/manuals/fidelityfx_sdk/techniques/super-resolution-upscaler/,
  https://gpuopen.com/manuals/fidelityfx_sdk/techniques/frame-interpolation/
