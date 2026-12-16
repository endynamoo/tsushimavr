# Combat and game design (VR-first)

This is not "Ghost of Tsushima with a VR camera". The premise is that **you are the
swordsman**: your hands hold the blade, your feet hold the ground, and the fight is
decided by where the steel is. The original game supplies the world, the story, the
enemies and the animation language; we supply the body, the contact model, and a
redesigned set of styles that make sense when the player is standing in the fight.

Numbers below are **starting points for playtesting**, not final values.

## 1. Design pillars

1. **The blade is the interface.** No attack button. Every cut is a motion; every
   defence is a position. If the game can be won by mashing a trigger, the design failed.
2. **Readable lethality.** Enemies telegraph like fencers, not like hit-stun sponges.
   In first person, an attack you cannot read is not difficulty — it is unfairness.
3. **Body honesty.** Reach, stance, height and footing matter. No teleport-dodges, no
   magnetised parries, no attacks that rotate the character 180° for you.
4. **The world reacts physically.** Sparks, blade bind, hitstop, haptics, recoil.
   Feedback is the reward loop.
5. **Comfort is a feature, not a mode.** Every physical mechanic has a seated/short-arm
   variant that preserves the decision, not the sweat.

## 2. The physical model

### 2.1 Tracing

- Controllers sampled at 120 Hz; weapon transform derived from the grip pose and the
  weapon's local offset (hilt in the hand, not the controller centre).
- Katana represented as a swept capsule: segment hilt→tip, radius 2.5 cm, plus a
  thinner "edge" test for parry alignment.
- Sweep substeps: at 120 Hz, subdivide each frame's motion so a fast cut cannot tunnel
  through a guard. Max 8 substeps per frame.
- Enemy weapons: segment(s) from skeleton bone transforms, updated at the game's
  animation rate; interpolate between animation frames for the physics test.

### 2.2 Swing classification

| Input pattern | Class | Game attack |
|---|---|---|
| Horizontal arc, wrist leads, tip travels > 1.2 m | **Cut (horizontal)** | light slash, wide |
| Diagonal down/up, shoulder drives | **Cut (diagonal)** | light/heavy diagonal |
| Overhead, both hands, high windup | **Overhead** | heavy overhead (guard break) |
| Forward thrust, low arc, high linear speed | **Thrust** | pierce (armour/shield) |
| Short, fast, low-amplitude | **Flick** | ignored below threshold (anti-wiggle) |
| Grip + pull toward body | **Draw/sheath** | equip/unequip |

Thresholds (initial): swing registered when tip speed > 2.5 m/s and arc length > 0.4 m;
thrust when forward speed > 1.8 m/s with arc < 0.2 m; cooldown 180 ms per attack; one
intent per swing edge.

### 2.3 Contact and arbitration

Contact is evaluated every physics tick between our blade capsule and enemy weapon
capsules (and optionally enemy body capsules for hit confirmation).

| Situation | Rule | Outcome |
|---|---|---|
| Blade meets incoming blade, low relative speed, angle < 60° | **Block** | stamina −15, spark, haptic "thud", push-back 10 cm |
| Blade meets incoming blade with opposing motion, angle < 35°, inside window | **Parry** | window 120 ms (Stone 160), enemy stagger, riposte opening, haptic "ring" |
| Blade strikes the incoming blade off-line (lateral impulse) | **Intercept** | enemy blade deflected aside, 300 ms riposte window, heavy spark |
| Blade meets nothing; enemy blade reaches body | **Hit** | game damage plays; no veto |
| Blade behind the body / angle > 100° | **No guard** | cannot block; the guard volume does not extend behind |
| Two-hand grip released during a heavy | **Weak guard** | block costs ×1.5, no parry |

Hitstop: 40 ms clash, 70 ms perfect parry, 25 ms normal hit; time-scale dip rather than
a hard freeze feels better in VR.

### 2.4 Stamina / resolve

- Guard has a stamina pool (reuse the game's resolve where possible).
- Block: −15; perfect parry: +20; intercept: +10; guard break at 0 → stagger 900 ms.
- Regeneration: 8/s after 1.2 s without contact; Stone +25 % regen.
- Heavy attacks drain 25 on block; a guard break is the punish window.

### 2.5 Dodge

- **Physical dodge**: a real step/lean of > 25 cm within 250 ms, tracked from the HMD
  or feet; grants 300 ms i-frames and a short slow-mo (optional).
- **Stick dodge**: allowed for seated play; 200 ms i-frames (shorter).
- Direction matters: dodging *into* the arc is punished; dodging away from the blade
  line is rewarded with a counter window.
- No auto-rotation: the player's body faces where it faces.

### 2.6 The combat arbiter (as built, 2026-12-03)

Bouts 91 and 92 showed the swing systems acting on the same VR swing each on their own: 23
swings became fake attacks, 9 paired reactions started, and 6 of them held Jin's body for 1.0
to 2.3 s each (9 s of a 2-minute fight); each swing into the guard started the pair again, and
the bow came out while a pair held him. The owner chose **"short pull, then me"**: the game
plays the hit and the bounce, then the player's arms come straight back. One place now decides
(`src/game/CombatArbiter.h`, pure and tested in `combat_arbiter_selftest`;
`CombatArbiter.cpp` ties it to `RealHit.cpp`, `FakeAttack.cpp` and `CameraProbe.cpp`).

**1. What is in the hands gates combat.** A swing makes enemies react only when the katana is
drawn and held in the right hand, no bow is out (on joint 639) or held (the left trigger or
grip), the right hand holds no torso gadget, and Jin is alive; and only when Jin's body is the
player's (in the game's move or a pair's hold the blade moves with the game's animation, and
its "swings" are not his). Gated: the captured and solo reactions (`pair_react.txt`,
`react_solo.txt`), the warning and the aim (`aim_target.txt`), the evade (`enemy_dodge.txt`),
the browse (`react_browse.txt`), the fake attack (`fake_attack.txt`), its pair
(`fake_guard.txt`) and its events at the end (`fake_events.txt`). Real hits, blocks and their
damage keep their own rules. With the blade out of the hand, a running fake attack winds down.

**2. Telling, then the deflect at contact** (bout 93: the fake attack went out at the swing's
start, the wind-up crossing the start speed; with his guard window open the game chose 9
Blocked and our pair started then, so the deflect pulled Jin exactly while the player swung
forward, and the cut still landed for damage; 38 fake attacks, 10 of 37 gaps under 0.5 s, 20
pairs, 16 handovers for 15.8 s, 9 hits):

- Enemies are **told** of a swing once, at the first moment its tip comes toward a living foe
  in reach and in the cone where the player looks, at `kApproachSpeed` = 150 cm/s or more
  toward his chest (110 cm above his feet), not at the swing's start; and not within
  `kAnnounceGapMs` = 400 ms of the last swing told, unless that one met somebody. Telling is
  only the warning: the reactions and evade, the aim, and the fake attack's ring entries with
  no outcome, its impact predicted from the approach (0.15 to 0.4 s). No plan, no outcome, no
  pair.
- The **deflect starts at contact**: when the blade meets a foe whose guard window is open
  (or was, within 300 ms), from in front, in a swing that would count as a hit, and the
  arbiter allows a pair, the game's evaluator plans Jin's attack at him (Blocked, his guard
  window being open) and his paired deflect starts there (`fakeattack::DeflectAtContact`).
  That contact is then **his block**: no damage, the sparks and recoil of a weapon guard, as
  with `guard_window_block.txt`. So the animation and the result agree. The same when his own
  weapon or shield stops the blade while his window is open (that was a block already; now
  his deflect plays with it). Without a deflect (the cooldown, no plan), the contact is as
  before.

**3. Who drives Jin's body** (`Owner`):

| Owner | When | Body |
|---|---|---|
| Player | otherwise | the player's arms and body |
| GameMove | the game's own move runs (`realhit::Finishing`: finishers, executions, X moves) | the game's, eased as before (let-go 0.25 s, take-back 0.9 s) |
| Pair | a pair of ours holds Jin (the foe's pair state is not -1, his partner is Jin) and its outcome is 9 Blocked or 10 Reversed | the game's, let go in 0.15 s (`kPairLetGoTime`) |

- **Limit:** a pair has his body for at most `kPairHoldMs` = 800 ms from its start; then the
  mod ends it (`SetPairState(his comp, -1)`, as the old 1.5 s clean-up did), even if the
  game's pair would go on, and the arms glide back (0.9 s).
- **Break-out:** the player's own new swing during the hold ends the pair at once, and his
  arms come back in 0.2 s (`kBreakOutTakeBackTime`) so that swing is his. During a hold the
  blade is the game's, so its hit and bounce would look like a swing to `RealHit`; the
  break-out applies `Swing.h`'s start and end to the player's tracked right hand in the room
  instead: a stroke starts at 200 cm/s and ends below 100 cm/s or when it turns back
  (`kHandStart`, `kHandEnd`). A stroke in the first 250 ms (`kBreakOutGraceMs`) is still the
  swing that met the guard.
- **Cooldown:** after a pair of ours stops holding Jin (its limit, a break-out, or the game),
  no new pair starts for `kPairCooldownMs` = 1000 ms, nor while the game has his body, so
  swings into a guard cannot chain holds. The fake attack itself still runs (its ring entries,
  its events); only the pair is refused.
- Any other pair of ours (not 9 or 10) ends by the same rules, but the body stays the player's.

**4. One line for each swing**, when it is over (after a pair's hold has ended, at most 3 s):

```
combat: swing 12: sword, told +120 ms, foes 1, outcome 9 Blocked, pair started, body pair 800 ms (limit), hits 0
combat: swing 13: sword, told +60 ms, foes 1, outcome 0 Damage, pair none, body player, hits 1
combat: swing 14: sword, told no (no approach), foes 0, outcome none, pair none, body player, hits 0
combat: swing 15: shut (the bow is out), told no, foes 0, outcome none, pair not allowed, body player, hits 0
```

`told` is when enemies were told, from the swing's start (`no (no approach)`: a wind-up;
`no (debounced)`: too soon after the last). The outcome is the pair's when one started (the
game's own decision), else what the blade met first. With them: `combat: swing N told: its tip
comes toward ...`, `fake attack: deflect: the blade met ... in his open guard: ...`, `combat:
body: a pair of ours (...) holds Jin ...` and `combat: body: the pair of ... let go of Jin after
N ms (limit | broken out | the game ended it) ...`.

**5. The body trace** ("track my position to the VRIK body"): while the game has his body and
for 0.5 s after, 10 times a second, `body: owner <pair|move|player> game share S, head gap H
cm, left hand gap L cm, right hand gap R cm (right hand V cm/s)`: the distance from the
player's view and wrists (from the controllers, as the arms are posed) to Jin's drawn head and
wrists (joints 18, 513, 561), in his model space (the same distances as in the world). The head
gap includes the eye's offset from his head joint: compare with the `owner player` lines after
a hold. On always for 150 lines a run; `combat_trace.txt` lifts the limit (a diagnostic, off
in the launcher; the uninstall script removes it).

**6. The game's steps in a hold are the game's** (bouts 95 and 96: "I can feel the magnetism
fighting with my movement, we should surrender it to the animation more"). The hook that moves
Jin (`RoomMove.cpp`) adds two moves of the mod's to the game's step: the combat pace
(`combat_pace.txt`, up to 3 times the game's slow combat walk with the stick) and room scale.
When the game took his body the pace's `free` went false, but its stretch only eased out over
0.15 s, so it stayed above 1.05 for about half a second: in all 9 seconds of bouts 95 and 96
with a hand-over, 281 more steps were stretched than the player walked him in, by up to 3
times, with the stick held at 0.9 to 1.0, so the pair's alignment and bounce were made up to
three times as long. Now (`CombatPace.h` `Pace`, `PairPause`):

- not free, the step is the game's at once; the stretch eases in again from 1 once he is free;
- a pair moves him while the arbiter follows one (a pair of ours, or the game's own block or
  parry: `roommove::SetHeld`) or while he is in any pair of the game's himself (his melee
  component's pair state `+0x10B0` is not -1: his block, a hit that staggers him, a paired
  move); then neither the pace nor room scale adds to the game's step, and room scale catches
  up after. A pair state still set after `kMostPairPause` = 3 s is taken as stale.
- Logs: `pace: a pair moves Jin (...): no pace and no room scale until it lets go`, `pace: the
  pair let go of Jin after N ms`, the per-second `pace:` line ends with `a pair moved him in N`,
  and `room: ... WAITING (a pair moves him)`.

**7. Evades** (`enemy_dodge.txt`): bouts 95 to 98 asked 69 times and none played. The node's
list of reactions was empty every time: the game's reaction update (`+0xA87C00`) returns at once
then, and `+0xA88A80` fills that list only with an evade set the node's data has for his class
and stance. A request is now tried again in each update of his node for 300 ms, and its line
says why it did not play and whether an evade set was chosen:
`dodge: X did not evade in 300 ms (N update(s) of his node): his node had no reactions at all
(its list was empty); 0 reaction(s), 0 rule(s) of type 1, 0 direction(s) tried; evade set none`.

### 2.7 Keeping up in a big fight (bout 133, 2026-12-04)

The intro's beach fight (the first fight of a new game: many samurai beside Jin against the
Mongols). The owner: hits dropping, mangled animations, "confused about when I'm guarding", a
two-handed guard animation with one hand on the sword, the fighting "kind of sticky". Fifteen
L3 marks (6 to 20, 11:06:12 to 11:09:01).

**The system was not short of time.** Every swing image casts the same 50 rays through the
game's own physics, whatever the number of enemies (the rays meet whoever is there; nothing
loops over the roster), at 47 to 686 us an image (most under 350); the frame stayed at 71 to
72 fps (60 at worst). The census (debug only, its own thread, 10 times a second) had 1 to 7
enemies near Jin through the fight, up to 5 within 4 m, 12 while they ran in. Nothing in the
hit path is capped or rate-limited by the enemy count. What failed was logic, and a few small
tables:

| What | Found in bout 133 | Now |
|---|---|---|
| Killing swings dropped | 8 swings would kill: 3 finishers landed, 4 were taken for "X started nothing" and handed back, 1 did not land. In all 4, Jin's action changed 7 to 12 ms after X, before the first camera update past X, which then read X's own action as the one before it. The hit made instead did nothing (the game's X was running). | The action X must change is the last one read before X (`GameMove.h`, test `native_climb_selftest` "let go: X's action ...") |
| The guard on by itself | 69 LB presses, 66 before their attack's hit window, 2 of those windows ever opened; 21 from over 3 m (enemies running up with blades out, the player's own swing at a held blade, a samurai's swing at a Mongol beside Jin). Each held LB 1.6 s: down for up to 7.7 s at a time. | A block's LB waits for the attack's window (`BladeBlock.h MayPressBeforeWindow`); parries and a pole's thrust do not; a late LB is still met by the blade itself. The two real early ones opened 150 to 390 ms after their press, still in time. `parry: N block(s) waited for the attack's hit window` every 5 s |
| Own cuts kept off by that guard | Mark 15: a 4,779 cm/s cut "not meant: 156 ms after a guard for his own attack", the guard being the mod's early press from the player's own swing at his blade | Goes with the early presses |
| Allies hit and guarded against | 4 real hits went into two samurai (60 health, none taken), and 18 presses were for their swings | The side that attacks Jin is learned from the attacks on him (`Sides.h`): once 2 different attackers of one side came and none of the other, the other side is Jin's; the blade passes allies by (`real hit: none, an ally`), their windows are not followed, and they are never foes |
| Two-handed guard with one hand | 26 holds of the game's own block or parry pair (9 Blocked, 10 Reversed): its animation had both arms ("game share 1.00", left hand 48 to 69 cm from the player's) | `NativeArms.h LeftArmKeep`: in a pair the left arm stays the player's unless the left hand held the hilt as the game took the body; the right arm and the sword stay the game's; finishers unchanged. `arms: a pair has his body: the left arm stays the player's (one hand on the sword)` |
| Lost window events | 16 slots for every fighter's window, allies' too | 64; the weapon's own window byte is read too |
| Foes for the aim and the tell | Only enemies Jin had hit or been hit by, 8 | An attack on Jin or an enemy's window beside him makes a foe; 16 |
| "went from X to X health" | 18 of 40 lines: 4 the finisher race and 3 more hits into the X it left running, 2 a samurai, 5 while the game's finisher was still on (2 landed just after), 4 a downed enemy | Says "(the game's move is still on)"; a hit made after a handed-back X is followed from then |

Per mark: 6 (between waves, no enemy near), 7 (no blade in the hand), 8, 11, 14 and 16 (the
nearest enemy 2.5 to 11 m away) and 18 to 20 (the fight over: a downed enemy, "no health",
whose end of suffering the game did not offer) were not dropped hits. 9: the swing hit just
after the mark. 10: the blade within 89 cm, but the game's block pair had his arms and the
blade (an in-window LB). 12 and 19: the blade met the dead first. 13: refused 216 ms after a
block the blade met itself (the guard's own motion, by design), then a poke. 15: the early-LB
refusal above, then six flicks.

**Headset test, the beach fight** (a new game, `real_hits.txt`, `physical_blocks.txt`,
`game_parry.txt`, `miss_mark.txt`, `enemy_census.txt` on; record it):

1. Fight the beach with the sword in the right hand only. Hold still in the crowd for a few
   seconds: Jin must not raise his guard by himself; `parry: N block(s) waited` lines, and
   few `parry: LB for an attack` lines (each should be followed by `the game's hit window
   opened`).
2. Let an enemy attack while holding the blade across: blocked (by the game's LB once his
   window opens, or `block: no LB in time, so the mod meets it`). In the game's block, the
   left hand stays where the controller is (`arms: ... the left arm stays the player's`).
3. Hold the hilt with both hands and block again: the game's two-handed block, both arms
   its own (`... both arms are the game's`).
4. Swing hard at an enemy right after a block: it lands (no `not meant ... after a guard`
   unless it was within 250 ms of a parry).
5. Finish enemies with a killing swing, also while guarding: `finisher: the game's finisher
   landed`, no `X started nothing` right after `input: X pressed`.
6. Swing through a samurai beside Jin: after a few enemy attacks on Jin, `real hit: the
   enemies are side N` and then `real hit: none, an ally`; no LB for samurai.
7. L3 at anything that feels dropped. Pass: no mark with "not meant ... after a guard" for
   a guard nobody attacked with, and no finisher handed back with its action changed.

### 2.8 The guard is only the sword's pose (owner, 2026-12-04)

The owner's decision: the guard is only the physical one, the sword held up to block. No
grip or button guards. What that changed, and what stays:

| LB path | Before | Now |
|---|---|---|
| The player's left grip as the game's LB (`HeadTracking.cpp` reads the grip into the pad's LB) | Reached the game with the sword drawn whenever the left hand was not on or near the hilt and `game_parry.txt` was off, or always with `physical_blocks.txt` off: a guard by grip | **Removed.** `SwordButtons.h` keeps the player's LB from the game whenever the mod knows the sword, drawn or put away (it already did when put away, so the grip could not draw). With the sword state unknown (the sword feature off, or no pose for 200 ms) the pad is passed as it is, as before, so the game's menus keep LB |
| The mod's LB for an attack the blade meets (`BlockHit.cpp Press`, `game_parry.txt`) | The blade's crossing with the attack (`Recent::Closing`, `ClassifySwing`, `Against`), a block waiting for the window (2.7) | **Kept.** This is the physical block: the game blocks or parries only when LB goes down, so the mod presses it (the virtual pad, `ViGEmGamepad.cpp HoldLeftShoulder`) when, and only when, the blade is set across an attack. Without `game_parry.txt` the mod meets the attack itself, with no LB |
| The mod's LB for an arrow (`ArrowDeflect.cpp`) | The blade swatting at, or held across, the arrow's path | **Kept**, for the same reason: the blade's pose and motion decide it |
| The mod's LB to draw (`SwordButtons.h` draw, `HorseSword.h`, `dismount_draw.txt`) | LB pressed for the hand's draw from the scabbard | **Kept**: a draw, not a guard; only with the sword put away |
| `LetGoOfLbThenPressAttack` (finisher from a guard, `GameMove.h`) | Lets go of LB | Kept: it only ever lets go |
| `NativeArms.h LeftArmKeep` (one-hand guard) | Keeps the left arm the player's in the game's guard pair | Kept: an arm pose, no LB press |

Tests: `block_selftest` "pose only: ..." (the left grip is no guard with the sword drawn, a
blade away from or along an attack makes no guard, the draw still presses LB), and
`native_draw_selftest` "grip: ... never LB".

**Headset test** (`physical_blocks.txt`, `game_parry.txt` on, recorded):

1. Draw the sword and squeeze the left grip, away from the hilt, near no enemy: no
   `input: LB pressed` in the log, Jin does not guard.
2. In a fight, hold the left grip without the blade up while an enemy attacks: no guard,
   Jin is hit.
3. Hold the blade across the attack (one hand, then two): `parry: LB for an attack` and the
   game's block; a fast swing into it: a parry.
4. Swat at an arrow: `parry: LB for an arrow` still.
5. Sheathe, then draw by hand (and on the horse, and dismounting): the draw still works.
6. Open the pause menu with the sword put away and drawn: note whether L1 tabs still work
   (with the sword known they did not before either, with `game_parry.txt` on).

### 2.9 Parries only (owner, 2026-12-11)

The owner, standing still with the sword up: "Like this, I don't take any damage, and I just
guard the whole time. Maybe disable guarding, and we just keep it to parries only, that you
can't guard." So, by default (`physical_blocks.txt`, `ParriesOnly.h`):

| What | Before | Now |
|---|---|---|
| A blade or held guard held still (or slow) in the attack's path, at the hit (`BlockHit.cpp Meets`) | A block: the mod met it, no damage | **No guard**: the hit lands, with the game's damage. Graded by the swing there (as with `game_parry.txt`), even without it. Log: `block: not a parry (blade N cm/s, still; ...): parries only, the hit lands` |
| The mod's LB for a block (`Press`, `PressArm`) | LB held for the game's block | **Never.** LB goes to the game only for a soft or a perfect parry. Log: `parry: no LB against X: not a parry (blade N cm/s, still ...)` |
| A forearm held still, or one whose hand holds something (`MeetArms`) | A block | **No guard**; `armguard: NOT met: ... not a parry (arm N cm/s, still): parries only, the hit lands` |
| A blade or forearm only held across a pole's thrust (`PoleParry.h` `still`, `Unarmed.h PoleArmGrade`) | A soft parry | **No guard**: a swing into the shaft at the soft speed is a soft parry, a flick into it a perfect one, as before |
| A swing into the attack at the soft-parry speed (`parry_swing.txt`), in the timing window | A soft parry | Kept |
| The perfect parry (blades meet within 25 cm, attack coming at Jin) | Perfect | Kept |
| The player's own LB (the left grip) | Kept from the game while the sword is known (2.8) | Kept so: no block can be held from the pad. Said once in the log (`block: parries only: ON ...`) |

Kept as they were: unblockable attacks need dodges, no guard while Jin is downed, Genjutsu's
death interception, arrow swats. The word `guard` (or `block`, `blocks`) in
`physical_blocks.txt` brings the plain blocks back. Tests: `block_selftest` "parries only: ...".

**Headset test:** stand still with the blade up against a swordsman: every hit lands (log
`not a parry`); swing into his attack: a soft parry, no damage; the tight perfect still works;
a forearm held still is hit, one swung into the attack parries; against a spear, a still blade
across the shaft is hit, a flick into it parries.

### 2.10 Magnetic blocks (owner, 2026-12-16)

The owner, in the headset: "The blocking should feel a little more connected and magnetic. Right
now it feels like I'm trying to block and sometimes I get a reaction, or a good block, or a hit,
when they should really come to collide and get that visual feedback that the force is pushing
your own hand. And the sparks."

The logs of that morning (08:37 to 09:48, the `block: an attack by` lines): 27 strikes reached
the mod's guard; 5 were parried (2 soft, 1 perfect, 2 more soft/perfect against a pole and a
sword at 52 to 60 cm apart), 21 hit Jin. Of the 21: 16 had the blade near the attack's path but
held or moved slowly (5.7 to 58.5 cm apart; 8 slow, 8 swung "not into the attack"), and parries
only let them through; 2 were out of reach (28.5 cm at 84 degrees, 69.9 cm); 3 came with no blade
in the hand. A parry could count 56 cm away while a still guard 5.7 cm away was hit, and nothing
showed the blades meet. `MagneticBlock.h` (words in `physical_blocks.txt`):

| What | Before | Now |
|---|---|---|
| The capture | none | The blade within `magnet_radius` (25 cm) of the attacking weapon (segment to segment), up to 1.4 times that for a guard held still, and no more than 55 degrees from square to the attack's way, while its attack is live (hit window open, or the game grading it on Jin) |
| The drawn blade (only what is shown) | where the hand is | Pulled to the contact over a few frames (`magnet_strength`, the share of the gap closed; eased in 35 ms, out 80 ms); never the controller. Log `magblock: pull:` |
| A guard held in the path, at the hit | No guard (parries only) | A **block** (`hold_blocks`): the mod meets it, `chip` % (4) of Jin's most health goes through (by the weapon's weight, never his last point). Log `block: a guard in its path: a BLOCK by the magnet` |
| Parries | By swing speed, timing and angle | Kept as they were |
| The push | recoil.txt's plan, 3 to 17 cm, back in 0.24 to 0.4 s | `push_cm` (8) for a sword's block, by weight and grade: 4 to 12 cm (a brute's heavier, a perfect parry the least), back in 0.15 s, the blade's turn at most 20 degrees; a haptic thud as strong as the push |
| Sparks | The mod's own contacts only | Every blade-on-blade contact, the game's guards too; bigger for parries, a second burst (a shower) for perfect ones |
| The log | | `magblock: contact N: a block by the blade ...: pulled N cm, pushed N cm, chip N health`; every 10 s `magblock: 10 s: N attack(s) on the guard: N met (...), N through` |

Against that morning's 16 near hits, the capture makes 9 blocks; the 7 from 37 cm out stay hits.
`hold_blocks off` brings parries only back as it was; `magnet_strength 0` stops the pull, `push_cm
0` the magnet's push. There is no clash sound: the mod plays no audio of its own and the game has
no event for it that the mod can post yet. Tests: `magnetic_block_selftest`.

## 3. Styles (the four stances, rebuilt)

The original stances counter enemy types. In VR they become **physical styles** with
different weight, arcs, guards and perks. Switching is a deliberate act — blade pose +
grip button, or a quick radial — not a menu.

| Style | Weapon idea | Physical identity | Counters | Signature mechanic | Perks (examples) |
|---|---|---|---|---|---|
| **Stone** | Katana, one hand or two | Balanced, fast recovery, precise | Swordsmen | **Blade Catch**: parry window 160 ms; perfect parry opens a 700 ms riposte | Riposte damage +25 %; parry refunds 25 stamina; counter-cut after block |
| **Water** | Katana, flowing | Wide, continuous arcs, shield work | Shields, armour | **Shield Split**: charged thrust pierces shields; consecutive blocks build Flow (3 stacks → free heavy) | Flow decays slower; thrust reach +15 %; block cost −20 % |
| **Wind** | Long blade / spear-like reach | Distance control, sweeps, vaults | Spears, groups | **Long Arc**: reach +40 %, sweep hits up to 3 enemies; backstep attack | Enemies at > 2 m take +20 %; vault over low obstacles; sweep stagger |
| **Moon** | Two-handed heavy grip | Slow, enormous, guard-breaking | Brutes, crowds | **Earthbreaker**: overhead creates a shockwave; heavy swings stagger all in arc | Two-hand required; +30 % stagger; armour ignore on heavy; slow walk |
| **Ghost** (tools) | Unarmed / throwables | Stealth, misdirection | Any, from behind | Physical kunai, smoke, grapple; silent takedown by hand | Throwing accuracy, smoke radius, grapple speed |

Design rules:

- Each style must be **readable from the hands**: the guard pose, the blade angle and
  the idle animation differ enough that the player knows the style without a HUD icon.
- Each style must have one **defensive** and one **offensive** verb that only it does.
- No style may be strictly best: Stone wins duels, Water breaks shields, Wind controls
  space, Moon breaks crowds, Ghost avoids fights.
- Unlock pacing follows the story: Stone from the start; Water after the first shield
  encounter; Wind after the spear duel; Moon after the brute; Ghost tools throughout.

**The game's own pairs (bout 95).** A block of an enemy's attack with LB (or a parry) is the
game's own pair on Jin, with Jin the defender: it pulled his body while the player's arms held
the sword, and the owner saw his hands mangled ("surrender it to the animation more"). The
arbiter now follows it as it follows ours (`fakeattack::GamePairOnJin`: Jin's comp +0x10B0
not -1, the partner attacking Jin with outcome 9 or 10 on his weapon): the game has the body
with the same let-go, limit and break-out, but we never end it (the game ends it, after 0.4 to
0.55 s in bout 95). A hit on Jin (outcome 0) stays the player's.

### 3.1 Style switching

- Hold grip + rotate the blade to a named pose (up = Wind, down = Moon, left = Water,
  right = Stone); a subtle haptic tick and a sheath-sound confirm.
- Alternative: radial on the off-hand stick for accessibility.
- Switching mid-swing is not allowed; switching during a block costs 100 ms.

## 4. The bow

- **Nock**: off-hand reaches to the quiver (shoulder/hip anchor) and grips an arrow;
  optional auto-nock for comfort. Arrow visible in hand.
- **Draw**: bow hand forward, string hand to anchor near the cheek/jaw; draw length
  0.30–0.80 m maps to power on a curve `power = 0.35 + 0.65 * ((d-0.30)/0.50)^1.4`.
- **Aim**: bow's orientation defines the shot; no crosshair. The arrow shaft is the
  sight. Optional laser only in tutorial.
- **Release**: string snap haptic, arrow leaves at 45–80 m/s scaled by power, gravity
  and wind drift applied; headshot zones.
- **Focus**: drawing past 0.65 m and holding > 400 ms triggers the game's focus slow-mo
  (comfort: max 3 s, vignette).
- **Fatigue**: no real fatigue; a soft "hold breath" meter limits infinite aim.
- **Damage**: use the game's arrow damage where possible; our arrow applies the hit to
  the bone it strikes. If the game's projectile must be used, override spawn direction
  and speed at the muzzle/aim hook.

### As built for the alpha (`vr_bow.txt`, `VrBow.h`)

The game's own bow, arrows and damage. The left trigger raises the bow (the game's LT).
The right trigger near the left hand (20 cm) nocks, pulling past 28 cm holds RT (the
game's draw), 60 cm is full, and letting go of the trigger lets go of RT (the shot). The
arrow is the line from the right hand through the left, and the arrow is launched along
it.

**What bout 17 (2026-12-02) showed.** The draw worked: nocked at 14 cm, RT down at 29 cm,
full at 61 cm, loosed after 4.1 s. The right stick did turn the game's camera onto the
line (from 91 degrees off to 0.6 in 2.2 s, at 38 degrees a second for a full stick), and
the game turned Jin's upper body with it. But the arrow went to the game's crosshair, the
middle of the view that the mod gives the game, which follows the head: the game aims its
arrows along that view, not along its camera. And the bow showed where the game's own left
hand was, although joint 639, which the bow hangs on while it is out (type 10 in Jin's
things, on joint 5 on his back when put away), was kept 9 cm from his drawn left hand as
the game had it.

**What bout 19 showed.** Turning the view's pose between images never ran: the image is
shown on another thread than the one that poses the camera, so it is gone. The stick did
bring the game's camera onto the line, and is the likely cause of the view shaking while
drawn. The bow's object sat on joint 639, and 639 was 25 to 68 cm from the left hand:
the sword's code (`PlaceSword`, `PullItems`) put 639 where the scabbard is, since 639 is
also where the game puts the scabbard during a draw.

**Since then.** While the bow is out (type 10 on joint 639, read on each pose), the
sword's code leaves 639 (the bow) and 637 (the arrow in the right hand) alone, and
`HoldProps` keeps both in the hands as the game holds them. The arrow is aimed where the
game launches it, as the Cyberpunk 2077 VR port aims its bullets at the one place the shot's
ray is made: the launch `+0x8734E0` reads the main view's final pose (`+0x140` forward,
`+0x170` place) to turn the new arrow, then asks the aim (`+0x872B60`) for its velocity.
The mod gives the turn the bow's line from the arrow itself (`+0x873679`), and the velocity
the bow's line at the game's speed (`+0x8737A5`). Only Jin's arrows, within 0.4 s of a
drawn image. The stick is off unless the mode is 2 or 3.

Steps for the next test:

1. `vr_bow.txt` empty (mode 1), or tick "VR archery" on the launcher's Combat tab. Expect
   `bow: the arrow's launch hooked (+0x873679, +0x8737A5)` once, and
   `bow: vr_bow.txt ON: mode 1 (arrows launched along the hands yes, stick on the game
   camera no), ... bow in the left hand yes; launch hooks in`.
2. **The bow in the hand.** Raise the bow (LT) and move the left hand around: the bow should
   stay in it. Draw: the arrow should be in the right hand. `bow: object ... on joint 639:
   ... 639 is N cm from the hand (the game holds it about 9)` twice a second: N should now
   be about 9, not 25 to 68. The sword should still be on the hip, and come back to the
   hand as before when the bow is put away and the sword drawn.
3. **The aim.** Face a clear mark 15 to 30 m away. Look at the mark, point the bow about 30
   degrees to its right, draw, hold a second, shoot. Then point the bow at the mark while
   looking 30 degrees away, and shoot. Then high and low. Note where each arrow lands.
   - Each shot: `bow: ARROW ... launched along the hands: H/P, the game's aim H/P (N deg
     apart), S cm/s, turned yes/no; from (...), D cm from the bow hand; aim kind K, target
     T, point (...); ...`. N is how far the game would have sent it from where the bow
     points; D how far from the bow hand the game started it.
   - If no `ARROW` line comes after a shot: look for `bow: an arrow ... was launched while
     the bow is drawn, not seen as Jin's` (the shooter test is wrong: send the log), or
     for nothing at all (the launch is not this function for the player's bow: send the
     log).
4. **The view.** Say whether it still shakes while drawing (it should not, with the stick
   off). Then write `2` in `vr_bow.txt` (the stick as well), draw again, and say whether
   Jin's upper body follows the aim and whether the view shakes.
5. Report where the arrows landed, where the bow and arrow were, and how the view behaved,
   with the log and a clip.

Reading it: arrows where the bow points confirm the aim. Arrows that leave along the bow
and then bend toward the crosshair would mean that the game steers them in flight toward
its target (the `target` and `point` of the `ARROW` line): that is the next place to change.
Arrows that start well away from the bow (D above 30 cm) would mean that the game launches
them from its own hand: the line is still right, only the start is off. The game's own
crosshair is drawn in the middle of the image, where the head looks, so it can be ignored.

### With the grips (after bout 20, `bow_grips.txt`, `BowGrips.h`)

The owner, after bout 20: the bow is held with the grips, as the sword is. This is now the
default; `vr_bow.txt`'s 6th number at 0 brings back the triggers above.

- **Take the bow:** the left grip where Jin carries it takes it into the left hand. Two
  places count, whichever is nearer the left wrist: the game's bow on his back (type 10 on
  joint 5, read live) and a spot behind the left shoulder (`kBowSpot`, a child of the chest,
  joint 10, as the gadgets are), within 45 cm. The mod then holds LT for as long as the grip is held, the game's way to bring the
  bow out. Letting go of the left grip anywhere puts it away (LT up), as letting go of the
  right grip lets go of the sword; the bow is not dropped. The left grip near the scabbard
  is still the sword's. With the sword in the right hand the bow is taken all the same,
  and the game puts the sword away for it (after bout 22).
- **An arrow:** the right grip at the quiver takes one: the game's quiver (type 13 in Jin's
  things, on joint 5, at his hips; taken to be the quiver) or a spot at the right hip
  (`kHipQuiver`, a child of the belt), within 25 cm; or a spot behind the right shoulder
  (`bow_grips.txt` 1, a child of the chest). With
  no quiver (2), the right grip at the string takes and nocks an arrow at once. Until it is
  taken, the arrow that the game puts in the right hand (joint 637) is shown at the quiver.
- **Nock, draw, loose:** the arrow within 20 cm of the bow hand is nocked (a tick in the
  right hand). Pulled past 28 cm, the mod holds RT (the game's draw); 60 cm is full. Letting
  go of the right grip past 28 cm lets go of RT, and the game shoots (RT is held at least
  0.18 s). Before that, the arrow is let down, and no shot is made. Once RT is down, the
  game cannot be made to let down without putting the bow away, so a let-go then shoots.
- While the bow is held, neither grip reaches the game, nor does the right trigger.
- **The string:** the bow has a skeleton of its own. While the bow is out, every skeleton job
  but Jin's and the horse's is compared with the bow's place, and the one whose world matrix
  is within 5 cm of it is the bow's; its joints are logged once. In each draw, the joint that
  the game's own draw moves the most from where it rests is the string's middle (5 cm at
  least). From then on, while the right hand has a nocked arrow, that joint is moved to the
  right hand (7 cm along its fingers from the wrist), at most 70 cm from where it rests.
  `bow_grips.txt`'s 4th number names the joint instead, or turns it off (-1).

Not known: whether the right places are where the player reaches; whether type 13 is the
quiver; whether the bow's job is found by its place, and its string by the game's draw;
whether a joint written in its model-space buffer moves the string on screen (it does for
Jin's); and how the arrow looks in the quiver. The bow's "own skeleton" at `+0x38` that
`ProbeBow` logs was at Jin's root, so it may be Jin's: the log now says.

Steps for the next test:

1. `vr_bow.txt` empty (or `1`), no `bow_grips.txt`. Expect `bow: vr_bow.txt ON: mode 1 ...,
   taken with the GRIPS (LG the bow, RG an arrow); launch hooks in` and `bow: grips: the bow
   within 30 cm of the left wrist ..., the quiver at the right hip within 25 cm ..., the
   string joint found from the game's draw, pulled at most 70 cm, the arrow in the quiver
   until taken (bow_grips.txt not there or empty: defaults)`.
2. **Take the bow.** Reach over the left shoulder and squeeze the left grip. Once a second
   while a hand is near: `bow: reach: left wrist N cm from the bow on his back (joint 5, at
   ...) and M from the shoulder spot ...; right wrist ...`. On the press: `bow: LG took the
   bow (N cm from the bow on his back, M from the spot ...): LT held for the game`, then the
   game's `bow: carried (raised)` list. A press out of reach (but within twice it): `bow: LG
   pressed N cm from ... not in reach (within 30 cm takes it)`. Say where the hand was when it
   worked, or which place should count.
3. **An arrow.** Reach to the right hip, squeeze the right grip: `bow: RG took an arrow from
   the quiver (at the right hip; N cm from the game's quiver, M from the spot)`. Before that,
   `bow: the arrow (joint 637) waits in the quiver until RG takes one`; after, `... is in the
   right hand`. Say where the arrow was shown before it was taken. A miss: `bow: RG pressed N
   cm from the game's quiver and M from the spot ...: no arrow`.
4. **Nock and draw.** Bring the right hand to the bow: `bow: nocked, hands N cm apart` and a
   tick. Pull: `bow: drawn N cm: RT down`, `bow: drawn N cm: full draw`, and `bow: drawn N
   cm, tension T` twice a second.
5. **The string.** The first time the bow is out: `bow: its own skeleton job X: N joints, its
   world matrix D cm from the bow's object, rigid; joints in its model space (cm):` and one
   `bow:   joint i at (...)` line each. If instead `bow: no skeleton job on the bow yet ...;
   the nearest small one was D cm away, with N joints` repeats, the bow's job is not found
   by its place: send the log. After the first draw: `bow: the game's draw moved joint K of
   the bow D cm (the next, joint J, E cm): the string's middle`. From the second draw on,
   `bow: the string (joint K, found) on the right hand: pulled N cm (at most 70), ...` twice
   a second: say whether the string's middle is in the right hand. If the wrong part bends,
   write `0 30 25 J` in `bow_grips.txt` with the joint that should (J from the list).
6. **Loose and let down.** Let go of the right grip at a full draw: `bow: RG let go: loosed at
   N cm, tension T (most), RT held M ms`, then `bow: ARROW ... launched along the hands` as
   before. Take another arrow, nock it and let go before 28 cm: `bow: RG let go: let down at N
   cm (not drawn past 28): no shot`, and no arrow should fly.
7. **Put away.** Let go of the left grip: `bow: LG let go: the bow put away (LT up)`. The
   sword should then draw from the hip as before.
8. Send the log and a clip, with where the hands were when the bow and the arrow were taken.

### Bouts 21 and 22

**Bout 21** ("the bow now shoots from a different ray ... it should be lined up with the
index knuckle"; three shots, the triggers build). Each arrow started at the bow object
(joint 639): the `ARROW` line's start, read from the arrow's `+0x640`, was the bow's place
to the centimetre, 7 cm from the left controller. Its direction was the line from the right
controller's grip centre through the left one's, smoothed, which came out 9.5, 14.0 and
16.4 degrees from the game's own aim. So the ray was right for the controllers but not for
Jin: the controllers' grip centres are inside the handles, not where his drawn hands hold
the arrow, the arrow that is shown (joint 637) points where the game's grip puts it, and
the smoothing lags. In the clip the game's white bow reticle (an X with an arc) stayed in
the middle of the view, which is where the head looks, not where the arrow goes.

Now (`vr_bow.txt`'s 7th number): the line runs from Jin's drawn right index knuckle (joint
565, the nock) through his left one (joint 517, the arrow rest), read each image after the
mod has posed his hands. At 2, the default, the arrow is also moved on the image after its
launch so that it starts on that line, at the left knuckle. 0 is the controllers' line as
in bout 21. The 8th number hides the game's aiming reticle while the bow is out (0 shown,
1 the bow's, 2 also the general one, the default), with the game's own hide.

**Bout 22** ("doesn't feel or look different"; the grips build). The reach lines said `IN
REACH` 88 times, but no grip ever took anything: the sword was drawn (HELD from 13:19:57
to 13:22:12), and the grips refused with the sword out and said nothing. The bow then came
out with the game's own LT, the game put the sword away for it, and the mod drew it again
for 0.8 s (`draw: the game put the sword away by itself: drawing it again`) before it gave
up. The six arrows were shot with LT and RT. The bow's skeleton was found (9 joints: 3 and
7 at plus and minus 73 cm look like the limbs' tips, 4 and 8 at (-22.7, 0, ±0.2) may be the
string's middle); the string was never moved, as no arrow was taken with the grip. Now:

- The grips take the bow and an arrow with the sword out; the game puts the sword away for
  the bow, and the mod leaves it put away (`bow_grips.txt`'s 8th number 0: the old way).
- Every grip press within twice the reach that takes nothing says why, and buzzes twice.
- The player's own LT does not reach the game while Jin's arms are posed (the 7th number
  1 lets it through).
- The reach line gives the sword's state and the bow's draw.

Steps for the next test (expected lines):

1. Start: `bow: vr_bow.txt ON: ..., taken with the GRIPS (LG the bow, RG an arrow), the
   arrow's line from the index knuckles, starting at the left one, the game's reticle hidden
   (the bow's and the general one); launch hooks in`, `bow: grips: ..., the player's LT kept
   from the game, with the sword out the grips still take (the game puts it away) ...`, and
   `bow: the game's HUD maps found: the aiming reticle can be hidden (+0x348F7F8, hide
   +0x6F9220)`. If it says `NOT found`, the reticle stays.
2. **LT alone.** Press LT on foot: `bow: LT pressed: kept from the game ...`, and the bow
   does not come out.
3. **The bow with the sword drawn.** Draw the sword, then reach over the left shoulder and
   squeeze LG: `bow: LG took the bow (...): LT held for the game; the sword was out: the
   game puts it away for the bow`. Then `draw: STORED ...`, no `drawing it again`, and no
   LB press from the sword. The reach line before it ends with `the sword OUT (HELD); the
   bow not held, no draw` or similar.
4. **A miss.** Squeeze LG a hand's width short of the bow: two short buzzes and `bow: LG
   pressed N cm from the bow on his back and M from its spot (within 30 cm takes it; -1 is
   not known): REFUSED, out of reach; the sword ...`.
5. **The reticle.** With the bow out: `bow: the game's ReticleBow (HUD map 17) OPENED, with
   the bow out`, `bow: the game's ReticleBow hidden (vr_bow.txt's 8th number 2)`, and every
   5 s `bow: reticles hidden A (bow) and B (general) times in 5 s`. A and B near 1 mean it
   stays hidden; in the hundreds mean the game opens it each image (say if it flickers).
   Say whether the white X with the arc is gone.
6. **The knuckle line.** Draw and loose. `bow: loosed or let down: the controllers' line
   H/P, the knuckles' line H/P (D deg apart), the launch gets H/P (smoothed, the knuckles')`,
   then `bow: ARROW X launched along the knuckles: ... from (...), N cm from the bow hand and
   M from the left knuckle ...` and `bow: ARROW X lines: the controllers' ..., the knuckles'
   ..., D deg apart; its start N cm off the knuckles' line`. On the next image: `bow: ARROW X
   on the next image (T ms): at (...) (+0x120 ...), free; launched from +0x630 (...) and
   +0x640 (...); flies H/P at V cm/s (+0x1E0), its gravity (+0x370) X Y Z: A deg from the knuckles' line and B from the
   controllers'; C cm off the knuckles' line ...; MOVED onto it` and `bow: ARROW X moved N
   cm, to start on the line through the left knuckle`; 120 ms later `bow: ARROW X 120 ms
   later: flew N cm, H/P: A deg from the knuckles' line ...`. A near 0 both times means the
   arrow leaves along the knuckles; say whether it looks lined up with the left index
   knuckle. `STILL ATTACHED` or `not moved` means the start could not be moved.
7. Send the log and a clip.

### The arrow locked in (after bout 103, `vr_bow.txt`'s 7th number 3)

The owner: "Arrow needs an animation like we did for the sheathe, we lock it in and pull it
through motion controls and a animation plays to represent the range. Tip of the arrow
should sit between top 2 fingers on the opposite hand. Arrow straight with some pivot. Aim
from arrow head so pivot counts as well." Built as the sword's sheathe is
(`src/game/ArrowNock.h`, `NockArrow` and `BendBow` in `CameraProbe.cpp`):

- **Lock-in.** At the nock (the hands within 20 cm, as before) the arrow on joint 637 leaves
  the game's grip in the right hand and swings onto its line in 0.25 s, eased at both ends,
  as the blade lines up with the scabbard's mouth. The string's middle eases onto the nock
  in the same time, so neither jumps.
- **The line.** From the nock (the right index knuckle, as the knuckles' line had it)
  through the rest: between the left index and middle fingers, halfway along their first
  bones, read after the fingers are posed. The arrow (its joint turned the short way, its
  roll kept) lies on it with the point the hand holds at the nock, so it passes between
  those two fingers and its head is ahead of them.
- **The pivot.** The line may turn about the rest away from the bow's own line by at most
  12 degrees (`bow_grips.txt`'s 9th number), and the last quarter of that is eased, so the
  aim has no corner. 12 lets the draw hand move about 13 cm to the side at a 60 cm draw, the
  spread from anchoring at the chin to the ear, which is about as far as a real arrow turns
  on the hand before it leaves it. Past that, the arrow stays at the limit, the bow hand
  alone turns it, and the nock is shown where the hand is along the limited line.
- **The pull.** The game's draw is RT and only knows drawn or not, so the range is shown
  by what follows the hand: the string's middle on the nock, the arrow sliding back with
  it, and the bow's own skeleton, which goes from its pose at rest to its pose at the
  game's full draw as far as the string is pulled of the game's own full draw (eased at
  both ends). Both poses are taken from the game's own pose: at rest after 0.8 s without a
  draw, and the most drawn image of a draw. Joints that the game's draw moves at least 80%
  as far as the string's middle (the string's other half) go with the nock. After a shot
  the string goes back in 40 ms, after a let-down in 150 ms. RT and the tension in the hands
  are as before (28 and 60 cm between the controllers).
- **The aim** is the arrow's line, smoothed as before, so the pivot counts; the arrow is
  launched from the rest along it (the 7th number 2's move of its start, from the rest).
- **Learned, not known.** Which way the arrow points in joint 637, and the bow's line in
  joint 639, are not in the game's files we know. Both are learned from the game's own pose
  while it draws (RT down 0.3 s, its right hand's arrow at least 35 cm from the bow): the
  arrow lies from the right hand to the bow then. After 20 such images each is the nearest
  of its joint's axes, if within 15 degrees, or the average. So the first draw of a session
  teaches them: until then the arrow is not laid and the pivot is free. The same draw shows
  the bow's full draw, so the bow bends from the second draw on.

Not known: whether the arrow (type 25 on 637) and the bow's line are along an axis of their
joints; whether the bow's skeleton bends its limbs in the game's draw or only moves the
string; whether the bow's line as the game holds it is where the player holds the draw (the
log says how far off, as a pitch and a heading); whether 12 degrees feels like "some pivot".

Steps for the next test (expected lines):

1. Start: `bow: vr_bow.txt ON: ..., the arrow's line LOCKED IN at the nock: ...` and
   `bow: grips: ..., the nocked arrow pivots at most 12 deg off the bow's line (...)`.
2. **The first draw** (it teaches): take the bow and an arrow, nock, draw past 28 cm and hold
   a second, loose. Expect `bow: the arrow locks in: it rests between the left index and
   middle fingers, N cm from the nock; the bow's line is not known yet (the game's first draw
   teaches it): it pivots freely`, then while held `bow: learned from the game's own draw (20
   images): the arrow points along its joint's +X (the game's line A deg off it), the bow's
   line along its joint's +X (B deg off): ...` (the axes may be others) and, after the loose,
   `bow: the game's full draw learned: it moves the string's middle (joint K) D cm; each
   joint (cm): ...`. A and B under 10 are good; `no axis within 15 deg` means the average is
   used: send the log.
3. **The second draw.** Nock slowly: the arrow should swing from the right hand's grip onto
   the line between the left index and middle fingers in a quarter of a second, and the
   string onto the right hand. `bow: the arrow is on its line: the hand's line N deg off the
   bow's (U up, L left), the arrow M deg off it (limit 12)`. Say whether the arrow passes
   between the two fingers and looks straight from hand to hand.
4. **The pull.** Draw slowly to full and back a little, twice. Twice a second: `bow: arrow:
   drawn N cm along its line, ...` and `bow: the string (joint K, found) on the nock: pulled
   N cm (at most 70) of the game's full draw's D, the bow P% bent, on the nock 100%`. Say
   whether the bow bends with the hand and whether anything jumps at the nock, at RT down
   (28 cm) or at the loose.
5. **The pivot.** At full draw, move the right hand slowly 15 cm to the side and back, then
   up and down. The arrow should turn about the fingers and stop turning at about 13 cm;
   past that `LIMITED` in the lines. Then keep the right hand still and turn the bow hand:
   the arrow should follow it. Say whether the limit feels too tight or too loose (write
   `0 45 25 0 70 1 0 1 20` in `bow_grips.txt` for 20 degrees, or 90 for no limit).
6. **The aim.** Shoot at a mark 15 to 30 m away three times, once with the draw hand at the
   chin, once at the ear, once with the hand far to the side. At each loose: `bow: at the
   loose the arrow's line ... ran from the right index knuckle through the rest between the
   left index and middle fingers, N cm along it; the hand's line A deg off the bow's and the
   arrow B (limit 12)`, then the `ARROW ... launched along the knuckles` lines as before, now
   from the rest. Say where each landed against where the arrow pointed.
7. To compare with the old line, write `1 20 12 0 1 1 2 2` in `vr_bow.txt`.
8. Send the log and a clip.

## 5. Ghost tools and traversal

Taking the tools and the healing gourd from places on Jin's body with the grips, and
throwing or drinking them: [TORSO-GADGETS.md](TORSO-GADGETS.md).

- **Kunai**: physical throw; arc and spin; sticks where it lands.
- **Smoke bomb**: throw to ground; radius from impact; wind affects drift.
- **Grappling hook**: aim and throw with the off-hand; reel with a pull gesture; the
  game's grapple state is triggered natively.
- **Climb**: hand-over-hand on ledges; grip strength acts as a stamina bar for long
  climbs (optional).
- **Horse**: seated mode; comfort-first. The reins follow the hands (Jin's hands stay with
  the player's, and the rein ends come to his fists), and steering is loose: move the
  hands to a side to turn, pull both back to slow and stop, push both forward to gallop;
  the left stick to a side always steers. Either hand alone, or both. Details and the
  headset test: [REINS-STATUS.md](REINS-STATUS.md#bout-131-the-reins-follow-the-hands-and-loose-steering).
- **Photo mode**: a 2D panel or a free camera in VR — decide after G1; it is a great
  body-validation tool either way.

## 6. Enemies and encounters

- **Attack tokens**: at most two enemies may attack within a 3 s window; others circle
  and feint. Prevents unreadable surround spam in first person.
- **Telegraph contract**: every reactable attack has ≥ 600 ms windup, a distinct guard
  pose, a blade-line the player can see, and an audio cue. Unblockable attacks are
  marked by a red glint + unique sound, never by an unreadable instant hit.
- **2026-12-08: the glints are refused at the source** (`no_glints.txt`, on without it: the
  weapons' windup effects never fire, in and out of fights), and an attack aimed at Jin buzzes
  both hands instead (`attack_tell.txt`: two pulses red, one blue). docs/GAME-SOUND.md, "The
  glints at the source".
- **No glints and no warning sounds in VR, by design (the owner's call, 2026-12-04).**
  After a fight: "Good instinct on removing the glints ... It's a good move and I want to
  keep it", and "also remove the sound cues that come with the red hits". In VR the enemy's
  body and blade are the telegraph (the contract above, minus the game's flat-screen
  markers). The game's blue glint (an attack to parry) and red glint (unblockable: dodge)
  are not in the eyes: with the floating UI, the eyes get the game's image from **before
  its UI pass** in play (docs/FLOATING-UI.md, "The eyes"), and the glints are not in that
  image. Their sounds go through the block list `sound_block.txt` (docs/GAME-SOUND.md, "The
  attack warnings"): the red attack's event ID is still to be named by one probe bout, then
  it goes in the mod's default list. Keep both off; a future option to bring them back would
  be an accessibility setting, off by default.
- **Enemy archetypes** (per style counter): swordsman (Stone), shield (Water), spearman
  (Wind), brute (Moon), archer (dodge/cover), assassin (Ghost).
- **Reactions**: stagger, guard break, disarm (intercept), knockdown (Moon heavy).
  Reaction choice follows the physical outcome, not a random roll.
- **Crowd readability**: enemies announce themselves (voice line, footstep, shadow);
  the player gets a directional audio/haptic cue for off-screen attacks.
- **Difficulty**: scales windup speed, feint frequency, token count and damage; never
  scales the player's ability to parry by removing information.

## 7. HUD and feedback

- Health: breathing, blood vignette, controller of the wounded side; a small diegetic
  indicator when resting.
- Resolve/stamina: haptic pulse and blade-hand shake; optional wrist band.
- Style: hand pose + blade tint (subtle); no floating icon by default.
- Compass/wind: the game's guiding wind is already diegetic; use it. Wrist compass
  optional.
- Prompts: minimal, on the object; no screen-centre text unless the game requires it.
- Damage numbers: off by default; accessibility option.

## 8. Progression and economy (draft)

- Technique points unlock style verbs (Blade Catch, Shield Split, Long Arc,
  Earthbreaker) and passive perks.
- Charms modify physical parameters (parry window, stamina, draw speed) with visible
  trade-offs, not flat +% stacking.
- Equipment: armour changes protection and weight (weight affects dodge distance and
  block stability); cosmetics remain the game's.
- No crafting grind added; respect the original pacing.

## 9. Comfort and accessibility

- Modes: standing/roomscale, seated, short-arm (elbows bent), one-handed.
- Locomotion: smooth + snap turn (30/45/90), vignette strength, teleport option for
  traversal-only, horizon lock.
- Combat assists: parry window multiplier, guard volume enlargement, slow-mo on
  incoming (accessibility, not default), auto-nock, one-hand bow.
- Height/reach calibration persisted; recenter on demand; "pause VR" panic button.
- Subtitles in the theater panel, sized for VR.

## 10. Playtest metrics (what we measure)

- Parry success rate per enemy type (target 35–60 % for average players, 80 %+ expert).
- Phantom hits per 10 duels (target 0).
- Time-to-first-blood in the tutorial (target < 2 min).
- Swing-to-attack latency (target < 80 ms perceived).
- Session length without discomfort (target 45 min).
- Frame time p95 in duels (target < 13.8 ms at 72 Hz).
- Motion-controller fatigue after 10 min (survey).

## 11. Open design questions

1. Do we keep the original **third-person camera** as an optional "cinematic" mode, or
   commit fully to first person?
2. How much of the original **stance-counter** design survives when the player's
   physical style is the counter? (Proposal: styles counter by *mechanic*, not by
   enemy type; enemy type still rewards the matching style.)
3. **Dismemberment/limbs**: off by default for rating consistency, or on?
4. **Horse combat**: full physical archery from horseback is a stretch goal.
5. **Legends mode**: co-op is out of scope; do not promise it.
6. **Difficulty of the original**: the game becomes easier when you can actually block;
   rebalance enemy aggression upward.
7. **Death**: first-person death is intense; use a fade and a "kneel" transition.
8. **Save compatibility**: mod must not corrupt saves; test flat↔VR save round-trips.
