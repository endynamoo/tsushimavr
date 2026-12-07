# Dual wield: either blade in either hand, held either way

The owner, 2026-12-06: "Make sure both weapons can be held both ways, so reverse grip and
forward grip. That way, if you want to dual wield them in any kind of way, you can. And you
should be able to block and attack with either one." And later the same evening: "Like let me
change hand grip while holding weapons."

`dual_wield.txt` in the game folder tunes it; **without the file it is ON** with the defaults
below (`off` in the file turns all of it off: the katana forward in the right hand, the tanto
reverse in the right hand, as before). Code: `src/game/DualWield.h` (pure, tested by
`dual_wield_selftest`), `src/game/HeldBlade.h` (each blade's frame from either hand, either
way), and the wiring in `CameraProbe.cpp` (`DualWieldHands`, `DriveDraw`, `DriveTanto`,
`PoseJinArms`, `PoseTanto`), `BlockHit.cpp` and `RealHit.cpp`.

**Nothing here has been seen in the headset yet.**

## What it does

### Forward and reverse grip, for both blades, in either hand

- **Forward**: the blade out of the thumb's side of the fist (the katana's grip until now).
  **Reverse**: out of the little finger's side (the tanto's grip until now, bout 155). The
  reverse grip is the forward one turned half way round the grip's Y through the middle of the
  fingers (`heldblade::InGrip`), so the fist stays where it is, the blade runs the other way
  and its edge stays on the same side of the hand, exactly as the tanto's has since bout 155.
- **Chosen as it is taken** (`dualwield::ChooseGrip`): by how the fist lies along the handle.
  The way a blade held forward in that hand would point (the grip frame's +Z) against the
  blade's own way (handle to tip): within 60 degrees of it (`grip_axis 0.5`) is forward (the
  thumb toward its guard), within 60 degrees of the opposite reverse (the thumb toward its
  pommel); across the handle it says nothing and the blade's own grip is kept (the katana
  forward, the tanto reverse). So the usual right-hand draw of the katana stays forward; a
  tanto taken with the thumb toward its guard comes out forward. `nogripchoice`: each blade's
  own grip at every take.
- **Turned over while held: a quick roll of the wrist** (`dualwield::RollFlip`). The forearm
  rolled by **140 degrees or more within 0.4 s** (either way round), while the hand itself
  moved **slower than 100 cm/s** on average over the roll, and not within 0.8 s of the last
  flip. Why this gesture: no button is free while a blade is held (A, B, X, Y, the sticks and
  their clicks, the triggers and grips all do something), and a roll that large is nearly all a
  wrist can turn, so it is not made by accident; in a swing the hand moves far faster than
  100 cm/s, so a roll in a cut never flips. Jitter, slow rolls (over 1 s) and rolls of 120
  degrees do nothing (tested). A haptic tick says it flipped. `noflip` turns it off;
  `flip_angle`, `flip_time`, `flip_still`, `flip_rest` tune it.
- Everything that follows the blade follows its grip at once: the blade's frame comes from the
  hand through `heldblade::FromHand`, so the joint it is drawn on, the swing points that real
  hits and blocks use, the walls and Jin's body, its weight and recoil all turn with it in the
  next image. The fingers close on the handle the same way both ways (the handle stays on the
  same line through the fist).

### Either blade in either hand

- **The left hand's grip** (`dualwield::GripFrame`): the game's own two-hand grip of the left
  hand (`hilt::kLeftWrist` and its fingers and thumb, 208 samples on 2026-12-01), slid up the
  hilt so its fingers' middle is where the right hand's is when it holds alone
  (`LeftAloneSlide`, 13.9 cm). The left hand's joint is joint 513's frame (X along the fingers,
  Z away from the thumb), as PoseJinArms already builds it.
- **The tanto in the left hand**: a left grip at its handle (within `reach` of `tanto.txt`, and
  nearer its handle than its sheath's middle) draws it, the same draw as the right hand's (a
  cross draw from the right front of the belt). The left hand is then its hand for the draw,
  the hold, the put-away, the drop and the flip.
- **The katana in the left hand: by the pass.** Draw it with the right hand as always, put the
  left hand on the hilt too (the two-hand grip), and let go with the right: it stays in the left
  hand (before, it fell). The same with any held blade: the other hand's grip within 12 cm
  (`pass`) of its handle takes it over at once, the hand that held it lets go
  (`dualwield::PassTo`). So the katana can be in the left hand and the tanto drawn by the
  right, or the tanto drawn by the left and the katana by the right.
- **Not built: the left hand drawing the katana straight from its scabbard.** The left hand's
  hold on the scabbard's mouth (the draw's other hand, `kGrab[0]`) is within reach of the hilt
  (24 and 20 cm), so telling a left grip on the hilt from one on the scabbard needs where the
  left wrist really is in a same-side draw, from the headset. The pass gives the same result.
- `noleft` keeps every blade in the right hand (the left hand keeps the scabbard and sheath).

### Blocks and real hits with both

- **Blocks** (`BlockHit.cpp`): the second hand's thing was already a stand-in guard (the held
  scabbard or sheath, `SetHeldGuard`): against each enemy weapon whichever of the two is nearer
  is the one its attack must cross. A second **blade** is now fed the same way, and each of the
  two has its **own swing history** (its tip round its hilt), so a parry's grade (soft, perfect,
  block) is by the swing of the blade that meets it, never the other one's. One hand or both:
  the same `Meet`, `ClassifySwing` and physical LB as before.
- **The first blade and the second** (`dualwield::FirstBlade`): the katana whenever it is in a
  hand (either), else the tanto. Chosen by what is held, not by the hand, so that a blade
  turning into one hand never takes the first track from the other for a moment; and the tanto
  has no finishers anyway.
- **Real hits** (`RealHit.cpp FollowTrack`): each held blade has its own track: its own swing
  (`swing::Swing`: speed, sweep, thrust, heavy), its own last places, rays (also the ones cast
  on the game's threads an image later) and world speed. The first track is the full path as
  before: the enemies told of its swings, the heavy swing, the aim, the game's finishers and
  counters. The second track (`SetSecondBlade`; the swing state swapped in, `SwapTrack`) makes
  its own cuts (the same `Meet`: guards, shields, damage by power, the tanto's half damage by
  its own kind), but tells nobody and never starts one of the game's moves (finisher, counter,
  assassination: `finisher: swing N of the second hand's blade would kill ...: its own hit`): a
  game move has Jin's body and both blades. Its swings are numbered from 1,000,000 up, so they
  are never taken for the first track's.

### What renders where

- The katana is on joint 637 whenever the game has it drawn (as before); the mod writes 637
  from whichever hand holds it (`heldblade::FromHand` on joint 561 or 513).
- The stops at walls, trees, props, the ground and Jin's body (`TouchSword`, `StopSwordAtBody`),
  the weight and the push on a block (`KickBlade`) are the first blade's, in the hand that holds
  it (the other hand's forearm and palm are then the ones it stops at). The second blade has
  none of them yet.
- The tanto is put on 637 while out, or 639 while the katana is on 637 (`spare`, bout 164),
  chosen as it leaves its sheath (`AttachLatch`); the mod writes that joint from whichever
  hand holds it. The game itself never shows a weapon in the left hand outside the bow (639);
  nothing of the game's is asked to.

## The log

- `dual: dual_wield.txt ON (...)` / `off`, at the start and on a change.
- `grip: the katana in the right hand flips to reverse (a wrist roll of 152 deg in 0.27 s, the
  hand at 31 cm/s)`; and `grip: the tanto in the left hand flips to forward (...)`.
- `grip: the left hand rolled 118 deg in 0.30 s at 40 cm/s: no flip (not far enough)` (a near
  miss: two thirds of the way or more), at most once a second.
- `grip: the katana TAKEN in the right hand FORWARD (the hand's way along it 0.86)`, and for
  the tanto `grip: the tanto TAKEN in the left hand REVERSE (... -0.74)`; `(... 0.12: across
  it, its own grip)`.
- `dual: the katana PASSED to the left hand (...)`, `dual: the tanto PASSED to the right hand`.
- `tanto: TAKEN by the left hand (...)` and the tanto's usual lines.
- `block: a second blade in the other hand guards too, by its own swing (dual_wield.txt)`.
- `real hit: a second blade in the other hand (the tanto): its own swings and cuts`, then the
  usual `real hit:` and `damage:` lines for its cuts (swing numbers from 1000000).

## Headset test

Record it (`record-every-test`). Start on foot, katana sheathed, tanto on the belt.

1. **Flip the katana.** Draw the katana (right hand). Hold the hand still and roll the wrist
   quickly all the way over: the blade turns to a reverse grip (`grip: the katana in the right
   hand flips to reverse`), the hand stays where it is. Roll back: forward again. Swing hard a
   few times with big wrist turns: never a flip.
2. **Flip the tanto** the same way, in each hand.
3. **Grip at the take.** Take the tanto with the thumb toward its guard: it comes out forward.
   Take it as before (bout 155's palm up): reverse.
4. **The tanto in the left hand.** Reach across with the left hand to the tanto's handle and
   draw: it comes out in the left hand. Put it back with the left hand.
5. **The pass.** Katana in the right, left hand on the hilt, let go with the right: the katana
   stays in the left hand and moves with it. Grip its hilt with the right again: back in the
   right.
6. **Both at once.** Katana passed to the left, draw the tanto with the right (or the tanto in
   the left, draw the katana with the right). Both move with their hands.
7. **Blocks.** Against an enemy, block with either blade: sparks and a block. Parry with the
   blade that swings into his attack.
8. **Hits.** Cut an enemy with each blade: both hit (`real hit:` lines; the tanto at half).
   A killing swing with the katana may still be the game's finisher; with the tanto beside it
   it is a plain cut.
9. **What to look for.** The left hand's grip on a blade (the fingers round the handle, not
   through it; the blade out of the thumb's side forward); the reverse katana's edge facing out;
   a blade showing in the wrong hand or in both; any flip you did not mean.

## Left to do

- The left hand drawing the katana from its scabbard (above).
- The second blade (the tanto while the katana is in the other hand) does not stop at walls or
  Jin's body, trail or get pushed; alone, in either hand, it does.
- A grip chosen at the take only from the scabbard or the sheath: a blade picked up from the
  ground, or passed, keeps the way it was held.
- The two-hand grip on a katana held in the left hand (the right as the second hand), and on the
  tanto.
- The game's own finishers with the left hand's blade (it cuts only).
