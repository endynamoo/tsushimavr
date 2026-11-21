# XR pipeline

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


## Next

1. **Mono game image in the headset.** Blit the game's backbuffer into the XR
   swapchain each frame (fullscreen triangle + SRGB sampling), duplicating it to
   both eyes. This also puts menus in the headset.
2. **Stereo.** Render the game twice per frame (left/right camera) and submit
   both eyes; start with AER if the engine cannot be asked for a second view.
3. **Pose ownership.** Replace the yaw-only offset with a full quaternion
   (yaw/pitch/roll), and freeze/restore the game pose after rendering.
4. **Menus and cutscenes.** Detect the state, switch to the mono blit, and stop
   applying the HMD pose while the game owns the camera.
