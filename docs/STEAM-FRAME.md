# Steam Frame and other controllers (research, 2026-12-15)

Owner, 2026-12-15: "research Valve's Steam Frame headset — res and input — and do work for that",
plus OpenXR bindings for other controllers, since OpenXR input is standardised. Public sources
only; every fact below is cited. Built on `feat/steam-frame-bindings`; ships 🧪 until a tester
with each headset confirms.

## 1. Steam Frame: the headset

| | Steam Frame | Source |
|---|---|---|
| Panels | 2 x LCD, **2160 x 2160 per eye**, pancake optics | [Road to VR][rtvr], [vr.org][vrorg] |
| Refresh | **72 to 120 Hz, 144 Hz experimental** | [Road to VR][rtvr], [Tom's Hardware][toms] |
| FOV | "up to 110 degrees" | [Road to VR][rtvr] |
| SoC | Snapdragon 8 Gen 3, 16 GB, SteamOS (standalone too) | [Road to VR][rtvr] |
| Eye tracking | two interior cameras; drives **foveated streaming** | [Road to VR][rtvr] |
| PC VR | streamed from SteamVR over a bundled Wi-Fi 6E (6 GHz) adapter | [Road to VR][rtvr] |
| Tracking | four outward mono cameras (inside-out), IR illuminator | [Road to VR][rtvr] |

**How it runs this mod.** On PC the Frame is a SteamVR headset: the PC renders, SteamVR encodes
and streams. So the mod's OpenXR runtime is SteamVR, and resolution and rate come from SteamVR
like on an Index. The mod names the Frame when the runtime reports its controller profile
(section 5). Nothing else headset-specific is needed:

- **Resolution:** the mod already takes the runtime's recommended eye size
  (`xrEnumerateViewConfigurationViews`, resolution.txt, tsushimavr_headset.txt,
  HeadsetResolutionGame.cpp). With SteamVR's render scale at 100 % the Frame asks for roughly
  its panel size or more; the mod accepts whatever it is given.
- **Refresh:** SteamVR sets it (the player picks 72/90/120/144 in SteamVR's settings). Whether
  SteamVR lists `XR_FB_display_refresh_rate` to PC apps is not known from our logs (all are
  Virtual Desktop, which does); the start line `xr: XR_FB_display_refresh_rate on` / `no
  XR_FB_display_refresh_rate` says. Without it the mod cannot ask for a rate, and its 10 s check
  still reports the rate the loop really runs at. Where a runtime does list the extension (Virtual Desktop, Quest Link),
  `headset_rate.txt` can say `max` to ask for the highest listed rate; the default asks for the
  frame period's rate and never a lower one (xr/RefreshRate.h). Unchanged here.
- **Foveated streaming** is done by SteamVR's encoder with the headset's eye tracking: "when
  using PC VR, the eye tracking is always used to encode the video stream at higher resolution
  wherever you are looking" ([vr.org][vrorg], [Road to VR][rtvr]). It needs nothing from the app.
- **Foveated rendering** (fewer pixels rendered away from the gaze) would need app work. Valve's
  custom-engine page lists SteamVR's foveation extensions: `XR_FB_foveation`,
  `XR_FB_foveation_configuration`, `XR_FB_foveation_vulkan`, `XR_FB_swapchain_update_state`,
  `XR_META_foveation_eye_tracked`, and eye gaze through `XR_EXT_eye_gaze_interaction`
  ([Steamworks: custom engines][sw-custom]). Those foveation extensions shape a **Vulkan**
  swapchain; the mod submits D3D12 images that the game rendered, so they do not apply. A gaze
  ray (`XR_EXT_eye_gaze_interaction`) could later steer the game's own resolution scale or FSR
  per region; research note only, not built.

## 2. Steam Frame: the controllers

From Valve's input page ([Steamworks: Steam Frame input][sw-input]) and [Road to VR][rtvr]:

- **Right:** A, B, X, Y (all four face buttons), menu, system, bumper, trigger, grip (squeeze:
  touch/click/value), thumbstick (touch/click), every button with a touch sensor.
- **Left:** D-pad (up/down/left/right, touch and click), View, system, bumper, trigger, grip,
  thumbstick (touch/click).
- Capacitive finger sensing on all surfaces (OpenVR skeletal input), magnetic (TMR) sticks,
  haptics, AA batteries.
- **OpenXR profile:** `/interaction_profiles/valve/frame_controller_valve`, enabled by the
  instance extension **`XR_VALVE_frame_controller_interaction`** ([Steamworks: Steam Frame
  input][sw-input]).
- **Fallback:** "SteamVR will always use a Frame Controller binding by default but in the case
  one is not available it will first look for a OpenXR Generic Controller binding, then an Oculus
  Touch binding, and remap those to the Frame Controller layout"; Touch's menu becomes View
  ([Steamworks: Steam Frame input][sw-input]). So the old Touch-only build already worked on a
  Frame through the remap; the Frame binding below puts every action where the mod wants it.

## 3. The other profiles (component lists from the Khronos registry, [xr.xml][xrxml])

| Profile | Extension (OpenXR 1.0) | What it lacks for the mod |
|---|---|---|
| `/interaction_profiles/oculus/touch_controller` | core | nothing (the mod's layout) |
| `/interaction_profiles/valve/index_controller` | core | menu (system is SteamVR's), thumb rest |
| `/interaction_profiles/htc/vive_controller` | core | stick (trackpad), A/B/X/Y, stick touch, thumb rest |
| `/interaction_profiles/microsoft/motion_controller` | core | A/B/X/Y, stick touch, thumb rest |
| `/interaction_profiles/hp/mixed_reality_controller` | `XR_EXT_hp_mixed_reality_controller` | stick touch, thumb rest |
| `/interaction_profiles/bytedance/pico4_controller` | `XR_BD_controller_interaction` | thumb rest |
| `/interaction_profiles/khr/simple_controller` | core | everything but select, menu, poses, haptic |
| `/interaction_profiles/valve/frame_controller_valve` | `XR_VALVE_frame_controller_interaction` | left X/Y (D-pad instead), thumb rest |

- **Trackpad press zones** use `XR_EXT_dpad_binding` ([xr.xml][xrxml]): `/input/trackpad/dpad_up`,
  `dpad_down`, `dpad_center` ... are binding sources of their own, with the runtime's defaults
  (centre region 0.5, click/force threshold 0.5). Used only when the runtime lists it; without it
  a plain trackpad click stands in (see the table in section 4).
- **`/interaction_profiles/khr/generic_controller`** (`XR_KHR_generic_controller`) is not
  suggested: it has no menu and no touches, and SteamVR prefers it over Touch for a Frame
  ([Steamworks: Steam Frame input][sw-input]), which would lose the menu.
- **PSVR2 Sense under SteamVR:** there is no Sense profile in the OpenXR registry ([xr.xml][xrxml]);
  Sony's PC adapter runs the controllers through SteamVR, whose binding UI remaps them
  ("Some VR games require you to change the controller bindings", [PlayStation: PS VR2 on PC
  settings][ps-settings]). The Sense layout is Touch's (sticks with click and touch, two face
  buttons per hand, trigger, grip, options/create), so the Touch binding is the one SteamVR
  remaps. 🧪: a tester reads which profile the runtime reports (section 5). The mod's Sense
  detection and grip fixes are separate (docs/PSVR2.md, game/SenseControls.h) and unchanged.

## 4. What the mod binds where

Every action the mod has (HeadTracking.cpp CreateActions) on every profile, or its fallback.
The tables live in `src/xr/ControllerBindings.h`; `tests/controller_bindings_selftest.cpp`
checks every path against the registry's component list, the hand each action is read on, and
that every action is bound or has a fallback written down.

| Action (read on) | Touch | Index | Vive | WMR | HP G2 | Pico 4 | Simple | Frame |
|---|---|---|---|---|---|---|---|---|
| a (R) | A | A | pad down * | pad down * / pad click | A | A | – | A |
| b (R) | B | B | menu, pad up * | menu, pad up * | B | B | menu | B |
| x (L) | X | A | pad down * | pad down * / pad click | X | X | – | D-pad down |
| y (L) | Y | B | pad up * | pad up * | Y | Y | – | D-pad up |
| menu (L) | menu | pad press (force) | menu | menu | menu | menu | menu | View |
| lstick / rstick | stick click | stick click | pad centre * / pad click | stick click | stick click | stick click | – | stick click |
| stick touch | stick touch | stick touch | pad touch | – | – | stick touch | – | stick touch |
| thumb rest | thumb rest | pad touch | – | – | – | – | – | – |
| trigger | trigger | trigger | trigger | trigger | trigger | trigger | select | trigger |
| grip | squeeze | squeeze | squeeze click | squeeze click | squeeze | squeeze | – | squeeze |
| stick | stick | stick | trackpad | stick | stick | stick | – | stick |
| poses, haptic | yes | yes | yes | yes | yes | yes | yes | yes |

`*` with `XR_EXT_dpad_binding`; after `/` the binding without it.

**Fallbacks** (what a player without the input does):
- **Thumb rest** (horse call): the horse call already falls back to the thumb resting on the
  stick (game/HorseCall.h, ThumbSense.h); where there is no stick touch either, no whistle by
  thumb (the game's own D-pad call through the menus still works).
- **Stick touch** (controller overlay, thumb sense): the overlay shows on a stick move instead;
  thumb sense reports "-1 not there" and keeps its button path.
- **Recenter** is the hold of the right stick click; on a Vive it is the hold of the right pad's
  centre (or the whole pad without dpad binding). On the simple controller there is no recenter
  button: SteamVR's own recenter (system menu) works.
- **Crouch** is physical (duck, game/Crouch.h) on every controller; the stick click crouch is on
  lstick, which is the left pad's centre on a Vive.
- **Simple controller:** room-scale only (no stick): trigger, menu and B (right menu) work.

## 5. Logs

- `xr bindings: suggested for <profile> (<n>): ...` once per profile accepted;
  `xr bindings: <profile> not suggested: <why>` when the runtime lacks its extension or rejects it.
- `xr controllers: left <profile> (<name>), right <profile> (<name>)` whenever the runtime's
  interaction profile changes (xrGetCurrentInteractionProfile), followed by the existing
  `xr bindings: what the runtime bound ...` audit.
- `controller_profiles.txt`: empty suggests every profile the runtime supports; `touch` suggests
  only Touch (the old behaviour, if a runtime misbehaves).

[rtvr]: https://roadtovr.com/valve-steam-frame-release-date-price-specs/
[vrorg]: https://vr.org/steam-frame-specs
[toms]: https://www.tomshardware.com/virtual-reality/valve-steam-frame-review
[sw-input]: https://partner.steamgames.com/doc/steamhardware/steamframe/input
[sw-custom]: https://partner.steamgames.com/doc/steamhardware/steamframe/engines/custom
[xrxml]: https://github.com/KhronosGroup/OpenXR-SDK-Source/blob/main/specification/registry/xr.xml
[ps-settings]: https://www.playstation.com/en-ie/support/hardware/pc-ps-vr2-settings/
