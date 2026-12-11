# xrEndFrame stalls in gameplay (2026-12-10)

> **Status (2026-12-10):** Diagnostics and one fix built. The frame cap ties the game to the headset's rate (2 x with alternate eyes; on, 🟡 untested). **The owner's rule: never lower the headset's frame rate, it makes people motion sick.** So the stall backoff is **off** by default (`fps_cap.txt` `backoff on` tries it), and so is the HUD's stall guard (`hud.txt` `stall_guard = 1` tries it).

## What the log showed

Session `tsushimavr.log` from 18:37:46 (Virtual Desktop 1.34.25, VDXR 1.1.0, OVR 1.64, Quest 3
at 72 Hz, RX 9070 XT):

- Up to 18:38:23 the loop ran at 72/s with `xr: endFrame result=0 layers=1..4` and `end` 1-7 ms.
- From `xr: endFrame result=0 layers=8 projection=1` (the projection + the HUD's 7 part quads) the
  `end` stage blocked in whole steps of 100 and 200 ms:
  `xr starve: 10 loops (longest 100.9 ms), most in end; ... end 97.63/99.4`,
  `8 loops (longest 200.5 ms) ... end 135.70/199.5`, while the game drew 75-105 fps.
- It is not tied to one layer: it stalled with 8 layers and no banner (18:38:27, 18:39:13-20,
  18:40:13-21, in "one image" and in "matched pairs" mode alike), and 9 layers with the Resolve
  pips ran clean for seconds (18:39:59-18:40:03). With the menu's 4 layers it stopped at once
  (18:39:57).
- Our GPU work is not what is waited for: the XR thread waits for its own frame's GPU work before
  it releases the images (`gpu 2.7/7.9` ms), and the HUD's and eyes' images are acquired and
  released once a loop.
- Earlier sessions the same day: 17:10 (229 starve seconds, none over 90 ms), 17:49 (17 over
  90 ms, short), 18:37 (48 over 90 ms, whole seconds at 10 fps).

The 100 ms steps look like a timeout in the runtime or its streamer, not work of ours. Which one
is not known from our side (VDXR's internals are not ours to read).

## What was wrong in our code, and fixed

- The debug panel's swapchain (it also carries the item banner and Resolve pips strip) was
  destroyed every time nothing was shown (`debug panel: off: its layer let go`) and made again for
  the next banner (`debug panel: layer ready ...`, a 5-7 ms stall, `first image (7283 us)`), in
  play. It is now made once, before anything asks for it, and kept: with nothing to show the layer
  is just not submitted (DebugPanelLayer.cpp Update).

## What the next session tells (diagnostics)

- `xr: endFrame result=0 layers=8 projection=1 [projection 1 hud 7]`: the layer set, when it
  changes.
- Once a second with any `xrEndFrame` of 50 ms or more:
  `xr: end by layers (72 loops, 10 over 50 ms): [projection 1 hud 7] 60 loops, end 14.2/99.6 ms,
  10 stalled; [projection 1 hud 7 banner 1] ...; swapchains (acquired/released, held now): eyes
  144/144 hud 72/72 panel 1/1` - which set stalls, and whether any swapchain image is held
  (`HELD n`) or a swapchain was made or destroyed (`MADE n DESTROYED n`) in that second.

## The stall guard (an A/B in the headset)

`xr/LayerStall.h` Guard: two seconds in a row in play with 3+ stalled ends and 4+ layers put the
HUD's parts on one band quad (the fallback the HUD already had for runtimes with few layers), so
the frame has 2-3 layers instead of 8-9:

- `xr: stall guard: ... the HUD's parts on one band quad for 10 s` - then the parts come back;
  if the stalls come back with them, they are cut again for twice as long (up to 120 s).
- `xr: stall guard: ... the layers are NOT the cause; ... the guard off for the session` - the
  stalls went on with the fewer layers: the cause is elsewhere (GPU contention with the
  streamer's encoder, the game's frame rate uncapped, the network).

The guard is **off** by default since 2026-12-10 (`HudLayout.h`: it changes the HUD). hud.txt
`stall_guard = 1` tries it; `stall_guard = 0` keeps the parts always.

## The game's frame rate (2026-12-10 evening, fix/game-fps-cap)

### Does the stall follow present fps > 144? No.

Every `game: present fps` second of today's 11 logs (3,354 seconds) against whether xrEndFrame
stalled in that second or the one before (`end by layers ... N over 50 ms` in the 19:00 log, an
`xr starve` loop of 90 ms or more in the older ones):

| present fps | seconds | stalled |
|---|---|---|
| under 80 | 581 | 33 (6%) |
| 80-120 | 900 | 92 (10%) |
| 120-150 | 256 | 2 (1%) |
| 150-200 | 474 | 2 (0.4%) |
| 200 and more | 143 | 5 (3%) |

The stalls come when the game is slow (80-120 presents/s: heavy scenes, the GPU busy all the
time), not when it is fast. The worst stretch of the 19:00 session, 19:00:27-39 (`end 135.18/197.8
ms`, 5-10 images shown a second), had one layer (`[screen 1]`) and the game at a steady
`fps=97.8 .. 103.7`; the 18:38 stalls the same (`fps=93.0 .. 101.7`, `longest 113.2 ms`). The
stall does not slow the game (its rate is the same before and during), so it is not the stall
lowering the rate. A cap at 144 alone would not have touched any of those seconds.

What fits is the GPU being full, whatever the rate: an uncapped game is always GPU-bound, at 320
presents/s in a light menu and at 100 in a heavy fight, and Virtual Desktop's encoder (on the same
RX 9070 XT) has to find room in between. That is a hypothesis, not proven; the backoff below is
the A/B for it.

### The cap (xr/FpsCap.h, fps_cap.txt; on without the file)

- HeadTracking.cpp OnGameFrame, after the image is handed to the XR thread and just before the
  game's Present: the game's thread waits for the next deadline of a fixed grid (a
  high-resolution waitable timer for all but 0.8 ms, then a spin). Only while the XR session runs.
- The rate: 2 x the headset's with alternating eyes (one eye a present: 144 at 72 Hz), 1 x with
  one image or a whole pair a present (the flat screen, menus, native stereo). The headset's rate
  is followed live (a Quest switched 72 -> 90 -> 120 Hz): xrWaitFrame's predictedDisplayPeriod
  every frame, changed only after 30 frames in a row agree on a new rate (RefreshTracker), and
  XrEventDataDisplayRefreshRateChangedFB at once when the runtime has XR_FB_display_refresh_rate.
  `rate N` in fps_cap.txt overrides it.
- Why a free grid at the exact rate and not one locked to xrWaitFrame's phase: where in the
  headset's period a pair must be complete depends on how many frames the game has in flight on
  the GPU after Present, which we cannot see and which changes with load. A lock at the wrong
  phase stays wrong; a free grid at the runtime's own rate drifts only by clock skew and crosses a
  bad phase once in minutes. Late by up to one interval the grid keeps its phase (the next wait
  is shorter); later than that it starts again from now, so there is no catch-up burst.
- The backoff (the A/B for the GPU hypothesis) is **off by default**: see the owner's rule below.
  With `backoff on` in fps_cap.txt, two seconds in a row
  with 3+ stalled xrEndFrames lower the cap to 85% of the rate the game reached (never below 1 x
  the headset's rate) for 10 s, doubling each time the stalls come back, up to 120 s. Stalls on
  while lowered: `the game's GPU load is NOT the cause`, the backoff off for the session.

### The owner's rule: never lower the frame rate (2026-12-10)

Never ramp the frame rate down in the headset: it makes people motion sick. The cap stays at the
headset's rate, and the backoff stays off unless someone turns it on to test. The owner also caps
the game in its own settings.

### What to watch in the next session

- `fps cap: 144 presents/s (2 x 72 Hz, alternate eye)` at the start, `fps cap: 72 presents/s
  (1 x 72 Hz, one image a frame)` in menus and on the screen; `xr: headset rate 72.0 -> 90.0 Hz`
  then `fps cap: 180 ...` after a refresh change.
- `game: present fps=... cap=144 waited=2.31 ms`: menus no longer at 320; in play, if the game
  makes 100, `waited` is 0 and the cap changes nothing.
- Only with `backoff on`: `fps cap: backoff: ... lowered to 85` then either the `end by layers` lines stop (the GPU load
  was it; the `xr starve` lines back at about 72 shown) or `... NOT the cause` (look at the
  network, VD's encoder settings and bitrate, or the runtime next).

## Ranked causes and quick tests (2026-12-11)

Research only (no code changed). Public sources are cited by link; nothing from other mods or
from Virtual Desktop's internals was read. Our own evidence is the 11 logs of 2026-12-10, the
Virtual Desktop files on this PC (`C:\ProgramData\Virtual Desktop\OpenXR.log`,
`StreamerSettings.json`) and the bout recorder (`C:\Apps\tsushimavr-recordings\tools\rec_bout.sh`).

### What the logs add

Stalls of 90-300 ms (`xr starve ... longest` and `end by layers ... end avg/max`), loading
screens of 1 s and more left out:

| run | AA | game cap | median play fps | 100 ms steps | 200 ms steps | per minute |
|---|---|---|---|---|---|---|
| 17:10 (6.8 min) | SMAA | none | 112 | 0 | 0 | 0 |
| 17:36 (1.8 min) | SMAA | none | 68 | 2 | 0 | 1.1 |
| 17:49 (22.6 min) | SMAA | none | 93 | 18 | 0 | 0.8 |
| 18:26 (1.1 min) | SMAA | none | 110 | 0 | 0 | 0 |
| **18:37** (2.6 min) | SMAA | none | 102 | 35 | 14 | **19.0** |
| **18:59** (1.1 min) | SMAA | none | 103 | 21 | 15 | **33.2** |
| 19:24 (4.9 min) | SMAA | 72/144 | 72 | 16 | 0 | 3.3 |
| 19:40 (19.9 min) | FSR native AA | 72/144 | 72 | 11 | 0 | 0.6 |
| 20:00 (4.9 min) | FSR native AA | 72/144 | 73 | 7 | 0 | 1.4 |
| 20:06 (31.2 min) | FSR native AA | 72/144 | 72 | 64 | 0 | 2.0 |
| 20:38 (3.0 min) | FSR native AA | 72/144 | 72 | 3 | 0 | 1.0 |

- **FSR 4 / FSR native AA is not the cause.** The two runs that collapsed (18:37, 18:59) were on
  SMAA; FSR native AA came in at 19:40 and every FSR run was at 0.6-2 stalls a minute.
- **The 200 ms steps went away with the fps cap** (none after 19:24), and the rate fell from
  19-33 a minute to 1-3. But 17:49 was uncapped at 93 fps too and had 0.8 a minute, so the game's
  load alone does not explain the two bad runs. What else was different at 18:37-19:00 is not in
  our logs (scene, network, another program on the GPU).
- **The 100 ms steps remain with the cap, with the game idle much of each frame.** 20:19:29-31:
  `cap=72 waited=11-13 ms`, `[screen 1]` (one quad), `end 85.52/101.5 ms, 10 stalled`. In the
  20:06 run 51 of 79 stalled seconds were `[screen 1]` and 5 more `[menu 1]`-like screen sets:
  one image a frame, no alternating eyes, one layer.
- The steps are whole multiples of ~100 ms (97-102, 200, once 2 s). That is what a timed wait
  of 100 ms that is retried looks like (a fence or event the runtime waits on, with a timeout),
  not work that takes a variable time.
- From Virtual Desktop's own files: the streamer is 1.34.25 with VDXR 1.1.0; **the codec is
  H.264** (`"CodecName": "H.264"`); VDXR asks for 2688x2880 an eye with **`1.000 upscaling`**,
  so Snapdragon Game Super Resolution is **off** (its upscaling would lower that factor).
- The bout recorder is a **second AMD encoder session** for the whole run: `ffmpeg -f lavfi -i
  "ddagrab=output_idx=0:framerate=60,hwdownload,format=bgra" -c:v h264_amf -b:v 30M` (Desktop
  Duplication, a GPU-to-CPU copy of every desktop frame, then AMF H.264 at 60 fps). It also
  leaks: its loop only checks for the game between parts, so a part keeps recording into the next
  session. `bout278`-`bout280` (started 16:23, 16:35, 16:50) all closed at 17:09, `bout282`
  (17:37) and `bout283` (17:49) both at 18:25: up to three ffmpeg encoders at once, and
  `bout275_ffmpeg_errors.txt` has `Too many open duplication sessions`. `bout270/271` ended with
  `SubmitInput() failed with error 6`, which is `AMF_OUT_OF_MEMORY` in AMF's public
  [Result.h](https://github.com/GPUOpen-LibrariesAndSDKs/AMF/blob/master/amf/public/include/core/Result.h).
  The 18:37 and 18:59 runs had one recorder each, so this is not proven to be the cause either.

### The ranked causes

**1. Virtual Desktop's encode stage falling behind on the AMD encoder (H.264, high resolution).**
VDXR is Virtual Desktop's own OpenXR runtime ([UploadVR](https://uploadvr.com/virtual-desktops-vdxr-runtime));
the frame we hand it in `xrEndFrame` has to be converted and encoded before it goes over the
air. The OpenXR spec puts frame pacing in `xrWaitFrame`, and `xrEndFrame` is not meant to block
for long ([xrWaitFrame](https://registry.khronos.org/OpenXR/specs/1.1/man/html/xrWaitFrame.html);
a forum reply on runtimes that block in `xrEndFrame` because they record work on the swapchain
there: [Khronos forum](https://community.khronos.org/t/framepacing-understanding-xrendframe/111901)),
so a stall *in end* points at the runtime waiting on its own downstream work. AMD's H.264 encoder
is reported to jump from about 4 to 10 ms per frame above roughly 2700 pixels wide
([crayphish, AMD VR and encoding](https://crayphish.github.io/posts/amd-vr-and-encoding)); two
2688-wide eyes are far beyond that. A full GPU (uncapped game) makes it worse, which fits the
200 ms steps vanishing with the cap.
- *Test (1 min each, same spot in the game):* in the headset, Virtual Desktop > Streaming,
  switch the codec from H.264 to **HEVC**, then **AV1** (the RX 9070 XT encodes both). Do not
  touch the frame rate. Turn on the **performance overlay** for the run and watch which number
  jumps when the view hitches: encoding/"Codec" latency (this cause) or network (cause 4).
- *Confirms it:* `xr: end by layers (... N over 50 ms)` lines become rare or stop with HEVC/AV1
  while `game: present fps` stays the same; the overlay's encode time spikes with H.264 at the
  moments of the stalls.

**2. A second encoder and a desktop copy on the same GPU: our recorder, AMD's recording.**
Every bout runs ffmpeg ddagrab + `hwdownload` + `h264_amf` at 60 fps (above), sometimes two or
three at once. AMD users report that Instant Replay and Record Desktop in Adrenalin cause
hitching on their own ([AMD community](https://community.amd.com/t5/pc-drivers-software/relive-instant-replay-causing-game-stutter/m-p/654813/highlight/true)).
Both compete with Virtual Desktop's encoder (`libVirtualDesktopAMF.dll`) for the same video
engine and memory.
- *Test (2 min):* check Task Manager that **no stale `ffmpeg.exe`** is running from an earlier
  bout; record this run with a CPU encoder instead (`-c:v libx264 -preset ultrafast -b:v 30M`,
  so the run is still recorded), and in Adrenalin > Record & Stream turn **Instant Replay and
  Record Desktop off**.
- *Confirms it:* the stall rate in `end by layers` drops against the run before with
  `h264_amf`; no new `SubmitInput() failed` in `boutN_ffmpeg_errors.txt`. Whatever the result,
  rec_bout.sh should stop its ffmpeg when the game exits (a fix for later, not part of this
  research).

**3. The AMD driver and Adrenalin's per-game features.** A VRChat tester reports that on an RX
9070 XT the 26.x driver branch makes Virtual Desktop's encoder stall or stop while Steam Link and
PICO Connect were fine, and that a clean rollback removed the stutter
([VRChat feedback](https://feedback.vrchat.com/open-beta/p/testing-the-amd-stutter-workaround-on-the-rx-7900xt-rx-9070-xt)).
Adrenalin is known broken on this PC (its overlay blocks recording). Driver-level frame
features (Fluid Motion Frames, Chill, Boost, Anti-Lag, HYPR-RX which turns several on) change
when the game's frames reach the GPU queue, which the runtime then waits on.
- *Test (2 min):* note the Adrenalin version (Adrenalin > System); in the game's profile turn
  **HYPR-RX, Fluid Motion Frames, Chill, Boost and Anti-Lag off**, and the overlay / metrics off.
  If the version is 26.1.1 or newer and the stalls stay, a DDU clean install of the last 25.x
  is the longer test (not 1-2 min; ask first, it fights the "keep FSR 4" plan).
- *Confirms it:* stalls stop with the features off (`end by layers` rare); or they follow the
  driver version across runs.

**4. Wi-Fi and Virtual Desktop's bitrate control.** A 100 ms step is close to the usual Wi-Fi
beacon interval of 102.4 ms ([Beacon frame](https://en.wikipedia.org/wiki/Beacon_frame)), and
the two bad runs were in the evening (18:37-19:00) when neighbouring networks are busiest. If
the streamer's send queue backs up, the encoder and then the runtime wait.
- *Test (2 min):* halve the maximum bitrate in Virtual Desktop's streaming settings (and turn
  off automatic bitrate adjustment for the run), keep the frame rate; check the router is on a
  free 5/6 GHz channel with only the headset on it. With the overlay on, watch the network
  latency at a stall.
- *Confirms it:* the overlay's network latency spikes with each stall, and halving the bitrate
  cuts the `end by layers` count. If the counts do not move, rule the network out.

**5. Synchronous Spacewarp (SSW).** When SSW is set to engage automatically the runtime changes
how often it takes a frame when the game falls behind; that can show up as long waits. Virtual
Desktop's release notes have fixed SSW stutters before ("Fixed occasional stutter when switching
to VR with SSW enabled", 1.34.22, [releases](https://github.com/guygodin/VirtualDesktop/releases)).
- *Test (1 min):* Virtual Desktop > Streaming > SSW **Disabled** (the headset's rate stays 72).
- *Confirms it:* the stalls stop; with SSW on they come back when `xr starve` shows
  `most in wait` before them.

**6. Windows GPU scheduling (HAGS) and multiplane overlays (MPO).** Both change how the queues
of the game, the runtime and the encoder share the GPU
([Microsoft on HAGS](https://devblogs.microsoft.com/directx/hardware-accelerated-gpu-scheduling/)).
Public reports tying them to Virtual Desktop on RX 9000 are weak (one Meta forum user tried HAGS
off on a 9070 XT for a Link problem:
[Meta forum](https://communityforums.atmeta.com/other-troubleshooting-14/asw-failure-amd-rx-9070-xt-in-meta-link-pcvr-no-generated-frames-quest-3-171061)).
- *Test:* Settings > System > Display > Graphics > default settings > Hardware-accelerated GPU
  scheduling off, reboot (about 2 min with the reboot). MPO is a registry switch; only if HAGS
  shows something.
- *Confirms it:* stall counts against the run before.

**7. Our own frame pacing with alternating eyes (unlikely).** Most stalled seconds after the cap
are `[screen 1]` and menus: one image a frame, no alternating eyes, one layer; and our GPU work
is waited before release. No test needed beyond the ones above; if every test above leaves the
stalls, a run in native stereo or "matched pairs" is the check.

**Ruled out from the logs:** Snapdragon Game Super Resolution (off: `1.000 upscaling` in
VDXR's log); FSR native AA vs SMAA (the collapsed runs were SMAA); the layer count and held
images (above); the game's fps above 144 (above).

### The three tests to do first

1. **Codec H.264 -> HEVC (then AV1) with the performance overlay on**, one minute each in the
   same scene: tells encoder (cause 1) from network (cause 4) in one go.
2. **No `h264_amf` recorder and no Adrenalin recording**: kill stale `ffmpeg.exe`, record the run
   with libx264, Instant Replay/Record Desktop off (cause 2).
3. **Adrenalin game profile clean** (HYPR-RX, Fluid Motion Frames, Chill, Boost, Anti-Lag off)
   and note the driver version (cause 3).

For every test compare the `xr: end by layers (... N over 50 ms)` lines a minute and
`game: present fps` against the run before; the headset's rate stays at 72 Hz in all of them.
