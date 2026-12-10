# xrEndFrame stalls in gameplay (2026-12-10)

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

hud.txt `stall_guard = 0` keeps the parts always.
