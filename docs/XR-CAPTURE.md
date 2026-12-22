# XR capture: recording what the headset shows (xr_capture.txt)

The owner, 2026-12-18: "They look alright in the headset but look flat on recordings. Can we
actually pull the XR view instead of the flat view so the blinks and highlighting show?"

`xr_capture.txt` (a development switch, shipped off) streams one eye of the headset's view, put
together the way the runtime puts it together, to a named pipe; `tools/rec_xr.ps1` records it
with ffmpeg. Code: `src/xr/XrCapture.{h,cpp}`, `src/xr/XrCaptureMath.h`,
`src/render/XrCaptureDraw.{h,cpp}`, `shaders/xr_capture.hlsl`; checks: `build/bin/xr_capture_selftest.exe`
(the words, pacing, ring, crop, the layers' maths, the hooks) and `build/bin/xr_capture_draw_selftest.exe`
(the composite drawn on the software device, DXIL and DXBC, against the CPU's maths).

## 1. Why the window recordings look flat (research)

The recordings so far (`rec_bout.sh`: ffmpeg `ddagrab` of the desktop) show the game's own
window: the game's frames as it presented them (one image per frame; with native stereo the eyes
in turn, `eye_tag.txt` marks which). The headset gets much more, in two places the window never
sees.

**A. Drawn only into the eye images** (`RenderTestPattern`, `src/xr/HeadTracking.cpp`), on the XR
thread's own list, into the eye swapchain images after the game's image is blitted in:

| Order | What | Where |
| --- | --- | --- |
| 1 | the game's image (blit, RCAS sharpen, native-stereo warp, title grade, FSR made frames) | `xr_blit*.hlsl`, `StereoReproject`, `TitleGrade`, `FsrFrameGenGame` |
| 2 | the proxy body | `proxyrender::Draw` |
| 3 | Kanashibari's Shura realm | `realm::Draw` |
| 4 | the glows: scabbard, gadget marker, dropped weapons, reins, markers, Ki marks, digits | `highlight::DrawBoxed` |
| 5 | the gadget meshes (kunai, ...) | `gadgetmesh::Draw` |
| 6 | Gofu's paper, the sparks, Chi-Homura's and Onibi's fire, Tsukumo's light, Ikazuchi's bolt | `paper::`, `sparks::`, `flame::`, `bolt::` |
| 7 | the game's prompts and markers per eye, out of a fight | `hudlayer::RecordEyes` |
| 8 | the comfort vignette, the combat sting, the peripheral cues | `vignette::Draw` |
| 9 | the calibration prompt, the VR menu drawn in the eye, the skip ring | `DrawCalibrationPrompt`, `DrawVrMenu`, `DrawSkipRing` |

(`window_sparks.txt` draws the sparks and gadget meshes into the window too; nothing else of
this list ever reaches it.)

**B. Composition layers the runtime lays over the eyes** (the `xrEndFrame` layer list in the XR
loop), each from its own swapchain:

| Layer | Kind | Space | Module |
| --- | --- | --- | --- |
| the eye images | projection (2 views) | local | `HeadTracking.cpp` |
| the HUD (up to `hud::kMostQuads`) | quads | local | `HudLayer` |
| the VR UI window (vr-ui-layer, when on) | quads / cylinder | local | `UiWindowLayer` |
| the debug panel, the item banner | quads | local | `DebugPanelLayer` |
| the in-game VR menu: panel and lasers | quads | local | `MainMenuXr` / `MenuPanelLayer` |
| the floating screen (not first person) | quad or cylinder of the right eye's image | local | `ScreenLayer` |
| the VR main menu's realm and 3D lobby | projection (2 views, its own swapchains) | local | `MenuRealmLayer` |
| its panel and lasers | quads | local | `MenuPanelLayer` |
| the black cover (seamless boot, fades) | quad | view | `BlackCoverLayer` |
| the loading circle | quad | view | `FadeSpinnerLayer` |

So: everything in A and B is missing from the window, which is why the jutsu, the glows (the
"blinks and highlighting"), the HUD and the menus never show on the recordings.

## 2. The design

**Capture point.** After the mod's last drawing into each image, and the frame's own layer list
after `xrEndFrame`: the recording is put together from exactly what the runtime was given.

1. **Tap** (`xrcapture::Tap`): each swapchain image the mod gives the runtime is copied, on the
   list that drew it and before it is released (in RENDER_TARGET, as the binding requires), into
   a texture of the capture's own (one per swapchain, made once, in the format's typeless family,
   read with the swapchain's own format). The eyes are tapped only on a recorded frame (the
   right always: mono and the screen show it; the left for `eye left|both`). A chain drawn every
   frame (the HUD, the realm) is copied only on a recorded frame; one drawn now and then (a menu
   panel, the spinner's atlas) each time it is drawn, so it is there when it shows. Taps: the
   eyes and the HUD in `RenderTestPattern`; `MenuRealmLayer`, `MenuPanelLayer`,
   `DebugPanelLayer`, `FadeSpinnerLayer`, `UiWindowLayer` before their release.
2. **Compose** (`xrcapture::Compose`, right after `xrEndFrame`, its own list on the XR queue):
   the frame's layers in order, one full-screen draw each into the recording's image
   (`B8G8R8A8_UNORM_SRGB`: sampled and blended in linear light, stored as sRGB bytes, as the
   runtime blends). The camera is the frame's first projection layer's view for the eye (the
   eye image exactly as drawn, at the pose it was drawn for), or, with none (the screen, a menu
   of quads), the eye as located. Per pixel (`shaders/xr_capture.hlsl`, `XrCaptureMath.h`):
   - a projection view: the camera's ray turned into that view (rotation only, as the runtime's
     reprojection), its uv by the view's tangents;
   - a quad: the ray against its plane (both faces), uv by its size, `subImage.imageRect`;
   - a cylinder (`XR_KHR_composition_layer_cylinder`): the ray against the arc from inside,
     `centralAngle` wide, `radius * centralAngle / aspectRatio` tall;
   - the blend: premultiplied (`BLEND_TEXTURE_SOURCE_ALPHA`), unpremultiplied, or opaque, by the
     layer's flags; `eyeVisibility` kept; spaces other than the camera's (the view space of the
     cover and the spinner) located with `xrLocateSpace` at the frame's display time.
   Then a copy into one of 4 readback buffers (a ring), and a fence.
3. **Writer thread**: waits for the slot's fence (never the XR thread), writes the frame to
   `\\.\pipe\<name>` (raw BGRA rows, no padding; overlapped, so the session's end cuts it short),
   frees the slot. With no slot free the XR thread **drops the recording's frame**, never holds
   the headset's; the 10 s log line counts the drops.

**Where the pixels go.** `crop` (default): the eye's middle at 1:1 (the Quest 3's 2688x2880 eye
into 1920x1080 shows its middle 71% x 38%); `scale <s>` takes s eye pixels per recorded pixel
(1.4 shows the eye's whole width); `fit`: the whole eye with bars. `eye both`: the two eyes side
by side, each in half the width. Downscaling takes four taps per pixel.

**Colour.** The eyes are `R8G8B8A8_UNORM_SRGB` (log: `xr: swapchains 2x 2688x2880 format=29`):
the bytes in the image are sRGB, which is what the runtime decodes. The recording samples them
through the sRGB view and writes an sRGB target, so at 1:1 the bytes are the eye's own; the
encode is BT.709 limited range (`rec_xr.ps1`).

**Not reproduced** (the runtime's own): Virtual Desktop's lens warp, sharpening, its own
overlays and its reprojection to the live head (the camera is the image's own pose, so a
head-locked layer, the spinner or the cover, can sway against the frame by the render-to-display
time). The black cover is not tapped (the recording's clear is black anyway).

**Cost.** Nothing at all without the file. With it, and a reader on the pipe, per recorded frame
(60 of the headset's 90): one eye copy (2688x2880x4 = 31 MB, about 0.1 ms of GPU), the HUD's
copy, the composite (one 1920x1080 pass per layer, four taps a pixel) and an 8.3 MB readback copy:
about 0.2 ms of GPU, added to the wait the XR thread already makes for its frame. The XR thread's
CPU: recording the composite list, tens of microseconds. Never a wait on the writer or ffmpeg:
behind, the recording drops frames (`-use_wallclock_as_timestamps` keeps the video in time). The
measured numbers are in the log every 10 s while recording:
`xr capture: 10 s: N frames recorded, M dropped (...), W written (x ms each), the composite
c us CPU and g us GPU a frame` (g: the composite and readback copy, timed by GPU timestamps).
Made once, never per frame: the copies (one per swapchain, at most 32), the recording's image,
the 4 readbacks (8.3 MB each at 1920x1080), the allocators, the pipeline. Released at the
session's end after a wait for the GPU.

**Privacy.** Only the images the mod gives the runtime: never the desktop or another window. The
pipe takes local readers only (`PIPE_REJECT_REMOTE_CLIENTS`), one at a time.

## 3. The switch

`xr_capture.txt` in the game folder (no file: off; a file without `off`: on). Read once a second;
logged on each change. Words:

| Word | Meaning | Default |
| --- | --- | --- |
| `on` / `off` | | on with the file |
| `eye right\|left\|both` | which eye; both side by side | right |
| `size W H` | the stream's frame (even); kept until the game starts again once made | 1920 1080 |
| `fps N` | frames a second (1..120), never more than the headset's | 60 |
| `pipe <name>` | `\\.\pipe\<name>` (letters, digits, `_ - .`) | tsushimavr_xr |
| `crop` / `fit` | the eye's middle / the whole eye with bars | crop |
| `scale <s>` | eye pixels per recorded pixel in crop (1..4) | 1 |

## 4. Recording

```
powershell -NoProfile -ExecutionPolicy Bypass -File tools\rec_xr.ps1 -Bout <N> -Ffmpeg <ffmpeg.exe>
```

It waits for the pipe, writes `bout<N>_xr_start.txt` (the video's and the audio's start clocks,
unix seconds), records `bout<N>_xr.mp4`, and with `process_audio.exe` (by default
`C:\Apps\tsushimavr-recordings\tools\process_audio.exe` when it is there; `-NoAudio` for none)
the game's own sound to `bout<N>_xr_game.wav`, then muxes both into `bout<N>_xr_av.mp4` by the
start clocks (within a frame or two; the mod's `xr capture: a reader is on ...` log line is the
first frame). The ffmpeg command it runs:

```
ffmpeg -hide_banner -loglevel warning -use_wallclock_as_timestamps 1 -f rawvideo -pix_fmt bgra
  -video_size 1920x1080 -framerate 60 -i \\.\pipe\tsushimavr_xr
  -vf scale=out_color_matrix=bt709:out_range=tv,format=nv12 -fps_mode cfr -r 60
  -c:v h264_amf -b:v 40M -color_primaries bt709 -color_trc bt709 -colorspace bt709 -color_range tv
  -movflags +frag_keyframe+empty_moov -y bout<N>_xr.mp4
```

Beside `rec_bout.sh` (the window recording keeps going: the two are separate): start
`rec_xr.ps1 -Bout N -NoAudio` from it once the game is up (it waits for the pipe itself) and
mux with the bout's own `bout<N>_game.wav` by the start files (`bout<N>_part1_start.txt` and
`bout<N>_xr_start.txt`'s `video` line), or let `rec_xr.ps1` record a second process-loopback wav.

The headset's own view in a recording is one eye: no `eye_tag.txt` cut is needed for these.
