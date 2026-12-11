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
