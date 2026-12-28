# Where a frame's time goes

2026-12-28, branch `perf/stalls` (from v0.4.1). The mod makes about 32 stereo pairs a second on the owner's PC (RX 9070 XT,
Ryzen 7 7800X3D, Quest 3 over Virtual Desktop at 120 Hz); a VR player wants 72 or more. This is the map of that time, what was
taken out of it, and what the rest would take.

Tags: **[log]** counted in a bout's log, **[worked out]** arithmetic on logged numbers, **[read]** in our code or in a draw
trace, **[guess]** neither. **Nothing changed here has been in the headset yet.**

## The short answer

1. **The GPU holds the pairs back.** In bout410 it had the next image waiting in all 95 full windows [log].
2. **About 30% of the GPU does not work for the game at all.** Each headset frame costs it about 2.5 ms, whether or not there is a new
   pair, and there are 117 of them a second for 32 pairs [worked out below from how the rates move together, not timed]. Virtual Desktop's
   own program takes only 2.6%, so most of it is spent inside the game's process: our drawing of the eyes, and what the OpenXR runtime does there.
3. **The game's thread is close behind.** A pair takes 31 ms there, two serial renders and a simulation. How much of that is work and how
   much is waiting, no log could say until now.
4. **72 pairs a second is not in reach by removing waste.** It needs an image in at most 5 ms of GPU time (11 today) *and* a tick in
   13.9 ms on one thread (31 today).

## One pair, bout410 (31.2 ms)

`tsushimavr-full.log`, 12:08 to 12:25, native stereo, 1792 x 1920 drawn and 2688 x 2880 shown (FSR Quality, FSR 4 by the driver), `lod 3`;
medians of 98 windows, `python tools/debug/frame_time.py <log>`.

| Where | Per pair | Source |
|---|---|---|
| **GPU** | 31.2 ms, never out of work | [log] `B13 10 s:` "the GPU took" 15.4 + 15.8 ms |
| - the left and the right image | 2 x 10.8 to 11.3 ms | [worked out] below |
| - of it the upscaler | about 2 x 1.2 ms | [guess] AMD's reported 1.3 ms at 4K on this card, by area |
| - of it our copies of each image | 5 x 31 MB and the depth, 0.5 to 0.8 ms an image | [read] draw_trace_4.log; the time a [guess] |
| - headset frames, 3.7 a pair | 3.7 x 2.4 to 2.6 ms | [worked out] below |
| **The game's thread** | 15.0 ms first half + 16.2 ms second render | [log] `B13 10 s:` |
| - step 42, the renderables | 11.1 ms in the second render; the left render's is not timed | [log] |
| - frame begin, jobs, the rest of the second render | 2.5 + 1.6 + 1.0 ms | [log] 12:21:25 |
| - the mod's own code | 0.67 ms (2%) | [log] `perf: 10 s:` |
| **Other threads of the mod** | 0.42 ms, on the game's render workers | [log] `perf: 10 s:` |
| **The presenting thread** | 0.23 ms of ours, 0.17 ms in Present, twice; the cap's wait 0.00 | [log] |

The game submits an image as five calls with 29 lists at the very end of its CPU half [read, draw_trace_4.log, frames 0 and 3].

### What a headset frame costs

Virtual Desktop halves the rate it asks for now and then (`xr: headset rate 120.0 -> 60.0 Hz`, 72 times in bout410). The same view, the
same settings, only fewer headset frames, so the log holds its own experiment:

| Headset frames a second | Game images a second (median) | Seconds |
|---|---|---|
| 60 to 69 | **74.4** | 22 |
| 70 to 79 | 71.5 | 29 |
| 80 to 89 | 70.3 | 30 |
| 90 to 99 | 68.3 | 24 |
| 100 to 109 | 67.3 | 28 |
| 110 to 119 | **63.8** | 805 |

With a full GPU, `images x a + headset frames x b = 1000 ms`. Over the 765 steady seconds from 12:09 to 12:21: **b = 2.6 ms, a = 10.8 ms**
(90% of resamplings 2.5 to 2.75). Each slow second against its own neighbours: b = 2.4 ms, a = 11.3 ms (32 seconds). So at 117 headset
frames a second 28 to 31% of the GPU goes there.

**The next session fits.** In bout411 (2026-12-28, 09:44 to 10:12, a build without this branch) the runtime held the loop at 72 a second while it
claimed 120. In the quiet first seven minutes the game made 36 to 37 pairs a second (24 windows, 33 to 39), where the table's row for 70 to 79 says
36. It is not the same view, so this supports the table and does not prove it. `tools/debug/gpu_share.ps1` ran beside it for 40 s from
09:47:15 (7 samples):

| Program | The 3D engine | The video engine |
|---|---|---|
| the game, with the mod and the OpenXR runtime in it | 86.8% | - |
| ffmpeg (the test's recording) | 3.8% | 20.7% |
| Virtual Desktop's streamer | 2.6% | 29.5% |
| dwm (the desktop) | 2.3% | - |
| sunshine | under 0.3% | 13.7% |

So nothing outside the game takes much, and recording a test costs it about 4% of the GPU, one to two pairs a second. The rest to 100, about
4%, was idle: as the thin margins below say, the GPU was only just the limit.

What is in the 2.5 ms: our eyes (two sharpened full-size passes, the UI over them, the HUD's image and its mips), and the runtime's own
work in the same process [guess: its library is loaded there and its program takes little]. The log's best clue to our part is an upper bound of about 1.2 ms: the XR thread's wait for its own list
when the GPU was least busy (12:08:26, 1.15 ms on average). **The split is not measured**; the new line below measures it.

### Is it the GPU, the game's thread, the present or the cap?

`B13`'s old verdict said "the GPU" for nearly everything: 1211 of 1281 windows over 37 bouts. It asked whether the GPU was still drawing at
the Present, and since the game submits a whole image at its end, it always is: menus held at 90 images a second by our own cap were called
GPU-bound too (bout407, 18:36). The stricter test is whether the GPU had finished the image before when the next one came. From the averages
in the old lines (time from Present to done, against the time between images):

- **bout410: the GPU always had the next image waiting**, 95 windows of 95.
- Over all bouts 523 of 1192 full windows show gaps: there the game's thread was the limit part of the time. bout409: 17 of 26.
- bout393 and 394 were held at exactly 22.5 pairs/s by **our own cap** (`cap=45 waited=11 ms`), while the verdict said the GPU. That was
  mended in v0.4.0 (StereoHistory.h `PaceSkips`); in bout410 the cap waited 0.00 ms.

So the two limits lie close together. Work taken off the GPU alone will meet the game's thread soon, at a rate no log can name yet.

### What a fight costs

bout411 at the same 72 headset frames a second, native stereo throughout [log]:

| | Pairs/s | GPU an image | Step 42 | The tick's first half |
|---|---|---|---|---|
| Quiet, 09:45 to 09:52 | 33 to 39 | 12.3 to 15.4 ms | 7 to 11 ms | 12 to 15 ms |
| Camps and fights, 09:55 to 10:12 | **23 to 34** | 14.2 to 22 ms | 10 to 16 ms | 15 to 21 ms |

The place changed with the people in it, so this is a ceiling for what the people cost, not a price a head.

## The four checks

### 1. Calls that hold the process's memory lock

None of ours runs at a steady pace in play with the shipped files [read].

| VirtualQuery in | When it runs | Shipped? |
|---|---|---|
| CameraProbe `ReadableExtent`, `IsCommittedReadable` | the bone hierarchy probe, `bone_parent_probe.txt` | no |
| CameraProbe `ScanRigWindow` | `rig_scan.txt`, once a second | no |
| EnemyScan, MemoryScan, PageGuard | one scan or watch for each trigger file | no |
| CombatFxProbeGame, SliceProbe, Probe `IsReadableRange` | `combat_fx_probe.txt`, `slice.txt` probe words, `[Probe] DumpCbvs` | no |
| CrashGuard | in a crash | - |
| **SpiritFxGame `ScanThread`** | **once a start, the first 9 s of play**: three passes over 5.6 GB (12:08:15 to 12:08:24, "0 context(s)") | yes |
| PsysIndexGame `ScanThread` | once, when an art asks for an effect's index: 5.7 GB in 1.75 s (bout409) | yes |

The two scans walk about 4700 regions on a below-normal thread. They can explain a hitch in the first seconds (worst pair 92 ms in that
window), not the steady rate. The spirit scan's last pass found no context in 36 of 38 starts and one in 2 (bouts 368 to 410) [log]; whether
that earns its 9 seconds is its owner's question.

- Toolhelp snapshots: PageGuard (only with a watch armed), the module lists at the start; since today one a minute from the frame-time meter.
- SuspendThread: PageGuard with a watch armed. Hooks freeze threads only while they are made.
- GetModuleHandle, LoadLibrary, large VirtualAlloc: at the start and at first use only.
- Files: the control thread asks for well over a hundred switch files twice a second. No memory lock, not a game thread; its cost now shows as
  `TsushimaVR control` in the threads line.

### 2. Our threads

| Thread | Priority | Wakes | Work |
|---|---|---|---|
| headset (HeadTracking `ThreadMain`) | normal | every headset frame | input, the eyes, xrEndFrame; 5.2 of its 8.3 ms were waiting for its own GPU list [log] |
| control (CameraProbe) | normal | 2 a second | the switch files |
| present fence (StereoPerfGame) | normal | every present | two clock reads |
| log writer | normal | when lines wait | the file; callers never wait for the disk [read] |
| hang watch, focus, heap watch | normal | 4, 1 and 2 a second | a few reads |
| trigger watchers (guard, scan, enemy scan, rig scan) | normal and below | 10, 1, 2 and 1 a second | one to three file checks |
| frame time (new) | lowest | 1 a second | the meter |

None spins, none is above normal, none is bound to a core [read]. The one spin is the frame cap's last 0.8 ms on the presenting thread, and it
does not run below the cap. The game starts up to 10 workers for each of two job queues on 16 logical cores (NATIVE-STEREO.md, B13-async).

### 3. The refresh rate

**It can be wrong, and we do measure it** (since 2026-12-15: `xr refresh: 10 s:` counts the loops and names both claims). In bout410 the period and
the refresh said 120 and the loop ran 117.6. In bout411 both said 120 and the loop ran 72.0 for all 28 minutes: `REFRESH LOCK: the runtime holds each loop in
xrEndFrame`, 12 ms a loop. Whether that is a setting in Virtual Desktop or its own doing, the log cannot say. The two claims **do** part when the runtime halves its rate: the period says 60 (45 on a 90 Hz headset), the refresh still 120.
Our frame cap follows the period, so native stereo is then capped at 60 or 45 pairs/s. That is above today's rate and costs nothing yet; it
must be looked at again before pairs pass 45 a second, and so must a cap of 120 over a headset that shows 72.

### 4. Hooks and traces

- **The draw trace's 26 hooks a command list are not on for players.** They go in with `draw_trace.txt` (in the owner's folder since
  2026-12-16) or with `slice.txt`'s probe words. The shipped `slice.txt` says `kill`, which uses "none of this file's hooks" (SliceProbe.cpp
  `Init`). About 7800 calls an image pass through them there, each a flag test and a table walk: well under 0.1 ms, spread over the render
  workers [guess]. Take the file out of the game folder all the same.
- **The HUD split's hooks are on for everybody**: reset, close, barriers, draws, targets, clears; about 1700 calls an image, a thread-local
  lookup each [read]: a few hundredths of a ms over ten workers [guess].
- **The engine's per-draw hooks** (headwear, the cut bodies): 0.29 ms a pair over all workers [log], `HeadwearGame: OnSite...`.
- **A leftover that cost every player**: the browser preview of November. Every 45 headset frames both whole eye images were copied to the CPU,
  62 MB, on the headset's high-priority queue: 2.6 times a second at 120 Hz, and 1.1 ms of the XR thread each time [log]. Its only use in
  play was a letterbox test that can never be true: it counts every fourth pixel and asks for three quarters of the full width (no log has
  its line). `xr::CutsceneDetected()` has therefore always been false, and stays so.

## What was changed

| Change | Before | After | Worth |
|---|---|---|---|
| The eyes are drawn when their picture changed (`xr/EyeRedraw.h`) | drawn 117 times a second | about 32, all 117 frames still sent | 85 drawings a second at 120 Hz, 36 at 72; at 0.3 to 1.0 ms each 2.5 to 8.5% of the GPU, or 1 to 3.5% [worked out from a guess] |
| The browser preview only with `xr_preview.txt` | 160 MB/s read back | nothing | under 1% of the GPU, and a hitch 2.6 times a second [guess] |
| The image from before the UI is not copied twice (`FrameCapture.cpp`) | 5 x 31 MB an image | 4 | about 0.1 ms an image [guess], and 31 MB of VRAM in each capture slot |

**Why the picture is the same.** Between two pairs the mod drew the same two images, with the same poses, again. OpenXR takes the image of the
last `xrReleaseSwapchainImage` ([xrEndFrame](https://registry.khronos.org/OpenXR/specs/1.0/man/html/xrEndFrame.html)), so sending the frame without
drawing shows the same pixels; the HUD's quads still move with the head each frame. While something moves by itself over the picture (the
vignette and cues, the UI's fade, the VR menu, the skip ring, a made frame, a recording) it is drawn as before, and nothing is kept
longer than 100 ms. `eye_redraw.txt` with the word `always` brings the old way back, live. The risk is a runtime that handles a repeated
projection image badly; the menu panel and the black cover were always sent this way over Virtual Desktop, the eyes never. If a runtime refuses such a frame,
every frame is drawn from then on and the log says so.

## The new lines

Always on, every 10 s, written by a thread of lowest priority (`perf_meter.txt` `off` stops them):

- `xr eyes: 10 s:` headset frames, drawings by reason, and frames sent again as they were.
- `frame time: 10 s: the GPU on the mod's own lists:` the GPU's clock round our eyes and our capture: ms each and share of the GPU. **This
  splits the 2.5 ms.**
- `frame time: 10 s: threads:` the busiest threads and all of ours, by CPU cycles, as shares of a core.
- `sync stereo: B13 10 s:` now ends with the share of each half the game's thread was *running*, has the busy share of the slowest steps
  (read in one render of eight), and says how long the GPU can have been out of work. Its verdict uses that.

With the word `lists` in `perf_meter.txt`: once every 10 s one pair runs with the GPU's clock between its command lists
(`frame time: lists:`): the ms by kind of work (shadow maps, the world, render-size, smaller and output-size passes, compute) and the 14
longest lists. It puts lists of ours between the game's in one pair of 300. It is not on by default because no other card has been asked to do
it; it leaves proxy queues (Streamline) alone and switches itself off if a pair cannot be read.

What the meters cost [worked out, not measured]: two stamps a list, one thread snapshot a minute, about 120 cycle reads in every eighth render.

## Headset test

Before: take `draw_trace.txt` out of the game folder; `lists` in `perf_meter.txt`; `gather_log=1` in `native_stereo.txt` (read at start).

1. Load outdoors in the sun, stand still, look at one view for all of this. 60 s as it is.
2. `eye_redraw.txt` with `always`, 60 s. Take it out, 60 s more. Any difference in the picture, or judder when only the head turns? It should
   look the same.
3. Turn the head fast, open and close the VR menu, take a hit, walk with the vignette on: nothing may stick or lag.
4. On the desktop meanwhile: `powershell -File tools\debug\gpu_share.ps1 -Seconds 60` (what Virtual Desktop takes of the GPU).

Then `python tools/debug/frame_time.py <log>`. In the log: `xr eyes: 10 s:` "drawn in" near the pairs a second; `xr submit sample` keeps the
same `idx` over a pair's loops; pairs/s of steps 1 and 3 against step 2.

## What next, by what it could bring

| # | What | Could bring | How sure | Who decides |
|---|---|---|---|---|
| 1 | The headset at 72 or 90 Hz in Virtual Desktop | at 60 headset frames a second bout410 made 37 pairs/s instead of 32; bout411, held at 72, made 36 to 37 in quiet places; 90 would give about 35 | high for bout410's own seconds | **the owner**: we never lower the headset's rate |
| 2 | FSR Performance (1344 x 1440 drawn) | about 1.8 ms an image by B13-perf's 1.2 ms a million pixels: 32 to 36 pairs/s | medium | **the owner**: a softer picture |
| 3 | The game's shadow, fog and detail settings and `lod 3`, chosen with `frame time: lists:` in hand | not known: this is what the map is for | - | the owner, each with a picture |
| 4 | Step 42 for both eyes at once or on the workers | up to one step 42 a pair (11 ms of the game's thread), if it is work and not waiting | low until `gather_log` and the busy shares are read | a large change |
| 5 | The sun's shadow maps drawn once a pair | 0.7 to 1.5 ms a pair | low (NATIVE-STEREO.md, B13-shared-shadows) | ours |
| 6 | The capture takes the UI split's two textures and gives its own free ones back, in place of copying them | two more of the four copies, about 0.2 ms an image | medium | ours |

Rows 1 and 2 and today's changes together may pass 40 pairs/s if the game's thread follows [guess]; nothing in this table reaches 72.

**Villagers, followers, relief enemies.** Each adds to the simulation once and to step 42 and the draws twice. Over 37 bouts step 42 and the GPU's
time go together (correlation 0.72 over 1211 windows) [log], so a crowd costs both limits at once, and today's fights already run at 23 to
34 pairs a second: **there is no room for more people without giving something else up first.** What one person costs is not known:
compare the `lists` and busy lines of the same view with and without a village's people before settling on numbers.
