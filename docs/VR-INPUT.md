# VR input

OpenXR actions drive a virtual Xbox 360 pad through ViGEmBus, so the game sees
ordinary gamepad input.

## Mappings

| OpenXR input | Gamepad |
|---|---|
| Right A / B | A / B |
| Left X / Y | X / Y |
| Left thumbstick click | START |
| Left trigger / right trigger | LT / RT |
| Left grip / right grip | LB / RB |
| Left thumbstick | left stick |
| Right thumbstick | right stick |

The action set is attached to `/interaction_profiles/oculus/touch_controller`.
Menu navigation and gameplay therefore use the same pad the game already
supports.

## Startup evidence

```
input: virtual Xbox 360 pad connected
xr: controller actions attached
```

`ViGEmClient` (MIT) is vendored under `externals/ViGEmClient`; the static library
is linked into the ASI. `src/xr/ViGEmGamepad.cpp` owns the pad and logs each
button press (`input: A pressed`, etc.) for verification.

## Notes

- Oculus Touch does not expose the system menu button to applications; START is
  mapped to the left thumbstick click.
- Paths that are not in the profile fail `xrSuggestInteractionProfileBindings`
  with `XR_ERROR_PATH_UNSUPPORTED`; right-hand X/Y was such a case and was moved
  to the left hand.
- If ViGEmBus is missing, the rest of the mod still runs; only the virtual pad is
  unavailable.
