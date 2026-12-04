# Controls (Quest 3 / Touch)

The source of truth for the launcher's Controls guide (`src/launcher/ControlsTable.h` holds the same rows, same labels). Read from the code on 2026-12-04 (HeadTracking.cpp input mapping, SwordButtons.h, StickShift.h, HorseCall.h, TorsoGadgets.h, BowGrips.h, Reins.h, ReinMount.h, StandoffInput.h, BladeWipe.h, HeavySwing.h, CalibrationPrompt.h, Comfort.h, LauncherCore.h defaults).

- **Replaces**: the Xbox pad button the mod presses through ViGEmBus. None: the game has no button for it.
- **Default**: On = works with the launcher's default (tested) settings; Option = off until turned on.
- **Status**: Tested = seen working in the headset; New = built and on, not confirmed in the headset yet (the guide must not promise it).


## Basics

| Control | How | Replaces | Hand, part | Setting | Default | Status |
|---|---|---|---|---|---|---|
| Move | Left stick, where you look | Left stick | Left, Stick | - | On | Tested |
| Walk | Step in your room | Left stick | None, None | `room_scale.txt` | On | Tested |
| Turn | Right stick | Right stick | Right, Stick | - | On | Tested |
| Look | Turn your head | Camera | None, None | - | On | Tested |
| Run | Click left stick | L3 | Left, StickClick | - | On | Tested |
| Jump, climb | A button | A | Right, A | - | On | Tested |
| Interact | Y button | Y | Left, Y | - | On | Tested |
| Crouch | Crouch for real | None, looks only | None, None | `no_leg_follow.txt` | On | Tested |
| D-pad | Hold right click, push left stick | D-pad | Both, StickClick | - | On | Tested |
| R3 | Tap right stick click | R3 | Right, StickClick | - | On | Tested |

## Sword

| Control | How | Replaces | Hand, part | Setting | Default | Status |
|---|---|---|---|---|---|---|
| Draw sword | Right grip on hilt, pull | LB | Right, Grip | `no_sword_draw.txt` | On | Tested |
| Hold scabbard | Left grip on scabbard | None | Left, Grip | `no_sword_draw.txt` | On | Tested |
| Thumb push | Click left stick, scabbard held | None | Left, StickClick | `no_sword_draw.txt` | On | Tested |
| Sheathe | Slide blade in, let go | D-pad right | Right, Grip | `no_sword_draw.txt` | On | Tested |
| Light attack | Swing the blade | X | Right, Grip | `real_hits.txt` | On | Tested |
| Stab | Thrust the point | X | Right, Grip | `real_hits.txt` | On | Tested |
| Heavy attack | Big, hard two-hand swing | Y | Both, Grip | `no_heavy_swing.txt` | On | New |
| Two hands | Left grip on the hilt too | None | Both, Grip | `anchors.txt` | On | Tested |
| Finisher | Killing swing, it plays itself | X | Right, Grip | `finishers.txt` | On | Tested |
| Drop sword | Let go of right grip | None | Right, Grip | `no_sword_draw.txt` | On | Tested |
| Throw sword | Swing and let go | None | Right, Grip | `no_sword_draw.txt` | On | Tested |
| Force pull | Right grip, sword within 2 m | None | Right, Grip | `realistic_grab.txt` | On | Tested |
| Plant sword | Drop it point first | None | Right, Grip | `no_blade_stick.txt` | On | Tested |
| Wipe blade | Left grip on blade, slide to tip | D-pad right | Left, Grip | `blade_wipe.txt` | On | New |

## Defence

| Control | How | Replaces | Hand, part | Setting | Default | Status |
|---|---|---|---|---|---|---|
| Block | Blade across the attack | LB | Right, Grip | `game_parry.txt` | On | Tested |
| Parry | Swing into the attack | LB, timed | Right, Grip | `game_parry.txt` | On | Tested |
| Perfect parry | Two hands, fast, turn the wrist | LB, last moment | Both, Grip | `game_parry.txt` | On | Tested |
| Deflect arrows | Swat them with the blade | LB | Right, Grip | `arrow_deflect.txt` | On | Tested |
| Guard | Empty left grip, sword out | LB | Left, Grip | - | On | Tested |
| Dodge, roll | B button | B | Right, B | - | On | Tested |

## Bow

| Control | How | Replaces | Hand, part | Setting | Default | Status |
|---|---|---|---|---|---|---|
| Take bow | Left grip behind left shoulder | LT | Left, Grip | `vr_bow.txt` | On | New |
| Take arrow | Right grip at right hip | None | Right, Grip | `vr_bow.txt` | On | New |
| Draw | Arrow to the bow, pull back | RT | Right, Grip | `vr_bow.txt` | On | New |
| Aim | Point the bow | Right stick | Left, Grip | `vr_bow.txt` | On | New |
| Shoot | Let go of right grip | RT release | Right, Grip | `vr_bow.txt` | On | New |
| Put bow away | Let go of left grip | LT release | Left, Grip | `vr_bow.txt` | On | New |

## Gadgets

| Control | How | Replaces | Hand, part | Setting | Default | Status |
|---|---|---|---|---|---|---|
| Kunai | Right grip on left forearm, throw | RB | Right, Grip | `torso_gadgets.txt` | On | Tested |
| Sticky bomb | Right grip on right chest, throw | RB | Right, Grip | `torso_gadgets.txt` | On | Tested |
| Smoke bomb | Right grip over right shoulder, throw | RB | Right, Grip | `torso_gadgets.txt` | On | Tested |
| Take gourd | Right grip low on right hip | None | Right, Grip | `torso_gadgets.txt` | On | Tested |
| Heal | Gourd at mouth, pull trigger | D-pad down | Right, Trigger | `torso_gadgets.txt` | On | Tested |
| Put back | Let go slowly | None | Right, Grip | `torso_gadgets.txt` | On | Tested |
| Chosen tool | Empty right grip | RB | Right, Grip | - | On | Tested |

## Horse

| Control | How | Replaces | Hand, part | Setting | Default | Status |
|---|---|---|---|---|---|---|
| Call horse | Thumb on thumb rest, at mouth | D-pad left | Either, ThumbRest | - | On | Tested |
| Mount | Grab his reins | Y | Either, Grip | `no_rein_mount.txt` | On | New |
| Dismount | Let go of the reins | Y | Either, Grip | `no_rein_mount.txt` | On | New |
| Ride on | Hold the reins | Left stick | Either, Grip | `reins.txt` | On | New |
| Steer | Move hands to a side | Left stick | Either, Grip | `reins.txt` | On | New |
| Slow, stop | Pull hands back | Left stick | Both, Grip | `reins.txt` | On | New |
| Gallop | Push both hands forward | L3 | Both, Grip | `reins.txt` | On | New |
| Stick steer | Left stick, it always wins | Left stick | Left, Stick | - | On | Tested |
| Back up | Pull left stick straight back | None | Left, Stick | `no_horse_back.txt` | On | Tested |
| Saddle draw | Right grip on hilt, pull | X | Right, Grip | `horse_sword.txt` | On | Tested |
| Air draw | Draw while jumping off | X, LB | Right, Grip | `dismount_draw.txt` | On | Tested |

## Standoffs

| Control | How | Replaces | Hand, part | Setting | Default | Status |
|---|---|---|---|---|---|---|
| Start standoff | Hold scabbard, click left stick | D-pad up | Left, StickClick | `standoffs.txt` | On | New |
| Wait | Right hand still on hilt | Hold Y | Right, Grip | `standoffs.txt` | On | New |
| Strike | Fast draw-cut when he attacks | Release Y | Right, Grip | `standoffs.txt` | On | New |

## Comfort

| Control | How | Replaces | Hand, part | Setting | Default | Status |
|---|---|---|---|---|---|---|
| Recenter | Hold right stick click | None | Right, StickClick | - | On | Tested |
| Calibrate | Arms out in a T at start | None | None, None | `no_calibration_prompt.txt` | On | New |
| Skip calibration | B button | None | Right, B | `no_calibration_prompt.txt` | On | New |
| Snap turn | Flick right stick | Right stick | Right, Stick | `turn_mode.txt` | Option | New |
| Calibrate anytime | Hold a T for 3 s | None | None, None | `auto_calibrate.txt` | Option | New |

## Menus

| Control | How | Replaces | Hand, part | Setting | Default | Status |
|---|---|---|---|---|---|---|
| Pause, map | Left menu button | Start | Left, Menu | - | On | Tested |
| Choose | A button | A | Right, A | - | On | Tested |
| Back | B button | B | Right, B | - | On | Tested |
| X, Y | X and Y buttons | X, Y | Left, X | - | On | Tested |
| Tabs | Grips | LB, RB | Both, Grip | - | On | Tested |
| Triggers | Triggers | LT, RT | Both, Trigger | - | On | Tested |
| Cursor | Left stick | Left stick | Left, Stick | - | On | Tested |

## Where this stands

WIP, stopped early (owner near the usage limit). Done: this list, and `src/launcher/ControlsTable.h` (the data table plus the pure first-launch flag logic `ShowOnStart`, `SeenFromLine`, key `controls_seen`). Not done: `ControlsGuide.cpp/.h` (the drawn page), the hooks in Launcher.cpp (Home 'Controls' button, Help button, `controls_seen` in State/LoadState/SaveState, `--controls`), `tests/controls_guide_selftest.cpp`, screenshots. Nothing here is built yet.

Plan for the page: an owned popup over the launcher's client area (no sibling clipping trouble with Launcher.cpp's controls), sidebar of groups + Done, two columns of cards, each with an original top-down controller drawing (part in vermilion) and a small body icon for the spot. Note: SaveState rewrites the whole ini, so `controls_seen` must be added to State, or it is lost.

## Unclear, for the owner

1. **View/Back is never sent** (`pad.back` is never set in HeadTracking.cpp). The game's map/touchpad button has no control; START opens the menus.
2. **Left trigger is kept from the game in play** (bow_grips.txt 7th number 0): LT only reaches the game in menus. Bow only from the back.
3. **Right trigger and R3 pass through**: what they do in the game (stance? focused hearing?) is not in the code; the guide just says RT, R3.
4. **Empty left grip is LB** with the sword out (a button guard besides the physical block), and an **empty right grip is RB** (throws the game's chosen tool). Intended?
5. **Gourd and quiver are both at the right hip** (GourdFirst decides by distance). Confusing for players?
6. **Heavy swing (Y), standoffs, blade wipe, bow, reins mount/steer/gallop, calibration prompt** are on by default but not confirmed in the headset: marked New.
7. **Mount/dismount by reins replaces Y**, but Y still mounts as in the game.
8. Crouching only lowers Jin's body (no game crouch/stealth): is that the wanted message?
9. Sheathe 'replaces D-pad right' only in effect: the mod never asks the game to put the sword away.
10. Physical dodge (COMBAT-DESIGN 2.5) is not built: dodge is still B.

## Owner decisions (2026-12-04, after reading the open points)

- **Motion only is fine.** In VR some game buttons are replaced by a motion and have no button at all.
- **Map:** right hand up to the right ear, plus a touch on the right thumb rest (sends the pad's View/Back). New, to build.
- **Wind call (guiding wind):** both hands idle and both thumb rests touched (believed to be D-pad up on the pad; check). New, to build.
- **Guard:** only the physical guard (the blade meeting the attack) guards. Empty grips must not press LB/RB or any guard; no buttons guard.
- **Gourd:** at the right thigh. **Quiver:** at the lower back (motion-wise, for now). Fix the table and the code's anchors to match.
- **Intro fight (INTRO-HORDE):** no extra allies; allies should die; Jin's side outnumbered, barely making it out of the opening fights (the boss fight is still lost, as in the game).
