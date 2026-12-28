# Hand gestures and the gesture guard

Every hand gesture the mod reads, where the hand must be, what it presses, how long, and which
gestures collide. The owner, 2026-12-18: "Also clap/seal can trigger horse call and ibuki can
trigger map we need to improve protection against accidental triggers."

The **gesture guard** (`src/game/GestureGuard.h`, tested by `gesture_guard_selftest`) settles
the collisions. Switch: `vr_input.txt gesture_guard on|off`. It ships on, and it is also on with
no word. With it off nothing is held off, and a gesture that fires during a stance is logged.

## 1. The gestures

"Grip" and "trigger" mean the player's own presses. "The pad's grip" is what reaches the game
after the clap, the seals and the fist gate have kept a grip from it (`GripHeld`). The
distances are to the controller's grip pose.

| Gesture | Zone | Inputs | Timing | Code |
|---|---|---|---|---|
| Jutsu clap (seal stance) | both controllers together, side by side, at the chest | both grips + both triggers | held 0.3 s, then tip the hands 90 deg and hold `hold` | `HandSigns.h`, `UpdateHandSigns` |
| One-hand seal | a fist on the chest's centre line (within 10 cm) | grip + trigger + thumb on the rest | still (under 0.4 m/s) for 0.3 s (0.5 s on the stick), then tip it | `OneHandSeal.h` |
| Fist seal | both fists knuckle to knuckle at the chest | both grips + triggers | as the one-hand seal | `OneHandSeal.h` |
| Ibuki | each fist at its side of the ribs (Raiken's box: 10-36 cm out, 28-60 cm under the head) | both grips + triggers, thumbs OFF the rests, both hands free | still (6 cm) for 0.2 s, then fires once | `Ibuki.h`, `UpdateRaikenStance` |
| Raiken | the same chamber | the same, thumbs ON the rests | 0.3 s (1.0 s to turn it off again) | `Raiken.h` |
| Horse call | the hand within 10 cm of the mouth | thumb on the rest (or resting on the stick), no grip held, that hand no fist | held 0.1 s (since 12-18), once per pose, 1.5 s apart | `HorseCall.h`, `PlayHorseCall` |
| Map scroll (`hip`, shipped) | the right grip within 10 cm of the scroll on the right side, over the smoke bomb | the pad's right grip closing there | the take waits 0.1 s (since 12-18); letting go closes the map | `MapScroll.h`, `PlayMapScroll` |
| Map at the quiver (`quiver`) | the right hand at the quiver | right thumb alone on the rest; any trigger, grip or button cancels it | 0.3 s | `MapScroll.h RestBeat` |
| Focus grip | the right ear (13 cm) | the pad's grip closing there, free hand | on the close; ends on letting go | `FocusGrip.h`, `PlayFocusGrip` |
| Belt and torso gadgets | gourd low on the right hip, smoke and sticky bombs, kunai on the left forearm (12 cm) | the pad's grip; the trigger throws or drinks | on the grip | `TorsoGadgets.h`, `PlayGadgets` |
| Gourd drink | the held gourd at the mouth (14 cm) | the trigger of the hand that holds it | on the press | `TorsoGadgets.h` |
| Bow | the left grip at the spot over the left shoulder | the left grip | on the grip | `BowGrips.h` |
| Back slot | behind the right shoulder | the grip | on the grip | `BackSlot.h` |
| Challenge start | the left grip on the scabbard | left thumb on the rest | 0.4 s (1.0 s with the katana drawn) | `ThumbRest.h` |
| VR menu clap | as the jutsu clap | as the jutsu clap | since 12-07 it only closes the open menu; the `guide` seal (out, out) opens it | `VrMenu.h` |
| Kanashibari, every jutsu | the clap's or a seal's tips | as the clap or the seal | as above | `HandSigns.h`, `JutsuSigns.h` |
| War horn (reworked 2026-12-21, untried in the headset) | a free hand before the mouth (4-22 cm under the eyes, 3-25 cm in front, 12 cm to a side), the other hand 30 cm or more away | none: the hand holds nothing and its thumb is off the rest | armed after 0.2 s, blown at 1 s, one each 30 s (`challenge.txt horn`) | `ChallengeOverhaul.h`, `HornStep` |
| Commands to the followers (2026-12-28, untried in the headset; only while somebody follows) | a free hand out in front: 20 cm ahead of the head, 30 cm out, 25 cm from the head, 30 cm from the other hand | that hand's grip, its trigger NOT pulled; the way the palm faces as the grip closes says which (section 4) | grip at least 0.3 s, finished within 1.5 s, 0.5 s apart | `FollowerCommands.h`, `FollowersGame.cpp XrUpdate` |
| Hand-to-hand fist gate | anywhere | grip + trigger on an empty hand: a free fist, whose grip takes nothing | from the image the trigger closes | `FistGate.h` |

## 2. The collisions found

**Clap tipped to the mouth calls the horse.** This happened twice:

- `captures/bout380`: `07:59:22.753` both thumb rests DOWN, `22.787` the clap, then the hands
  tipped (`23.732` "half way to a sign"). At `23.966` came "CAST urami" and, in the same
  millisecond, "horse: left thumb on the rest at the mouth (10 cm): the call".
- `captures/bout382`: `08:19:38.003` "the clap forms at the chest", `38.316` SEAL STANCE,
  `38.946` both hands tipping, `39.038` "horse: left thumb on the rest at the mouth (10 cm)",
  and `39.117` the cast.

Why: on a Quest the thumbs rest on the thumb rests while the hands grip. Tipping the clasped
hands brings the controllers within 10 cm of the mouth. The call's "no grip held" read the pad's
grips, and those were 0 because the clap keeps them from the game ("the grips and triggers kept
from the game"). The one-hand seal has the same hole: its fist's grip is kept from the pad, and
the seal needs the thumb on the rest anyway.

**A fist closing for Ibuki takes the map scroll** (`captures/bout380`):

- `08:03:04.364` the left hand is a FREE FIST.
- `04.386` "map: the right grip took the scroll: START".
- `04.398` "the right hand is a FREE FIST", and in the same millisecond "Ibuki: the pose
  TAKEN (... right -5, 28, 37 cm)".
- `04.531` the map's screen comes up.

Why: the right fist was chambered at the right ribs, within the scroll's 10 cm. The grip reached
the pad one image before the trigger, which is the image that makes it a free fist. The fist gate
keeps the grip only from that image on, and the scroll is taken on the grip's close, so a single
image was enough.

**Others, by the zones (no log evidence yet):**

- The focus grip at the right ear against a fist raised in a guard.
- The belt gadgets against a grip that closes as the clap or a seal ends.
- The challenge start and the horse call: both use the left thumb on the rest, but the challenge
  needs the left grip on the scabbard and the call needs no grip, so they cannot both fire.
- The map scroll and the gourd or smoke bomb: the nearest one wins (`GrabInput::gadgetCm`).
- The bow's spot and the left ear: the bow decides first.

## 3. The guard

The owners are the stances that hold the hands. They are noted in every input frame
(`NoteGestureOwners`, after the clap and the seals):

| Owner | Holds | Noted while |
|---|---|---|
| Clap | both hands | `HandSigns.h` state is not Idle: forming, the stance, or waiting for the let-go |
| Seal | its hand (the fist seal: both) | `OneHandSeal.h` state is not Idle |
| Fists | both hands | both hands free fists (grip and trigger at 0.6 or more, nothing held): Ibuki's or Raiken's chamber, the fist seal forming, a guard up |
| Whistle | its hand | the horse call's pose is counting, pressed, or still held after its call (`PlayHorseCall`) |
| Horn | its hand | the horn is held to the lips, from the first image there; never a hand whose thumb is down (`HornOwns`): that is the horse call's |
| Command | its hand | a command to the followers is being made, from the grip's close until it is given or ends (`FollowerCommands.h`) |
| Blade | both hands | Mushin's stance is held (counting, or begun and not let go): a weapon held, the hands at the ribs (`MushinStance.h`, 2026-12-18; noted in `UpdateRaikenStance`) |

What each owner holds off:

| Asks | held off by | after the owner ends |
|---|---|---|
| Horse call (either hand) | Clap, Seal, Fists, Blade; Horn only while it lasts | 0.5 s |
| Map scroll take (its hand) | Clap, Seal, Fists, Blade | 0.5 s |
| Focus grip (its hand) | Clap, Seal, Fists, Blade | 0.5 s |
| Belt gadget take (its hand) | Clap, Seal; Fists and Blade only while they last | 0.25 s |
| Clap and seals forming | Whistle, Horn | none |
| War horn | Clap, Seal, Whistle, unless it is held already | 0.5 s |
| Mushin's stance | Clap, Seal (0.5 s after); Whistle (none after) | as said |
| A command to the followers | Clap, Seal, Fists, Blade (0.5 s after); Whistle, Horn (none after) | as said |
| Everything above, on a commanding hand | Command | none |

**The horn and the horse call** are at the same place, told apart by the thumb. It may go down before or
after the hand is at the mouth: held 0.1 s it calls the horse and the horn ends (after 75 ms of thumb,
so one touch never does both). A shorter brush leaves a held horn as it is
(`gesture_guard_selftest` "mouth: ...", 2026-12-22).

How it decides:

- **Whoever began first keeps the hands.** A stance noted earlier in the frame wins against a
  gesture that asks later. A held scroll, a running focus, a gadget in the hand and a stance
  already formed are never taken away.
- **No late fire.** A gesture that was held off waits until its own pose is left: the thumb
  lifted or the hand taken away for the call, the grip opened for the scroll and the gadgets. It
  never fires on its own when the hold-off ends.
- **Dwells.** Two gestures used to fire on a single image. The horse call is now held 0.1 s
  (`horsecall::kDwellMs`), and the scroll's take waits 0.1 s with the grip held
  (`mapscroll::kTakeDwellMs`). In that time a fist forming lets go of the pad's grip, or a stance
  appears. While a take waits, and after one is refused, the grip is the scroll's (not RB or a
  gadget) until it opens.
- **A fist is not a whistle.** The horse call now reads the player's own grip and trigger. A hand
  closed into a fist never calls, whatever the pad's grips say.

Log lines:

- `gesture guard: <gesture> held off by <owner>[ (just after it ended)]: <what>`, at most every
  2 s per gesture.
- `gesture guard 10 s: held off ...`, only when something was held off.
- `gesture guard: vr_input.txt gesture_guard on|off (...)`.
- With the guard off: `gesture guard: OFF ...: <gesture> fired during <owner>`.
- `map scroll: the grip opened within the take's 100 ms wait: no map`.

Not changed: how each gesture is made when nothing collides. The 0.1 s waits are the only cost.

## 4. The commands to the followers

2026-12-28, [FOLLOWERS.md](FOLLOWERS.md). Four gestures of one free hand, read only while a follower is here, in play
and on foot. As the grip closes, the palm decides which of them it can become; the four never overlap:

| Palm | Then | Command |
|---|---|---|
| up, or toward you (within 60 deg) | drawn 12 cm toward the chest | Follow |
| away from you (within 45 deg), the hand not hanging | still for 0.3 s | Hold |
| down (within 37 deg) | pressed 10 cm down | Hide |
| none of those, the pointing line ahead | still for 0.3 s, within 8 cm and 12 deg | Attack, or go there |

A grip that began as something else never becomes a command, and a grip a command took takes nothing else until it
opens. What keeps each other use of a hand apart (each has its check in `followers_selftest`):

| The other use | Kept apart by |
|---|---|
| The jutsu clap, the seals, the fist seal | they pull the triggers, and a pulled trigger ends a command; the clap's hands are together; the guard |
| Ibuki, Raiken, Mushin's stance, a punch | fists (triggers), at the ribs; the guard |
| The horse call, the war horn | no grip, and at the mouth: a command's hand is at least 25 cm from the head |
| The focus grip, the map scroll, the belt, the bow, the back slot | not out in front, or the thing is in reach and has the grip |
| The guard (the blade held across) | that hand holds a weapon and never commands. The free hand may, 30 cm from it |
| The second hand on a handle | the hands together |
| The force pull | a loose weapon that this hand's pull has claimed keeps the grip (`camera::GripClaimed`) |
| A free hand in a fight (grabs, blocks, strikes) | no commands with an enemy within 2 m of the player |
| An enemy's weapon, a prompt, the reins, a climb | the pull's claim, a prompt shown, on foot only, both free hands gripping |
