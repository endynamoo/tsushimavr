# Reins: grip, mount and dismount (status 2026-12-03, corrected 2026-12-07)

## Read first: where this stands on 2026-12-07

The sections below are the history, oldest first. Where they disagree with this section, this
section is right. The design for what comes next is
`build/housekeeping/captures/REINS-RESEARCH-2026-12-07.md` (phases R0 to R5).

- **Mounting is RT, not Y.** A grab at the lit bar at the front of the saddle presses **RT**,
  the game's mount (49282da; the owner, bout 167: "only right trigger mounts the horse"). Y
  never mounted. `rein_mount.txt` can still name the buttons (Y, B, A, X or RT).
- **Getting off.** Letting go of the reins in the saddle no longer dismounts (bout 134): the
  reins drop and the horse stands. `letgo` in `rein_mount.txt` brings the old dismount back.
  The game's own dismount is **A** (bouts 134 and 226); Y in the saddle did not dismount.
- **The rein that is seen is not on the horse.** It is its own skeleton job of **13 joints**.
  Its world matrix is at the horse's root (0 cm), its joint 3 lies about 6.9 cm from Jin's
  posed left palm and its joint 9 about 5.8 cm from his right (bouts 146 to 155, the line `rein
  attach probe: ... other skeleton jobs within 4 m of the horse: [... 13 joints 0 cm: L j3 6.9
  cm, R j9 5.8 cm]`). Every horse has one.
- **The horse's own joints do not carry it.** ReinFollow and ReinAnchor move the horse's
  joints 10 and 11, and nothing changes on screen (bouts 141 to 143 lifted 10/11, 46/47 and 59
  to 90). 46 and 47 are the horse's eye, not the bit.
- **The game glues the rein ends to Jin's posed palms** (rider-driven tack, LRein 0x10 and
  RRein 0x20), even when his hand is open and posed by the mod (bout 139). So the reins look
  held by both palms, always.
- **Riding by the reins' motions (2026-12-08, after bout 234, built, not yet in the headset):**
  push to go, pull to stop, move to a side to turn, whip the reins to go faster, and the hand
  closes round the rope it holds. Section "Rein gestures and fists" at the end.
- **Free reins (2026-12-08, built, not yet in the headset):** on the horse his hands are his own
  and the reins hang from the bit to the saddle front until a grip takes one (`auto_grab off`,
  the default; section "Free reins" at the end).
- **Grabbing like the katana (2026-12-08, after bout 239, built, not yet in the headset):** the
  rope runs straight through the fist on its grip axis, the rein's joints at the hand 9 cm
  apart, and the left hand's missed grabs are fixed and logged. Section "Bout 239" at the end.
- **Next (R1):** pose the 13-joint job ourselves, the way the bow's string is (`WatchBowJob`):
  the grab point at the palm, the span from the bit laid with FABRIK, the free rein draped to
  the saddle front. That needs the joint map from the probe below.

## What to test in the headset (R0, 2026-12-07)

Branch `feat/reins-grab`. Built, and all 137 selftests pass (`rein_attach_probe_selftest`
70 checks, the new `saddle_lead_selftest` 27). Nothing here has been tried in the headset.

Start the game from the launcher. Record the bout. Nothing here changes how the reins work.

### 1. The rein rope probe (about 2 minutes)

1. Put a file `rein_rope_probe.txt` in the game folder with one word in it: `try`. (An empty
   file, or `log`, logs only and lifts nothing.)
2. Get on the horse. Let go of the reins, and keep both hands still in your lap. Do not ride.
   Stand still for **80 s** and look down at the reins the whole time.
3. Every 6 s one joint of the rein is lifted 15 cm for 3 s, j0 first, up to j12. Watch which
   piece of the rein jumps up each time. If nothing ever moves, say so: then a write to the
   rein is not seen.
4. Then ride: walk forward 5 s, pull the left stick back to back up for 3 s (the drawn horse
   turns while it backs up), and get off with A.
5. Delete `rein_rope_probe.txt` and send the log and the recording.

Log lines to look for (all start with `rein rope:`):
- `probe ON, lift j0 to j12 in turn ...`: the file was read.
- `riding: the pose order is recorded for 2 s`, then `order in the 2 s after the mount: hero
  ... horse ... rein ...; the rein is posed once per eye` (or `once a frame`), and `order (eye,
  ms) hero L 0.0, horse L 0.4, rein L 0.6, ...`: the order of the poses in a frame.
- `job ... 13 joints, world ... cm from the ridden horse's` with 13 lines `j0 at (...) X(...) seg
  ... cm from j..; horse j.. ... cm, head .. cm; L palm .., R palm .. cm`: the joint map. The
  joints nearest the horse's head are at the bit.
- `parents [-1,0,1,...]` or `parents not found (...)`: the parent table.
- Every 2 s: `job ... ; his L palm nearest j3 ... R palm j9 ...; the horse's head nearest j..`.
- `TRY lift j5 by 15 cm for 3 s (cycle 5, 30.2 s after ...)` and `OFF j5 (lifted in 270 images,
  0 not written)`: match each one to the recording by its time.
- While backing up: `the drawn horse is turned .. deg (FaceHorse); the rein's world is .. deg
  from the drawn horse's ...`: whether the rein turns with the drawn horse.
- `no 13-joint job on the ridden horse yet`: the rein was not found (send the log).

### 2. Room scale in the saddle (about 2 minutes, room scale on)

These are on by default. `no_saddle_lead.txt` turns the box off and `no_mount_lead_zero.txt`
turns the zero off.

1. Get on the horse. The log says `room: he got on the horse: the head's lead of .. cm ...
   zeroed`.
2. Stand still on the horse and lean or step forward, back and to each side, as far as you
   can. The view should stop about 15 cm ahead, 10 cm back and 12 cm to the side of where you
   sat, and come back at once when you sit back. The log says `room: saddle box: the head's
   lead held at the box ...` at most once a second while it holds.
3. Ride at a walk and a gallop and lean the same way: the same stop.
4. Lean far to one side, and get off with A while leaning. The log says `room: he got off: the
   head's lead of .. cm ... zeroed`. Jin must not slide along the ground after he lands.
5. Say whether the stop felt too tight or too loose. The box can be changed with a line
   `saddle 15 10 12` (ahead, back, side, in cm) in `room_scale.txt`.

Branch `feat/reins-grip`. These changes answer what the owner asked for after bouts 106 to 108:

- "Left hand hits grab anchor but grab anchor should be on reins like right hand."
- "Right hand also should be optional and not automatic. You should have to grab it
  manually with LG/RG and this will replace the interact button for the horse." The
  chosen design: grab the reins to get on, let go of them to get off.
- "Should just be one grip, either or." One hand on the reins is enough, and it can be
  either hand.
- "Right now when I press it I damage the horse with kunai, we need to tighten up
  gadgets." A grip at the reins must never take a gadget, and it must never draw the
  sword at the horse.

Builds, and every selftest passes (57 executables, among them `reins_selftest` with 71
checks and the new `rein_mount_selftest` with 36). Nothing here has been tried in the headset yet.

## What changed

### In the saddle (`src/game/Reins.h`)

Who gets a grip press. The list goes from highest priority to lowest:

1. **What the hand already holds.** This is unchanged. A hand holding the sword, the
   scabbard, the bow or a gadget keeps it.
2. **The reins, within `reach` (16 cm).** The reins take the press even when a gadget is
   nearer. For the **left** hand the scabbard's anchor no longer counts. That anchor was
   what took the left grip at the reins (the "Nearer" event), and in the saddle the sword is
   drawn with the right hand alone. The **right** hand still gives way to the hilt when the
   press is nearer the hilt than the reins, so the one-handed horse draw
   (`horse_sword.txt`) keeps working.
3. **The reins, within `guard` (26 cm).** This applies when the press is nearer the reins
   than the hilt (for the right hand) and nearer than any gadget that hand can take (the
   "Gadget" event). The guard is the new 12th number in `reins.txt`.
4. **Everything else.** The sword, the bow and the gadgets work as before.

A grip that holds the reins still reaches nothing else. It sends no LB or RB to the game,
and it cannot reach the sword, the bow or the gadgets. Either hand alone holds the reins
and steers by moving to a side, and both hands work as well.

The gadget distances come from `NearestGadgets` in HeadTracking.cpp. It finds the nearest
built gadget that the hand can take, within that gadget's own reach. The kunai is on the
left forearm, right behind a left hand that holds the reins. With this change, a right grip
pressed at the reins takes the reins and not the kunai.

### Getting on and off (`src/game/ReinMount.h`, new)

- **Getting on.** Jin is on foot, and a grip is pressed within 25 cm of the reins of his
  horse. "His horse" means the one he rode last: CameraProbe keeps it in `g_lastHorse` and
  reads its rein ends, joints 10 and 11, from its palette. The press is accepted only when:
  - that hand is empty;
  - the sword is put away and the bow is down (otherwise Y is the heavy attack);
  - the press is nearer the reins than the hilt or scabbard, and nearer than any gadget.

  Then the mod presses the game's mount once. (This said Y; since 49282da it is **RT**,
  250 ms, and Y never mounted.) The grip is swallowed until it is let go. If it is still
  held when he is in the saddle, it **holds the reins** (`Input::carry`) with no new press.
- **Getting off.** (Off since bout 134: letting go drops the reins and the horse stands;
  `letgo` in `rein_mount.txt` brings this back. The game's own dismount is A.) The dismount
  waits until a hand has held the reins on this ride. After
  that, if no hand is on the reins for **1 s**, the mod presses **Y** once. The timer
  pauses while either hand holds the sword (drawn), the bow or a gadget. After the
  weapon, the player has **3 s** to take the reins again. Taking the reins again re-arms
  the dismount. If he got on with Y and never held the reins, the dismount never fires.
- **Limits on presses.** At most one press every 1.5 s, so a mount that is still under way
  is not pressed off again.
- **Settings.** `no_rein_mount.txt` turns this off and is a new launcher setting, on by
  default. `rein_mount.txt` can name the buttons and set the times:
  `<mount button> <dismount button> <let go s> <reach on foot cm> <after a weapon s>`, with
  the buttons Y, B, A, X or RT (RT and Y by default since 49282da). The uninstall script
  removes both files.

Every step is logged with the `reins:` prefix. The logs cover the take, the carry, arming,
the dismount, a refusal, and a press that went to something nearer. On foot near the horse,
a line every second gives how far each controller is from its reins.

## What needs a headset test

1. **Left grip at the reins in the saddle.** It should take the reins and glide the hand
   onto the left rein, not onto the scabbard. The log should say `LG TOOK the reins`, with
   no `Nearer`.
2. **Right grip at the reins near a left hand on them.** It should take the reins, throw no
   kunai and not hurt the horse. Also check that the kunai can still be taken on the
   horse, by pressing right on the forearm. The log line `pressed ... from a gadget: that
   takes it` shows where the line falls.
3. **One hand only, left or right.** Holding and steering should work, with the sideways
   move as a neck rein.
4. **Horse draw.** The right hand at the hilt in the saddle should still draw with X. Look
   for `RG pressed ... nearer the hilt` and the `draw:` lines.
5. **Mount by grabbing.** Walk to the horse with the sword put away and grab the front of
   the saddle, where the rein ends are, with either grip. Check that:
   - Y is pressed and Jin gets on;
   - after the mount, the grip still held holds the reins (`holds the reins from getting
     on`).

   Unknowns:
   - **Is Y the game's mount?** Answered: no. RT is (49282da, bout 167).
   - **Does the game accept the press** from where the hand reaches?
   - **Does the horse's palette update while he is on foot?** The `on foot by his horse`
     log line shows the distances. If it never appears, the horse is not read.
   - It works only for **the horse he rode last** in this session. The first mount of a
     session still needs Y.
6. **Dismount by letting go.** Let go of both grips while riding: Jin should get off after
   about 1 s. Unknowns:
   - **Is Y the game's dismount?** Answered: no. A is (bout 134).
   - **Is 1 s too short or too long?**
   - **Is the dismount safe while moving?** A gallop dismount may be a jump-off.

   Also check that passing the reins from one hand to the other does not dismount him.
7. **Sword and bow on horseback.** With the sword drawn or the bow up and no hand on the
   reins, he must stay on. After putting the weapon away, he gets off only if the reins are
   not taken within 3 s.
8. **On foot, other uses of Y.** No grip near the horse should ever press Y anywhere else.
   Look for `reins: ... took his horse's reins on foot` lines that should not be there.

## Bout 131: the reins follow the hands, and loose steering

Branch `feat/reins-hands` (2026-12-04). The owner, after bout 131: "the hands anchor to
the saddle, and what we need is that the reins anchor to the hands. And it needs to be
looser controls ... make it as easy as possible."

- **The reins follow the hands** (`src/game/ReinFollow.h`). While a grip holds the reins,
  Jin's hand stays with the player's hand, with its turn. It is only kept within reach
  of where it would hold the rein at rest: free for 28 cm, then it slows smoothly to a stop
  at 42 cm, so his arm never stretches far. The horse's rein ends (its joints 10 and 11)
  are moved to the middle of his fist on the horse's drawn pose, and the rest of the rein
  runs from the bit to them. One hand alone holds both ends, 5 cm apart.
  `no_reins_follow_hands.txt` brings back the old way (his hands go to the saddle's rein
  ends); it is a new launcher setting on the Hands tab, on by default.
- **Loose steering** (`src/game/ReinSteer.h`, used by `Reins.h`):
  - Only the sideways move steers: the middle of the held hands, measured from where they
    took the reins. The first 4 cm steer nothing. Past that, a smooth curve reaches a full
    turn at 15 cm (it was 30 cm, and one hand pulled back more than the other also turned:
    that is gone).
  - The steer follows the hands over 0.35 s, so jitter does not reach the horse.
  - While a hand is inside the dead zone, its neutral follows it slowly (6 s), so posture
    drift never becomes a turn. A held turn outside the dead zone is not recentred.
  - A hand that takes the reins while the other holds them starts from the other's offset,
    so the steer does not jump.
  - Pull both hands back 10 cm: slower; 22 cm: stop (unchanged).
  - Push both hands forward 12 cm: one click of the left stick (L3), the game's gallop.
    Push again after coming back for another click.
  - The left stick pushed to a side (past 0.35) always steers as it is. Pulled back, it
    still backs up.
  - How a hand is turned never steers.
- **New `reins.txt` numbers**: the 13th is the recentre time (s, 0 never) and the 14th is
  the push for the gallop (cm, 0 none). The defaults of the 6th (side, 15), 10th (dead, 4)
  and 11th (smooth, 0.35) changed. The 5th (pull) is read but no longer used.
- Either hand alone still holds and steers the reins, as before ("one grip, either or").
- Tests: `rein_hands_selftest` (36 checks) and `reins_selftest` (87).

### The 3-minute headset test

Start from the launcher, ride the horse, record the bout.

1. **Take the reins** (0:00 to 0:30). Press a grip at the front of the saddle. The log
   says `TOOK the reins`. Look down: Jin's hand should be where your hand is, and the rein
   should run from the horse's bit to his fist. Move the hand around slowly: the rein end
   goes with it. Reach far out: his arm stops at about 40 cm and does not stretch.
2. **Hands against the reins** (0:30 to 1:00). With both hands, then only the left, then
   only the right, check that the rein ends stay in his fists. With one hand, both reins
   are in that fist. The log has `the rein ends follow his hands` every 2 s.
3. **Steer** (1:00 to 2:00). Move both hands about 5 to 10 cm to the left: a gentle left
   turn. About 15 cm: a full turn. Back to the middle: straight again. Then the same to
   the right. Hold the hands still for 10 s: the horse should go straight with no drift.
   Push the left stick to a side while holding the reins: the stick steers.
4. **Stop** (2:00 to 2:20). Pull both hands back toward the chest: it slows (`SLOW`),
   and further, it stops (`STOP`).
5. **Gallop** (2:20 to 2:40). Push both hands forward about 12 cm: the log says `the
   gallop (L3)`, and the horse should gallop. Is a click the right press, or does the game
   want it held?
6. **Let go** (2:40 to 3:00). Let go of both grips: Jin's hands go with yours. The reins
   go back to the saddle, and after 1 s he gets off (ReinMount.h).

Say how easy steering felt (too loose, too sharp, just right), whether the reins looked
attached to his hands, and send the log. Tuning without a build: `reins.txt` (the 6th,
10th, 11th, 13th and 14th numbers).

Unknown: whether the horse's rein mesh is skinned to joints 10 and 11 far enough that
moving them moves the reins visibly. If the reins do not move, the log line still shows
where the ends were sent, and the hands still follow the player.

## Not done

- The game's own buttons (RT to get on, A to get off) still work, so they are not blocked
  for the horse.
- Other horses (not his last) cannot be mounted by grabbing them.
- No retry when the game ignores a mount or dismount press. The player presses again or
  takes the reins again.

## Where this stands (bout 134 fixes, 2026-12-04, WIP)

- Done in code: a highlight on the reins at the saddle on foot (`LightMount`, `RenderedView::mount`), grab reach 35 cm, the mount press retried up to 3 times (`Event::Retry`), press 250 ms; letting go in the saddle no longer dismounts (`letgo` in rein_mount.txt brings it back); `GripLatch` lets go when the squeeze drops 0.3 below its peak; pulled past the stop for 0.5 s (or 8 cm further) backs up (`Mode::Back`, the stick straight back); a flick of the reins (7 cm in 0.15 s) or a 18 cm push is a spur with a buzz, and it clicks L3 only below 650 cm/s, because a second click stopped the sprint; `kFar` 120 -> 180 (the log often said "0 moved").
- Built once; reins 103/0, rein_hands, rein_mount 45/0 passed. The last rebuild, after the GripLatch/Flick tests, was cut off: rerun all selftests and check_formats.
- Log findings (bout134_log.txt): Y in the saddle (11:18:16, 11:18:33) did not dismount, and A (11:16:28) did. Y on foot 24 cm from the reins (11:16:38) did not mount. The mount at 11:17:01 had no logged button. So Y may not be the mount: watch the `Retry` lines; try A or X in rein_mount.txt.
- At 11:18:10 the grips still read held (grips=11) until LetGo at 11:18:15, so a half-open grip kept the reins. GripLatch is the fix.
- Not done: docs and headset steps for these changes. Headset test: walk to the horse, see the bar lit, grip it (get on?), take both reins, let go (the horse stands, draw the sword), pull back and hold (backs up), flick the reins (gallop and a buzz), flick again (no stop).

## Bout 136: steering like the stick, harder to gallop by accident, no double grab

- **Why left failed:** the hands were measured in the horse's frame, turned by Jin's heading minus the drawn horse's. While the horse turned, that gap moved, so a still hand seemed to swing 20 to 50 cm sideways and steered against the turn. The log shows sideways jumping from +34 to -13 cm in 0.5 s with one hand. Now steering reads the controllers in the room, about the way the head faced when the reins were taken (`ReinSteer.h` StageToRider, `Input::stage`).
- **The mapping is like a stick:** linear (was a smooth step), with a 2 cm dead zone and a full turn at 13 cm. Smoothing is 0.1 s and recentring happens only inside the dead zone. Left and right are the same.
- **The gallop:** a flick of 12 cm in 0.15 s (was 7), with both hands on the reins and not while steering (|steer| < 0.3). The push is unchanged at 18 cm.
- **No double grab:** each rein end follows only its own hand; one hand no longer pulls both reins into its fist. With the reins following the hands, a hand no longer lets go of the rein when the controller goes far (it did every second).
- **Backing up:** unchanged.

### Headset steps (2 minutes)

1. Take the reins with the left hand only. Only the left rein goes to the hand; the right stays on the horse.
2. Move the hand slowly 5 cm left, then 10 cm left: a gentle left, then a sharp left, in proportion. Then the same to the right. Compare with the stick.
3. Keep turning for 5 s: the turn holds and does not fight back.
4. Take the right rein too, and steer with both hands.
5. Wave the hands around while steering: no gallop. Snap both hands forward hard once: one gallop and a buzz.
6. Pull back and hold: stop, then back up.

## Bouts 137 and 138: let go means let go, and the reins don't take the sword

- **Bout 138:** in the saddle, a hand that does not hold the reins now opens (open_hand.txt) instead of keeping the game's riding fist. The mod never took the reins there: the fist and the reins came from the game's animation. Each rein end that no hand holds now lies on the neck, 35% of the way toward the bit and 6 cm lower (`ReinFollow.h` RestEnds). The arms still follow the controllers.
- **Bout 137:** in the saddle the hilt takes a press only within 12 cm and nearer than the reins. A press up to 14 cm past the reins' guard that is not taken is kept from the sword and the scabbard until the grip opens (`Reins.h` Event::Shielded, the log line `kept from the sword`).

### Headset steps
1. Load in on the horse with no grips held: Jin's hands are open and follow yours, and the reins lie on the neck.
2. Grip at a rein to take it, then open the hand: the rein drops back onto the neck.
3. Grip the left rein, then reach a little past it: the scabbard is not taken, and the sword is not drawn.
4. Put the right hand right on the hilt and press: the sword still draws.

## Bout 139: one rein, grab and let go (probe)

- **Finding:** the rein you see ends in Jin's own palm, even when his hand is open and posed by the mod. So its hand end follows his posed hand, not the horse's joints 10 and 11. The log said "2 on the neck" (those joints did move), and nothing changed on screen. That end is most likely carried by one of his own joints. It cannot be decided offline: two probe lines below pick it.
- **Probe lines (every 3 s in the saddle):**
  - `rein probe: his joints near the game's hands before posing`: Jin's joints within 25 cm of the game's hands, excluding the hands' own 513 to 608.
  - `rein probe: the same joints after posing`: how far those are from his posed right hand. Any joint that stays near it is carried with the hand, and is a candidate for the rein's end.
  - `rein probe: horse joints within 6 cm of the left rein`: the horse's own rein chain from end 10 to bit 46 (and 11 to 56).
- **Grab:** a press also counts against the rein as it is seen, the line from its hand end to the bit (`Pose::rein`, ReinDistance), within 16 cm.
- **Steady grip:** the reins let go only below half, or after the squeeze has stayed 0.45 below its peak for 4 updates in a row (was 0.3, at once).

### 1-minute probe bout
1. Sit on the horse and hold both controllers still, hands open, near the game's rein place, for 10 s.
2. Then hold the right hand still 30 cm to the right of it for 10 s.
3. Grip the left rein where you see it, hold it 5 s, then let go. Do this 3 times.
4. Send the log. The joint that stays near the posed right hand in step 2 carries the rein's end.

## Rein attach probe (2026-12-04, after bouts 141 to 143)

Bouts 141 to 143 lifted horse joints 10/11, 46/47 and 59 to 90, and Jin's 501 to 512, 645 to
647 and 652 to 654: none is the rein's hand end. So the end is held some other way.

**What the exe says** (static, build v1053.9.1110.1020, offsets from the image base):

- A flags enum of tack parts a rider drives (its to-string is `+0x82CAD3`): LBridle 0x1,
  RBridle 0x2, LStirrupBar 0x4, RStirrupBar 0x8, **LRein 0x10, RRein 0x20**, LStirrup 0x40,
  RStirrup 0x80, **AllRiderDriven 0xFF**, Generic1 to 8 0x100 to 0x8000, All 0xFFFF, None 0.
- An animation event type **`HorseTackDrivenByRider`**, number 55 of the 59 event types
  (names `+0x17CB1D0` to `+0x17CB3A8`, matched by name at `+0x817550`).
- Names `CHorseTack`, `SHorseTackData`, `HorseSaddleSkin`, `CRope`, `SRopeData`.
- The generic "thing on a joint" transform `+0x93B370`: thing `+0x38` is its parent,
  `+0xF4` (byte) says it is attached and `+0xF0` is the joint in the parent's palette
  (`+0x278`), as for the sword.

So the game most likely has the rider's hands drive the reins (a mask with LRein and RRein,
switched by that animation event) and lets them rest when nobody drives them. Where the mask
and the event state are kept at run time was not found statically: the probe looks live.

**The probe** (`rein_attach_probe.txt`, `src/game/ReinAttachProbe.h`, `ReinAttach*` in
CameraProbe.cpp). Only while riding, or on foot within 5 m of his last horse. Every 2 s:
`rein attach probe: riding=...` (his posed hands and the horse), `Jin carries` and `the horse
carries` (each thing: vtable, type, joint, parent, cm to his posed hands), and `other
skeleton jobs within 4 m of the horse` (each job's joint count and its joints nearest his
posed hands). At each mount and dismount, `diff horse +0x...`, `diff horse +0xA>+0xB ...` (a
block the horse points to) and `diff jin +0x...`: fields that kept one value riding and
another on foot, tagged `(Jin's pawn)` or `(tack-like)` (0x10, 0x20, 0x30, 0xFF, 0xFFFF).

Tries, 4 s on and 4 s off, each logged `rein attach probe: TRY ...` and `OFF ...`:
- `try lift 637 639`: lifts Jin's joints 25 cm (637 and 639 are where his hands hold things).
- `try job <joints>`: lifts the skeleton job with that many joints near the horse.
- `try <horse|jin|jin.thingN|horse.thingN> <0xA>0xB> <u8|u16|u32|f32> <value>`: writes a field
  and puts back what was there.

## R1: the reins on the rein's own bones (2026-12-08, built, not yet in the headset)

The rein that is seen is its own 13-joint skeleton job at the ridden horse's root (R0,
`rein_rope_probe.txt`). Bout 229 (2026-12-07 17:22 and 17:29) gave its layout in its model
space: j1 and j7 are the bit rings (0.0 cm from the horse's joints 35 and 39), j4 and j10 lie
between the bit and the hand, j3 and j9 are the hand ends (5.8 to 6.9 cm from his posed palms).
j2 and j8 sit on the horse's 13 and 15 (the saddle front), and j5, j6, j11 and j12 hang lower by
the neck: those are left alone. There is no parent table, and the game's own spacing changes
from image to image (j4 to j3: 25 to 108 cm). The rein is posed once per eye, after Jin's
image of the same eye. The lift bisect only reached j0 to j3, in the dark: not readable.

**What it does** (`src/game/ReinRope.h`, `RopeHoldImage` in CameraProbe.cpp). While riding, a
grip that holds the reins (Reins.h decides that, unchanged) takes the rein nearest its palm at
the spot nearest it: any spot along the chain, either hand, either rein, and a hand within 2 cm
of both reins takes both. The spot and the joints past it (toward the hand end) are kept in the
palm's frame as they were at the press, the spot at most `reach` cm from the palm. Each image the
bit stays, the spot goes to the hand, FABRIK lays the bit-to-spot span with the game's spacing
(straight and stretched when the hand is further than the rein is long), two hands on one rein
pin both spots, the tail rides with the furthest hand, and each joint turns by the shortest arc.
A take eases in over 0.15 s; letting go eases back to the game's pose over 0.25 s. The horse's
joints 10 and 11 are no longer moved (PinReinsToHands) while the rope is on. Steering, the take
and the stick are unchanged.

**The switch: `reins.txt`** (the reins' numbers stay as they are; a line starting with a word is
not one of them now):
- no `rope` line: on (whenever reins.txt is there; no reins.txt, off);
- `rope probe`: log only (`reins rope: ... took ...`, `let go`, a 2 s summary), nothing written;
- `rope off`: nothing;
- `rope left 1 4 3`, `rope right 7 10 9`: the chains, bit first, hand end last (the defaults);
- `rope reach 10`: the most a grab spot keeps from the palm, cm.

`rein_rope_probe.txt try` does no lifts while the rope poses the rein: set `rope probe` for them.

Selftests: `build\bin\rein_rope_selftest.exe` (87 checks).

**Needs a live check:**
- That writing j1/j4/j3 and j7/j10/j9 moves the rein that is seen (the bisect never confirmed a
  write is visible), and that the chain order is right: if a held rein bends wrongly, try
  `rope left 1 3` or add j5/j6 in reins.txt.
- That the game does not re-pose the rein after our hook (the write wins in both eyes).
- The hand end: the game glues j3/j9 to his posed palms; a free rein still does that (the game's
  pose), so a free hand still carries its rein end. Draping a free rein to the saddle is next.
- The game's one-hand pose (both ends in the right palm) with the left hand taking a rein.
- FaceHorse (backing up): the rein does not turn with the drawn horse (R0: 1 deg), so the bit end
  may sit off the turned head.
- The stretch when the hand is far (the log's `stretched` number) and whether it looks right.

## Free reins: the hands are not on the reins until you take them (2026-12-08, built, not yet in the headset)

Branch `feat/reins-free` (from test/rolling-10). The owner: "when you mount the horse, your hands
don't automatically grab the reins ... grab whichever side of the rein you want with either hand,
or one hand in the middle ... make sure its physics is not broken." Research:
`build/housekeeping/captures/REINS-FREE-2026-12-08.md`.

**What put his hands on the reins.** Not his arms: in the saddle the mod already poses his arms from
the controllers (PoseJinArms), and a hand that holds nothing is open (bout 138). Two things did:
- the game poses the rein (its 13-joint job) with each hand end in his posed palm, every image
  (the rider-driven tack, LRein 0x10 and RRein 0x20; bouts 139 and 146 to 155). Where the game
  keeps that switch at run time was never found, so it is not switched off: the rein is posed
  over the game's, every image, as the bow's string is;
- the mod's own hold: a held grip glided his hand onto the saddle's rein ends (HoldReins and
  ReinFollow's reach limit). With the free reins that is off: the rein comes to the hand.

**What it does** (`src/game/ReinFree.h`, `RopeFreeImage` in CameraProbe.cpp). Each rein is a rope
of 13 points from its bit (the game's j1 and j7), simulated in the rein job's own space (the
horse's root, so its run and turn carry the rope with no whip), with gravity and a little drag:
- **Free:** it hangs from the bit to the saddle front (the job's j2 and j8, `rope rest`), and lies
  on the neck (a chain of capsules on the horse's neck joints 21 to 24, 61 and the head 26; auto
  radius a little inside the bit and the saddle front, so neither end is in it).
- **Taken:** a grip that holds the reins (Reins.h, unchanged) takes the rope nearest its palm at the
  spot nearest it: either hand, either rein, anywhere along it. A hand about as near both (within
  `both` cm), or between them, takes both in one fist. Two hands on one rein hold two spots. The
  spot is kept in the palm's frame from where the rope was at the press (no pop) and eased to
  within `reach` (10 cm) of the palm over 0.15 s. Reins.h now measures a press against the rope as
  it is drawn (the bar is not used while the rope is known).
- **Never stretched:** a hand further from the bit than the rope to it lets the rein slide through
  the fist toward the hand end; past the hand end the rope lies straight toward the hand and stops
  short of it (the log's `taut`). The rein past the hand lies on the saddle while slack and lifts
  off when the hand pulls it taut.
- **Let go:** the end goes back to the saddle front along the rope over about `settle` s.
- **Getting on, off, a new horse:** the rope starts from the game's pose, hangs for 150 steps
  before it is shown, and is blended in from the game's pose over 0.4 s. A rope that goes
  non-finite or far starts again the same way. Off the horse nothing is written (the game's own).
- **Both eyes:** an image with no time (the other eye's) gives the same rope.
- Steering, the take rules, the stick and the mount are unchanged. Holding the reins still steers
  by moving the hands; the stick still steers and wins to a side.

**reins.txt** (new lines; the numbers and the `rope` lines stay as they are):
- `auto_grab off`: the default (also with an empty reins.txt). `auto_grab on`: as before (R1: a
  rein no hand holds is the game's, in his palm, and a held grip glides his hand to the saddle).
- `rope length 110` (cm, one rein, 30 to 300) or `rope length auto` (1.2 times its bit to the
  saddle front).
- `rope rest left 2`, `rope rest right 8`: the job's joint a free rein's end hangs at.
- `rope neck auto`, `rope neck off`, `rope neck 14` (cm).
- `rope both 2` (cm), `rope settle 0.5` (s).
- `rope probe` works out and logs everything with nothing written; `rope off` turns the rope off.

Log lines (`reins rope:`): the mode line at start; `LG took the left rein 80 cm from its bit (of
103), its spot 4.2 cm from the palm`; `RG let go: the free rein hangs back to the saddle`; every
2 s `free reins posed; left 103 cm long, 1 grabs, taut 1.00, slid 0.0 cm, its end 0.4 cm from the
saddle, neck 9 cm, blend 1.00; right ...; 2 steps, 6 joints written`; `the left rein went wrong
... started again` (should never show).

Selftests: `build\bin\rein_free_selftest.exe` (64 checks: parse, start, drape, neck, length,
grab, ease, let go, two hands, one hand on both, either hand on either rein, the head swinging,
reset, NaN guards, mirror, determinism, both eyes, Reins.h's distance to the rope).

**Needs a live check:** that the written joints are what is drawn (the R1 unknown), that j2 and j8
really sit at the saddle front, how the rope looks with only three joints per rein (j1 j4 j3: the
sag shows at j4), and the neck's auto radius.

### Headset steps (about 4 minutes, record the bout)

Start from the launcher. reins.txt as the launcher writes it (no `auto_grab` line).
1. **Get on** with RT (or grab the saddle). Look down: his hands follow yours, open, and the reins
   are not in them. Both reins hang from the bit and lie along the neck to the front of the saddle.
   Nothing jumps or flies at the mount.
2. **Free hands:** wave both hands around the reins without gripping: the reins do not follow.
3. **Take one rein:** grip the left rein about halfway along with the left hand. It comes into the
   hand with no jump. Lift and move the hand: the rein follows; the part past the hand lies on the
   saddle while slack and lifts off once pulled taut. Pull the hand far back and up: the rein
   slides through the fist and then goes straight, never longer. Let go: it falls back and
   settles at the saddle in about half a second.
4. **Either hand, either rein:** the right hand on the left rein, then the left hand on the right.
5. **Two hands on one rein:** both hands on the right rein, apart, then move them.
6. **One hand in the middle:** one hand between the reins just ahead of the saddle: both reins in
   one fist.
7. **Ride:** with the reins held, steer by moving the hands, and with the stick; walk, back up (pull
   back and hold) and turn: the reins stay on the bit and do not jerk. Let go while moving.
8. **Get off** with A and back on: no jump either way.
9. **The old way:** add a line `auto_grab on` to reins.txt (read within 2 s): the reins are in his
   palms again as before. Remove it after.

Send the log and the recording; say how the drape looks (too long, too short: `rope length`), and
whether the reins sink into the neck (`rope neck 14`) or float off it (`rope neck 8`).

## Auto mount (2026-12-08, built, not yet in the headset)

The owner: "Once you're in range, you just automatically mount ... if you just got off, it's
hard to get back on, but if you've been off a while, it's easy." `src/game/AutoMount.h`
(tests: `auto_mount_selftest`); CameraProbe's `MeasureAutoMount` measures, HeadTracking's
`PlayAutoMount` presses **RT** (the game's own mount, bout 167) for 250 ms, at most 3 times
per approach. The player's own RT and the reins' grab (ReinMount.h) still mount as before.

- **His horse** is the one he rode last this session. Before the first ride nothing happens.
- **The zone** is around the saddle's front (the middle of the rein ends), in the horse's own
  frame: 90 cm to either side, 135 behind (a jump from behind), 63 ahead; his feet 220 cm under
  that point to 150 over it (a fall onto the horse).
- **Moving to it:** his feet at 10 cm/s or more toward the saddle, or a jump or fall (120 cm/s
  up or down) not away from it. Standing still beside the horse never mounts.
- **The gate:** after a dismount, nothing for 3 s; then a zone of 55% (50 cm) that needs
  50 cm/s toward the horse, easing (smoothstep) to the full zone and 10 cm/s over 4 s.
- **Never** in a cutscene or menu, with the sword drawn, the bow up or a gadget in hand, or
  while the horse moves over 250 cm/s.
- The hands stay free on the horse: the free reins (`auto_grab off`) are the default.
- `auto_mount.txt`: `off`, `probe` (logs only), `range <cm>`, `cooldown <s>`, `ease <s>`.
  The launcher has it under Movement (On, Probe, Off).

Log lines all start with `auto mount:`: the settings once, `gate shut/hard/easy`, once a
second near the horse the gate and his feet's place and speeds, `IN RANGE: RT to get on`,
`still on foot: RT`, and why it did not press (`too fast`, the sword, `a cutscene or a menu`).

## Rein gestures and fists (2026-12-08, after bout 234; built, not yet in the headset)

Branch `feat/rein-gestures` (from `test/rolling-13`). The owner, bout 234: "Getting on the horse
felt natural. The reins still need work ... The grab anchors need to be improved for the hands,
and the motion controls need a complete rework. They're too confusing. They should be natural
and simple."

### The motions (`src/game/ReinGesture.h`, `steer gesture`, the default)

Read from where each hand took the reins (its neutral), in the player's own frame; with two
hands their middle counts, with one that hand. Either hand, either rein.

| Motion | Rule (default) | What the horse does |
|---|---|---|
| Push the reins forward | the middle 8 cm forward (`push`) | a standing horse goes, at a trot; the hands can come back, it goes on |
| Pull back toward the chest | past 8 cm (`pull`) the stick eases off, at 20 cm (`stop`) it stops | slower (a canter or gallop drops to the trot), then stands; held at the stop 0.5 s or 8 cm (`reverse`) further: backs up |
| Move to a side | linear past 2 cm (`dead`), full at 13 cm (`turn`); half the hands' forward difference counts too (`twist 0.5`: left back, right forward turns left) | turns that way, in proportion |
| Whip the reins (shake a hand up and down) | a hand drops 5 cm (`whip`) within 0.25 s right after rising at least 2 cm in the 0.6 s before; its forward and sideways travel at most 1.5 times the drop; one whip per 0.3 s, however many hands | one step faster: trot, canter, gallop; at the gallop nothing more; from standing, it goes at a trot |
| Nothing | no whip for 8 s (`decay`) | one step slower, never below the trot while going; `decay 0` holds the gait until a pull |

The decay: chosen so a horse does not stay at a gallop while the player looks around, and slow
enough that a whip every few seconds keeps it up, as a rider's would.

Taking the reins while the horse already moves keeps its gait from its speed (over 650 cm/s a
gallop, 330 a canter, 100 a trot), so grabbing them never stops the horse. With no rein held,
the stick works as before. The left stick to a side still steers, and pulled back still backs
up.

### The gaits to the game

The game has no gait button: its horse goes by the left stick's length, and L3 clicked is its
gallop, a toggle (bout 134: a second click stopped the sprint). A full stick runs 420 to 490
cm/s, a gallop over 650 (Reins.h, bouts 65 and 134).

| Gait | Stick | L3 |
|---|---|---|
| Stand | none (the game stops the horse) | - |
| Trot | 0.55 forward (`trot`) | - |
| Canter | 1.0 (`canter`) | - |
| Gallop | 1.0 | one click while the horse is under 650 cm/s; again after 1.5 s if it still is (2 tries); none while it gallops |
| Back from a gallop | the canter's or trot's stick | one click to end it if the horse still gallops 1 s after (2 tries) |
| Back up | straight back (HorseBack.h) | - |

`GaitPress` in ReinGesture.h decides the clicks. The trot's 0.55 is a guess: the log gives each
gait's real speed (`was CANTER for 6.2 s at 455 cm/s on average`), so `trot` and `canter` can be
set from a ride.

### The fists (`src/game/ReinFree.h`, `rope fist on`, the default)

- A held rein eases (0.25 s) into the middle of his closed fist: in the right hand's frame
  (-7.6, -2.6, -2.1) cm, the left mirrored, from where the game's own hand holds the katana's
  hilt (HiltAnchor.h). `rope fist x y z` moves it.
- The rein's middle joint (j4 / j10) is drawn in the fist (it slides there along the rope over
  0.5 s), so the rein's mesh bends at the hand, and the rope runs through it along the fist's
  axis (across the curled fingers, as the hilt does); with two hands on one rein the hand nearer
  the bit has it.
- The fingers close round it (the fist pose, the thumb over it): `fingers: the left hand CLOSES
  round the rein (rope fist)`.
- The rope gives up to 12% (`rope give 1.12`) before a hand pulled too far leaves it (the stop,
  pulled toward the chest, was where the hand left the rope).
- Let go: the drawn rein eases from its held shape over 0.2 s (no pop).
- `rope fist off` brings back the spot kept where it was at the press (within `rope reach`).

### reins.txt words

`steer gesture` (default) or `steer old` (the earlier rules: `go`, the flick, the push to
gallop); `push`, `pull`, `stop`, `turn`, `dead`, `twist`, `whip`, `decay`, `trot`, `canter`,
`smooth`, `reverse`, each with one number; `rope fist on|off`, `rope fist x y z`, `rope give
1.0 to 1.3`. Words out of range keep their default and are counted in the log.

### Log lines

- `reins: reins.txt ON, steer GESTURE ...`: the rules and numbers, once and on each change.
- `reins: gesture NOW CANTER (was TROT for 4.1 s at 302 cm/s on average): a whip of the reins:
  one step faster; 1 whips ...`: each change of gait and why (push, pull, stop, whip, decay,
  taken, let go).
- `reins: gesture: L3 clicked: the game's gallop (horse 470 cm/s)` and `... the gallop ended`.
- `reins: gesture GALLOP by both hands; forward .. cm, sideways .. -> steer .., brake ..%, ..
  whips; stick ... sent as ...; horse .. cm/s` twice a second while held.
- `reins rope: fists: LG 0.3 cm from its rope (joint j4 in it), RG ...` once a second.

### Headset steps (about 4 minutes; start from the launcher, record the bout)

1. Get on the horse. Take the reins with both hands. The horse stands. Look down: each fist is
   closed round its rein, and the rein bends at the hand (no hand off the rope).
2. Push both hands about 10 cm forward and bring them back: the horse trots on and keeps
   trotting.
3. Move both hands about 7 cm to the left: a gentle left turn; 13 cm: a full one. Then right.
4. Shake one hand up and down once, sharply (about a hand's width): a buzz, and the log says
   `NOW CANTER`. Again: `NOW GALLOP` and L3 is clicked; the horse should sprint. A third whip:
   still galloping (no stop).
5. Stop whipping for 10 s: `NOW CANTER` (decay), 8 s later `NOW TROT`.
6. Pull both hands back toward the chest: slower, then `NOW STAND`. Keep them there: it backs up.
7. One hand only (let go with the other): push, steer and whip the same way.
8. Wave the hands around gently and look around for 20 s while trotting: no whip, no turn.
9. Pull one hand far back toward the chest while holding: the fist stays on the rein.

Say whether the trot is a trot (or a walk), whether the whip needed too much or too little
shake (`whip 4` or `whip 7`), and whether the decay is too fast (`decay 15`). Send the log.

## Bout 239: grab the reins like the katana, the rope through the fist (built, not yet in the headset)

Branch `feat/rein-grab-2` (from `test/rolling-18`). The owner, bout 239 (17:46, riding): "Grabbing
the reins needs to be as natural as the katana ... Sometimes the left hand can't even grab the
reins. And with the right hand, when it grabs, the rope doesn't go through the hands; it's pinched
in some weird way. You probably need to anchor more bone segments."

### Why the left hand failed (the log, 17:45:30 to 17:46:15)

- Every press that took was **18 to 23 cm** from the rope (`TOOK the reins (22 cm from them)`, the
  spot 20 to 26 cm from the palm), and the left's refused ones were **26, 31 and 32 cm** (`kept from
  the sword and scabbard`: past the 26 cm guard). The left hand never took the left rein: twice it
  took the right one.
- The grab measured the rope as the physics has it (13 points, sagging toward the neck), while the
  player reaches for the rein **as drawn**: three joints a rein (j1 j4 j3), straight between them,
  well above the sag. So a hand on the rein he sees was 20 to 30 cm "from the reins".
- Two more ways a left grip never reached the reins (none in this bout, both fixed): any left
  trigger past 0.2 counted as "the bow" (`LeftTriggerHeld`), so a finger resting on LT made **both**
  hands busy; and the fist gate (rolling-17) kept an empty hand's grip from every grab once its
  trigger was squeezed, which is how a rider closes his hand round a rein.

### What changed

- **The reins are the rein as drawn too** (`Pose::ropeDrawn`, ReinDistance): a press is measured
  against the rope and the drawn rein, whichever is nearer; the guard is **30 cm** (was 26; the reach
  stays 16, the hilt in the saddle being 27 cm from the bar).
- **The take** (ReinFree.h `Take`): the hand is its fist's middle (what is seen), the spot is the
  closest point along the rein's curve (rope or drawn), kept as an arc-length place that slides.
- **The bow** in the saddle is the left grip holding it, or the player's LT reaching the game; a
  finger on LT kept from the game is no bow.
- **The fist gate** spares a hand within the reins' guard and shield in the saddle
  (`SparesFistGate`): grip and trigger together take the rein (`hand-to-hand: the left grip closes
  with its trigger at the reins ... lets it take them`). The trigger of a hand on the reins (or
  gripping at them) is kept from the game.
- **Every refused press is logged with why:** `too far` (new, with the nearest rein), `kept from
  the sword` (with the nearest rein), `the hilt ... takes it`, `a gadget`, `the hand holds ...`, and
  `reins rope: LG holds the reins but took no rein yet: his posed palm is not seen`.
- **The rope through the fist** (`rope through on`, the default with `rope fist on`): a held rein is
  pinned at two points on the fist's grip axis (the axis the katana's handle runs along, from
  HiltAnchor.h), an **entry and an exit 9 cm apart**, eased there from where the rope was over
  0.25 s. The rope runs straight through the hand and slides through it (the grip's arc place moves
  toward the rein's end when the hand pulls further than the rope; never back).
- **The drawn joints are redistributed** (`PlaceJoints`): each hand gets two joints, at its entry and
  exit (9 cm apart, where the joints near the hand were 37 to 64 cm apart), so the mesh runs
  straight through the fist and never bends at it (the pinch was the middle joint in the fist with
  the hand end back at the saddle: a V). With the game's three joints a rein, the rein drawn ends
  just past the fist, as the game's own rein does at the rider's hand. With more joints in the chain
  (`rope left 1 4 5 6 3`), the spare ones are spread where the rein is longest between joints,
  the tail out to the rein's end. Two hands on one rein with three joints: one joint in each fist.
- **Both reins in one fist** lie side by side, 1 cm each way off the fist's middle. Two hands on one
  rein never grip inside each other's fist.
- The gestures (push, pull, turn, whip) are unchanged: they read the hands, not the rope.

### reins.txt

`rope through on|off`, `rope through <cm>` (the fist's width, 4 to 20, default 9). `rope through
off` brings back bout 234's single middle joint in the fist. The 12th number (the guard) still
overrides the 30.

### Log lines

- `reins rope: LG took the left rein 80 cm from its bit (of 124), its spot 3.2 cm from the fist,
  found on the rein as drawn; the rope runs through the fist on its grip axis`
- `reins rope: fists: ... the drawn joints either side of a hand 9.0 cm apart on the left rein`
- `reins: LG pressed 45 cm from the reins (the left rein nearest; reach 16, guard 30): too far`

Selftests: `rein_grab_selftest` (44, new: the closest point along a curve, the grip sliding, the
joints redistributed, either hand on either rein, the drawn rein, the fist gate's spare),
`rein_free_selftest` (89), `reins_selftest` (110).

### Headset steps (about 3 minutes; start from the launcher, record the bout)

1. Get on the horse. Look at the left rein and grab it where you see it with the **left** hand,
   the whole hand (grip and trigger together). It is taken: `LG took the left rein ... found on the
   rein as drawn`. Do it five times at different places; no press should say `too far` or `kept
   from the sword` while the hand is on the rein you see.
2. Look down at the fist: the rein comes out of both sides of it along the fist (like a katana's
   handle), not bent at the hand.
3. Pull the hand back toward the chest slowly: the rein slides through the fist, then goes taut.
4. The right hand on the left rein, the left on the right; one fist between them (both reins in
   it); both hands on one rein.
5. Ride with the gestures (push, turn, whip, pull): unchanged.
6. Say whether the rein looks pinched anywhere, and whether the end just past the fist looks right
   (with three joints a rein the drawn rein ends there). Send the log.

