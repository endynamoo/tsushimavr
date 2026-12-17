# Sneaking

> **Status (2026-12-15):** the crouch asked of the game's own toggle (`crouch_direct`), the game's crouch read from its movement set, and a seated crouch (below): not yet tested in the headset. The noticing as before.

The owner, 2026-12-04 (bout 174): "It's rough trying to sneak. I hit the crouch button, but I
still get detected like I'm not crouching. Adjust it so it's easier to sneak."

Code: `src/game/Crouch.h` (header only: the player's own crouch, the one decision, the press at
a run), `src/game/Sneak.h` (header only: the crouch from the hips, `sneak.txt`, the noticing),
`src/game/CameraProbe.cpp KeepCrouch` (each image of the samurai), `src/xr/HeadTracking.cpp`
(the right stick click's tap, the press), `src/xr/ViGEmGamepad.cpp ToggleCrouch`. Tests:
`build\bin\crouch_selftest.exe`, `build\bin\sneak_selftest.exe`.

## "Crouch is sticky" (2026-12-16, later)

> **Status:** fixed, not yet tested in the headset.

The owner, ~11:40 (the build from 11:18, before the tall-grass fix below): "Crouch is sticky and
pushes up in grass." The log of 11:18:49:

- **Pushes up in grass:** the tall-grass case below. `11:19:46.686` the set A748B53156AB6F34
  right after the tap's press; `11:19:49.216` and `11:19:56.750` a crouch-run in it read
  "standing" by the hips (59 cm at 336 to 338 cm/s), and three put-backs each (the stick let go 250,
  547, 250 and 250, 531, 250 ms): up, down, up.
- **Sticky, 1: the want left behind.** `11:19:51.677` and `11:19:59.131` `presses did not take: it
  waits for a new ask` with the crouch still **wanted** and the samurai standing. At
  `11:19:53.617` the player's tap flipped that want to "stand up" (nothing to press: he stood) and
  a second tap was needed (`11:19:55.116`).
- **Sticky, 2: nothing else could move it.** With the crouch already wanted and the tries spent,
  the player's head 14 and then 22 cm down (`11:20:03`, `11:20:13`; down at 28 cm, the seated
  size from a 140 cm top) could change nothing either.
- **The put-back itself.** Each "the game stood Jin up with no button" put a tap's crouch back,
  with the move stick let go first at a run: the samurai stopped dead and was toggled against the
  player.

**Now** (`Crouch.h Decision`, `FastAct`, `Body`):
- A tap flips what the player sees: the game's crouch as believed once it is settled (`Seen`), so
  a want left behind never swallows it; the pad's fast tap the same (`FastAct`), and a crouch nobody
  pressed is stood up by a tap.
- Presses that do not take leave the game's state: the want follows the game (`FollowGame`).
- The game's stand-up with no button ends a tap's crouch for good: never put back. Only the
  player's own body, still down, is put back (`sneak.txt keep`).
- The player's head rising ends the tap's crouch too: their stand-up always wins.
- The head's crouch: down at the drop (`downCm`), up again 6 cm less (`kBand`), 0.15 s each way
  (`kHold`). Was up at 0.6 of the drop after 0.35 s (a 13 cm band for 33 cm).

The log: `crouch: presses did not take: it waits for a new ask (want standing ...)`, `crouch: the
game stood Jin up with no button (want standing ...)` with no `PRESS to crouch` after it, `crouch:
the player stands up (... up at 22 cm)`. Tests: crouch_selftest `TestLive1119Sticky`.

## Tall grass "popped" the crouch (2026-12-16)

> **Status:** fixed, not yet tested in the headset.

The owner, 2026-12-16 ~10:35: "Tall grass also seems to be physically colliding with Jin, popping
him out of crouch." **It was not a collision.** The mod has no capsule or stand-up query for the
samurai's body (its own rays, `GroundRay.h CastTouch`/`CastHard`, already pass through grass and
water, and only serve the hands, the blade and dropped items), and the game's own controller did
not stop him. The crouch's own decision stood him up:

- `09:59:42.828` (log of 09:53, `tsushimavr.1.log`): crouch-running into tall grass, the hero
  skill's movement-set key became **A748B53156AB6F34** (speeds 0/0/341), which `ReadSet` did not
  know, so the hips read it: 70 cm at 349 cm/s, "standing" (a run's speed is never the crouch).
  `crouch: the game stood Jin up with no button`, then `PRESS to crouch ... at a run: the move
  stick let go to end the run first` (he stopped dead for 297 ms, as at a wall), and the press
  toggled the game's crouch, which **stood him up** (`the set 10AC0C` 36 ms later). Two more tries
  crouched and stood him again, then `presses did not take: it waits for a new ask`, standing.
- `10:08:28.345`: the same, from the same set.

**Why the set [static, build v1053.9].** The hero's set key for a stance (`+0x8EF7C0`; the same
choice in the hero skill's update at `+0x905772`) gives, for stance 2 (the crouch) only:
A748B53156AB6F34 when he is concealed (`+0x691AE0`, a value of his query at `+0xA90` over 75; or
his tag 0x97; or a zone flag, kind 0xD bit 23), A748B5313DB02CDF when `[skill+0xAD4]` is set, else
the stance table at `+0x1215620` (F50C99EF28). The game's toggle itself reads the stance field
`[skill+0x660]` (2 crouched) at `+0x904AD6`. Tall grass is the owner's report; the 75 test and the
tag are read, not named.

**Now** (`Crouch.h ReadSet`, `ReadStance`, `GameRead`): every crouch set reads as the crouch; an
unknown set reads the stance field (2 crouched, 0/1/3/4 standing); the hips only when neither is
known. The grass's bend is unchanged: the game's own displacement, and what grass touch writes into
the same map (`grass_touch.txt`, [GRASS-TOUCH.md](GRASS-TOUCH.md)). The crouch in tall grass is also **cover** now
(`Sneak.h InCover`): stance 1 never showed in tall grass, because the game keeps stance 2 there with
the grass's set.

The log: `crouch: the game's crouch reads CROUCHED by the game's movement set (the set
A748B53156AB6F34, the crouch in tall grass; ...)`, every 10 s in it `crouch: in 10 s: N images in
the game's crouch in tall grass (the set A748B53156AB6F34), read CROUCHED by the set; M of them the
hips alone read as standing (a crouch-run): ignored, nothing pressed`, and `sneak: cover BEGINS (the
game's crouch in tall grass; ...)`. No `the game stood Jin up with no button` in the grass.

## Sneaking in VR (2026-12-16, the rebuild)

> **Status:** built, not yet tested in the headset.

The owner, 2026-12-14: "Rebuild sneaking: detection while crouched, moving quietly, and
assassinations from cover." Code: `game/Sneak.h` (`NoticeScaleFor`, `GameStance`, `TellNow`,
`AssassinArmedBy`, `BehindExtra`), `game/SneakNotice.cpp` (the fill's hooks and the tell),
`CameraProbe.cpp KeepCrouch` (the posture each image), `RealHit.cpp TantoLook` (the tanto's
assassination). Tests: `sneak_selftest`, `tanto_selftest`.

**What the logs of 2026-12-15 showed.** Most `SPOTTED` lines came at a run or a sprint (400 to
620 cm/s, x0.80), several standing still at 24 to 30 m (x0.50), and one crouched still at 6.9 m
(x0.30, 14:45:56). The game's crouch was believed for the noticing only from the crouch's own
decision; the player's own height, the gait and cover did not count. The tanto's assassination was
armed only by the player's own 20 cm drop (`tanto.txt crouch`), so a seated player, or one who
pressed the crouch, could not assassinate at all.

**1. Detection by posture, gait and cover.** Each fill of an enemy's awareness meter for the
samurai is times:

| Posture | Creep (under 150 cm/s) | Walk | Run (330) | Sprint (500 and over) |
|---|---|---|---|---|
| Standing | `notice_creep` 0.4 | `notice_stand` 0.5 | `notice_run` 0.8 | `notice_sprint` 1.0 |
| Crouched | `notice` 0.3 | `notice` 0.3 | `notice_stand` 0.5 | `notice_sprint` 1.0 |

then times `notice_duck` (0.7) when crouched and the player's head is down by `duck_share` (40%)
of their standing height, and times `notice_cover` (0.5) in the game's hidden stance; the product
is at least 0.05. The speed is the samurai's own step (`roommove::JinSpeed`), which follows both
the stick and real walking, so a slow real walk or a stick creep is quiet.

**Cover: the game's hidden stance [static, build v1053.9; inferred for tall grass].** The game's
"is the hero stealthy" check (`+0x8E8C80` -> `+0x8E8CC0`, whose yes multiplies the sight rate by
`STEALTHY_TARGET_AWARENESS_BUILDUP_MULTIPLIER`) asks `+0x8ED760` for his stance: from the hero
skill's movement-set key (10AC0C 3, 75E153B 0, **26D1B3AB5 1**, F50C99EF28 2, 11ED39 4), else with
controller mode 1 its field `+0x660`, else 3. Stances 1 and 2 are stealthy; 2 is the crouch. Stance
1 has never shown in the crouch probe's lines up to 2026-12-15, and tall grass is the game's other
hiding place, so it is expected to be stance 1: to be seen live. The light was not found: no light
term is read. **2026-12-16:** tall grass is not stance 1 but the crouch's own set A748B53156AB6F34
(stance 2; "Tall grass popped the crouch" above); cover is stance 1 or that set (`InCover`).

**2. Quiet movement:** the table above (a creep standing counts as sneaking; a crouch-run is as
loud as a standing walk; a sprint is the game's own).

**3. Assassinations from cover.** The tanto's neck touch (`tanto.txt`, Tanto.h AssassinGate) is
armed by the player's own crouch as before, and with `cover_assassinate` also by the game's
crouch or its hidden stance: press the crouch (or sit) or be in tall grass, hold the tanto, touch
its tip to an unaware neck. From behind (within 70 degrees of the middle of his back) the neck may
be `behind_reach` (10) cm further, since the neck is a guess (his feet plus 150 cm). The rest is
the game's own assassination, asked by key (`assassinate_direct`).

**4. The tell.** When an enemy's meter for the samurai first passes `tell_at` (0.25), one light
buzz in both hands (`tell_strength` 0.25, 90 ms), out of a fight only, at most once every 4 s. The
game's own awareness marks over the heads are the visual (the prompts in the world); nothing is
added to the view.

**sneak.txt words** (all present by default with no file): `notice_creep`, `notice_sprint`,
`notice_duck`, `duck_share`, `notice_cover`, `tell` (0 for none), `tell_at`, `tell_strength`,
`cover_assassinate` (0: the player's own crouch alone), `behind_reach` (cm, 0 to 30).

**The skill tree's words** (2026-12-17, `SkillTree.h`; docs/JUTSU-TREE.md 3). With no file they are
the numbers before the tree: `creep_speed` (150: a creep is under this many cm/s, 100 to 250),
`crouch_run` (1: a crouched run's noticing is `notice_stand` times this, 0.5 to 1), `tell_gap` (4: s
between two tells, 1 to 10), `grace` (0: s in which an enemy's first noticing fills at `grace_scale`,
0 to 3) and `grace_scale` (0.5). The Stealth skills learned on the Skills page add their words after
this file's; a word you name here stays yours. The log says which: `skills: the learned skills set in
sneak.txt: ...`.

**The log:** at the start `sneak: in VR: notice_creep=0.40 ...`; every 5 s while an enemy watches
`sneak: noticing x0.20 (standing, creeping, 90 cm/s; the posture and gait x0.40, the game's hidden
stance) ...`; `sneak: the game's hidden stance BEGINS (stance 1 ...)` and `ends`; `sneak: the player
DUCKS LOW`; `sneak: TELL: <who> starts noticing the samurai ...`; `tanto: the assassination ARMED
(the player's own crouch no, the game's crouch yes, ...)`; `tanto: <who>'s neck 27 cm from the tip
(..., from behind: more reach)`.

## The katana the game still holds drawn: put away first (2026-12-15, `crouch_putaway`)

The owner's run of 2026-12-15 08:56 ("crouch not working"): the right stick click reached the crouch
once, at 08:59:44.717 (`r3: crouch (the tanto at the hip; no target ...)`), and was refused at
08:59:44.742: `crouch: the tap is refused: the katana is drawn (the game's button is the dodge)`.
The player had put the katana back by hand 44 s before (08:59:00.197 `draw: SHEATHED ... game=1`):
the mod holds the game's put-away timer off while the sword is shown sheathed (NativeDraw.h
PutAwayHold, so the game does not play its own put-away and its sound), so the GAME kept its katana
drawn until 09:01:37.914 (`draw: the put-away timer is the game's again`, `STORED ... game=0`).
Every crouch in those 2.5 minutes was refused. Every other stick click of that run (20 by its end)
was the LEFT stick's (`input: L3 pressed`, the game's run: its short dip read as `anchor: the game's
crouch STARTS ... ends` 0.35 s later), not the right's.

Now (`vr_input.txt crouch_putaway`, on with no word; `game/Crouch.h` Block::Sheathing): a crouch
wanted (the tap, or the player's own body) while the game has its katana drawn but it is shown in
the scabbard asks the game to put it away (its put-away timer set to 0 on its next check,
CameraProbe.cpp OnSwordTimer) and holds the crouch, not forgetting it; once the game has put it
away the crouch is pressed as usual (crouch_direct). If it has not put it away within 3 s, the
katana's refusal as before. A katana in the hand is still refused (B is the dodge then).

Log: `crouch: a crouch is wanted while the game still has its katana drawn (shown sheathed ...)`,
`crouch: the game's katana put away now for the crouch ...`, then `crouch: PRESS to crouch` and the
intent's line `intent #N Crouch: ... route ... > the game's katana put away first (shown sheathed)
> ... result TOOK` (xr/Intents.h, docs/OPENXR-ONLY.md "The intent layer").

## crouch_direct: the game's own crouch toggle, asked directly (2026-12-15, later)

The keyboard-column press below did not take either (08:24:24 to 08:24:31: six presses as bit
32 in the pad column, the mapper moving 262 crouch lookups each time, the movement set standing
throughout). Why [static]: every btnk read (`FIsBtnkPressed +0x536970` and its siblings) first
asks `+0x5362F0` whether the input context allows it, and that also checks the *mapped bit*
against the context's raw-bit mask (`[ctx+0x70]`), which holds the live column's bits, so bit 32
is refused in the pad column [the mask's contents inferred]. No button press reaches the crouch
in the pad column except B (the dodge's) or R3.

The crouch toggle itself [static]: the hero skill's update reads `FIsBtnkPressed(ctx
[skill+0x48], btnk 8)` at `+0x904AD6`; on a yes and the Stealth permission (`+0x8E87A0(.., 0)`)
it asks stance 2 (crouched; the movement-set key F50C99EF28) when `[skill+0x660]` is not 2, else
stance 3 (standing; 10AC0C). The stance-to-key map is at `+0x8ED830`, the key table at
`+0x1215620`.

**Now** (`vr_input.txt crouch_direct`, on with no word; `xr/PadInject.h CrouchAsk`): the mod
hooks `FIsBtnkPressed` and answers YES to that one read (by its return address `+0x904ADB`) once
per ask. The game then crouches or stands exactly as for its own button, with its own conditions
and no pad bit. The ask lapses after 500 ms if the toggle did not run (a move, a menu), and then
the old press goes (logged). The result is read back from the movement set.

The log: `input: direct: crouch_direct: the game's crouch toggle's read (+0x904ACD) found, ...
hooked`, `crouch: the game's toggle asked, to crouch (crouch_direct: ...)`, `crouch:
crouch_direct: the game's crouch toggle (+0x904AD6) took the ask`, then `crouch: the game's
crouch reads CROUCHED by the game's movement set` and `crouch: the press took`. If it lapsed:
`crouch: crouch_direct: the game's crouch toggle did not run within 500 ms`.

## "Crouch still broken" after v0.3.3 (2026-12-15)

The log of 2026-12-14 16:42:24 (and 16:14) showed three faults under the one decision:

- **The press became a dodge.** The one press made while the game was still in its keyboard
  column went in as bit 32 and crouched the samurai (`btnk 0x06 is bit 32 in column 4`, the
  movement set the crouch's 2 ms later). Once the VR controllers moved the game to the pad column,
  every press went in as bit 8, B (`bit 8 in column 0`), and each was followed within 1 ms by
  `ability: JIN asks ... reason 117` (the dodge's ask) and no crouch: 12 presses in 20 s, none
  took. In the pad columns the crouch (btnks 6 to 9) and the dodge (0x0A, 0x14) share B; only the
  keyboard column gives the crouch a bit of its own, 32, which nothing else reads in any column
  (pad_inject_selftest checks the table). **Now** the crouch's press is always bit 32, and for
  350 ms the game's btnk mapper (+0x5375C0, hooked) reads the crouch's btnks through the keyboard
  column: the game sees the keyboard's crouch key, B is never touched (`PadInject.h CrouchColumn`).
- **A crouch-run read as standing.** The game's own crouch has a movement set of its own: the
  hero skill's set key F50C99EF28 (speeds 0/0/360) from 2 ms after each crouch that took, until
  he stood (10AC0C). It stayed the crouch's while he crouch-ran at 362 to 388 cm/s (hips 74 to 80),
  which the hips and speed read as standing, so the decision "put back" a crouch the game still
  had, three times. **Now** the set is read first (`Crouch.h ReadSet`, `GameRead`); the hips only
  when the set is not a known one.
- **Seated.** The head's top read 111 to 124 cm all session for a 166 cm calibration.ini eye: a
  seated player, who had to drop the head 33 cm (to about 85 cm over the floor) and never did (no
  `the player CROUCHES` in any log). **Now** a top more than 15 cm under calibration.ini's is
  `seated`: the crouch is sized from the top (0.2 of 120: 24 cm, at least 20).

The log: `input: direct: the btnk mapper hooked`, `input: direct: the crouch: btnk 0x06 is bit 32
(the game in column 0 mode 0; pressed as the keyboard's crouch key, ...)`, `crouch: the game's
crouch reads CROUCHED by the game's movement set`, `crouch: PRESS to crouch (... why: ...; the
game's crouch before: ...)`, `crouch: the press took (... believed crouched, was standing, read
crouched by the game's movement set ...)`, `crouch: the player's standing height from the head's
own top, under calibration.ini's: seated`.

## The crouch, one decision (2026-12-14)

The owner: "We need to rebuild sneaking and fix the crouch. Crouch first." The PSVR2 video: "I
can't grab the crouch, I have to physically crouch."

**What the logs of 2026-12-14 showed.** Four things pressed the game's crouch toggle, each on its
own reading of a crouch the mod cannot see (the game's crouch flag is not found yet; it was
guessed from the hips):

- The hips read "the game's crouch ON" and "off" every second during a standing walk with the
  katana out (hips 76 to 84 cm at 57 to 262 cm/s, 14:19:13 to 14:21:11): the crouch-walk band
  (75 to 86 cm at 40 to 280 cm/s) was also the katana's walk.
- So the keeper "put back" a crouch that never was, in a fight whose fight flag was clear (an
  enemy attacking, the katana in hand, 14:22:50.482): it let go of the move stick for 344 ms and
  pressed B, which the game took as a dodge.
- The keeper's three B presses for the player's own crouch (13:50:57 to 58) each became the
  katana's dodge asks (reason 117), never a crouch; then it gave up.
- No right stick click tap reached the crouch in today's ten logs.

**Now.** One decision (`Crouch.h Decision`) says whether the samurai should be crouched, and the
game's toggle is pressed only when that and what the game has differ:

- **Wanted** = the tap's toggle, or the player's own crouch (unless a tap stood the samurai up
  while the player stayed down: held off until the player stands up).
- **The player's own crouch** (`Crouch.h Body`): the head over the floor against the player's
  standing height, learnt as the highest the head has been lately (it rises in 0.5 s, and only
  follows down after 20 s lower: a sitting player, or a new floor after a recalibration). Down
  at `body_ratio` of it (0.8: 33 cm for a 165 cm eye) for 0.25 s; up again under 0.6 of that
  for 0.35 s. No floor from the runtime: the legs' drop against `body_drop`.
- **What the game has** is believed: each press flips it; a plain hips reading (still at or
  under 75 cm, standing over 86, or a run's speed) corrects it. Between the lines (a walk, the
  crouch-walk, the katana's stance) it stays as believed. A crouch the hips read that nobody
  pressed (no press, no B) is never stood up and never put back.
- **The game's stand-ups are respected:** a stand-up within 1 s of a button (a jump, a sprint,
  an attack) is the player's choice: the toggle is cleared. A stand-up with no button is put back
  once (`keep 1`). The player's own B that crouches the samurai becomes the toggle.
- **Never pressed** in a fight (the game's flag, or an enemy attacked lately), with the katana
  drawn (the game's button is the dodge then), riding or in a scene: the tap is refused and
  logged, and the toggle is forgotten. In a game move, a finisher or the air it waits.
- **A press that does not take** (the hips plainly the other way 2 s later) is pressed again, at
  most three times until something new is asked.
- **At a run** (`Crouch.h Presser`, `run_crouch 1`): the move stick is let go until the samurai
  slows to 150 cm/s (0.2 to 0.7 s), then the crouch is pressed. A stand-up asked meanwhile
  cancels both.

The log: `crouch: the player CROUCHES (...)`, `crouch: the tap: crouch (want CROUCHED: ...)`,
`crouch: PRESS to crouch (try 1, ...)`, `crouch: the game's toggle pressed: crouch ON (...)`,
`crouch: the press took`, `crouch: the tap is refused: the katana is drawn (...)`, `crouch: the
hips read CROUCHED|standing (...)`, and every 10 s `crouch: want ...; the game's crouch believed
...; blocked by ...`.

**The fix of 16:20 (the owner: "crouch broke").** Two faults in the first build:

- A crouch press that did not take (16:17:54.672, the hips stayed at 98 cm) was still believed
  for 2 s, so the next tap pressed "stand up" and crouched the samurai; that press was "seen to
  take" 0.03 s later because the hips were already standing. Now the hips win over a press once
  it is 0.7 s old: a press counts as taken only when the plain reading moves to it; a plain
  reading the other way after 0.7 s means it did not take, and the belief follows the hips before
  anything else is pressed (a crouch is tried again, at most three times). No press is made
  while another is younger than 0.7 s and unseen. With nothing known, the hips are looked at for
  0.3 s first. The log now says what each press is for ("the game's toggle pressed, to crouch").
- The head over the floor read 117 to 123 cm standing for a 166 cm eye (calibration.ini), so a
  crouch was 24 cm. Now the crouch's size is always from calibration.ini (0.8: 33 cm), the
  standing height is calibration.ini's when the floor's reading agrees within 15 cm, else the
  head's own top (a floor off by a constant still gives the right drop); a recenter learns it
  again. The source is logged: `crouch: the player's standing height from ...`.

**Finding the game's crouch (the probe).** Each change of the walk/run skill's movement set, the
hero skill's movement-set key (`+0x670`) or its controller mode (`+0x658`) is logged as `crouch
probe: the movement set ... (key ...), controller mode ..., speeds .../.../... cm/s` with the
belief and the hips. The crouch is expected to choose its own movement set (the crouch-walk's
slower clips) [to be seen live]; once a headset session shows one that comes and goes only with
the crouch, the decision reads it instead of the hips.

For the sneaking rebuild: `Crouch.h Decision` has `want()` (crouched wanted), `belief()` (the
game's crouch as believed) and `block()`; `sneak::CrouchRead()` gives the belief to any thread.

## What bout 174 says

The game's crouch is a toggle on B (Circle) out of a fight; in a fight B is the dodge. The mod
reads the crouch from his hips in the game's own pose (before the mod's): about 95 cm over his
root standing or walking, 68 to 71 in the crouch, 24 to 34 in a roll.

- **The game's crouch did hold.** In the stealth parts (22:36 to 22:46, 22:54) his hips stayed
  at 69 to 71 cm for tens of seconds at a time; the only times they went over 85 were loads
  after being spotted (22:44:33, 22:54:02) and a scripted scene (22:54:56). No B, LB, X or Y
  reached the game in 22:36 to 22:46, so neither the mod's buttons (its LB holds for blocks, its
  X for attacks, the thatch hop's A or B) nor the VR menu's B block stood him up there.
  Confidence: medium-high (from the log; the recording was not gone through frame by frame).
- **The mod misread it (a mod bug, fixed).** The line between standing and the crouch was
  70 cm, right where the crouch sits, so the eye anchor saw the crouch start and end several
  times a second (`anchor: the game's crouch STARTS ... ends (hips 70 cm up)`, 300 lines), and
  learnt his "standing" head from crouched frames (131 to 137 cm instead of about 160). The view
  followed that: the crouch looked and felt like it came and went. The line is now 82 cm
  (`NativePosture.h kHipsTall`), and the keeper reads the crouch with a gap (crouched at or
  under 80, standing over 86, for 0.15 s; since bout 237: 75 for 0.45 s). Confidence: high.
- **Blind sneaking (the likely main cause).** The eyes had the world without the game's UI
  (docs/FLOATING-UI.md), so the enemies' awareness meters (the white, then yellow, then red mark
  over a head that is noticing Jin) were never shown: the player could not see an enemy
  noticing him until it was too late, which plays exactly like "detected as if not crouching".
  Fixed with the prompts in the world (FLOATING-UI.md, "Prompts in the world"): out of a fight
  the eyes have the game's UI again. Confidence: medium (the recording would show the meters).
- **A real crouch did nothing for the game.** Crouching in the room only lowered Jin's body
  (docs/CONTROLS.md said "looks only"); a VR player ducks behind cover by instinct and is then
  standing for the game. Now it crouches him (below).

## The keeper (on by default)

- **The player's own crouch crouches Jin.** The player's head 25 cm down (the legs' drop, the
  tanto's "crouched") for 0.3 s while Jin stands: one B. Standing up again for 0.3 s: one more B,
  only if it was the keeper that crouched him (a crouch of the player's own B stays).
- **A crouch that ends with no button is put back.** If his crouch ends and no button that
  may stand him up (A, B, X, Y, LB, RB, L3, LT, RT, the player's or the mod's) was down in the
  0.8 s before, one B 0.25 s later. Nothing the player asked for stood him up. Only a crouch
  that a B began (read within 1 s of a B, the player's or the keeper's, or of a tap of the right
  stick click, which toggles the game's crouch through its own pad object and counts as that B:
  input::ToggleCrouch): bout 218 (2026-12-06,
  the owner: "I was trying to walk and it looked like Jin started dodging or crouching and
  sliding") had seven such B presses at a run, six of them after a sprint's dip of his hips
  (73 to 80 cm after L3), a landing or his getting up, none of which is the game's crouch.
- **Never** in a fight (the game's fight flag: B is the dodge there), off his feet (riding, in
  the air, in a finisher, the mod without control), in a scripted shot or for 2 s after one, or
  within 0.8 s of a button. At most one B a second; after 3 presses that did not crouch him it
  waits for a crouch that holds 10 s, or the player standing up for 2 s.
- **The player's B wins:** if the player stands Jin up with B while still crouched in the room,
  the keeper leaves him standing until the player stands up for real.

The log: `sneak: keep=1 body=1 body_drop=25 cm notice=0.50 ...` when `sneak.txt` is read,
`sneak: the game's crouch ON (hips 70 cm up; ...)` and `off` at each change, and `sneak: B
pressed: the player crouches: Jin crouches too (...)`, `... the player stands up: Jin stands
too`, `... his crouch ended with no button: put back`.

## sneak.txt

`name number` lines (`=` or `:` allowed, `#` starts a comment), read again when saved; without
the file, the defaults:

| Name | Default | What |
|---|---|---|
| `keep` | 1 | Put back a crouch that ended with no button (0: off) |
| `body` | 1 | The player's own crouch crouches Jin (0: off, "looks only" as before) |
| `body_drop` | 25 | cm the player's head is down for "crouched" (10 to 80) |
| `notice` | 0.3 | How fast the enemies' awareness of Jin fills while he is crouched (0.1 to 1; 1: the game's own) |
| `notice_stand` | 0.5 | The same, standing or walking |
| `notice_run` | 0.8 | The same, at a run or a sprint (330 cm/s and over) |
| `run_crouch` | 1 | A crouch tap at a run ends the run first (0: the tap crouches at once, as before) |
| `body_ratio` | 0.8 | The player's own crouch: the head at or under this share of their standing eye height (0.5 to 0.95; 0: `body_drop` alone) |

## Stealth tuning (2026-12-11)

The owner: "We need the crouch button to work and to actually be able to physically crouch. And
to be able to sneak around. Right now the enemies, they basically auto-detect you."

What the log of 2026-12-11 (12:19 and 13:08 sessions) showed, and what changed:

- **The crouch read failed at a walk or a run.** 12:27:05-12:27:13: five right stick taps, each
  pressed after the run's stop at 229 to 238 cm/s; each time his hips went to 76 and then 82
  while he ran on at 318 to 427 cm/s. The read needed 75 or under for 0.45 s, so it stayed
  "standing" or "not known" (`R3 tap toggles crouch ON/off (not known which)`), and the next
  tap toggled the wrong way. His hips at a run (82 to 85) and in the crouch-walk (about 82,
  12:22:45-49 at 160 to 250 cm/s) are both between the lines: his own speed now tells them
  apart (`Sneak.h ReadHips`): 330 cm/s and over is never the crouch (a sprint's dip to 73 is
  not one either), between the lines at 40 to 280 cm/s is the crouch-walk. The read is then
  firm at a run and in the crouch-walk, so the toggle knows which way it goes, the keeper can
  stand Jin up from a crouch-walk, and the noticing is scaled while he crouch-walks.
- **The crouch press at a run.** The stop before the press now waits for 150 cm/s (it was 240;
  the crouch that held, 12:22:44.9, was pressed at 87 cm/s), at least 0.2 s and at most 0.7 s;
  a press that never held while he ran on again is pressed once more after a 1.4 s stop.
- **The player's own crouch** is by height: the head at or under `body_ratio` (0.8) of the
  player's standing eye height (learnt over the floor while the head is up; `body_drop` cm when
  not known). At a run it goes the right stick tap's way (the run ended first). Rules with the
  tap: a physical crouch crouches a standing Jin; standing up stands him only if the body
  crouched him; a tap while the player is down wins until they stand up; a tap's crouch stays
  when the player stands up.
- **The mod alerted enemies on quiet kills.** The rescue (more_attackers.txt) sent the nearest
  three in to attack on every assassination, backstab and Kage-Kubi cut (13:09:51.8: "Jin's
  backstab of 4E8B88FD000: 2 enemies sent in"), and counted a Kage-Kubi cut as a kill in the
  open, which raised the alarm of their encounters. Now a quiet kill nobody near is aware of
  sends nobody and alarms nobody (`Rescue.h SendsRescuers`). The challenge's call (a deliberate
  alert) and the fortress counter-attack still alarm, by design.
- **The game's own perception, tuned down.** Every fill of an onlooker's meter for Jin is
  scaled: `notice` crouched, `notice_stand` standing, `notice_run` at a run. Each meter of Jin's
  crossing half or full is logged: `sneak: SPOTTED by <who> at <m> m (crouched|standing|running,
  <cm/s>): his meter 0.97 -> 1.00, filling 0.150/s (the game's 0.500/s x0.30)`.
- **The game's own stealth, read from its code [static]:** the sight rate `+0x94EAE0` multiplies
  by curves of Jin's stats 0x35 and 0xC3 (`+0x8EB220`), caps with status 0x9D (`+0x8E87A0`), and
  multiplies by tuning `[+0x35034A0] + 0x2F0` when `+0x8E8C80(Jin)` is true (his hero skill,
  class 0x21E: `+0x8ED760` gives 1 or 2, or his controller mode `+0x658` is marked in the
  table `+0x1214E20`). Which of these is the crouch or tall grass is not known live yet: the
  mod's scale sits after all of them, so the game's own bonuses stay.

Needs a live check: the crouch-walk hips (about 82) and its speed under 280 cm/s; that a press
at 150 cm/s holds; the `SPOTTED` lines (the meter at `+0xA8`, the onlooker at the awareness
object's `+0x8`).

## The crouch at a run (bout 230, 2026-12-08)

The owner tapped the crouch (the right stick click) at full stick, running at 436 to 464 cm/s
(the game's run, L3). Each time the game took the press, announced a move of Jin's own 5 to 12
ms later (`incoming: JIN ... announces an attack, kind 0`), dipped his hips to 72 cm for 0.28 s
and ran on at the same speed. No B from the keeper, no other button. At a walk the same press
is the crouch and it holds. So at a run the game turns the crouch press into a quick dip of the
run: the run, kept while the stick stays out, wins.

Now (`Sneak.h RunCrouch`, `HeadTracking.cpp`): a crouch-ON tap while Jin moves at 330 cm/s or
more (`roommove::JinSpeed`, the game's own step) lets go of the move stick the mod sends to the
game until he slows to 240 cm/s (at least 0.10 s, at most 0.40 s), then presses the crouch; the
stick comes back and the game crouch-walks him. For 1.2 s it watches the crouch: it holds, or the
game stands him up again while he is fast (one more try with a 0.8 s stop), or no crouch is read.
A second tap while it waits cancels it. Taps at a walk, taps that stand him up, and
`run_crouch 0` press at once as before.

The log: `crouch: at a run: the stick let go to end the run first (452 cm/s, the stick 1.00, the
crouch read 0)`, `crouch: the run ended: the crouch pressed after 180 ms with the stick let go
(230 cm/s now)`, then `crouch: the crouch HELD (1.20 s after the press, 210 cm/s, ...)`, or
`crouch: the game stood him up again while he was fast: ...`, `... on the second try too: left as
it is`, `crouch: no crouch read after the press`, `crouch: the crouch ended at a walk (a button,
or the game)`.

## "Crouch is still broken" (bout 237, 2026-12-08)

- **The R3 press reached the game.** 16:34:24.5 to 27.6, five taps standing still: each put the
  crouch bit (B) in the game's pad object, and 10 ms later the game asked Jin's katana abilities
  with reason 117 (the dodge's reason, `Mushin.h kDiveReasonDodge`), exactly as after the
  keeper's own B presses at 21.6, 23.5 and 29.6, which did not crouch him either. So the press
  path is not the fault: the game took B into its dodge branch and nothing came of it. Why it
  did so out of a fight (fight flag 0) is not known yet. The tap now reads the crouch first and,
  if a crouch-ON press left his hips standing (over 86) for the whole 1.2 s watch, presses once
  more as the keeper's longer B (`crouch: no crouch and his hips stayed standing: once more`).
- **The crouch read was wrong.** The drawn katana's stance holds his hips at 76 to 80 with no B
  (12:55:06 "crouch ON (hips 79)" as the katana came out), and B's quick dip (75, 68, 83 in 0.25 to
  0.4 s) read as the crouch too. The line is now 75 cm and a crouch must last 0.45 s
  (`kCrouchIn`, `kSettleIn`); standing is still read at 86 after 0.15 s.
- **The pop back up.** The keeper's "the player stands up" B (16:34:12.49) was pressed on a read
  of hips 85, between the lines, from the dip above: it dipped him again. The keeper now presses
  only on a plain read (`CrouchSense::firm`: crouched at or under 75, standing over 86), and the
  stand-up waits 0.6 s of the player's head up (`kBodyUpHold`). The R3 toggle says "ON/off (not
  known which)" between the lines.

## The enemies' noticing (on by default: half while crouched)

The owner asked for the enemies' detection to be slower while Jin is crouched (`notice`, half).
Code: `src/game/SneakNotice.cpp`, the math `Sneak.h NoticeRate`; the RE is in
`docs/RE-NOTES.md`, "Enemy awareness: the meter's fill".

- **What it scales.** Each enemy keeps an awareness meter of each target (0 to 1, at
  `[record + 0xA8]`), filled each update by `rate * dt`, where the rate is the larger of his
  sight's (`+0x94EAE0`) and his other sense's (`+0x94F0D0`, likely hearing). Two mid hooks
  (`+0x9541DA`, `+0x959461`) multiply that rate by `notice` when the target is Jin and the crouch
  keeper reads him crouched (its read of his hips, `CrouchSense`, no older than 0.5 s). With the
  default 0.5 a meter takes twice as long to fill. The game's own stealthy multiplier still
  applies on top. Standing, riding, other targets (allies, animals) and the meter's decay are
  untouched. In registers only: no memory writes.
- **Checked against the bytes.** Each hook is made only if 69 bytes of the game's code around
  it are as expected; otherwise the log says so and `notice` changes nothing.
- **Confidence.** High that this is a meter filled by rate times dt for one target; medium
  that it is the meter the player sees over a head (static only, not seen live). The first
  candidate, `+0x9560D0` (where the game's STEALTHY, SWIMMING and MOUNTED multipliers are
  applied), turned out to scale how far an enemy can perceive, not how fast he notices: it is
  left alone.
- **The log.** `sneak: notice hooks at +0x9541DA and +0x959461 (...): 2 of 2 installed` at the
  start, and while it scales, at most once a second: `sneak: notice 0.50: an enemy's awareness
  of crouched Jin fills at 0.400/s, not 0.800/s (N scaled so far)`.

### The challenge's spotting (2026-12-09, bout 265 hotfix)

The same hook works the other way at a challenge's start (docs/CHALLENGE.md): for 8 s
(`sneak::ForceNoticeUntil`), every awareness meter filling for Jin fills at least at 4 a second
(`kForceRate`: full in 0.25 s), so the game's own AI spots him and comes. It is every enemy whose
meter is filling, not only the challenge's (a TODO after 0.2). Built, not confirmed in the headset.

## To check in the headset

- Run at full stick (L3), tap the right stick click: Jin slows to a crouch-walk and stays
  crouched while the stick stays forward; `crouch: the crouch HELD`.

- Press B out of a fight: Jin crouches and stays crouched while walking; the log has one
  `sneak: the game's crouch ON`, not dozens of anchor lines.
- Crouch for real for half a second: Jin crouches (`sneak: B pressed: the player crouches`);
  stand up: he stands. Lean down to look at something for a moment: nothing.
- Press B while crouched for real: Jin stands and stays standing until you stand up.
- In a fight, B is still only the dodge: no `sneak: B pressed` lines while the census shows
  attackers.
- Sneak up on an unaware enemy: his awareness meter shows over his head (the prompts in the
  world), and the assassination prompt shows.
- Crouch in sight of an unaware enemy at the same distance as before: his meter should take
  about twice as long to fill (`notice 0.5`), and the log has `sneak: notice 0.50: an enemy's
  awareness of crouched Jin fills at ...` about once a second while one is watching. Stand up
  in the same spot: it fills at the game's speed and those lines stop. `notice 1` in sneak.txt
  gives the game's own back for a side-by-side.
- The start of the log has `sneak: notice hooks at +0x9541DA and +0x959461 (...): 2 of 2
  installed`. If it says 0 of 2, the game's code differs and nothing is scaled.
- Swim and climb while crouched: no stray B (watch for `sneak: B pressed` in water; the keeper
  has no swimming check yet).
