# The controller overlay (for recordings)

The owner, 2026-12-04: "For our recordings: a controller on each side showing what I'm
pressing on the Touch controllers. A simple outline drawing, and a part gets shaded when it's
pressed, so viewers can see things like the thumb rest (palm rest), which is confusing if
they don't see it."

With `controller_overlay.txt` in the game folder, the game's window shows a Meta Quest Touch
controller in each lower corner: the left controller on the left, the right on the right. It
is a development switch, off without the file, and it is drawn **only in the window** (the
image ffmpeg records), never in the headset.

## Turning it on for a recording

1. Put an empty `controller_overlay.txt` next to `GhostOfTsushima.exe`. The mod looks once a
   second, so it can be made or deleted while the game runs.
2. For a per-eye cut (AER), also put `eye_tag.txt` there, as for every recording (the GIF
   method: `eye_tag.txt`, a 60 fps recording, then `righteye.py` cut by the tag).
3. Start the game from `TsushimaVR.exe` as usual and record the window.

The log says `controller overlay: in the window, for recordings (controller_overlay.txt): ON`,
then `pipeline: making controller_overlay` and `controller overlay: in the window (format N)`
with the first image drawn. `no_controller_overlay_pipeline.txt` keeps the pipeline from
being made (as the other overlays' `no_*_pipeline.txt`; the mod writes it itself after a
crash in the driver's shader compiler while making it). The uninstaller removes both files.

## What it shows

Each controller is an outline on a dark, see-through panel, about 180 px tall at 1080p (in
proportion at other sizes, smaller in a narrow window), 24 px from the edges.

| Part | Left | Right | Shown |
|---|---|---|---|
| Face buttons | X, Y | A, B | filled while pressed |
| Menu button | the menu button | (the system button: no app can read it) | filled while pressed |
| Stick | | | the cap moves with the stick; light fill while touched, full while clicked; an amber dot at where it points, once pushed |
| Thumb rest | | | light fill while the thumb is on it |
| Trigger | the tab beside the face | | fills from the bottom as far as it is pulled |
| Grip | the bar beside the handle | | fills from the bottom as far as it is squeezed |

A pressed part is white, a touched one a light grey. The stick sits toward the other hand
and the buttons and thumb rest on the outer side, as on the controllers; the right
controller is the left one mirrored. With no controller reading for 250 ms (the headset
asleep, the XR thread stopped) only dimmer outlines are drawn.

These are the player's own presses, read before the mod changes anything (holding A for the
cutscene skip, the reins taking a grip, a snap turn taking the right stick): the overlay
shows the hands, not what reached the game.

## How it works

- **Reading** (`src/xr/HeadTracking.cpp`, `ReadControllerOverlay`): right after
  `xrSyncActions`, only while the switch is on, the XR thread reads both hands from the
  actions it already has (A/B/X/Y, menu, stick clicks, triggers, grips, sticks; stick touch
  and thumb rest touch on both hands; the right stick's touch has its own binding now) and
  packs them into one 64-bit word (`controlleroverlay::Pack`: the buttons as bits, triggers
  and grips in 64 steps, the sticks in 63 with a sign). `capture::SetControllerInputs` keeps
  it in an atomic with its time.
- **Drawing** (`src/render/FrameCapture.cpp`, `Submit`): on the game's present thread, after
  the window's image was copied for the headset and after the window's sparks and meshes,
  before the eye tag. `controlleroverlay::Place` puts the two boxes for the image's size
  (whole pixels, the same for every image of that size, so both eyes' images have them in one
  place, and never over the eye tag's 16 px corner); `controlleroverlay::Build` makes each
  controller's shapes (about a dozen rounded boxes and circles, in pixels) for the inputs;
  `controlleroverlay::Painter` draws one quad per shape with `shaders/controller_overlay.hlsl`.
- **The art** is procedural: each shape is a signed distance to a rotated rounded box, with a
  smoothed outline and a fill that rises from the bottom by a level (the analog parts). It is
  crisp at any size and needs no image. The pipeline is made once, for the window's format,
  after the headset's own pipelines (as the window's sparks).

The files: `src/render/ControllerOverlay.h` (the pure parts: packing, placement, shapes,
and `Shade`, the shader's pixel on the CPU), `src/render/ControllerPainter.{h,cpp}` (the
pipeline), `shaders/controller_overlay.hlsl`.

## Tests and a picture without the game

`build\bin\controller_overlay_selftest.exe [preview.bmp]` checks the packing (round trips,
each button its own bit, the ends, NaN), the placement at many sizes (in the image, apart, off
the eye tag, the same every time), what each press fills, that the right is the left
mirrored, and the shader's constants. It then draws the overlay on the software device (WARP)
through the mod's own pipeline over a striped background and compares every pixel of both
boxes with `Shade` (within 3 of 255), as DXIL and DXBC. With a path it writes that
1920 x 1080 image, with sample presses (left: X, the stick touched and pushed forward-left,
the thumb rest, the trigger at 60 %, the grip full; right: B, the stick clicked and pushed
right, the trigger at 30 %), to see the overlay without starting the game.

## Later

The same drawing is meant to feed the control videos and pictures the launcher shows on the
first run. Labels (the parts' names) and the touch sensors of the face buttons and triggers
are not drawn yet.
