# The floating UI

> **Status (2026-12-10):** ✅ confirmed in the headset (README: the HUD on floating panels; menus, maps and loading on a floating screen). Open issues and the next plan: [UI-AUDIT.md](UI-AUDIT.md).

The owner, 2026-12-03: "we need that floating UI the CP2077 VR mod has". In the Cyberpunk
2077 PC VR mods, the menus, the map, the inventory, the dialogue choices and the loading
screens are shown on a big screen that floats in front of the player, fixed in the room and
placed in front of the head when it opens; and in play the HUD floats at a comfortable
depth, not glued to the eyes. It is readable and it does not make the player sick.

This is that, for Ghost of Tsushima. It is **on by default** (the owner's rule: every
gameplay feature ships on); `no_floating_ui.txt` in the game folder turns it off and gives
back the old screen. The launcher has it on its Picture page.

Code: `src/xr/FloatingUi.h` (the screen's placement, the switch's reasons, header only),
`src/xr/HudLayout.h` (the HUD's parts, header only), `src/xr/HeadTracking.cpp` (`ScreenLayer`,
`UpdateFloatingUi`, the frame's layers), `src/render/HudSplit.*` (the copy before the UI
pass), `src/xr/HudLayer.cpp` and `shaders/hud.hlsl` (the
HUD's image and quads), `src/game/CameraProbe.cpp` (`RenderedViewFor`, the reason each
image carries). Tests: `build\bin\floating_ui_selftest.exe`, `build\bin\hud_layout_selftest.exe`,
`build\bin\hud_split_selftest.exe`, `build\bin\highlight_selftest.exe` (the HUD shader makes a pipeline as DXIL and as DXBC).

## Why it is comfortable

Everything the floating UI shows is an OpenXR composition layer of its own (a cylinder or a
quad), not pixels drawn into the eye images. The runtime draws a layer at its place in the
room for each eye at the display's own rate and pose, so the screen stays perfectly still in
the room while the head moves, even when the game runs slower than the headset. A flat image
that moves with the head (what a menu used to be in many VR mods) is what makes players sick;
a still screen in a dark room is like a cinema.

## What each state looks like

| State | What the player sees |
|---|---|
| Play (the mod poses the camera from the head) | The game in VR. The HUD's five parts float 1.4 m away around the view (below), following the head lazily. |
| Pause menu, map, inventory, loading screen (the game does not pose its gameplay camera) | Black all around, and the game's whole image on a curved screen 2.4 m wide, 2.2 m away (about 62 degrees), its middle 10 degrees below the eyes. |
| Cutscene, dialogue, a scripted shot (the game's own camera) | The same screen, with the cutscene on it. |
| The headset's own menu, or the headset off (no focus) | The same screen. |

### The screen (menus, map, loading, cutscenes, dialogue)

- **Where:** in front of the head when it opens, facing the way the head faced (yaw only: it
  stands upright whatever the head's pitch or roll), 2.2 m away, its middle 10 degrees below
  the eyes, where the eyes rest when reading (it was 4 degrees in bout 126; the owner:
  "UI layout needs to be lower").
- **Fixed in the room:** while it is open it does not move with the head. Looking at a corner
  of the image is turning the head, as at a real screen.
- **Not lost:** turned more than 60 degrees away from it for 2 s, or walked more than 0.75 m
  away, it glides back in front, slowly (0.45 s).
- **No jumps:** closed for less than 1 s and opened again (the game flickers between play and
  a menu while one opens or closes), it opens where it was. Closed for longer, it is placed
  in front of the head again.
- **Curved:** a part of a cylinder whose axis goes through the eyes, so every column of the
  image is at the same distance and square to the eyes (a curved cinema screen); the corners
  are as sharp as the middle. A runtime without `XR_KHR_composition_layer_cylinder` gets a
  flat screen of the same size, tilted to face the eyes; near the middle the two agree to
  0.3 % (the self-test checks it).
- **Sharp:** its image is the eye image's (about 2000 pixels wide on current headsets): over
  62 degrees, about 33 pixels a degree, more than the headsets show.
- **Surround:** black. Nothing else is drawn while it is open.
- **Its shape:** the game window's (from the copied image's size), 16:9 for 2560 x 1440. A tall
  image keeps its shape (never cropped or squashed): the owner's 2688 x 2880 (an eye's size; the
  game lays its UI out for that 0.93:1 frame) is 2.4 x 2.57 m, 61 degrees tall, from +20 to -40
  degrees. `max_height` (degrees, 90: nothing narrowed) holds it lower by making it narrower
  (54: 2.10 x 2.24 m, +17 to -37, text 13 % smaller; 2026-12-15, for a headset A/B). The log says
  the size once per image size: `floating ui: the image 2688x2880 on a screen ...`.

All of these are numbers in `floating_screen.txt` (`name = number` lines, read again when
saved; `docs/STATUS.md` lists them): `distance`, `width`, `curve`, `drop`, `follow_angle`,
`follow_after` (0: only placed when it opens), `follow_move`, `reopen_gap`, `smooth`, `max_height`.

### The HUD in play

The game draws its HUD into its image, at the edges, where a headset shows it at the rim of
the lenses. There is no HUD-only image to take (`src/xr/HudLayout.h` says why). So the mod
draws the image's edges into an image of its own (`shaders/hud.hlsl`) and shows parts of it
on quads in front of the player:

| Part | From the image | Where it floats (from the HUD's anchor, the head's direction) |
|---|---|---|
| Bottom left: health, resolve, the tools, the bow's name | left 32 %, bottom 34 % | 15.6 degrees left, 26.5 below |
| Bottom right: prompts, arrows, the tool's count, the arrow's name | right 32 %, bottom 34 % | 15.6 degrees right, 26.5 below |
| Top left: the objective, notices | left 32 %, top 25 % | 15.6 degrees left, 2 above |
| Top right: pick-ups, the wind's prompts | right 32 %, top 25 % | 15.6 degrees right, 2 above |
| Subtitles | the middle 36 %, bottom 20 % | 28.3 degrees below |
| The prompt line (only in a fight, while Jin is low on health or downed) | the middle 36 %, from 55 to 66 % down | 20.7 degrees below |

- Where each part is follows from where it is in the image (`HudLayout.h PartYaw`,
  `PartPitch`; the numbers above are for `size = 46` and a 16:9 image): the bottom row's three
  parts meet edge to edge, as in the image, so what the game draws across them (the area's
  name) lines up. Until 2026-12-04 they were placed by hand (17 degrees out, the subtitles 29
  below) and the area's name broke at the seams (the owner, bout 153: "three quads wrapped into
  each other ... the area name isn't aligned perfectly"). `spread` other than 1 opens the
  seams again.

- Lower since bout 126 (the owner: "UI layout needs to be lower"): the bottom row was 21
  degrees below the head, the top row 5 above. The bottom row is now where the eyes glance
  down to a car's dashboard; the top row just above the line of sight, out of the middle.
  `bottom` and `top` in `hud.txt` move the rows (degrees, `-27` and `2`).
- 1.4 m away (a comfortable depth: not at the eyes, not lost in the world); each part as big
  as in the whole image shown 46 degrees wide, and facing the eyes, so its text is square to
  them.
- Only the HUD's own pixels, not the scene behind it (the HUD split, below).
- The middle of the view has nothing in it.
- Each part has a soft rim (1.2 % of the image), so it reads as a card, not a cut-out.
- The anchor follows the head lazily, as before: it stays while the head looks around a
  little, glides back when the head turns more than 30 degrees, or after 3 s looking
  elsewhere.
- `hud.txt` holds its numbers (`docs/STATUS.md`): `layout = 0` gives back the band (one quad
  with the edges and a clear middle); `spread` moves the parts further from or nearer to the
  middle. With the floating UI on, the HUD is shown whether or not `hud.txt` is there; with it
  off, only with `hud.txt`, as before.
- A runtime that takes fewer than 6 layers a frame gets the band (the log says how many it
  takes).

### The HUD split: only the HUD's own pixels

The owner, bout 126: "the camera it hooks should filter out anything not a HUD element". The
parts were rectangles cut from the game's image, so the scene behind the HUD showed on them.
The game draws its HUD into the same image as the scene, so the mod takes **the image just
before the game's UI pass** as well, and keeps only what that pass changed
(`src/render/HudSplit.*`, `src/render/HudSplitRules.h`, `shaders/hud.hlsl`,
`HudLayout.h MaskPixel`).

- **Finding the UI pass.** The draw trace of 2026-12-03 (`docs/GAME-DEPTH-PLAN.md`, 1.1)
  saw it: a depth buffer of the backbuffer's size, `D32_FLOAT_S8X24_UINT`, cleared late with
  the depth flag only (the scene's own depth is cleared with depth and stencil), then about
  138 draws, mostly instanced quads, into an `R8G8B8A8_UNORM` target of 2560x1440. That
  target is **the game's own image, not the backbuffer**: after the UI pass the game draws it
  into another target with one fullscreen triangle, and that into the swapchain's buffer in a
  list of its own (see "Clouds through the HUD" below). Hooks on the game's command lists
  (`ClearDepthStencilView`, `OMSetRenderTargets`, the draws, `ResourceBarrier`, `Close`; the
  device's view creation to know which resource a view is) see that clear, then a target of
  the backbuffer's size bound together with that depth: that target is the UI's.
- **The copies.** Before the first draw after that binding, the UI target is copied into a
  texture of the mod's own ("before"), in the game's own command list: a barrier from
  `RENDER_TARGET` to `COPY_SOURCE`, the copy, and back to `RENDER_TARGET` (the draw that
  follows needs it there, so that is its state). At the end of the pass the same target is
  copied again ("after"): before the first barrier of that list that moves the target out of
  its state (from the state the barrier names), or, if there is none, at the list's `Close`
  (still `RENDER_TARGET`). The pass's list moves between threads (bind and clear on one, the
  UI's draws on another, `Close` on the first), so the wait for the "after" copy is kept by
  list, not by thread. Nothing the game draws or reads is changed; the game's list gets those
  commands twice a frame. Both copies are of one target in one game frame, so they always
  match each other (also under alternate-eye rendering: the pair goes with the image whose
  present follows that frame). At present the pair goes into the capture slot next to the
  image itself (`FrameCapture.cpp`, SRVs at `kSlots + slot` and `2 * kSlots + slot`), and the
  headset's HUD image reads the pair: "after" as the post image and "before" as the pre image.
  The HUD's colours are thus the UI target's, from before the game's last full-screen pass.
- **The mask.** The UI blends over the scene: `post = a * ui + (1 - a) * pre`. A pixel that
  changed by more than `mask` (3 % in the channel that changed most) is HUD, fully from 4
  times that, so antialiased text keeps soft edges; its colour, premultiplied, is
  `post - (1 - a) * pre`, which is the UI's own part. A pixel the UI did not touch is clear,
  so the parts float with nothing around the health bar, the icons and the text. What the
  UI only darkens (black or near-black: the cutscene's letterbox bars, the subtitles' boxes,
  dark panels) is dropped (bout 131, below), so light text over such a box floats alone.
- **When there is no pair** with the split on (the game drew no HUD, so its UI pass had no
  draw and nothing was copied; a copy missed; the first images): **nothing** (bout 131,
  below), never the world. The log says `hud: nothing to show (the split has no pair: the
  game drew no HUD)` when that starts.
- **With the split off** (`no_hud_split.txt`, or turned off by a fault): the key
  (`key = 0.6` in `hud.txt`: darker pixels dropped) instead of the whole rectangle. The log
  says which: `hud: only what the game's UI pass drew (the HUD split)` or `hud: the key (no
  copy from before the UI pass)`.
- **Off:** `no_hud_split.txt` (or `no_floating_ui.txt`) in the game folder when the game
  starts: the hooks are not installed at all. In safe mode they are not either.
- **Cost:** four copies of the image a frame on the GPU (two in the game's list, two at
  present; about 15 MB each at 2560x1440, a fraction of a millisecond together), and two
  textures per capture slot (8 slots, about 240 MB).

### Clouds through the HUD (bout 128, 2026-12-04)

The owner, bout 128: "clouds coming through HUD". The log said why, every second of the
bout: `hud split: in the last second 210 UI depth clears, 210 backbuffer binds (0 with the UI
depth), 0 copies before the UI; 0 of 210 images had one (the HUD uses the key)`. The UI pass's
depth was found every frame, but it was never bound with the backbuffer, so no copy was ever
made and the HUD fell back to the brightness key (`key = 0.6`), which keeps every bright pixel:
the clouds and the sky inside the HUD's rectangles.

The draw trace of 2026-12-03 shows the frame's order: the scene and post-processing into a
2560x1440 `R8G8B8A8_UNORM` target (the game's own image), the UI pass into **that same
target** with the late D32S8 (bound three times, cleared once, then about 50 indexed quads on
another thread), then one fullscreen triangle from it into another 2560x1440 target, and last
a list of five quads into the swapchain's buffer, with no depth. The "backbuffer binds" the
log counted were that last list. So the rule "the backbuffer bound with the UI depth" could
never match.

The fix (`HudSplitRules.h UiPassBind`, `HudSplit.cpp`): the UI pass is any single-sample
target of the backbuffer's size bound with the UI depth; that target is copied before its
first UI draw and again at the end of the pass, and the HUD's mask compares those two
(`Pick` takes any target, and only a finished pair). Comparing "before" with the presented
backbuffer would not do: the game's last passes change every pixel a little, so the scene
would show through the mask again. `hud_split_selftest` replays the binds of one traced frame
(the three UI binds are found, the scene's, the post-processing's, the output's and the
swapchain's are not), and checks the pair's ring and the lists' waits.

**Bout 130: the first version of this fix crashed** right after the splash, on its first copy
(`tsushimavr.asi+0x115A5F`, `rax=0`, `r8=0`: a call through a null vtable entry with the
arguments of `CreateCommittedResource`). The game makes two D3D12 devices and drops the first;
the split kept the device pointer from its device hook, which saw only the first one, and so
made its first texture on a freed device (before bout 128's fix no copy was ever made, so that
pointer was never used). Now the device is taken from the UI target itself each time
(`GetDevice`); the ring remembers which device its textures are on and starts again on another
one; `Find` gives a pair only on the presenting device. Every copy also runs under a
structured-exception guard: a fault turns the split off for the session (`hud split: a fault
(0x...) in its copies: the split is off for this session, the HUD uses the key`) instead of
taking the game down, and descriptions of resources found through views are read guarded.
`hud_split_selftest` checks that nothing is assumed set up (no list, no target, a fault, the
dropped device, an empty ring: each skips the copy, and the HUD uses the key).

The log now says, once: `hud split: the UI pass draws into ... (2560x1440 format 28, the game's
own target, not a backbuffer)`, and once a second: `hud split: in the last second N UI depth
clears, B binds of a target with the UI depth, C copies before the UI and A after it (x at a
barrier, y at the list's end); X of Y images had the pair`, followed by the pairing of one
image: `hud split: pairing: image P shows entry E, before copied at frame F, after at frame G`
(both copies are of one ring entry, made in one list of one game frame: F and G are the same,
and F is below P).

**Bout 131: "a camera pointed up" in the HUD.** No crash, and most seconds said `200 of 200
images had the pair`. But from 10:09:32 to 10:09:44, during play, the log said `147 UI depth
clears, 147 binds of a target with the UI depth, 0 copies` and `hud: the key (no copy from
before the UI pass)`: the game was showing no HUD (the window has none then), so its UI pass
bound its target and drew nothing, no copy was made, and the HUD fell back to the brightness
key, which keeps every bright pixel of the world: the sky, in the top quads. The pairs
themselves were right (one entry, one list, one frame). The fix (`HudSplitRules.h Choose`,
`FrameCapture.cpp`, `HeadTracking.cpp RecordHud`): with the split working, an image without a
pair shows **nothing** (the same image bound as before and after: the mask finds no change,
every pixel clear); the key is used only when the split is off. `hud_split_selftest` checks
that no pair with the split on is nothing, never the key, and the pairing frames.

Left to watch: a full-screen effect drawn inside the UI pass (a vignette or a fade, if the game
has one there) changes the world's pixels in the pair too, and would show through the mask
where it is strong; the next headset test says whether any remains.

**Bout 131, subtitles on: black rectangles in the HUD, and the subtitles and the letterbox in
the eyes.** The owner: the subtitle text in the HUD was right, but with three black
rectangles around it; and the eyes still showed the subtitles and the cutscene's black bars.
- *Where they are drawn.* The recording (6:55 to 10:00) shows the bars, about 12 % of the
  height each, pure black, with the subtitle line in the bottom one. The log shows the UI pass
  drawing every frame of those cutscenes (one pair a frame), and the HUD's mask showed the
  bars as black rectangles; a bar drawn before the UI pass would be in both copies and so
  clear. So the bars (and any subtitle box) are drawn **in the UI pass**, over a full image of
  the scene, not a crop of the 3D view. (Not yet confirmed with a draw trace of a cutscene:
  `draw_trace.txt` during one would show it.) The three rectangles are the bottom bar in the
  three lower parts (bottom left, subtitles, bottom right).
- *The HUD* (`HudLayout.h MaskPixel`, `DarkOwn`; `shaders/hud.hlsl`): a change that only
  darkens is dropped. The UI's own colour is taken under the least alpha that explains the
  change (each channel that darkened needs `(pre - post) / pre`, each that brightened
  `(post - pre) / (1 - pre)`): a black bar or a black veil at 60 % comes out black, white
  text comes out white. Black to near-black UI (0.05 to 0.15 in the brightest channel) fades
  out. Dark HUD panels go too; the text, the icons and light panels stay.
- *The eyes* (`FrameCapture.cpp Submit`, `HudSplitRules.h CleanWorld`): when the view is the
  head's (not the floating screen, which needs menus and the map) and the image has its pair,
  the eyes get the UI target from **before** the UI pass instead of the presented image: no
  HUD, no subtitles, no bars, the scene under them whole. The subtitles are then only on the
  HUD's subtitle part (the lower middle quad, 29 degrees below). `no_clean_world.txt` turns
  it off (the launcher has it under Picture; the uninstaller removes it). The log says
  `hud split: the eyes get the world without the UI: ON` at start, and once a second
  `N gave the eyes the world without the UI`.
- *To watch:* the image from before the UI pass is the game's image before its last
  full-screen pass (into another target, then the swapchain). If that pass changes the
  colours (a brightness setting, sharpening, grain), the eyes may look a little different
  with the split than without, and could change when the HUD appears or goes (an image
  without UI has no pair and takes the presented one). `no_clean_world.txt` compares.

### The area banner (2026-12-04)

The owner, 2026-12-04: "When we cross areas, there's a HUD layer that makes this opaque. It
just messes up the view." And after bouts 152 and 153 (L3 pressed at the moments): "it almost
ping-pongs in your vision and brightens everything up ... I guess it's not truly see-through",
and "the HUD can never interrupt what the VR user sees, in a way where we still see the HUD
elements".

*What the logs say.* Bouts 140 to 151: the UI pass is always the same target and depth; in
play it binds its target with the UI depth twice a frame (three times for a few seconds after
each load, when the area's name shows, and in some fights), and every image had its pair
while the HUD was up. Bout 153, in the seconds the owner marked: `61 of 115 images had the
pair`, `25 of 117`, `71 of 115`: as the HUD faded in and out (and the area's name came and went)
half the images had no pair. An image without a pair gave **the eyes the presented image** (with
the UI, and after the game's last full-screen pass) and the next one, with a pair, the world
without the UI. With alternate-eye rendering each eye's images flipped between the two: the
ping-pong, and the UI's layer (the name, its backdrop) in the eyes on every other image. A UI
pass made no copy when it bound its target and drew nothing, so its image had no pair.

*The fixes* (confidence: the ping-pong, high, from the log; the opaque quads, medium, from the
code; `hud_trace.txt` below pins what the game draws):

- **Every UI pass gives a pair** (`HudSplitRules.h EmptyPassPair`, `HudSplit.cpp
  CopyEmptyPass`): a pass that bound the UI target with the UI depth and drew nothing is
  copied at its end (its list's `Close`, or a barrier that moves the target), into both halves
  of a pair (the world without the UI), unless its frame and target have a pair already. So
  the eyes get the world without the UI on every image in play, and the HUD's quads nothing
  for that image. A pass that draws later in the same frame still gets its own pair, which is
  newer, and `Pick` takes it. The log's line counts them: `E passes that drew nothing (both
  copies the world)`.
- **A layer over the whole image is not HUD** (since bout 202 a wash, below: `HudLayout.h FitWash`; until then `FitFullLayer`, `MaskPixelLayer`;
  `shaders/hud.hlsl`): a veil, fade or tint drawn in the UI pass changes every pixel of the
  pair, and the mask took the whole of the five quads for HUD (opaque, or a bright sheet). In
  play the middle of the image has no HUD, so 16 points around it (not at its very middle,
  where the bow's reticle is) tell a layer: when most changed, the shader fits the layer as
  `post = gain * pre + offset` in each channel and masks against the scene under it, so the
  layer is clear and the HUD and the name's letters over it stay. A layer that is no such
  line (a blur, a picture: the fit's error over 3 times `mask`) empties the quads while it is
  up: nothing, never a sheet. `full_layer = 0` in `hud.txt` turns this off. A small marker or
  the reticle in the middle is not a layer (3 of 16 points).
- **The bottom row lines up** (above).

What is left: a backdrop drawn only behind the name (not over the whole image), if it is light,
is kept on the quads as the game draws it, translucent as in the game; a dark one is dropped
(the black UI rule). The trace says which it is.

### Jin hit, the bow's names, the prompt line (bout 202, 2026-12-06)

The owner, after the fight of bout 202: "We gotta fix the hud though." The README's jank: "The
HUD can glitch when Jin is hit, and the game's prompts, door interacts and the objective marker
are not always shown in your eyes." What the recording (the game's window) and the log show,
video time from `bout202_part1_start.txt` (00:02:57.19):

| Video | What | Where it went in VR |
|---|---|---|
| 71.98, 73.70, 75.23, 79.12 s | **Jin hit**: the game washes the whole image red for about half a second, stronger at the top and the sides, the middle clearing first (72.25 s: the middle clear, the top still red), dark blood drops at the edges. Each is the moment the log has Jin's health drop (200 to 120, 40, 1, 0). The HUD's white text and the resolve's dots are not red in it, so the red is drawn before them. | Drawn in the UI pass (the likelier: the owner's "glitch"), the mask took it for HUD: red cards on the five quads, or empty quads while the old layer fit said "not a line". |
| 22 to 60 s, and whenever the bow is out | **"HALF BOW" and "ARROW"** on banners at 67 to 72 % of the height, the left and right edges | The bottom corners started at 70 %: each banner was cut, its top on the eyes (out of a fight) or nowhere (in one), its bottom on the quad. |
| 75 to 79 s | **"LOW HEALTH! PRESS (+) TO HEAL."**, the middle, 59 to 63 % down | In a fight the eyes are clean (no glints): nowhere. |
| 79.6 to 89 s | **"PRESS (+) TO SPEND 3 RESOLVE TO REVIVE."**, the same line (Jin downed at no health, 00:04:16.5 to 00:04:26.1) | Nowhere: the player could not see how to get up. |
| 22 s on | The guiding wind's "PIN" (the middle top, 8 to 18 % down) and the objective's marker | In the eyes only out of a fight; the game's fight flag was up from 00:03:19 (22 s, the bow drawn, no enemy in the census) to 00:04:59, so for the whole bout. |
| 119 s to 39:27 | The map, open for 34 minutes | On the screen, as it should be; the log called it `cutscene or dialogue (the game's own camera)`, not `menu, map or loading`. Only the log's word. |

The log itself is clean through the fight: every image had its pair (`105 of 105 images had the
pair`, one copy before and one after the UI pass a frame), no fault, no `nothing to show`.

*The fixes:*

- **A wash over the image is not HUD** (`HudLayout.h FitWash`, `WashStrength`,
  `PixelStrength`, `MaskPixelWash`; `shaders/hud.hlsl`). The old layer model (one gain and
  offset per channel, told by 16 points around the middle) could not follow a wash that is
  stronger at the edges, and missed one whose middle had cleared. The UI pass blends with
  `SRC_ALPHA / INV_SRC_ALPHA`, so a layer it draws is `post = pre + a(u, v) * (c - pre)`: one
  colour, a strength that changes over the image. 36 probes where the HUD is not (16 around
  the middle, 7 along the top and 7 along the bottom edge, 3 on each side, 1.5 % from the
  edge) find it: a wash is up when most of any one group changed; c is where the probes'
  lines from `pre` along their change meet (least squares, with a little lean towards where
  they went, for an even scene); each probe's strength is how far along its line it went; a
  pixel's strength is its own, kept within 0.25 of the probes' there (blended by nearness).
  So the red goes off the quads and the white text, the dots and any HUD whose change does not
  point at the red stay; a red HUD element (the health bar) is kept where the wash is weak
  (under a strong red wash it is red on red in the game's own image too). A layer that is no
  wash (a picture) empties the quads while it is up, as before. The probes are read once in
  the vertex shader (the same for every pixel, passed on `nointerpolation`), so each pixel no
  longer samples 32 probes. `full_layer = 0` in `hud.txt` still turns it off.
- **The bottom corners start at 66 % of the height** (`HudLayout.h Parts`), so the bow's and
  the arrow's banners are whole on the quads. A part is placed by where it is in the image, so
  what was in the corners stays where it was; the corners only reach 1 degree higher.
- **The prompt line** (`HudLayout.h PromptPart`, `xr/WorldUi.h PromptLine`, `PromptShare`,
  `HeadTracking.cpp PromptLineShare`): the middle 36 % from 55 to 66 % down, on a sixth quad 20.7
  degrees below the anchor (where it is in the image, above the subtitles), shown only where the
  eyes do not show the game's UI (a fight) and only while Jin is low on health (at or under 30 %
  of the most health seen, at least 200) or downed (his life state 2, or no health), eased over
  `prompts_ease`. Not always in a fight: the glints cross the middle of the view and would show
  on it. Jin's health and life state come from the camera update (`game/JinState.h`). The log:
  `hud: Jin needs the game's prompt line (low on health or downed) (health 40.0 of the most seen
  200.0, life state 0)`, `hud: the prompt line on its quad ...` and `... off its quad`. A runtime
  that takes 6 layers (the projection and the parts) and not 7 gets the parts without it.

*Confidence:* the wash fix, medium: the recording shows the red and its shape, and the old model
fails on it in the self-test, but no draw trace has seen a hit, so that the red is drawn in the
UI pass (and not in the game's post-processing, where it would be in the eyes and never on the
quads) is inferred from the owner's report. `hud_trace.txt` and L3 just after a hit pin it (a
full-screen draw in the UI pass's list while the red is up). The banners and the prompt line,
high: measured in the frames.

*Left:* the guiding wind's "PIN" and the objective's marker are still only in the eyes out of a
fight, and the game's fight flag (`+0x5AC & 0x20`) was up through all of bout 202 from the
moment the bow was drawn, with no census enemy near: whether the flag rises for an aware enemy
far off or for the drawn bow alone is not known; the log line `world ui: a FIGHT (the game's
flag 1, nearest census enemy -1.0 m ...)` says which signs it had. With the red no longer on the
quads, a hit has no red at all in VR when the red is drawn in the UI pass (the eyes are the world
without the UI); the haptics' damage thud is the cue.

### Jin hurt: the red kept off the HUD (2026-12-07)

The owner, 2026-12-07: "When you get hit, it flashes red in the VR view, which is correct. But
then after that, there's a slight delay and it seems to bleed into the UI." The research is in
`build/housekeeping/captures/HUD-RED-BLEED-2026-12-07.md`. In short:

- *The pairs are right.* `image P shows entry E` compares two counters (the image's frame and
  the ring's copy number); before and after are always copied in one frame and one list.
- *The flash is not in the UI pass:* it is in the eyes, which show the image from before it.
  The fix of bout 202 above assumed it was.
- *The red that reaches the HUD is the low-health vignette, drawn in the UI pass.* In four
  sessions the UI pass binds its target a fourth time on about one image in three, starting 2 to
  7 s after a hit that leaves Jin low on health and lasting while he is hurt (10 to 37 s). The
  vignette is red, strongest at the corners (the quads), pulses, and has the blood's texture:
  the wash's probes (the middle and the edges' middles) missed it or followed it only in part.
  Which draw it is was not traced (`hud_trace.txt` and L3 while Jin is hurt would say); every UI
  draw is the same full-viewport quad, so it cannot be left out by its draw call.

*The fix, the hit tint guard* (`src/render/HudTint.h`, `FrameCapture.cpp`, `HudLayout.h
TintKeep`, `shaders/hud.hlsl`): with each pair, 13 rows of both images (dense at the top and the
bottom) go to a readback buffer; a few images later the present thread samples every 16th pixel
(about 2,000 points). A **tint** is up when at least 10 % of the points changed along lines that
meet at one coloured colour (60 % of the changed points on them, the colour neither near black
nor grey; each line one vote, those that miss the estimate counting less, so the HUD's white text
does not pull it): the HUD's own changes are a few % and point elsewhere; the letterbox (black)
and the area banner's veil (grey) are not coloured and are left to the rules above. The guard
holds it 0.75 s past the last image that had it, over the pulses and the fade, with the colour of
the reading that covered the most. While it holds, the quads take the wash as up with the guard's
colour, are never emptied for a poor fit, and drop each pixel whose change is a move towards that
colour, with or without a move towards black (the vignette and its darker blood). White text, the
resolve's dots and gold icons need a move towards white and stay; a dark red HUD element is
dropped while a red tint is up. The eyes are not touched: the flash and the vignette stay in the
view. In `hud_tint_selftest`'s synthetic vignette the wash of bout 202 alone already clears a
strong vignette, but leaves 1,556 red pixels on the quads at 35 % and 259 at 20 % (its pulses and
its fade: the probes' groups fall under their cover); with the guard, none at any strength.

The log: `hud: hit tint kept out of the UI (N% of the screen, frame F; colour r g b, M% of the
changed points on its lines)` at most every 5 s, `hud: the hit tint is gone (kept out of the UI
for T s)`, and in the line once a second `... binds of a target with the UI depth (K on a frame's
second list) ...; N had a tint kept out of the UI`. K says whether the vignette's fourth bind is
on a list of its own (the pair's copies are made in one list). `no_hud_tint_guard.txt` in the
game folder at start turns the guard off (the launcher's development list; the uninstaller
removes it). Checked offline: `hud_tint_selftest` (the readings, the hold, the pixels, and a
synthetic vignette with the HUD over it: red left on the quads without the guard, none with it).

### The hit's flash through see-through grey UI (2026-12-10)

README "HUD stays clean when Jin is hit" was still open: the red flash of a hit showed on the HUD's
panels. Evidence: every `hud split` line in the logs since the guard went in says `0 had a tint
kept out of the UI`, hits included (game log 2026-12-09 20:24:02 and 20:24:04, health 150 to 103
to 56, the UI binds exactly 3 per UI depth clear, no fourth bind); `hud_tint_selftest` shows a red
flash drawn in the UI pass is read as a tint. So the flash is drawn before the UI pass (as the
owner sees it in the eyes, which show that image) and the guard has nothing to remove. Bout 263
(part1, 449 s, the bear) shows the game's own image: a dark see-through panel behind the health
and resolve, red under it while the flash is up.

The way in is MaskPixel's formula. Its alpha is how much a pixel changed (3 % to 12 %), not how
opaque the UI is, and its colour is `post - (1 - a) pre`. A grey UI element of alpha k drawn over
the world changes a dark scene little (a near 0: not on the quads) but a bright red one a lot
(a = 1), and then the quad shows `post` itself: (1 - k) of the red world, opaque. In numbers, a
panel of grey 0.15 at 50 % over the flash (0.70, 0.10, 0.08) gave (0.43, 0.13, 0.12) at alpha 1.

*The fix* (`HudLayout.h FitNeutral`, `NeutralUi`, `shaders/hud.hlsl`): the HUD is mostly grey,
and a grey UI fits `post - pre = s - alpha pre` (s = alpha g) per pixel, by least squares, where
pre's channels spread (a coloured world). Where it fits (alpha 0.02 to 1.1, g 0 to 1, what is left
under 15 to 30 % of the change), the quad gets that grey at that alpha (never above MaskPixel's):
the panel above becomes grey 0.075 at 50 %, no red. White text, grey icons and opaque UI are as
before; coloured UI (the red health bar, gold icons) does not fit and keeps MaskPixel's; over a
grey world nothing changes. Only the quads (the eyes show the world under the UI anyway). On with
the hit tint guard: `no_hud_tint_guard.txt` turns both off. Side effect: see-through grey panels
over other coloured scenes (a blue sky) are see-through on the quads too, instead of carrying the
sky's colour.

*Log* (FrameCapture.cpp, `HudTint.h Survey`), at most every 5 s while a reading has 15 % of its
points red: `hud: a red image (frame F): X% of the points red before the UI pass, Y% after it (in
the world, before the UI pass | only in the UI pass); the UI pass changed C%, as a tint S% ...;
see-through grey UI over it at P% of the points, red on the quads up to R0 without the fit, R1
with it (the fit on)`. It says which image the red is in, and what the fit took off.

*Confidence:* the mechanism, high offline (the selftest's numbers, the frames); that it is all of
the red the owner sees, medium until the headset: if `red before the UI pass` is low and `only in
the UI pass` shows, the red is a UI-pass tint the guard's thresholds missed instead.
Checked offline: `hud_tint_selftest` (the fit's numbers, coloured UI untouched, the quads with the
vignette and the fit on, the survey, the shader's lines).

### Full-screen layers in the UI pass: corner blood and "twigs" (2026-12-15)

The owner (headset): "VR HUD still draws corner blood and twigs from trees." The 212 traces of
2026-12-10 (`D:/TsushimaVR-recordings/hud_traces-2026-12-10`) show the game drawing a
**full-screen layer in the UI pass**: one triangle of 3 vertices, one instance, not indexed,
straight-alpha over (`blend 1 5 6 1`), with the UI depth. It comes in two places:

- **On a list of its own** (a frame's second list that binds the UI target with the UI depth):
  `hud_trace_14307500.log` frames 23430 to 23441 read `list A: bind, clear; list B: bind,
  FULLSCREEN; list A: bind, 14 quads, 2 text runs, 2 quads, 3 text runs`. The split's pair was
  started by the first draw after a UI bind on any list, so it was made on list B around the
  triangle alone: the HUD's quads showed only the full-screen layer (blood strongest at the
  corners, and whatever picture it carries, the "twigs"), and none of the HUD.
- **Last on the HUD's own list**, after its quads and text (`hud_trace_14307500.log` 23666 to
  23671, `hud_trace_10752671.log` 2190 to 2193): the "after" copy at the list's Close had the
  layer over the HUD.

The hit tint guard (above) could not catch either: it needs a coloured tint over 10 % of the
screen along lines meeting at one colour, and the layer with a picture in it is not one (the
log of 2026-12-15 13:29 to 14:13: `0 had a tint kept out of the UI` in every line).

**The fix** (`HudSplitRules.h ScreenEffectDraw`, `AtUiDraw`; `HudSplit.cpp UiDraw`): such a
draw never starts the pair (the wait goes on to the HUD's first quad), and on a list whose pair
is open it ends the pair (the "after" copy is recorded just before it). No widget is drawn so:
text runs are lists of 6 vertices a glyph, quads are indexed. Nothing the game draws changes:
the layer stays in the game's image. The damage feedback in VR is left to the mod's own view-edge effects
(`combat fx`, the comfort vignette), not the HUD. Log: once `hud split: a full-screen layer in the UI pass ... kept
out of the HUD`, and in the 10 s line `N full-screen layers in the UI pass kept out of the HUD
(B before its first draw, E ending its pair), L UI draws after one left out` (L should stay 0:
the traces never had a HUD draw after the layer). `hud_split_selftest` replays those frames.

### Prompts in the world, out of a fight (bout 174, 2026-12-04)

The owner, bout 174: "You can't see quest objectives, and you can't see where the interact
symbols are. We need those on for now, since we don't have the VR implementation for them."
The clean world (above) takes the game's whole UI layer out of the eyes, and the quads only show
the image's edges, so what the game draws **in the world** was nowhere: the interact prompts over
things, the objective's marker and its distance, the guiding wind's prompts, the enemies'
awareness meters over their heads (which also made sneaking blind: docs/SNEAK.md).

*What it does* (`src/xr/WorldUi.h`, `HeadTracking.cpp WorldUiShare` and the eye loop,
`HudLayer.cpp RecordEyes`, `shaders/hud.hlsl`):

- **Out of a fight**, each eye gets the UI pass's own pixels drawn over its clean world again:
  the same shader and mask as the quads (only what the UI pass changed; no black bars or boxes;
  a layer over the whole image, the area banner's, taken out), blended premultiplied over the
  eye. Only **outside the quads' parts** (`mask.w = 1`: the middle of the image), so the HUD is
  never shown twice: the edges stay on the quads, the world's prompts are where the game drew
  them. With the HUD's quads off (no floating UI and no `hud.txt`), the whole image (`mask.w =
  2`).
- **In a fight** the eyes go back to the clean world: no glints and no telegraphs in VR
  (docs/COMBAT-DESIGN.md). A fight is the game's fight flag on Jin (`+0x5AC & 0x20`, the one
  the combat pace reads: `roommove::GameFight`), or an enemy of the census within
  `fight_radius` (15 m), or one attacking; it lasts 3 s after its last sign, so the UI does not
  blink in a fight's lulls. Unaware enemies are not in the census: sneaking keeps the prompts
  (the assassination prompt, the awareness meters).
- **Eased**: the UI's share goes from 0 to 1 (and back) over `prompts_ease` (0.3 s), smoothed at
  both ends, so it never pops.
- **Each eye its own:** the eyes' images are the game's camera for each eye (AER), and the UI
  pass of each image drew its markers for that camera, so the marker of one eye's image is
  where the world is in that eye. The pair used is the image's own (`capture::Frame`:
  `clean` and `beforeUi`, the SRVs at `kSlots + slot` and `2 * kSlots + slot`).
- Only on images that are the head's view with the world without the UI (`clean`) and their
  pair; with `no_clean_world.txt` the eyes have the presented image (with its UI) as before.

*Settings* in `hud.txt`: `prompts` (1; 0 keeps the eyes clean always), `fight_clean` (1; 0 keeps
the UI in fights too, glints and all), `fight_radius` (m, 15), `prompts_ease` (s, 0.3). The log:
`world ui: no fight: the game's prompts and markers in the eyes again ...`, `world ui: a FIGHT
(the game's flag 1, nearest census enemy 6.2 m, 1 attacking): the eyes go back to the world
without the UI (no glints)`, and `hud: the eyes' UI pipeline ready` the first time it draws.

### The pop-ups and the banner at the right (bout 257, 2026-12-09)

The owner: "The pop-up UI elements need to be shrunken by like 75%. And the horizontal banner
that pops up on the right side needs to be brought in and shrunk down." Two regions of the
image now have quads of their own (HudLayout.h `PopupPart`, `BannerPart`; the shader leaves
them out of the eyes): the pop-ups at the top in the middle (u 0.32-0.68, v 0.14-0.32: the
area's name) and the banner at the right (u 0.65-1.00, v 0.36-0.72: "EXPLORING TSUSHIMA",
notices, new-item cards, the bow's names; the bottom right now starts at v 0.72 and the prompt
line is u 0.35-0.65). Each is shown as if the whole image were `scale` times the eyes' width,
never under `popup_min` degrees: `popup_scale` (0.25; 0 leaves them in the eyes),
`banner_scale` (0.25), `popup_min` (40 degrees, so the text stays readable), `banner_yaw`
(18 degrees right of the anchor, at the eyes' level). The pop-ups stay where they are in the
image, shrunk towards the anchor. Logged once: `hud: banner u ... -> ... deg wide ...`.

Bout 258 (the owner: "the glitch is still there ... now it's cut two ways"): the new-item card
("ARCHERY MASTER'S ATTIRE") fills the middle of the image, so the pop-ups' region took its
diamond's top, the banner's its right-hand arrow (18 degrees off to the right) and the
subtitles' its lower rule. Now each region looks at its edges every frame (HudLayout.h `Seams`,
`Whole`; the vertex shader samples them): UI that crosses an edge (brighter just inside and just
outside it, at the same place) leaves that region in the eyes for that frame, its quad empty. A
card (8 or more crossings of the pop-ups' edges, or both the pop-ups' and the banner's edges
crossed) leaves the banner, the subtitles and the bottom corners in the eyes too, so the card is
whole, once. The area's name and "EXPLORING TSUSHIMA" cross nothing and stay on their quads. The
banner's yaw is logged as degrees right of the anchor.

Bout 266 (the owner: "when the UI levels up ... it flickers back and forth really fast ... it's
too big and needs to be shrunk down"): a card fades and scales in, so its edges crossed the seams
one frame and not the next, and it jumped between the eyes (full size) and the small quads every
frame. The shader keeps nothing between frames, so the seams' sums are now drawn into a 1 x 1
float target, read back three frames later (xr/HudLayer.cpp, the probe) and held on the CPU
(HudLayout.h `CrossHold`): a crossing moves its region after `card_frames` frames in a row (2)
and it stays moved until `card_hold` s (1.0) after it was last seen; the shader still moves a
region at once on its own crossing, it only comes back late. A held card goes on a quad of its
own (`CardPart` and `CardFoot`, the box u 0.14-0.86, v 0.25-0.97), shrunk like the pop-ups:
`card_scale` (0.55 of the eyes' width for the whole image, never under `popup_min`; 0 leaves the
card in the eyes, as before). While it is held only the top corners keep their quads (the others'
rectangles meet the card's); the eyes leave the card out from its first frame. Logged: `hud: a
card held on its own quad` / `gone`. Also bout 266 ("still getting the red flash on the VR HUD"):
the log showed the hit tint guard holding nothing after the hit, and the banner's, pop-ups',
prompt line's and card's quads now show the middle of the image, which only the eyes showed
before; there a change that only went up in red is dropped from the quads (white, grey and gold
UI also goes up in green and stays).

*Checked offline:* `world_ui_selftest` (the fight's signs and hold, the ease, the shader's
`where` for each mode, the settings, the shader's lines). *To check in the headset:* an interact
prompt (a door, an item) and the objective's marker sit on the thing in both eyes (one eye
against the other in the recording, the eye tag); no glint when an enemy attacks; the UI fades
(not pops) as a fight starts and ends; nothing of the HUD twice at the quads' edges.

### hud_trace.txt: what the game drew, around an L3 press

`hud_trace.txt` in the game folder when the game starts (the launcher's Debug tab, Rendering)
keeps the last seconds of the passes in memory, and **L3** writes those from 3 s before the
press to 5 s after it to `hud_trace_<n>.log` in the game folder (5 s later, from a thread of
its own; one at a time, 6 s apart). The owner presses L3 when the view goes wrong (the area's
name). Lines, in time from the press, with the game frame, the thread and the list:

- `BIND`: every bind of a target of the backbuffer's size, or with the UI pass's depth or
  target: the target, its size and format, the depth, and `ui-depth`, `ui-target`,
  `ui-bind` (the split's rule matched), `no-depth`, `BACKBUFFER`.
- `DRAW`: the draws after a UI bind, a bind of the UI target, or a full-size bind with no
  depth (not the scene's thousands): count x instances, `indexed` or `indirect`, the pipeline
  and its first target's blend (`on src dst op / alpha's / mask`, D3D12's numbers; `?` for a
  pipeline made another way), the viewport, `covers` (the whole target) and `FULLSCREEN` (one
  triangle over it).
- `CLEAR_DEPTH` (the UI depth), `CLEAR_RTV` (full-size targets), `BARRIER` (the UI target's,
  states before and after), `CLOSE`, `RESET`, `COPY_BEFORE`, `COPY_AFTER` (the split's copies,
  with the ring entry), `PRESENT` (each image and the entry of its pair, 0 for none), `EYES`
  (what the eyes got).

With the file the split also hooks the command lists' viewport, pipeline and colour-clear
calls and the device's `CreateGraphicsPipelineState`; without it none of that is installed.
The trace takes about 30 MB while on. The log says `hud split: hud_trace.txt ON ...` at start,
`hud split: hud_trace: L3 ...` at a press and `... written, N events` when it is written.

### The flat UI when the game waits (flat_ui.txt, 2026-12-11)

The owner, 2026-12-11: "We need that flat screen UI showing up in the XR view ... figure out how
to get the flat screen to show up on the XR view." In play the eyes get the world without the
game's UI (the HUD split's CleanWorld) and the HUD's parts on quads; a modal card, a tutorial's
time stop, a confirm box or a choice was on the flat window but not in the headset (the release
notes' known issue: "Item pop-ups ... show on the flat screen but not in the headset. If the game
seems to pause or wait for you, just keep pressing A").

Now, while the game waits for the player in play, the headset shows the **game's whole flat
image, its UI pass composited as the window shows it**, on the floating screen in front of the
player (placed, followed and curved as for menus), and goes back to Jin's eyes when it is
dismissed. The image is the HUD split's copy from after the UI pass (`capture::Frame` SRV
`2 * kSlots + slot`), since the slot itself holds the world without the UI; the head's overlays
(highlights, gadget meshes, sparks, the game's UI in the eyes, the vignette, the VR menu, the
proxy body) are left off it. The same image now also goes on the screen for a game menu screen
up in play (menu_button.txt `screen`, e.g. 85 ToolUnlockFullscreen with its menu active), which
before showed the clean world without the card.

What counts as the game waiting (`src/xr/FlatUi.h`, all logged by name):

| Trigger | Source |
|---|---|
| a modal screen up: 73 HaikuMenu, 74 PlayerChoiceMenu, 75 StartMissionMenu, 76 SurveyLandscapeMenu, 77 MissionFail, 82 ConfirmationPopup, 83 RewardCelebration, 85 ToolUnlockFullscreen, 86 UpsellNotification, 87 LegendsInvite (a CMenu: its menu active; any other: shown and active); never a card the mod closes at once (Progression.h `FastClose`: 83/85 not pausing, or with item_banner.txt on; 2026-12-15, a kill's reward card took the headset for 1.8 s) | `gamemenu::ModalScreen()`, read every image on the game's thread (GameMenuGame.cpp) |
| a game menu screen on the floating screen | `ingamemenu::GameMenuScreen()` |
| the game's time stopped in play for 0.5 s (a tutorial's prompt) | `freeze::Prompt` (FreezePrompt.h), input thread |
| a script's prompt stop standing in play (a new item's card) | `promptstop::Standing()` (PromptStopGame.cpp) |
| a card on the HUD (the card detection, `hud::kCrossCard`) | `hudlayer::CardHeld()`; in `auto` it only keeps the screen up after another trigger, at most 8 s |

A trigger must stand 300 ms first (a card the mod stamps out in 100-150 ms, item_banner.txt,
never shows it), and the screen stays 600 ms after the last one, so a card followed by the next
does not flicker. Never while the mod's own VR menu is up, and nothing to decide out of play
(menus, the map and cutscenes are on the screen anyway).

`flat_ui.txt` (launcher, Picture page): no file or `auto`: as above. `always`: a card on the HUD
alone shows it too (the card detection has false hits, UI-AUDIT.md I-5, so this can cover play
for a second; not with game_hud.txt `off`, where the player asked for no game HUD). `never`: the
headset as before. game_hud.txt (our HUD choice) is otherwise left as it is: the flat screen is
only up while the game waits for input, and the HUD's quads come back with Jin's eyes.

Log lines:

- `flat ui: auto (flat_ui.txt: no file, the default): ...` at start and when the file changes.
- `flat ui: SHOWN: the game's flat image on the floating screen (the game waits: a modal screen
  (ToolUnlockFullscreen), the game's time stopped in play (a prompt waits))`.
- `flat ui: held by a card on the HUD` when what holds it changes.
- `flat ui: hidden: back to Jin's eyes (dismissed)` (or `out of play`, `the mod's VR menu is up`).
- `floating ui: play -> the game waits for the player (a card, a prompt, a game menu in play)`.

Tests: `build\bin\flat_ui_selftest.exe` (the words, the modal screens by name, the triggers, the
settle, the hold, the card's cap, `never`, out of play), and launcher_selftest (the setting).
Not headset-tested yet: see the test step below.

## When it switches, and the log

Each game image carries the reason it is not shown from the head (`floatui::Why`,
`capture::RenderedView::why`), set where the camera is posed:

| Reason in the log | When |
|---|---|
| `play` | The mod posed the gameplay camera from the head. |
| `menu, map or loading (no gameplay camera)` | No camera record at all for the image. |
| `menu, map or loading (camera not posed for a while)` | The newest camera record is more than 30 images older than the image: the game stopped posing its camera. New with the floating UI: before, such an image was shown from the last pose the mod set, as if the head were still there. |
| `cutscene or dialogue (the game's own camera)` | The game's main camera was set from a place that is not the gameplay camera's (`CameraKind::Scripted`). |
| `cutscene_hold.txt` | That file is there. |
| `the headset has no focus` | The OpenXR session lost focus. |
| `camera or head not readable` | The gameplay camera was there but its numbers or the head could not be read. |

Log lines (all start with `floating ui:`):

- `floating ui: ON (no_floating_ui.txt turns it off)` and the screen's numbers, at start and
  when `floating_screen.txt` is saved.
- `floating ui: play -> cutscene or dialogue (the game's own camera) (after 12.3 s)`: each
  switch, with the time in the state before it.
- `floating ui: flickering between play and the screen (5 switches in a second; ...)`: once,
  instead of a line a switch, while it flickers.
- `floating ui: screen placed in front of the head (...)`, `... opened where it was ...`,
  `... closed ...`, `... gliding back in front ...`: the screen's moves, with its yaw and
  place.
- `xr: cylinder layers available (the floating UI's screen is curved)` or `not offered`,
  and `xr: the runtime takes up to N layers a frame`, at start.
- `hud: settings ... layout=parts spread=1.00 bottom=-27 deg top=2 deg mask=0.030` when the
  HUD's numbers are read.
- `hud split: ON ...` at start; `hud split: device hooks rtv=1 dsv=1` and `hud split: command
  list vtable ... hooked (8 of 8)`; `hud split: backbuffer ...`; `hud split: the UI pass's
  depth is ...` when the clear is first seen; `hud split: the UI pass draws into ...` when its
  target is first seen; `hud split: before-UI texture N made` and `after-UI texture N made`.
- Once a second while an image lacks the pair, else every 10 s (since the UI audit, 2026-12-10): `hud split: in the last S s N UI depth clears, B binds of a target with
  the UI depth, C copies before the UI and A after it (x at a barrier, y at the list's end),
  E passes that drew nothing (both copies the world); X of Y images had the pair`. This line says whether the rules found the pass: if the clears
  are 0 the pass's depth is not the one the trace saw; if B is 0 the UI's target is not of the
  backbuffer's size; if A is below C the pass's end was missed (a split barrier, or the list
  reset without `Close`); X near Y is the goal while the game shows its HUD (with the HUD
  hidden the pass draws nothing: C is 0 and the quads show nothing).

## What was checked offline

- The screen's placement (opening, keeping its place through a flicker, placing again after
  `reopen_gap`, gliding back after a turn or a walk, never for a look at a corner, the short
  way across the back), the flat and the curved forms (where they are, that they face the
  eyes, the curved mapping's middle, ends and top, and that the two agree near the middle),
  the settings file, the stale-camera rule and the log's flicker count:
  `floating_ui_selftest` (104 checks).
- The wash over the image (none, a few markers, a veil, a fade, bout 202's red hit stronger at
  the edges, its tail with the middle clear, the top alone, an even scene, a picture that is no
  wash; the white text and the health bar kept), the bottom row edge to edge, and that the
  shader has the same probes, groups and numbers: `hud_layout_selftest`.
- The prompt line (low at 40 and 1 of 200, downed, never dead, the most seen, its share only
  where the eyes are clean, its part clear of the others and in the shader):
  `world_ui_selftest`.
- The empty pass's pair (one a frame, never over a real pair, a later real pair still made and
  taken), and hud_trace's rules (the window, one at a time, which draws, full-screen, the
  blend's packing): `hud_split_selftest`.
- The HUD's parts (inside the image, none over its middle, no two overlapping, each at the
  HUD's distance facing the eyes, the same size as in the band, the image's shape kept, the
  spread, following the anchor), the soft rim, and that `shaders/hud.hlsl` has the same
  rectangles and is straight code (no loops, branches or discard), the lower rows and their
  settings, and the mask (the scene alone is clear, noise is clear, an opaque HUD pixel is
  kept in its own colour, a blended one without the scene's part, black bars and black or
  translucent black boxes dropped while the text on them stays, soft rims stay
  premultiplied): `hud_layout_selftest` (235 checks).
- The HUD split's rules (which clear and which binding start the UI pass, against the
  trace's other depth buffers and the binds of one traced frame; which pair belongs to which
  presented image, only finished pairs, one pair a frame; the lists' waits for the "after"
  copy; nothing assumed set up; no pair is nothing, never the key; when the eyes get the world without the UI): `hud_split_selftest` (111 checks).
- The HUD shader (now with the copy at t1) makes a pipeline as DXIL and as DXBC on the
  software device: `highlight_selftest`.
- The launcher's table, and that the uninstall script removes `no_floating_ui.txt`,
  `floating_screen.txt` and `no_hud_split.txt`: `launcher_selftest`.

## What needs a headset test

Bout 126 saw the first version: the layout too high, and the scene showing on the HUD's
parts. Nothing since then has been seen in a headset. In particular:

00000. **The flat UI when the game waits (flat_ui.txt, 2026-12-11).** Start a new game (or get
   a new item, a tutorial prompt or a confirm box). When the game stops for a card or a prompt,
   the headset shows the flat window's image, card and all, on the floating screen within about
   half a second; press what the card asks (A), and Jin's eyes come back. The log has
   `flat ui: SHOWN: ... (the game waits: ...)` and then `flat ui: hidden: back to Jin's eyes
   (dismissed)`. In normal play (no card) the screen never comes up.

0000. **Jin hurt: the red kept off the HUD (2026-12-07).** In a fight, take hits until Jin is
   low on health (the game's "LOW HEALTH" line). The flash shows in the view as before; after
   it, no red on the HUD's panels (health, resolve, tools, the objective), and the panels do not
   go empty while Jin is hurt. The log has `hud: hit tint kept out of the UI` a few seconds after
   the hit and `N had a tint kept out of the UI` in the lines that follow. If red remains, put
   `hud_trace.txt` in the game folder before the game starts and press L3 while Jin is hurt.

000. **Jin hit, the bow's names, the prompt line (bout 202, 2026-12-06).** With the recording
   on, and `hud_trace.txt` in the game folder (launcher, Debug, Rendering) before the game
   starts. Load a save near enemies, in daylight. (1) Draw the bow and switch arrows: "HALF BOW"
   and "ARROW" are whole on the bottom quads, not cut at their top. (2) Let an enemy hit Jin
   three or four times: when the red flashes, the quads show no red card or red rim, the
   health bar and the resolve's dots stay, and the quads do not go empty. Press L3 right after
   one hit (while the red is still up): `hud_trace_<n>.log` appears 5 s later; send it with the
   log. (3) At low health, still in the fight: "LOW HEALTH! PRESS (+) TO HEAL." floats below
   the middle of the view (about 20 degrees down, above the subtitles), and the log says `hud:
   Jin needs the game's prompt line` and `hud: the prompt line on its quad`. (4) Let Jin go
   down: "PRESS (+) TO SPEND 3 RESOLVE TO REVIVE." is on the same quad; revive. After healing
   above 30 % the quad goes (`off its quad`). (5) Out of a fight: no sixth quad; the prompts are
   in the eyes as before. If red still shows on the quads, try `full_layer = 0` in `hud.txt`
   once to compare and say which was better. Then remove `hud_trace.txt`.
00. **The area banner (2026-12-04).** Put `hud_trace.txt` in the game folder (launcher, Debug,
   Rendering) before starting the game, with the recording on. Load a save and ride across an
   area's border (or fast-travel) so the area's name shows, in daylight. Pass: no flicker
   between the eyes and no brightening when the name or the HUD comes and goes; the eyes never
   show the HUD or the name over the world; the HUD's quads show the name's letters lined up
   across the three bottom parts (no step at the seams) with no opaque or bright sheet; the
   HUD's own elements still show. The log once a second: `X of Y images had the pair` with X
   equal to Y in play, and `N gave the eyes the world without the UI` the same. Press L3 once
   while the name is up (and again if anything still looks wrong): `hud_trace_<n>.log` appears
   in the game folder 5 s later; send it with the log. Then remove `hud_trace.txt`.
   If the eyes look darker or brighter than before in play, try `no_clean_world.txt` once to
   compare; if the quads go empty while the name is up, try `full_layer = 0` in `hud.txt`.
0. **The HUD split** (the riskiest part; bout 128 showed clouds through the HUD because no
   copy was ever made, fixed since: "Clouds through the HUD" above). Test: start the game
   with the recording on, play outdoors under a bright, cloudy sky with the health bar and
   the icons up, look at the HUD's parts against the sky and against dark ground, then open
   and close the map once. Pass: the log has `hud split: the UI pass draws into ... the
   game's own target`, and once a second B, C and A all about one a frame and `X of Y images
   had the pair` near all (not `(the HUD uses the key)`); `hud: only what the game's UI pass
   drew (the HUD split)`; the HUD's parts show only the health bar, icons and text, with no
   clouds or sky around them; nothing in the game's own window changes (no flicker, no black
   frame, no lost HUD in the window); no frame-time change. The copies add barriers on the
   game's UI target in the game's own command list; a wrong state there is undefined
   behaviour in D3D12, so a crash, a GPU hang at load or a broken window image means
   `no_hud_split.txt` first, and the log's `(x at a barrier, y at the list's end)` says which
   end of the pass was used.
   Then, with subtitles on in the game's options, play the intro's first cutscenes
   (letterboxed, with spoken lines). Pass: the eyes show the scene whole, with no black bars
   and no subtitles, and the log says `N gave the eyes the world without the UI` about one a
   frame; the subtitle line floats alone on the lower middle quad, with no black rectangles
   around it; in play the health bar and icons are on their quads and not in the eyes; the
   eyes' brightness does not jump when the HUD appears or goes (if it does, say so, and try
   `no_clean_world.txt` to compare).

1. Whether the pause menu, the map and the inventory really stop the gameplay camera (if
   the game keeps posing it under a menu, the menu stays in the VR view with the HUD's parts,
   as before; the log then says `play` while the menu is open).
2. That the runtime draws the cylinder the right way round and at the right height (the
   spec puts the image's middle on the pose's -Z; checked only against the spec).
3. Whether 30 images is the right threshold for "the camera stopped" (no false screens in
   play, and the screen soon enough when a menu opens).
4. That the HUD's parts are where Ghost of Tsushima draws its HUD at the owner's resolution
   and HUD scale, and readable at 1.4 m.
5. Comfort: the screen's size, distance and drop, and the glide.

### Test steps for the owner

Before: deploy the build, start the recording (`record every test`), start the game with
the headset on. Leave `no_floating_ui.txt` and `hud.txt` out of the game folder.

1. **Main menu.** Before loading a save: a big curved screen in front, black around it.
   Turn the head left and right a little: the screen stays still in the room. Look at each
   corner: readable without leaning.
2. **Turn away.** Turn your body about 90 degrees and wait 2 s: the screen glides back in
   front, slowly. Turn back: after 2 s it comes back again.
3. **Load a save.** The loading screen is on the screen; when play starts, the game is in VR.
4. **The HUD in play.** Health and resolve are at the bottom left, well below the line of
   sight (a glance down, not a head tilt), readable; the tools and prompts at the bottom
   right; the objective at the top left, just above the line of sight; the middle is clear.
   Look around a little: the HUD stays; turn far: it glides back in front.
5. **Only the HUD.** Look at the parts against grass, sky and a wall: only the health bar,
   icons and text float; no square of the scene around them. In the window (the flat
   game) the HUD looks as always. Note any flicker or black frame.
6. **Subtitles.** Talk to someone or wait for a line: the subtitles are below the middle,
   with no strip of the scene behind them.
7. **Pause.** Press the pause button: the menu is on the screen, in front of where you
   looked. Unpause and pause again quickly (under a second): the screen opens where it was.
   Wait 2 s, look somewhere else, pause again: it opens in front of the head.
8. **Map.** Open the map: on the screen. Move the cursor to the map's corners: readable.
9. **Inventory / gear.** Open it: on the screen.
10. **A cutscene or dialogue.** Start one (a story mission's first talk): on the screen; back
    in VR after it.
11. **The split off** (only if step 5 failed, or something flickered): quit, put
    `no_hud_split.txt` in the game folder, start again: the HUD's parts use the key (bright
    pixels only). Remove it again after.
12. **Off.** Put `no_floating_ui.txt` in the game folder (or untick it in the launcher) and
    pause: the old small screen fixed where the headset was centred; no HUD in play. Remove
    it again.

Then the test form: for each step, seen as described (yes / no / what instead), and how
comfortable the screen was (size, distance, height), and how readable the HUD's parts were.
Send the log: the `floating ui:` lines say which reason each state had, and the `hud split:`
lines whether the UI pass was found.

If a step is wrong, the numbers to try first: in `floating_screen.txt`, `width` and
`distance` (size), `drop` (height), `curve = 0` (flat); in `hud.txt`, `bottom` and `top` (the
rows' height), `spread`, `size`, `distance`, `mask` (higher if bits of the scene still show,
lower if the HUD's faint parts are lost), or `layout = 0` (the band).
