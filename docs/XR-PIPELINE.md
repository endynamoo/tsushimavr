# XR pipeline

> **Status (2026-12-10):** Historical (2026-11): the first OpenXR session and test pattern. The rendering now: [NATIVE-STEREO.md](NATIVE-STEREO.md) (AER in 0.2), [FLOATING-UI.md](FLOATING-UI.md), [XR-ENDFRAME-STALL.md](XR-ENDFRAME-STALL.md), and [ARCHITECTURE-UML.md](ARCHITECTURE-UML.md).

Status: OpenXR session, swapchain and HMD orientation are live. The headset now
receives a test pattern; the browser mirror shows eye 0.

## What runs

- `src/xr/HeadTracking.cpp` creates an OpenXR instance with
  `XR_KHR_D3D12_enable`, binds the game's D3D12 device/queue, creates a session
  and a stereo swapchain (2688×2880, 3 images on VDXR), and samples the HMD
  orientation at frame rate.
- A composition layer is submitted every frame, so the headset is no longer
  black. The current layer is a solid test pattern (left red, right blue).
- Eye 0 is copied into a readback buffer every 15 frames, downsampled 8× and
  written to `%TEMP%\tsushimavr\xr_preview.bmp`. A tiny HTTP server serves
  `preview.html`, which refreshes the image — the browser mirror.
- HMD yaw is recentered at the first valid pose and applied to the game's camera
  palette matrices by the camera hook (both alternating bases).

## Verified

- `xr: swapchain 2688x2880 format=29 images=3`
- `xr: session running, sampling HMD orientation`
- `camera: applied yaw=-64.80 to base=...` on both camera bases; the desktop view
  rotated with the headset.
- Browser preview displays the red eye (live).

## Mono game image (2026-11-21)

The Present hook now hands the game backbuffer to the XR module, which copies it
to a private texture and blits it into both eyes with a fullscreen triangle.

```
xr: blit pipeline ready (RTV format=29)
xr: game copy 2500x1411 format=28
```

The browser mirror (`xr_preview.bmp`) shows the **game's main menu** in eye 0,
and the same image is submitted to both eyes. Menus are therefore visible in the
headset; the remaining menu work is input/selection.

Implementation notes:

- The copy runs on its own queue at Present, with barriers
  `PRESENT -> COPY_SOURCE -> PRESENT` on the backbuffer and
  `COMMON/PIXEL_SHADER_RESOURCE -> COPY_DEST -> PIXEL_SHADER_RESOURCE` on the
  private texture.
- The blit is a runtime-compiled HLSL fullscreen triangle sampling the private
  texture with a static linear/clamp sampler.
- The XR layer uses the blit when a game frame is available; otherwise it falls
  back to the red/blue test pattern.


## Floating menu panel

**Now the floating UI (`docs/FLOATING-UI.md`, 2026-12-03):** an image the mod did not
pose from the head (a menu, the map, a loading screen, a cutscene, a dialogue) is shown as
an OpenXR cylinder layer (or a quad, if the runtime has no cylinder layers), placed in front
of the head when it opens and fixed in the room; in play the HUD's parts are quad layers of
their own. `no_floating_ui.txt` gives back the old 1.6 x 0.9 m quad 2 m ahead of where the
headset was centred. The history below is kept for the record.

When no `camera_target.txt` exists (intro/main menu), the XR layer renders the
game image into a **centered sub-viewport** with a dark surround, and shifts the
viewport opposite head yaw/pitch so it behaves like a nearby world-fixed screen.
The panel is visible in the headset and in the right-eye browser monitor.

This is the stable panel path. A true per-pixel world-space raycast was also
implemented but sampled the wrong region; it remains disabled behind the viewport
path. The panel uses the same right-eye game copy and blit pipeline as the
fullscreen view.


While stereo is unstable, the mod runs a **mono** path: the XR swapchain has one
array slice, the game's right-eye frame is copied into it, and both eye views
sample that same slice. This removes left/right temporal mismatch entirely.

- `xr: swapchain 2688x2880 format=29 images=3`
- `xr: app frame avg=13.89 ms (72.0 fps)`
- Browser monitor is the **right eye** and refreshes from
  `%TEMP%\tsushimavr\xr_preview.bmp` every 45 XR frames (since 2026-12-28 only with `xr_preview.txt`:
  [FRAME-TIME.md](FRAME-TIME.md)).

The AER toe-in path is kept behind `g_stereo` (currently false) until the
left-eye stale-frame issue is resolved. The world-space menu panel code is
present but disabled (`PanelMode` returns false) while mono is stabilized.


- The game renders one eye per frame, alternating. The camera hook applies a
  per-eye toe-in (`stereo_toe.txt`, degrees) and an IPD translation
  (`stereo_ipd.txt`, cm); the Present callback copies the frame into that eye's
  texture.
- The XR blit samples eye 0 and eye 1 from separate game copies, and the browser
  mirror writes them side by side.
- Duplicate Present calls were the blocker: DXGI routed Present through both
  hooked slots, so both eyes received the same frame. A backbuffer/time guard in
  `OnGameFrame` now advances the eye once per rendered frame.

Evidence from a live gameplay capture:

```
xr: captured eye=0 copy=... value=1 (next eye=1)
xr: captured eye=1 copy=... value=2 (next eye=0)
...
preview: 30240 samples, different(>2)=2897, max delta=276, mean=1.289
```

The non-zero left/right difference is the parallax; in the headset the two
images are presented per eye and fused into depth.

Tuning (live, no rebuild, 500 ms polling):

- `stereo_toe.txt` — toe-in degrees per eye (0 is ignored; try 0.2–0.5).
- `stereo_ipd.txt` — half-IPD in cm (default 3.2).

Known limitation: GoT's camera rig recomputes the camera position from its own
source, so the IPD translation in the palette is not the effective separation;
toe-in provides the working per-eye disparity. Finding the position source is
the next step for true IPD.

