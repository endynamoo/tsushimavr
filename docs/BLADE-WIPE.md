# Wiping the blade (blade_wipe.txt)

2026-12-04. Marks as in RE-NOTES.md: **[static]** read in the exe or the code, **[guess]**
inferred, not seen live, **[web]** from player guides, not checked in the game.

## The owner's requests

1. "We need a grab anchor for the katana. [...] lay the blade into the other hand, there
   should be a grab anchor that lets us animate wiping the blood off the blade, like you can
   in the default game. [...] Keep it limited to the upper half of the body."
2. Bout 162: "You can grab the sword to polish it, but it should be more magnetic, so it
   slides up better. I kept slipping off. [...] I couldn't get the sword to clean itself."
3. After bout 162: the wipe is held with the **trigger** of the free hand (the hand not
   holding the sword), not its grip.
4. The blood goes **gradually**: each stroke along the blade removes some, a faster stroke
   more, so a slow wipe takes several strokes and a fast one one or two.

## What bout 162 showed (the live log, 20:15)

- 8 takes, all on the +Y side, 13 to 25 cm along, the palm 4 to 8 cm off the line.
- All 8 "FINISHED (the stroke reached its end)" within 0.1 to 0.6 s, and the mod pressed
  D-pad right 8 times (`input: D-pad right pressed`). **The game never put the sword away**:
  Jin's action stayed 15255 and the sword DRAWN for seconds after each one. So nothing
  cleaned the blade.
- The slipping: right after each finish the hand was 21 to 35 cm "from its place" and the
  first build let go at 16 cm once finished. The palm swings off the blade's line during a
  fast stroke.

## How the game cleans the blade, and what the mod uses

- **No blood level of the katana is known** (no float, wetness or decal value on the sword,
  its material or its decal has been found in RE-NOTES.md or the plan probe). **[static]**
  So the gradual blood is the **mod's own** "blood left" (1 to 0); the game's clean is
  all-or-nothing and is asked for when it reaches 0.
- **The game's clean is its sheathe**: after a fight Jin flicks the blood off before he
  sheathes (chiburi). **[web]** On PlayStation it is a touchpad swipe; on an **Xbox pad on PC
  it is D-pad right HELD, then the right stick pushed right** (D-pad right alone opens the
  gesture menu; the other stick directions are the other gestures, such as the bow). **[web,
  several guides and a Steam thread agree]** The first build only tapped D-pad right for 120
  ms, which explains bout 162: the menu opened and closed, nothing was chosen.
- The mod now holds D-pad right for `hold` ms (450) and pushes the right stick right from
  `stick` ms (150) to the end (`input::SheatheGesture`, ViGEmGamepad.cpp). One Steam player
  says the gesture menu comes only after some of the story. **[web]**
- When the game puts the sword away and it was not the player's own D-pad right, the mod
  draws it again (NativeDraw.h `redrawing_`). **[static]** The left trigger that pinched the
  blade is not taken for the bow then (`g_wipeDoneTick`: 4 s after DONE, and while the wipe
  holds), so that redraw is not refused.
- **Confidence that the blade comes out clean: medium.** The gesture input is from guides,
  not tried; that the sheathe flick clears the blood is how the flat game looks. Not
  confirmed in this mod. If the sword is put away and drawn again but the blood stays, the
  clean is not the sheathe and the blood state has to be found (a probe bout with the
  renderer's decals).

## What is built

`src/game/BladeWipe.h` (pure, `blade_wipe_selftest`, 164 checks), used in `PoseLateArm`
(CameraProbe.cpp).

1. **The pinch.** With the katana drawn in the right hand (not pulled, not at the
   scabbard), the **left trigger** (the free hand: the mod keeps the drawn katana in Jin's
   right hand, so the right trigger never pinches) pulled past half with the left palm (7 cm
   along the fingers from the wrist) within 9 cm of the blade's line, past the guard (sword Z
   13 or more) and at least 12 cm short of where a stroke ends, pinches the blade. The left
   hand glides onto it in 0.12 s: its palm on the blade's back (on the side the hand came
   from), its fingers along the blade toward the tip, curled over it (FingerPose.h
   `kLeftBlade`). The left grip stays the hilt's, but not while the blade is pinched.
2. **The magnetic latch.** While pinched, the player's palm is projected onto the blade: the
   shown hand sits on the blade's line where the palm projects (from Z 13 to 79), both ways
   along it. It lets go only when the trigger is let go or the palm is more than `drift` cm
   (10) off the blade (its distance from the line, and past either end). Holding still does
   not end it.
3. **Strokes and blood.** A stroke runs from the lowest point the hand went back to (at least
   12 cm below the stroke's end) up to `done` of the blade's length from the guard (0.7: Z
   62, not the tip). Each stroke takes `Removed(speed, rate)` of the blood: `rate` (0.6) for
   a stroke of 120 cm/s or faster (its length over its time), down to 20% of `rate` for a slow
   one. With the defaults a fast wipe is clean in 2 strokes, one of 60 cm/s in 4, one of 30
   cm/s in 7. Another stroke needs the hand back toward the guard first. The blood left is
   kept between pinches while the sword stays drawn, and is whole again after a clean.
4. **DONE.** The stroke that takes the last blood: `wipe: DONE`, the game's clean (`gesture`,
   above). Jin's arms then follow the game's move for `follow` ms (1200; the sword arm up to
   `right` 85%, the left arm `left` 0%), and glide back in 0.5 s. Once done, the hand stays on
   the blade until the trigger is let go (45 cm off lets it go, as the move swings the blade).
5. **Haptics (left controller).** A smooth light buzz while pinched (0.08 still, up to 0.25
   sliding at 40 cm/s or faster), a light tick per stroke scaled by the blood it took (0.15 to
   0.45, 40 ms), and a crisp tick on DONE (0.9, 50 ms). `no_touch_haptics.txt` silences them.
6. **Never** in the game's own moves (`HeroInFinisher`), in a standoff, while climbing or
   rolling, riding, dead, with the bow in the left grip or a gadget in it, or with the left
   hand on the reins or the hilt.
7. **Settings.** `blade_wipe.txt`, words on any line, read live (once a second):
   - `gesture` (the default), `stow` (the old tap of D-pad right) or `none` (no game clean,
     the arms stay the player's: the pinch and strokes only)
   - `drift <cm>` (4 to 25, default 10): how far off the blade before it lets go
   - `done <0-1>` (0.4 to 0.9, default 0.7): where a stroke ends, of the blade's length
   - `rate <x>` (0.05 to 1, default 0.6): the blood a fast stroke takes (1: one fast stroke)
   - `hold <ms>` (150 to 2000, 450), `stick <ms>` (150; at most hold - 50): the gesture
   - `follow <ms>` (200 to 5000, 1200), `right <0-1>` (0.85), `left <0-1>` (0)
   - `probe`: the state lines 10 times a second instead of twice
8. **Log lines.** `wipe: blade_wipe.txt ON: ...` on a change, `wipe: the left trigger
   PINCHES the blade ...`, `wipe: STROKE n at S cm/s took X% of the blood (rate R): Y% left`,
   `wipe: DONE (the last of the blood: ...) ...: the game's clean: ...`, `wipe: CANCELLED
   (let go | the hand drifted off the blade | ...)`, and while it holds (and 4 s after DONE):
   `wipe: <state>, blood B%, P% of the stroke, Z cm along (V cm/s), ..., the palm D cm off the
   blade; Jin's action A, the game has the sword DRAWN / PUT AWAY, T s since DONE`. The
   gesture's `input: D-pad right pressed` follows DONE.

**Known risks** [guess]:

- The right stick pushed for 300 ms may turn the camera a little if the gesture menu does
  not open (the story not far enough, or the game refuses it with the sword in the mod's
  hand).
- The game puts the sword away and the mod draws it again: its draw animation and sound
  play. If that is bad, `none` keeps the strokes without the clean.
- The blade's back is taken as 1.5 cm from its line (not measured).

## The headset test

1. Empty `blade_wipe.txt` (or "Wipe the blade" ticked on the launcher's Sword tab). Expect
   `wipe: blade_wipe.txt ON: the free hand's trigger pinches; lets go 10 cm off the blade, a
   stroke ends at 70% of the blade (62.2 cm along) and takes up to 60% of the blood ...`.
2. After a fight, the blade bloody. Lay the left palm on the blade past the guard and pull
   the **left trigger**: `wipe: the left trigger PINCHES the blade`, a light buzz.
3. Slide slowly toward the tip, wobbling a little off the line: the hand should stay on the
   blade (no `CANCELLED`), the buzz grows as it slides. At about two thirds of the blade a
   light tick and `wipe: STROKE 1 at ~30 cm/s took ~15%`. Go back toward the guard and again:
   several strokes.
4. Let go, pinch again, and wipe fast twice: `STROKE 1 ... took 60%`, then `DONE`, a crisp
   tick, `input: D-pad right pressed`; Jin flicks and sheathes, and the mod draws the sword
   again. **Is the blood gone?**
5. Pull the hand far off sideways: `CANCELLED (the hand drifted off the blade)`.
6. Grip (not trigger) at the hilt: the two-handed hold as before.
7. Report: does it feel attached, is `drift` right, are the strokes too many or too few
   (`rate`), is the blade clean after DONE, and does the camera turn when the gesture runs.
