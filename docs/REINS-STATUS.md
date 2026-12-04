# Reins: grip, mount and dismount (status 2026-12-03)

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

  Then the mod presses **Y** once for 150 ms. Y is added after SwordButtons, which drops
  Y while the sword is put away. The grip is swallowed until it is let go. If it is still
  held when he is in the saddle, it **holds the reins** (`Input::carry`) with no new press.
- **Getting off.** The dismount waits until a hand has held the reins on this ride. After
  that, if no hand is on the reins for **1 s**, the mod presses **Y** once. The timer
  pauses while either hand holds the sword (drawn), the bow or a gadget. After the
  weapon, the player has **3 s** to take the reins again. Taking the reins again re-arms
  the dismount. If he got on with Y and never held the reins, the dismount never fires.
- **Limits on presses.** At most one press every 1.5 s, so a mount that is still under way
  is not pressed off again.
- **Settings.** `no_rein_mount.txt` turns this off and is a new launcher setting, on by
  default. `rein_mount.txt` can name the buttons and set the times:
  `<mount button> <dismount button> <let go s> <reach on foot cm> <after a weapon s>`, with
  the buttons Y, B, A or X. The uninstall script removes both files.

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
   - **Is Y the game's mount?** This is a guess from VR-INTERACTIONS-PLAN.md. If it is not,
     set the button in `rein_mount.txt`.
   - **Does the game accept the press** from where the hand reaches?
   - **Does the horse's palette update while he is on foot?** The `on foot by his horse`
     log line shows the distances. If it never appears, the horse is not read.
   - It works only for **the horse he rode last** in this session. The first mount of a
     session still needs Y.
6. **Dismount by letting go.** Let go of both grips while riding: Jin should get off after
   about 1 s. Unknowns:
   - **Is Y the game's dismount?** If it is not, set it in `rein_mount.txt`.
   - **Is 1 s too short or too long?**
   - **Is the dismount safe while moving?** A gallop dismount may be a jump-off.

   Also check that passing the reins from one hand to the other does not dismount him.
7. **Sword and bow on horseback.** With the sword drawn or the bow up and no hand on the
   reins, he must stay on. After putting the weapon away, he gets off only if the reins are
   not taken within 3 s.
8. **On foot, other uses of Y.** No grip near the horse should ever press Y anywhere else.
   Look for `reins: ... took his horse's reins on foot` lines that should not be there.

## Not done

- Pressing Y yourself still mounts and dismounts, so the game's interact button is not
  blocked for the horse.
- Other horses (not his last) cannot be mounted by grabbing them.
- No retry when the game ignores a mount or dismount press. The player presses again or
  takes the reins again.
