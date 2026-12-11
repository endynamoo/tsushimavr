# Wiping the blade (blade_wipe.txt)

> **Status (2026-12-10):** 🧪 experimental (README): a pinch of the left trigger wipes the blade (`blade_wipe.txt`). Not confirmed in the headset.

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

## Bout 234 (2026-12-08): the real blood, taken off

The owner: "It's bloodier on the katana HILT. [...] Right now the gesture works, but it doesn't
clean the blade." In the log every take was CANCELLED at 10.3 to 10.9 cm off the blade before a
stroke ended, so no wipe ever finished, and even a finished one only sent the sheathe gesture.

**The game's own ways to take blood off a model [static, build v1053.9.1110.1020]:**

- **SET_BLOOD_LEVEL's model worker `+0x9DABF0(model, mode, level)`**: stores the level in the
  blood record's set level `+0x710`, drops its waiting spots (`+0x700` = 0), sets its level
  `+0x714` (at most 1) and queues the model; the renderer (`+0x9D99D9`) sends the set level with
  the frame's spots and clears it (-1). With level 0 it is the game's clean of a whole model (the
  scripts' SET_BLOOD_LEVEL 0). With no record and level 0 it does nothing (already clean).
- **A request of a negative amount** through `+0x9D6B30`: with a record it is stored as a spot
  all the same and lowers the level by the request's floor (`+0x9D6E22`: level += min(floor,
  0)). The game's drying does this to every bloody model, a little every frame (`+0x637960`: a
  whole-model request, radius 400, of -0.02 a step, floor -1/255), and when the level is down to
  -0.2 frees the record (`+0x9D8420(model, 1)`). Mud sends x -0.8 of its amount as blood.
- The weapons' list (`+0x782580`) is the same drying for mud (mode 0) on weapons.
- So the flick (the sheathe after a fight) is not needed: the mod calls the clean itself.

**What the wipe does now:**

1. **Strips.** While the blade is pinched, every 3 cm the hand slides (either way) the wipe sends
   a spot of a negative amount where the palm is on the blade (`gash: the wipe took blood off the
   katana: N strip(s) from Z a to b ...; its level x -> y`): radius 7 cm, amount -1 for a fast
   slide (120 cm/s) down to -0.2 for a slow one, the level lowered by 0.12 x that (never below
   0). It is placed in the katana's own frame (below), so it stays where the hand is.
2. **The clean.** The stroke that takes the mod's last blood (DONE) calls SET_BLOOD_LEVEL 0 on
   the katana's model (`gash: the wipe's clean: the game's SET_BLOOD_LEVEL 0 on the katana's
   model ...: its level x -> 0.000, n -> 0 spot(s) waiting, its set level 0.000`).
3. `clean` is the new default trigger: no game move, the arms stay the player's. `gesture` and
   `stow` still press the game's buttons (and clean too); `none`: the strips only.
4. `drift` is 14 cm by default (10 before).

**Why the hilt got the blood, and the blade little** (Gash.h, the katana's blood):

- The mod's spots were sent as world places at the hit; the renderer takes them a frame later
  against the blade where it is then. In a swing the tip has moved on by tens of cm, the hand
  hardly at all, so the tip's spots fell beside the blade. Now each spot is "on a joint" (joint
  -1: the katana entity's root, `[[model +0x68] +0x278] [0]`), which the renderer places
  through the entity's matrix when it draws: it stays on the blade.
- All of a hit's spots gathered where it met, clamped at 97% (almost every hit in bout 234): one
  small patch at the tip. Now 6 (8 on a kill) spread from 20% to 100% of the blade from the
  guard, drawn toward the cutting part (the most blood there), radius 4 cm (3) before blood.txt's
  x2.5, amount 0.6 (0.4), limit 0.5 (0.3).
- The game passes a request on Jin's body to the things attached to him (`+0x5874D0`), the
  katana in his hand too, with Jin as its actor: his hand's and arm's blood lands on the hilt.
  blood.txt's `katana_hand` (default 0.25) scales those, and `blood: in the last 5 s: N
  request(s) on a body passed on to the katana` counts them.

## How the game cleans the blade, and what the mod uses (2026-12-04)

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
     (only with `gradual`, below)
   - `full` (the default since bout 240) or `gradual`: with `full`, one stroke that starts in
     the guard's half of the blade and reaches `done`, or leaves the blade toward the tip past
     half of the stroke (a sweep off the end), is DONE and the game's clean of the whole blade.
     `gradual` keeps the strokes by `rate` (bout 234). Either way every strip covers the palm
     and the fingers (8 cm tipward), and a stroke that reaches `done` or sweeps off the end
     wipes on to the tip (`wipe: the stroke went on to the tip ...`).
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

## The headset test (bout 234)

1. Fight with the katana. Each hit: `gash: the katana's blood: 6 spot(s) ... spread from 34% to
   91% of it ... placed in the sword's own frame (Z along the blade) (entity ..., the ends
   0.x cm from the sword's frame ...)`. If it says `the katana's frame as measured` or `world
   places`, note the ends it gives. **Is the blade red along its length, more at the cutting
   part, and the hilt cleaner?**
2. Every 5 s with blood on Jin: `blood: in the last 5 s: N request(s) on a body passed on to the
   katana (its hilt)`. Note N (0 means the hilt's blood came from elsewhere).
3. Pinch the blade with the left trigger and slide slowly: `gash: the wipe took blood off the
   katana: N strip(s) ...; its level a -> b`. **Does the blood fade where the hand passed?**
4. Wipe fast to DONE: `wipe: DONE`, then `gash: the wipe's clean: ... its level x -> 0.000`.
   **Is the whole blade clean?** Jin does not sheathe (`clean`).
5. Hit again: the line says `its level was ... FELL since (a wipe or the game's clean)`.

## The headset test (2026-12-04)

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

## The blade cleaning system (2026-12-10)

The owner: "it is technically correct, but ... it doesn't clean enough. ... the game ... flicks the
sword ... like fishing line ... -35-degree angle to 35-degree angle of just slapping it down. And it
can happen during combat, but it shouldn't keep Jin in any kind of animation. ... then when you want
to clean the hilt, that's when you rub the sword down. ... so that the hilt and the blade get clean.
And we need to do that for all the weapons, so this needs to be a decoupled code that the weapons
call." And earlier: clean the blade on the bicep too, "the blade is upside down so it's not the sharp
end that you're slicing your arm with".

What the logs showed before it (tsushimavr.2.log 14:14, tsushimavr.4.log 20:25): the wipe worked
(`wipe: DONE (swept off the blade toward the tip ...)`, `gash: the wipe's clean: ... its level
0.000 -> 0.000, 4 -> 0 spot(s) waiting`), but only that gesture ever cleaned anything: in a fight the
blade stayed red until the player stopped to rub it.

**Built** (`src/game/BladeCleaning.h`, pure, `blade_cleaning_selftest`; the game's side
`src/game/BladeCleaningGame.*`; called once an image by `CleanBlades` in CameraProbe.cpp for every
weapon in a hand: the katana on joint 637, the tanto as shown, an enemy's weapon from PoseForeign):

- **One state per weapon** (`CleanState`: the blade's and the hilt's blood, the mod's count 0 to 1,
  raised by every landed hit through gash's NoteHit). The game's blood is changed only through that
  weapon's setters: negative spots (`gash::QueueWipe`) and `SET_BLOOD_LEVEL 0` (`gash::QueueClean`).
  A weapon with no blood profile (an enemy's: WeaponBlood.h has none yet) is detected all the same and
  logs once `clean: a flick (...): no blood setter for it`.
- **FLICK (chiburi).** The held blade's turn rate (deg/s) from its way each image, in Jin's model space
  (Z up). A flick starts at half of `flick_speed`, ends when it slows below a quarter, and counts when:
  its peak is `flick_speed` (800) or faster; its arc is `flick_arc` (45) to 140 deg; the tip went DOWN
  by at least half the arc and ends no higher than 25 deg; it took at most 0.3 s; the hand moved little
  against the tip (the wrist, not the arm: the hand's speed over the turn's tip speed at most 0.45; an
  arm swing is about 0.6 to 0.8); no hit by that blade landed within 250 ms; 0.4 s since the last. The
  plane does not matter, so the right hand's cast and the left's mirror are the same. It takes
  `flick_amount` (0.8) of the blade's blood: negative spots every 6 cm from 7 cm past the guard to the
  tip (the hilt keeps its blood). Nothing of the game's runs: no animation, no input, no hit, never a
  block. A pulse in that hand. The game's own blood-fling particle was not looked for (not found in
  RE-NOTES.md); the blood just goes.
- **WIPE** (the trigger pinch, unchanged gesture): DONE now also takes the HILT (strips from the hilt's
  end, `hiltZ` in the profile: katana -20, tanto -10, to the guard), then the game's clean of the whole
  model, and a second clean 300 ms later (spots the renderer had not taken, and the hand's blood the
  game passes on to the hilt). `wipe_amount` below 1: strips over the blade and the hilt at that
  strength, no SET_BLOOD_LEVEL.
- **ARM WIPE.** The blade against the OTHER arm as drawn (its bicep capsule, shoulder to elbow, 5 cm; its
  forearm, elbow to wrist, 4 cm): within 3 cm of the surface, with the SPINE toward the arm (the edge
  within 60 deg of pointing away from it: `SpineFacing`), drawn over the arm along 45% of the blade: the
  same as the wipe (blade and hilt). Strips every 3 cm where it touches. The edge toward the arm never
  wipes (`clean: arm wipe: the katana's EDGE faces the left forearm ...: no wipe; turn the blade over`).
  Not while the hand's wipe holds that blade or a second hand is on its handle.
- **The edge** is the profile's `edge`: -Y in the blade's own frame for the katana ([static]: its curve
  bends the tip to +Y, NativeDraw.h CurveY and its box ending at +5.6 cm on Y; the right hand's palm sits
  on +Y and its fingers curl to -Y, HiltAnchor.h: a katana's back is the inside of its curve, the palm's
  side) and, a guess, for the tanto (its held frame is the katana's grip frame). Its spots still sit on
  the axis (`edgeOff` 0).

**blade_wipe.txt words** (with the wipe's own; all optional): `flick on|off`, `flick_speed <deg/s>`
(300 to 3000, 800), `flick_arc <deg>` (15 to 150, 45), `flick_amount <0-1>` (0.1 to 1, 0.8), `arm
on|off`, `wipe_amount <0-1>` (0.1 to 1, 1). No file: the whole system is off.

**Log lines**: `clean: the blade cleaning system ON ...`; `clean: FLICK (right hand, 1450 deg/s, 68 deg
arc): the katana's blade 0.80 -> 0.16 (the mod's count; 13 strip(s) ...; the tip 35 -> -33 deg in 0.07
s, the wrist's 0.12)`; `clean: not a flick (right hand, the katana, ...): <why>` (at most once a
second: too short an arc, too wide an arc, too long, the tip did not snap down, the arm swung it, the
blade met something, too soon); `clean: arm wipe: the katana's spine on the left bicep at 40 cm along
it`; `clean: arm wipe (spine to the left forearm): the katana's blade 0.70 -> 0.00, its hilt 0.16 ->
0.00 ...`; `clean: wipe: blade and hilt -> 0.00 and 0.00 (the katana, the left hand; ...)`; and gash's
own `gash: the wipe took blood off ...` / `gash: the wipe's clean ...` (twice for a wipe).

**Headset test** (untested):

1. Fight, then flick the katana down hard from the wrist, tip from about +35 to -35 deg: `clean:
   FLICK`, a pulse; **is most of the blade's blood gone, the hilt's kept, and did Jin do nothing?**
   Do it mid-fight; a swing that hits must never log FLICK.
2. Swing normally through the air: `clean: not a flick (...)` with its reason, never FLICK. If a real
   flick is refused, its line says why: tune `flick_speed` / `flick_arc`.
3. Pinch-wipe to DONE: `clean: wipe: blade and hilt -> 0.00 and 0.00`, then two `gash: the wipe's
   clean` lines; **is the hilt clean too?**
4. Lay the blade on the left bicep, spine down (edge up), and draw it along itself across the arm:
   `clean: arm wipe ... spine`, then `clean: arm wipe (spine to the left bicep)`. Edge down: `EDGE
   faces ...: no wipe`.
5. The tanto, and an enemy's sword (`no blood setter for it`, once).

## The tanto's blade blood and its cleaning range (2026-12-10)

The owner: "The tanto also doesn't get bloody. The actual blade, the hilt does ... the same issue
that we're running into with the katana blade and being able to clean that."

What the logs showed (tsushimavr.5.log 13:45 to 14:36, every tanto hit): `gash: the tanto's blood: 4
spot(s) ... spread from 36% to 87% of it (Z 13 to 31 cm along it, guard 0, tip 36.1) ... placed in the
blade's own frame (... the ends 0.0 cm from its own frame: Z 0.0 0.0 1.0 and 0.0 -0.0 36.1); its level
0.486 -> 1.000: RAISED`. So the spots are on the tanto's blade in its own frame (Z 13 to 31 of a 0 to
36.1 blade, its box -9.4 to 36.1), the same frame the mesh is shown in: the placement and its axis are
**not** wrong. Two real faults were found, both fixed:

- **Its hilt got ten times the katana's hand blood.** The game passes Jin's hand's and arm's blood to
  the blade in his hand (+0x5874D0, an actor on the request). blood.txt scaled that x`katana_hand`
  (0.25) on the katana but let it through on the tanto as Jin's own, x`body` (2.5) amount and limits
  (its level was already 0.486 before its first hit). Now the tanto's are the katana's
  (`Blood.h BladeRequestKind`), and its model is known from the moment it is shown
  (`gash::NoteBladeThing`), not only after its first hit.
- **The cleaning spanned a shorter blade than the hits.** The hits fit the tanto to its box's tip
  (36.1); the flick, the arm wipe and the hand's wipe used the profile's 26, so the strips stopped
  short of the outer 10 cm. Now everything reads `weapon::LiveProfile` (the profile fitted to the tip
  the pose notes, `NoteLiveTip`). The katana's range was checked the same way and was right: its spots
  (Z 24 to 86) are inside its flick (16 to 85.6) and wipe (-20 to 85.6) strips.

Why the blade itself shows less than the hilt is still **not proven**: with the hilt's x2.5 blood gone
it may simply be that the hilt drowned it out. If the blade still shows nothing, the next suspect is
the tanto's blade material not drawing the blood mask (the game's asset), which the mod cannot change.

Log: `gash: the tanto's blood: 4 spot(s) at Z 13 to 31 cm (blade 0..36.1, hilt -10..0: all on the
blade) on its model ...`; `blood: another blade's model ... (the tanto's)` as soon as it is shown;
`clean: FLICK ... to the tip 36.1 cm`; `clean: wipe: ... (the blade 0..36.1)`.

**Headset test** (untested): fight with the tanto, look at it: is the blade red and the hilt only a
little? Flick it: does the blade clean to its tip? Pinch-wipe it to DONE: blade and hilt clean?
