# Dual wield: either blade in either hand, held either way

> **Status (2026-12-10):** ✅ confirmed in the headset (README: dual-wield, either grip in either hand, tosses between hands).

The owner, 2026-12-06: "Make sure both weapons can be held both ways, so reverse grip and
forward grip. That way, if you want to dual wield them in any kind of way, you can. And you
should be able to block and attack with either one." And later the same evening, in the
headset (about 22:20): "Katana reverse grip should be good at defense but it's currently not.
Rolling it over isn't the way I want to handle the grip flipping, let's just do the classic: the
way you grabbed it is the way it comes out. Left hand pulls it out in reverse grip by default,
then you can toss it to your other hand, and vice versa with the tanto."

`dual_wield.txt` in the game folder tunes it; **without the file it is ON** with the defaults
below (`off` in the file turns all of it off: the katana forward in the right hand, the tanto
reverse in the right hand, as before). Code: `src/game/DualWield.h` (pure, tested by
`dual_wield_selftest`), `src/game/HeldBlade.h` (each blade's frame from either hand, either
way), `src/game/BladeBlock.h` (`MotionAt`, the reverse blade's parry), and the wiring in
`CameraProbe.cpp` (`DualWieldHands`, `DriveDraw`, `DriveTanto`, `GripAtTake`, `PoseJinArms`,
`PoseTanto`, `StopSwordAtBody`), `BlockHit.cpp` and `RealHit.cpp`. The research behind the grip
rework: `build/housekeeping/captures/GRIP-REWORK-2026-12-06.md`.

**The first build (the wrist-roll flip) was tried once in the headset; the grip rework (no
flip, the left hand's draw, the toss, the reverse defence) has not been seen yet.**

## What it does

### Forward and reverse grip, for both blades, in either hand

- **Forward**: the blade out of the thumb's side of the fist (the katana's grip until now).
  **Reverse**: out of the little finger's side (the tanto's grip until now, bout 155). The
  reverse grip is the forward one turned half way round the grip's Y through the middle of the
  fingers (`heldblade::InGrip`), so the fist stays where it is, the blade runs the other way
  and its edge stays on the same side of the hand, exactly as the tanto's has since bout 155.
- **Decided only as it is taken, the classic way** (`dualwield::ChooseGrip`, CameraProbe's
  `GripAtTake`): "the way you grabbed it is the way it comes out". At every take (a draw from
  the scabbard or the sheath, a pass, a catch, a pick-up) by how the fist lies along the handle:
  the way a blade held forward in that hand would point (the grip frame's +Z) against the
  blade's own way (handle to tip): within 60 degrees of it (`grip_axis 0.5`) is forward (the
  thumb toward its guard), within 60 degrees of the opposite reverse (the thumb toward its
  pommel); across the handle it says nothing and **that hand's own grip** is taken
  (`heldblade::OwnGrip`): the katana **forward in the right hand and REVERSE in the left**, the
  tanto reverse in either. A force pull from afar (the hand never met the handle) takes that
  hand's own grip too. `nogripchoice`: each hand's own grip at every take.
- **Never turned over while held.** The wrist-roll flip of the first build is gone (the owner:
  "Rolling it over isn't the way I want to handle the grip flipping"). To change grip, take it
  again: pass it, or toss it to the other hand and back.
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
  the hold, the put-away, the drop and the toss.
- **The katana in the left hand, three ways.**
  - **Drawn from its scabbard by the left hand** (the owner: "Left hand pulls it out in reverse
    grip by default"). The left hand's hold on the scabbard's mouth and on the hilt are within
    reach of each other (its wrist 24 and 20 cm), so the wrist alone could not tell them apart:
    its FIST does (`dualwield::LeftFistOnHilt`). The middle of the left hand's fingers (where
    its grip frame puts `hilt::Middle(0)`), in the sword's own space: along the hilt between its
    end (-20, 3 cm past it allowed) and the guard (9), within 10 cm of its line, is the hilt; past
    the guard it is the scabbard's mouth, as before. Only with the right hand not on the hilt and
    its grip up, the left holding nothing (not the scabbard). The left hand then plays the hilt's
    part in the draw (a one-hand draw: a 9 cm pull starts it), its place on the hilt from its
    fist (`LeftSlideOnHilt`), and the blade comes out in the way the hand took it: reverse
    unless the thumb clearly points to the guard.
  - **By the pass.** Draw it with the right hand, put the left hand on the hilt too (the two-hand
    grip), and let go with the right: it stays in the left hand. The same with any held blade,
    either hand first: the second hand on its handle is a fake grip (docs/WEAPON-SYSTEM.md, grip
    roles), and when the first hand lets go it holds the blade. A press alone never takes a
    held blade over any more (bout 229: `dualwield::PassTo` was the original two-hand bug). The
    grip is decided by how the new hand lies along it.
  - **By the toss** (below).
  So the katana can be in the left hand and the tanto drawn by the right, or the tanto drawn by
  the left and the katana by the right.
- `noleft` keeps every blade in the right hand (the left hand keeps the scabbard and sheath).

### The toss: from one hand to the other

The owner: "then you can toss it to your other hand, and vice versa with the tanto". Let go of a
blade (the katana or the tanto, either hand) with a small throw toward the other hand, or simply
let go with the other hand gripping near it: it flies with the normal drop's physics
(`NativeDrop.h Fallen`), and **a free hand whose grip is down catches it** while it is in the
air, once its handle comes within **25 cm** of that wrist (`catch`), within **1.5 s** of being
let go (`catch_time`) (`dualwield::Catches`). The grip may already be down as it comes. The
other hand is asked first; the hand that threw it may catch it again too. Free: not holding the
scabbard, the tanto's sheath, the other blade, a gadget or the bow; not on horseback (the reins).
The caught blade turns into that hand in a few hundredths of a second (the pick-up's force pull
over that short way), and **its grip is decided by how that hand meets its handle**
(`GripAtTake`, "caught in the air"). A toss nobody catches falls on as any drop and is picked up
as before. `notoss` turns catching off.

### Blocks and real hits with both

- **Blocks** (`BlockHit.cpp`): the second hand's thing was already a stand-in guard (the held
  scabbard or sheath, `SetHeldGuard`): against each enemy weapon whichever of the two is nearer
  is the one its attack must cross. A second **blade** is now fed the same way, and each of the
  two has its **own swing history** (its tip round its hilt), so a parry's grade (soft, perfect,
  block) is by the swing of the blade that meets it, never the other one's. One hand or both:
  the same `Meet`, `ClassifySwing` and physical LB as before.
- **A blade held in reverse defends as a forward one** (the owner: "Katana reverse grip should
  be good at defense but it's currently not"). Its block segment always followed the real blade
  (the swing points come from joint 637 as written from the reversed grip, so they run from the
  fist back along the forearm). What was wrong:
  1. **Its parries were all taken for blocks.** Whether a swing goes INTO the attack
     (`blade::Against`) was asked of the tip's motion round the hilt. A forward blade turns
     about the wrist, elbow or shoulder, at its hilt or behind it, so that is how the part that
     meets moves. A reverse blade lies along the forearm and is swept by it round the ELBOW,
     which lies along the blade about 25 cm from the fist: the part between the fist and the
     elbow, where a cut across the forearm meets it, moves with the fist, against its tip. Swept
     up into a downward cut, its tip went down with the cut: "a block". Now, for a blade held in
     reverse, it is asked how the place where it meets moves round the place the blade turns
     about (`blade::MotionAt`, from its hilt's and tip's motion; `BlockHit.h SetGrips` says which
     blades are reverse). The swing's speed and turn are the same as a forward blade's: the same
     30% easier windows, one hand or both (tested: a reverse katana level across a downward cut
     is a block held still, a perfect parry swept up by the forearm, a soft one slower, a block
     swept down).
  2. **Its own upper arm pushed it off.** Jin's body stops the blade (`SwordBody.h`), both upper
     arms included; a reverse katana runs along its own forearm and on past that elbow, through
     that upper arm's end, so the shown blade (which the block follows) was pushed off the
     player's. That arm's upper arm is no stop for a reverse blade now.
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

### Two blades in one hand: the pinch

The owner, bout 230 (one right press drew the katana and force pulled the tanto into the same
hand): a feature, made deliberate (DualWield.h, the pinch;
captures/TWO-BLADES-ONE-HAND-RESEARCH-2026-12-08.md).

- One press takes one blade: a press that took the katana into a hand takes nothing else into
  that hand ("tanto: NOT taken: the same right press took the katana").
- With the katana in a hand and its grip down, that hand's TRIGGER takes the tanto into the
  same fist: from its sheath (its handle within tanto.txt `reach`; snatched straight out), or
  from the ground or the air (within 45 cm, or pointed at up to 2 m). "tanto: PINCHED".
- It lies beside the katana's handle, under the fingers, in the OTHER grip from the katana's
  (one blade up, one down). The katana stays the first blade; the tanto is the second (its own
  swings, cuts and guard).
- Let the trigger go: the tanto falls (or is thrown). Let the grip go: both go. The other
  hand's grip at its handle takes it over. RT is kept from the game while it is pinched.
- `nopinch` in dual_wield.txt: no pinch.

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
- `grip: the katana TAKEN by the left hand: reverse (across the handle, 0.12: the left hand's
  own grip; drawn from its scabbard)`, `grip: the katana TAKEN by the right hand: forward (the
  thumb toward its guard, 0.86; picked up)`, `grip: the tanto TAKEN by the right hand: reverse
  (the thumb toward its pommel, -0.74; caught in the air)`.
- `dual: the LEFT hand takes the katana's hilt in its scabbard (its fist -4.2 cm along the
  sword, 5.1 off its line; ...)`, or `dual: the left grip at the katana: its fist 13.8 cm along
  the sword ...: the scabbard's, not the hilt`.
- `dual: the katana PASSED to the left hand (...)`, `dual: the tanto PASSED to the right hand`.
- `toss: the katana from the left hand toward the right at 180 cm/s`, then `toss: the katana
  from the left to the right hand: CAUGHT (its handle 14 cm from the wrist, 0.31 s after it was
  let go)` or `toss: the tanto from the right to the left hand: missed (it landed): it falls on`.
- `block: an attack by ...: perfect parry (...), health 100.0 (reverse grip)` and `parry: LB for
  an attack ... (reverse grip)`: the blade that met it was held in reverse.
- `tanto: TAKEN by the left hand (...)` and the tanto's usual lines.
- `block: a second blade in the other hand guards too, by its own swing (dual_wield.txt)`.
- `real hit: a second blade in the other hand (the tanto): its own swings and cuts`, then the
  usual `real hit:` and `damage:` lines for its cuts (swing numbers from 1000000).

## Headset test

Record it (`record-every-test`). Start on foot, katana sheathed, tanto on the belt.

1. **Draw the katana with the left hand.** Right hand away. Reach down to
   the katana's hilt at the left hip with the LEFT hand, its fist on the hilt (not the
   scabbard's mouth), grip and pull: it comes out in the left hand in REVERSE (`dual: the LEFT
   hand takes the katana's hilt`, `grip: ... TAKEN by the left hand: reverse`). Put it back with
   the left hand. Then hold the scabbard's mouth with the left and draw with the right as
   always: nothing changed there.
2. **No flip.** With a blade held, roll the wrist all the way over and back: it never turns
   over.
3. **Grip at the take.** Take the tanto with the thumb toward its guard: it comes out forward.
   Take it as before (bout 155's palm up): reverse. Draw the katana with the right hand as
   always: forward.
4. **The tanto in the left hand.** Reach across with the left hand to the tanto's handle and
   draw: it comes out in the left hand. Put it back with the left hand.
5. **The pass.** Katana in the right, left hand on the hilt, let go with the right: the katana
   stays in the left hand and moves with it. Grip its hilt with the right again: back in the
   right.
5b. **The toss.** Katana in the left hand: toss it gently toward the right hand, right grip
   held: `toss: ... CAUGHT`, and its grip by how the right hand met it. Back again. Then the
   tanto both ways. Miss one on purpose: it falls and can be picked up as before.
6. **Both at once.** Katana passed to the left, draw the tanto with the right (or the tanto in
   the left, draw the katana with the right). Both move with their hands.
7. **Blocks.** Against an enemy, block with either blade: sparks and a block. Parry with the
   blade that swings into his attack. **The reverse katana**: hold it along the forearm, raise
   the forearm across his downward cut: a block (`(reverse grip)`); sweep the forearm up into
   the cut: a soft or perfect parry, as often as with a forward blade.
8. **Hits.** Cut an enemy with each blade: both hit (`real hit:` lines; the tanto at half).
   A killing swing with the katana may still be the game's finisher; with the tanto beside it
   it is a plain cut.
9. **What to look for.** The left hand's grip on a blade (the fingers round the handle, not
   through it; the blade out of the thumb's side forward); the reverse katana's edge facing out;
   a blade showing in the wrong hand or in both; a left grip meant for the scabbard taking the
   hilt (or the other way round); a catch you did not mean.

## Left to do

- The second blade (the tanto while the katana is in the other hand) does not stop at walls or
  Jin's body, trail or get pushed; alone, in either hand, it does.
- The two-hand grip on a katana held in the left hand (the right as the second hand), and on the
  tanto.
- The game's own finishers with the left hand's blade (it cuts only).
- The left hand picking the katana up from the ground (it catches it in the air only).

### The pinch's fingers (2026-12-10, UNTESTED IN GAME)

The owner: "pinch the tanto with the trigger needs help with the hand pose when the blade floats
in. The blade should be held by the index and second finger, or the ring and pinky finger,
depending on which way it's grabbed."

By the tanto's grip (the pinch takes the other grip from the katana's, Weapon.h DecideGrip):
forward, its blade up out of the top of the fist, between the index and middle fingers (the index
lifts over it, 22 degrees less bent at its first joint, the middle tucks under it, 10 more);
reverse, its blade down out of the bottom, between the ring and little fingers (the little finger
lifts, the ring tucks). It eases in with the blade's turn into the fist (FingerPose.h
`PinchBend`, on top of the hilt's grip, where the two-hand interlock goes). Log:
`fingers: the right hand PINCHES the tanto between the index and middle fingers (its forward
grip), the katana in the same fist`.
