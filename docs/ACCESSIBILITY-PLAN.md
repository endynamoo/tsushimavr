# Accessibility and comfort plan

Written on 2026-12-02, two days before the open alpha, from the code on `feat/enemy-guard`.
It is a plan only: nothing here is built yet unless it says so.

**Decision (owner, 2026-12-02): all of this waits for the beta gate.** The "alpha" marks
below are the planner's suggestions, kept for when the beta work starts.

**Effort:** S is up to about 2 hours with a self-test, M is 2 to 6 hours and one headset
check, L is more than that or several headset bouts. **When:** *alpha* (before Friday
2026-12-04), *beta*, or *later*.

Every new setting follows the rule in [LAUNCHER-SETTINGS.md](LAUNCHER-SETTINGS.md): a
file in the game folder, a line in `Settings()` in `src/launcher/LauncherCore.h`, its
name in `tools/uninstall.ps1`, and a row in that document, in the same commit. Most of the
items below are numbers that are fixed in the code today, so the work is mostly turning a
`constexpr` into a value read by the settings loop in `CameraProbe.cpp` (around line
7160), as `vr_bow.txt` and `more_attackers.txt` already are.

## Do now, for the alpha

The best value for the effort, and safe to test at a desk or in one bout. None of them
changes what happens when its file is absent.

| # | What | File | Effort |
|---|---|---|---|
| 1 | **Seated and standing presets** in the launcher, and a short "Comfort and accessibility" list in INSTALL.md of what already helps (below) | none new: `room_scale.txt` off and `no_leg_follow.txt` on for seated | S |
| 2 | **Combat assist**: lower swing speed bars, wider block angles, a perfect parry with one hand, and an easier arrow swat | `combat_assist.txt` | S to M |
| 3 | **Haptic warning for arrows** at Jin, from the arrival time that `ArrowDeflect.cpp` already has | `no_arrow_warning.txt` | S |
| 4 | **Turn speed**: scale the right stick before the game sees it | `turn_speed.txt` | S |
| 5 | **Virtual screen** size and distance, and placed where the player looks when it opens | `screen.txt` | S |
| 6 | **Lighter grip**: the grip and trigger levels that count as held | `grip_threshold.txt` | S |
| 7 | **Bow for short reach or seated**: nock range and full draw length in `vr_bow.txt` | 6th and 7th numbers | S |
| 8 | **No spark flash**: keep the sparks, without the 26 cm flash, for light sensitivity | `no_spark_flash.txt` | S |

Left-hand mode is **not** in this list. It touches the sword, scabbard, grips, fingers and
bow together, and needs at least two headset bouts (section 1). For the alpha, the README
should say that the sword is right-handed for now.

## What already helps today

Worth listing for players, as it costs nothing:

- **Buttons still fight.** With `real_hits.txt` off, the game's X and Y attacks work
  while the katana is held. B dodges. So a player who cannot swing hard can still play
  the game's own combat (Jin's arms do not animate the attack). There is no button guard:
  the left grip is never the game's LB while the mod knows the sword (`SwordButtons.h`),
  and the guard is only the blade held up across the attack (`physical_blocks.txt`; the
  owner's decision of 2026-12-04, COMBAT-DESIGN.md 2.8). A button guard for players who
  cannot hold the sword up would be a new, opt-in setting.
- **The head can aim the bow.** With `vr_bow.txt` off, the game's own bow aims at the
  middle of the view.
- **Force pull** brings dropped items back from 2 m (`force_pull_speed.txt`), so a
  seated player never has to reach the floor.
- **Level horizon.** The game's camera pitch and roll are dropped (`ComposeView` in
  `CameraMath.h`), and the view only turns with the head or the right stick
  (`ViewHeading`). On the horse, the gait's bounce is smoothed (`ride_camera.txt`) and the
  left stick alone steers, so the player can look around freely.
- **Lens effects off.** The launcher's Graphics page turns off depth of field, motion
  blur, film grain, the game's vignette and lens flares.
- **Recenter** by holding the right stick click, or with `recenter.txt`.
- **Crouching off** (`no_leg_follow.txt`), so a seated player is not crouched.
- **Fewer attackers.** `more_attackers.txt` writes the game's melee budget
  (`MoreAttackers.h`, the game's own is 5 to 9 by group size). A budget below the game's
  would make fights calmer; the parse would need to allow it (see 4.6).
- **No blade weight** (`sword_weight.txt` 0), and no recoil (`recoil.txt` is off by default).

## 1. Left-hand mode

**What:** the katana in the left hand, the scabbard on the right hip, the bow in the
right hand and drawn with the left. **Who:** left-handed players, and players with an
injury or a weaker right arm. **Why it matters:** the whole design is "you are the
swordsman", and today that swordsman is always right-handed.

### What is right-handed today

| Area | Where | What is fixed to a side |
|---|---|---|
| Controller bindings | `HeadTracking.cpp` `PollActions` (about line 670) | right grip is RB and the sword; left grip is LB and the scabbard; left stick click is L3 and the thumb push; right stick click is R3, recenter and the D-pad shift (`StickShift.h`); left trigger raises the bow, right trigger draws |
| Buttons the sword blocks | `SwordButtons.h` | `taken_[0]` is the scabbard, `taken_[1]` the handle; LB is the draw; the left stick click is the thumb |
| The draw | `NativeDraw.h` | `hold[0]` is the scabbard and `hold[1]` the handle; `kGrab[2][3]` and `kReach[2]` per side; `Grab()` mirrors only when the scabbard was turned; the swivel on the hip turns toward the right hand |
| The scabbard on the hip | `PinScabbard` and `nativedraw::Holster` in `CameraProbe.cpp` (about line 3049) | joint 592, learned on the left hip from the game's pose |
| The sword in the hand | `PlaceSword`, `HoldProps` in `CameraProbe.cpp` | joint 637 follows Jin's right hand (561) |
| Grips on the hilt and scabbard | `HiltAnchor.h` | `kWrist`, `kFingers`, `kThumb` are the right hand on joint 637; `LeftHold` is the second hand on the hilt, which never steers |
| Fingers | `FingerPose.h` | `kGripPoses` are `kRightHilt`, `kLeftHilt`, `kLeftScabbard`; `kThumbPoses` is the left thumb on the scabbard. There is no right hand on a scabbard |
| Weight | `NativeWeight.h` | the left hand on the hilt makes it lighter; the scabbard's weight is in the left hand |
| Hits and blocks | `Swing.h`, `RealHit.cpp`, `BlockHit.cpp`, `BladeBlock.h` | mostly side-free, as they are measured on the blade. The sides are: both hands is "the left hand within `kBothHandsCm` of the hilt"; `kHand` and `kThrustHand` use the sword hand's wrist |
| The sword stops at things | `BladeTouch.h`, and `CameraProbe.cpp` near line 2274 | "turns and moves the right hand", the left one on the hilt goes with it |
| Recoil | `Recoil.h`, `CameraProbe.cpp` near line 3263 | pushes the right hand back |
| Haptics | `HeadTracking.cpp` `BuzzHands`, `Clash`, `HitPulse` | a hit is always hand 1; a clash is hand 1 plus 0.7 (`clash::kLeft`) in hand 0 with both on the hilt; the draw pulses use 0 for the scabbard and 1 for the handle; arrow ticks go to the right controller |
| Hands that touch | `SelfTouch.h`, `KeepOthers` in `CameraProbe.cpp` | "the other arm", the hilt and the scabbard, by side |
| The bow | `VrBow.h`, `PlayBow` in `HeadTracking.cpp`, `HoldProps` | `bowHand` is `HandPose(0)`, `drawHand` is `HandPose(1)`; the bow (joint 639) in Jin's left hand (513), the arrow (637) in his right; LT raises, RT draws |
| Arms | `NativeArms.h` | not a problem: each controller already drives its own arm (`kArms[2]`), and that stays |

There are several hundred side indexes in these files (most in `CameraProbe.cpp` and
`NativeDraw.h`), but they are only a few ideas repeated.

### How

1. **Name the sides first (S, any time, no change in behavior).** A small `Handed.h`
   with `SwordHand()` and `OffHand()` (1 and 0 today), used in place of the literal 0
   and 1 in the files above. The self-tests stay green, so this can be merged before
   anything is mirrored. It also makes later reviews easier.
2. **Input and haptics (M).** `left_handed.txt`: the grips and triggers swap roles
   (the left grip holds the sword and is RB, the right grip holds the scabbard and is LB;
   the right trigger raises the bow and the left draws), the thumb push moves to the right
   stick click while the scabbard is held, and all haptics go through `SwordHand()`. Keep
   the sticks and face buttons as they are, as a separate choice (below).
3. **The scabbard on the right hip (M).** Mirror what `Holster` learned across Jin's
   hips: the place's side axis negated, and the turn as S·R·S with S = diag(-1, 1, 1) in
   the hips' frame, so it stays a proper rotation. Mirror `kGrab` and the swivel's
   direction, and the highlight's place follows. The obi may show a small gap, as the
   scabbard is not tucked into it on that side.
4. **The sword in the left hand (L).** `PlaceSword` and `HoldProps` from Jin's left hand
   (513). `HiltAnchor`: the left hand's grip on the hilt is already measured (`LeftHold`,
   `kLeftHilt`), so it becomes the main grip, and the right hand becomes the second one
   that never steers. A new `kRightScabbard` grip pose and right thumb poses, mirrored
   from the left ones: bends carry over, and the thumb's `along` and `hinge` vectors are
   mirrored with the hand axes in `NativeArms.h` (left fingers +X, palm +Y, thumb -Z;
   right -X, -Y, +Z). Then `NativeWeight`, `BladeTouch`, `Recoil` and the two-hands test.
5. **The bow (M).** Swap `bowHand` and `drawHand` in `PlayBow`, and in `HoldProps` put 639
   in Jin's right hand (561) and the arrow in his left. The launch along the hands already
   works from either hand, as it is the line between them.
6. **Tests.** Mirrored cases in `native_draw_selftest`, `hilt_anchor_selftest`,
   `finger_pose_selftest`, `vr_bow_selftest` and `stick_shift_selftest`, then two bouts:
   draw, put away, drop and pull back, both hands on the hilt, blocks, a finisher, and the
   bow.

**A limit that stays:** the game's own moves are right-handed: its finishers, counters,
the dash strike, button attacks, and its draw animation. While the game has his body
(`NativeFinisher.h`), the sword would be in his right hand, and glide back after. This
needs saying in the notes, not fixing.

**Separate input choices, which help left-handers and others:**

- `swap_sticks.txt` (S to M): move with the right stick and turn with the left. Swap the
  two vectors and the two clicks at the top of `PollActions`, so `StickShift`, the horse
  (`RideSteer.h`, `HorseBack.h`) and `roommove::SetStick` all follow. The thumb push and
  the thumb's ready pose (`LeftStickTouched`) must stay with the scabbard hand. Could ship
  in the alpha if it is tested once.
- Face buttons stay where the game's prompts expect them. A remap file later, if asked.

**When:** step 1 can go in any time. Steps 2 to 6 are for the **beta**: L in all, about
two days of work and two or three headset bouts.

## 2. Physical accessibility

| Item | What, and who it helps | How, in this code | Effort | When |
|---|---|---|---|---|
| 2.1 Seated preset | For players in a chair or wheelchair, or who tire standing. Room scale off, crouching off, force pull on | A preset button on the launcher's Movement tab that sets existing files. The view is already at Jin's eye height whatever the player's height, as it hangs from his head joint and the recenter is taken where the player sits | S | **alpha** |
| 2.2 Height offset for a seated player who recentered standing | Today a player who recenters standing and then sits is crouched, or sees from low | `seated.txt <cm>`: add to the head's height before `ComposeView`, and keep crouching off | S | beta |
| 2.3 Reach scale | Short arms, a seated player whose armrests block, children, limited shoulder range: the hands reach further than the controllers | `reach.txt <scale>`: scale each controller's offset from a point between the shoulders (from the head pose) before `StageToWorld`. Everything (draw, bow, blocks) follows, as all use the same hands. Jin's arms already stretch up to 30% (`kReachBuffer`) | M | beta |
| 2.4 Easier draw | The draw needs a 52 cm pull with one hand. Shorter for short reach or seated | `draw_length.txt <share>`: `kFree` and `kFreeThumb` in `NativeDraw.h` (60% and 50% of 86 cm) from a setting, 30% to 60% | S | beta (or alpha with item 2) |
| 2.5 Bigger grab range | Finding the hilt and scabbard mouth without looking, for low vision or a shaky hand | `kReach[2]` in `NativeDraw.h` (24.2 / 19.8 cm) and `LeftHold::kReach` from a setting | S | beta |
| 2.6 Lighter grip and trigger | Weak grip, arthritis, tremor: the grip counts as held at 0.5 today | `grip_threshold.txt <grip> <trigger>`: the `> 0.5f` in `PollActions` and the bow's `0.3f` | S | **alpha** |
| 2.7 Toggle grip | Holding the grip through a whole fight is tiring. Press once to take the sword; it stays until it is put away, or the grip is pressed twice quickly (drop) | `grip_toggle.txt`: a latch in front of `NativeDraw`'s `in.grip`. Throwing goes away in this mode. The same latch for the scabbard | M | beta |
| 2.8 Let go is put away | For one hand, or low vision: aiming the tip into the scabbard is hard. Letting go near the hip slides it in | In `NativeDraw.h`, a release within about 30 cm of the mouth starts the existing line-up and slide in (`kLineUp`) instead of a drop | M | beta |
| 2.9 One-handed play | One arm, or one arm in a sling. The sword already works with one hand; the scabbard hand is optional | A perfect parry with one hand (item 2 below). 2.8 for putting it away. The bow needs two hands: point to the head aim (`vr_bow.txt` off). Movement still needs the left stick: a one-controller mode (the sword hand's stick moves while a button is held) is **later** | S (parry) / L (one controller) | alpha / later |
| 2.10 Combat assist | Lower strength or speed, a small playspace (no room for a 120 cm sweep), older players | `combat_assist.txt <swing> <block>`: `swing` scales `kCutTouch` (550), `kGuardedTouch`, `kCut` (120 cm), `kHand` (30 cm) and `CutNeeded` in `Swing.h`, and the swat bars `kSwat` / `kSwing` in `ArrowPath.h`, down to about 0.4. `block` widens `kPerfect` / `kSoft` / `kBlock` (10/25/45 degrees) and `kNear` in `BladeBlock.h`, and lets `Classify` give a perfect parry with one hand. These are now `constexpr`, used in pure functions, so they become parameters, and `swing_selftest` / `block_selftest` / `arrow_selftest` get a case each | S to M | **alpha** |
| 2.11 Assisted deflect | Arrows are hard to see coming in first person | With the warning (4.3), a larger `kRadius` and `kGuardRadius` in `ArrowPath.h` so a blade held across the line counts again, as before bout 20 | S | beta |
| 2.12 Bow assist | Short arms, seated, or weak draw | `vr_bow.txt` 6th and 7th numbers: `nockRadius` (20 cm; large means "anywhere nocks", an auto-nock) and `fullDraw` (60 cm; down to 35). `drawStart` follows. Already in `vrbow::Config` | S | **alpha** |
| 2.13 Smaller playspace | Room scale, dodges and big swings need room | Room scale stays off by default; 2.10 shortens the swings. A playspace warning comes from the runtime's guardian | none | — |

## 3. Comfort

| Item | What, and who it helps | How, in this code | Effort | When |
|---|---|---|---|---|
| 3.1 Smooth turn speed | Smooth turning is the game's own camera turning, from the right stick. Slower helps anyone prone to sickness | `turn_speed.txt <scale>`: scale `pad.rightStickX` in `PollActions`. The game's own camera sensitivity in its menu may do this too (check it in a bout, then say so in INSTALL.md) | S | **alpha** |
| 3.2 Snap turn | The most asked-for comfort option in VR | `snap_turn.txt <degrees>` (30, 45, 90): when the right stick passes 0.7, add the step to `ViewHeading`'s heading (`CameraMath.h`) and send no right stick X to the game. Jin's body follows the view (`NativeTurn.h`), and moving is relative to the view the mod gives the game. Needs a check that the game camera's own heading drift does not pull Jin back. Not while the bow is drawn in modes 2 and 3 | M | beta |
| 3.3 Vignette | Narrows the view while moving, turning, riding fast, dodging, and in the game's moves. The most effective comfort aid after snap turn | A head-locked quad layer in VIEW space: a black ring with alpha (`XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT`), added after the projection layer in `HeadTracking.cpp` (about line 2920). Making the quad bigger widens the hole, so its strength is only its size. Driven by `PlayerTurning()`, `PlayerMoving()`, the ride speed, `PlayerDodged()` and `realhit::Finishing()`. `vignette.txt <strength>` | M | beta (alpha only if time) |
| 3.4 Keep the view still in the game's moves | In bout 19 the view swung toward a lantern during a finisher. The game moves Jin's body in finishers, counters, the dash strike, rolls and climbs, and the eye follows his head joint | Read the bout 19 log first: the heading only changes while the stick turns (`ViewHeading`), so the swing is likely the eye's place following his animated head, or the body turn. Then `still_moves.txt`: while `GameMove` runs (and in rolls), hold the heading, and move the eye along a smoothed path that keeps its height (as the riding camera smooths the gait). The option off keeps today's view | M | beta (first in the list) |
| 3.5 Riding comfort | The horse's speed and turns are a big source of sickness | Already smoothed. Add the vignette (3.3) at a gallop, and a "steady" choice for `ride_camera.txt` with a longer settle time. Document it | S | beta |
| 3.6 Dodges and rolls | A dodge moves the view sideways fast; a roll dips it | The vignette, and 3.4 for rolls | with 3.3 / 3.4 | beta |
| 3.7 Sprint and combat pace | `combat_pace.txt` makes Jin faster in fights (up to 450 cm/s) | Keep it off in the seated preset. A top speed for movement (`move_speed.txt`, scales the left stick) | S | beta |
| 3.8 Slow motion | The game slows time to 0.1 after a perfect parry or dodge. Some players find it strange in VR, others like it | Leave it. Later: write the time scale at `+0x149EE00` (`SlowMotion.h`) to skip or shorten it. Risky: the counter window depends on it | M | later |
| 3.9 Height, IPD and world scale | The view is life-size from Jin's eyes; the eye distance is the headset's | A world scale needs the stereo half-IPD (`SetStereoHalfIpd` exists), only with `stereo_on.txt`. `eye_offset.txt` already moves the eye | S | later |
| 3.10 Virtual screen | Menus and cutscenes are on a 1.6 x 0.9 m screen at 2 m, fixed in the room (`setupQuad` in `HeadTracking.cpp`). A player who has turned in the room, or cannot turn, finds it behind or beside them | `screen.txt <width m> <distance m>`, and place it in front of the head's heading each time it opens (it already resets the view's heading on the way back). Curved or bigger for low vision | S | **alpha** |
| 3.11 Flashes and shake | Light sensitivity, migraine, epilepsy. The block flash is 26 cm (`kFlash` in `SparkMath.h`); the death flash is the game's | `no_spark_flash.txt` keeps the sparks without the flash; `no_block_effects.txt` already removes both. The game's camera shake is mostly gone, as pitch and roll are dropped | S | **alpha** |
| 3.12 Horizon lock | Already done for the view. On the virtual screen, a cutscene's camera can still tilt | Nothing for the alpha. A level screen is a later choice | — | done |
| 3.13 Recenter | A 0.8 s hold of the right stick click (`StickShift.h` `kHoldMs`). Hard for some hands | From a setting, and a recenter button in the launcher that writes `recenter.txt` while playing | S | beta |
| 3.14 Comfort tab | One place for all of these | A `Tab::Comfort` in `LauncherCore.h` (with `TabName`), with the presets at the top | S | alpha with 2.1 |

## 4. Seeing, hearing and understanding

| Item | What, and who it helps | How, in this code | Effort | When |
|---|---|---|---|---|
| 4.1 Subtitles and HUD | The game draws them into its image, which fills the headset's view, so they sit at the edges. Hard to read for everybody, more so with low vision | Now: tell players to use the game's own subtitle and text size options, and `no_view_fill.txt` if text is cut off. Later: cut the HUD's area out of the game image onto its own quad below the view, as the Cyberpunk 2077 VR port's `HudQuad` does (`CYBERPUNK-PARITY-PLAN.md`, M7) | S (notes) / L | alpha / beta |
| 4.2 HUD scale | The same quad, with a size and distance | With 4.1 | M | beta |
| 4.3 Haptic cue for arrows | Arrows from outside the view, for deaf and hard of hearing players, and everyone in first person | `ArrowDeflect.cpp` knows each arrow at Jin and when it lands. A short double pulse about 0.5 s before, in the controller on the side it comes from, through `TouchBuzz` or `PulseHand`. `no_arrow_warning.txt` turns it off | S | **alpha** |
| 4.4 Haptic cue for melee attacks | The same for blades. `BladeBlock.h` already keeps the enemy blades that close on Jin (`kClosing`, the recent samples) | A light tick when an enemy blade starts to close within reach, on its side. A distinct one for the game's unblockable attacks once their state is found (`move:` log lines) | M | beta |
| 4.5 Parry window cue | Learning the timing without sound | A short tick in the sword hand when an attack is within the block window. Same data as 4.4 | M | beta |
| 4.6 Calmer fights | Fewer enemies attack at once: for learning, and for players who are overwhelmed in first person | Let `more_attackers.txt` take a melee budget below the game's (`kGameBudget` is 5 to 9). The game's difficulty setting also applies, and its parry timing still matters, as the mod's blocks press the game's LB | S | beta |
| 4.7 Highlight colors | The scabbard highlight is orange (`Highlight.cpp`), the sparks orange and yellow. With red-green color blindness, orange is hard to tell from green grass and brown leaves | `highlight.txt <r g b> <size>`: color and size from a setting | S | beta |
| 4.8 Swing feedback | Players cannot see how hard a swing has to be. Helps anyone using combat assist to tune it | While practising, the blade glows a little when its speed passes the hit bar (the highlight renderer can draw on the blade) | M | beta |
| 4.9 Practice mode | `training_mode.txt` is out of date and cannot be finished (`archive/TRAINING.md`) | Replace it: a practice switch that shows the swing feedback (4.8), logs each block's grade, and turns on calmer fights. The game's own duels and bandit camps are the range. Retire the old magenta target | M | beta |
| 4.10 Audio cues | Blocks have no sound yet; deaf players need the haptics, blind and low-vision players need sounds | The mod's own sounds (not the game's), for a clash and a perfect parry, through XAudio2. `AudioProbe.cpp` is only a probe today | M | beta |
| 4.11 Tips | Players may not know that holding the hilt near the guard makes swings easier, or that the guard is the blade held up across an attack (no grip or button guards) | A tips page in the launcher, and in INSTALL.md | S | **alpha** (notes) |
| 4.12 Damage numbers and cues | `COMBAT-DESIGN.md` 7 lists damage numbers as an accessibility option | Needs a HUD (4.1) | L | later |

## Order after the alpha

1. Keep the view still in the game's moves (3.4), as it was seen in a bout.
2. Vignette (3.3) and snap turn (3.2): built on 2026-12-04, not headset-tested yet ([COMFORT.md](COMFORT.md)).
3. Left-hand mode (section 1), starting with the side names.
4. Toggle grip (2.7), let go is put away (2.8), reach scale (2.3).
5. Melee attack cues (4.4, 4.5), calmer fights (4.6), practice mode (4.9).
6. HUD and subtitles on their own quad (4.1, 4.2).
