# VR input

> **Status (2026-12-10):** Superseded. The emulated pad is being replaced by direct OpenXR calls ([OPENXR-ONLY.md](OPENXR-ONLY.md)); the current controls are [CONTROLS.md](CONTROLS.md).

OpenXR actions drive a virtual Xbox 360 pad through ViGEmBus, so the game sees
ordinary gamepad input.

**Out of date as a control list (2026-11-29).** The table below is the first pad mapping. The
current controls are in [CONTROLS.md](CONTROLS.md) (the launcher's Controls page). What has
changed since, in short:

- The **left menu button** (`/user/hand/left/input/menu/click`) is bound: in play it opens the
  mod's VR menu and never sends START (`menu_button.txt` `vr`, shipped in 0.2; `game` makes it
  START again); its Game menu row sends START once ([VR-MAIN-MENU.md](VR-MAIN-MENU.md) 4.6).
  The note below that the system menu button is not exposed is no longer true for this button.
- The **right stick click's tap** is the crouch (R3 no longer reaches the game, 2026-12-06);
  both stick clicks together (L3+R3) show or hide the debug panel.
- The **grips** no longer press LB in play (only the physical guard guards); an empty right grip
  is still RB (the chosen tool). The left trigger is kept from the game in play.
- Several game actions are asked of the game by key instead of a button press
  (`vr_input.txt`, `game/DirectAsk.h`, `game/DirectBlock.h`).

## Mappings (the first version)

| OpenXR input | Gamepad |
|---|---|
| Right A / B | A / B |
| Left X / Y | X / Y |
| Left thumbstick click | START |
| Right thumbstick click (tap) | R3 |
| Right thumbstick click (hold 0.8 s) | recenter the VR view (buzzes) |
| Left trigger / right trigger | LT / RT |
| Left grip / right grip | LB / RB |
| Left thumbstick | left stick |
| Right thumbstick | right stick |

The action set is attached to `/interaction_profiles/oculus/touch_controller`.
Menu navigation and gameplay therefore use the same pad the game already
supports.

## Verified

```
input: virtual Xbox 360 pad connected
xr: controller actions attached
input: A pressed
input: B pressed
input: A pressed
```

Pressing the right Touch A/B while the game was focused advanced the in-game
menu (the capture moved from the main menu into a submenu page). The virtual pad
and the OpenXR action path are therefore both live.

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
