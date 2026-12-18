# The weapon system

> **Status (2026-12-10):** ✅ the weapon system is in use; most of its features are ✅ in the README. Force pull for every weapon and the weapon collisions are 🧪.

The owner, 2026-12-07 (headset, bout 226): "if we need to start decoupling this code and making
it more of a weapon system class that it calls and inherits, let's do it like that instead."
And: "we should code this into the weapon system as a check as well, so that we can start
decoupling our mechanics from these weapons and start coupling them into an actual system that
the weapons pull from."

The design and its research, with file and line references:
`build/housekeeping/captures/WEAPON-SYSTEM-RESEARCH-2026-12-07.md`. Each mechanic below is a
pure header (no game or Windows code, its own selftest) that every weapon plugs into, wired in
`CameraProbe.cpp`. Each has a game-folder switch that puts the old behaviour back for one test
cycle; each logs a line a headset test can read.

| Mechanic | Header (selftest) | Switch: the old behaviour | Log |
|---|---|---|---|
| The force pull | `src/game/ForcePull.h` (`force_pull_selftest`) | `no_weapon_pull.txt` | `pull:` |
| L3 for held weapons, the katana class's slide-up | `src/game/ThumbPress.h` (`thumb_press_selftest`) | none: the routing is unchanged | `l3:` |
| W0: the truth at each take and release (logs only) | `src/game/ThrowRelease.h` (`throw_release_selftest`) | none: no behaviour | `weapon:`, `throw:` |
| Sheathing by the hand's hold, not the grip button | `NativeDraw.h` (`native_draw_selftest` TestStickyInsert) | none (a regression fix) | `draw: the katana goes in held by` |
| Two hands on any weapon | `src/game/TwoHand.h` (`two_hand_selftest`) | `no_two_hand.txt` | `two-hand:` |
| The second hand stays on the handle as the first does | `src/game/SecondGrip.h`, `HiltAnchor.h` `LeftHold`, `TwoHand.h` (`two_hand_selftest`, `hilt_anchor_selftest`) | `second_grip.txt` with `old` | `second grip:`, `two-hand:` |
| W1: the core (WeaponDef, WeaponState, the grip rule) and the hand-attach core | `src/game/Weapon.h`, `src/game/HandAttach.h` (`weapon_selftest`) | none: not wired | none |
| W2: one grip rule, the last grip (the force pull keeps it) | `Weapon.h` `DecideGrip`, `CameraProbe.cpp` `GripAtTake`, `g_weapons` | `no_weapon_grip.txt` | `grip:`, `weapon:` |
| W4: the release from the real hand motion, the catch at flight speed | `src/game/ThrowRelease.h`, `HandAttach.h` `Blend`, `NativeDrop.h` `ForcePull::StartGlide` (`throw_release_selftest`) | `no_throw_release.txt` | `throw:` |
| No sheathing in a block or a parry | `src/game/SheatheGuard.h`, `Tanto.h` (`sheathe_guard_selftest`) | `no_sheathe_guard.txt` | `tanto: sheathe refused:` |
| Scabbards as data: the katana scabbard's grip, the tanto's sheath held the same way | `src/game/ScabbardDef.h`, `Weapon.h` `ScabbardInHand`, `Scabbard.h` `SheathHold` (`weapon_selftest` TestScabbards) | `no_weapon_grip.txt` (the sheath where it was taken) | `grip: scabbard` |
| The collision layer: held weapons meet; every held weapon stops at Jin, the world and a lying weapon. One collider per weapon def (`CollisionLayer.h`, docs/COLLISION-LAYER-AUDIT.md C0-C4): any two held weapons, enemy ones too; lying enemy weapons; shields and heavies at their real size | `src/game/WeaponCollide.h`, `src/game/CollisionLayer.h` (`weapon_collide_selftest`, `collision_layer_selftest`) | `no_weapon_collide.txt` | `collide:`, `swordbody:`, `swordtouch:` |
| The dropped-weapon finder: a marker over every dropped weapon or scabbard, its highlight lit in the whole loaded scene | `src/game/WeaponFinder.h` (`weapon_finder_selftest`, `highlight_selftest` TestMarker) | `weapon_finder.txt` with `off` | `finder:`, `highlight: the dropped` |
| Hand-to-hand H1 and H2: the bare hands as a WeaponDef, punches and arm guards | `src/game/Unarmed.h`, `WeaponCollide.h` `PickGuard` (`unarmed_selftest`, `weapon_collide_selftest`) | `hand_to_hand.txt` turns it ON (off without it) | `punch:`, `armguard:`, `hand-to-hand:` |
| Hand-to-hand H3 and H4: the charged launch punch (both triggers, then the gourd; one hit kills a normal enemy, the launch) | `src/game/Charge.h`, `src/game/Launch.h`, `RoomMove.cpp` `Launch` (`charge_selftest`) | `hand_to_hand.txt` (its `nocharge` turns it off) | `charge:`, `charge punch:`, `launch:` |

## The force pull (one choice, by the aim, either hand)

**Why (bout 226, 12:05 to 12:13):** "I'm trying to force pull and it's not working with the
katana", and "it's easier to force pull with the right hand, and some things can't be force
pulled with the left hand". The log showed:

- the katana was measured for the **right** hand only, so the left grip "took nothing" at 193 cm;
- within 45 cm a grip took the tanto whatever the hand pointed at (44 cm, 78 to 92 degrees off),
  and that claim made the katana's pick-up yield (`tanto: force pull ready: ... before the
  katana's`);
- the katana needed no aim and the tanto did, so the two were scored by different rules.

(The `pull=0` in the `draw:` lines is the draw's own slide out of the scabbard, not the force
pull: it is always 0 for a dropped sword. The right hand did pull the katana, at 12:12:01.)

**The rule now** (`weapon::Choose`, `weapon::ChooseBoth`), for every weapon and both hands:

- within 20 cm of the wrist a thing is at the hand: taken whatever the aim, the nearest first;
- beyond, up to its reach (2 m), only a hand whose fingers point at it: within the thing's cone
  (the katana and its scabbard 45 degrees, the tanto and its sheath `tanto.txt aim`, 40), and
  at least 60 degrees within 45 cm (picking a blade up off the floor is not a careful point);
- the lowest score wins: the degrees off the fingers plus 0.05 per cm (2 m costs 10 degrees).
  There is no fixed order of weapons;
- one thing is never claimed by both hands: the better score keeps it, the other hand takes its
  own next best;
- what a hand may hold at all is the item's, not the hand's: either blade in either hand (with
  `dual_wield.txt`'s left), the katana's scabbard in the left (the draw machine holds it there).

The left hand now force pulls the katana: its press, with the katana its claim and the right grip
up, makes it the hilt's hand, as after a catch (`pull: the LEFT hand pulls the katana`).

**The pull check:** every grip press with anything loose logs one line, naming the target or
"no pull" and, for each other thing, why not:

    pull: the left grip -> the katana (193 cm, 12 deg off) | the katana's scabbard: not loose | the tanto: aim too wide (44 cm, 85 deg, over 60) | the tanto's sheath: not loose

The reasons: not loose, in a hand, not for this hand, the hand is busy, out of reach, aim too
wide, aim not known, the hand is at his body (a re-grip at the belt, bout 163), realistic grab,
its pull is off (`tanto.txt nopull`), cooldown (none yet), the gate is closed (Jin dead,
riding), another scores better, the other hand takes it. And when a hand's claim changes (once
a second at most): `pull: ready: a right grip takes the katana (153 cm, 12 deg off)`.

**Always pullable** (the owner, bout 229): a loose weapon, of any class, is force pulled whether
it lies, is stuck in the ground or is stuck in a tree; a stuck one is pulled out (its fall is
cleared as it comes) and the line says so (`-> the tanto (110 cm, 26 deg off, stuck: pulled
out)`). "The hand is at his body" refuses only a re-grip: the wrist within 12 cm of a handle it
could take on his body (the katana's hilt, the tanto's handle or sheath, a gadget) and its
fingers not within 20 degrees of the loose thing (`ForcePull.h AtBodyRegrip`). Bout 229 had a
30 cm zone (and any grab pick): aiming down at a tanto stuck at his feet put the hand by the
hip, and every press 59 to 135 cm away was refused.

**To test in the headset:**

1. Drop the katana and the tanto 1 to 2 m apart. Point either hand at either one and grip: that
   one comes, with either hand. Read the `pull:` line for each press.
2. The tanto at your feet (within 45 cm), the hand pointing away at the katana: the katana comes.
3. Both hands pointing at the katana, both grips: the better-pointed hand gets it.
4. `no_weapon_pull.txt` in the game folder: the old pulls (the katana by the right hand only).

## No sheathing in a block or a parry

**Why (bout 226):** "with the tanto, when you block or parry with it, it can end up sheathed."
The log (12:05:55): `draw: SHEATHED ... game=1`, then `tanto: the katana came onto its joint 637
while it was IN THE HAND: back to its sheath`. The game had drawn its katana (its block draws
it; that time with no LB down for the game, so it draws it for its own reasons too), and a tanto
that left its sheath while the katana was in its scabbard hangs on the katana's joint 637
(`tanto::AttachLatch`); the two never share a joint, so the tanto went home. A parry that turns
into the game's own move went home the same way (`one of the game's moves has Jin's body: the
tanto is its`, 12:05:59), and a reverse-grip guard low at the hip can hold its tip at the
sheath's mouth (the insert, or the one-second escape).

**The rule now:** a weapon never goes into its sheath during a block or a parry, or for 1.5 s
after one (LB down for the game, LB's last press or release, or the blade meeting an attack).
Only the deliberate gesture puts it away, and only outside that time. A tanto in the hand that
the katana comes onto the joint of moves to its spare joint (`tanto.txt spare`, 639) and stays
in the hand, at any time. Riding, the bow and Jin's death still put it away.

**Log:** `tanto: sheathe refused: in a block/parry (its tip lined up at the mouth, 0.42 s since
the guard): the gesture works again after the guard`; `tanto: sheathe refused: the game's block
drew the katana onto its joint: it moves to joint 639`; `... (a game move ...): it stays in the
hand`. At most one a second for each reason.

**To test in the headset:** draw the tanto (katana sheathed), block and parry with it, in either
hand: it stays in the hand. Low guards at the hip: no sheathing while guarding; sheathe it a
moment later with the gesture: it goes in. `no_sheathe_guard.txt`: as before.

## L3: one arbitration point, the katana class's slide-up

(The slide-up's own machine, since 2026-12-10: `src/game/Koiguchi.h`, docs/KOIGUCHI.md, pinned
frame by frame by `koiguchi_selftest`. This section is the routing of L3 to it.)

**Why (the owner, 2026-12-07):** "The L3 katana slide-up was verified. Let's make sure that when
we add new skills or anything, it doesn't break this, because I noticed when we started doing
other things, it broke the L3 katana slide-up. ... decouple it and couple it to katana-class
weapons."

**What it is now:** the slide-up (the koiguchi, `NativeDraw.h kThumb`: L3 with the left grip on
the scabbard pushes the hilt up a few cm) is a feature of the weapon's class
(`weapon::WeaponClass thumbSlideUp`): every katana-class weapon has it, the tanto does not. Every
user of an L3 press is one row of `weapon::kConsumers`, in priority order:

| Priority | Consumer | Takes the press from |
|---|---|---|
| 0 | the standoff's kick (a standoff's wait, the scabbard held) | the miss mark |
| 1 | Mushin's kick | the miss mark |
| 2 | the katana class's slide-up | nobody |
| 3 | the miss mark (`miss_mark.txt`) | nobody |
| 4 | the game (run, gallop) | nobody: L3 always reaches it |

`weapon::RouteL3` is the one place that says who gets a press, on both threads (the pose job's
draw by hand, and the pad's miss mark). A new skill that wants L3 adds a row; the only way it can
keep a press from the slide-up is its `blocksSlideUp`, and `thumb_press_selftest` fails while
any row has it. The kicks never block the slide-up: they push the hilt up themselves. The
routing is exactly what was verified; no switch is needed.

**Log:** each press: `l3: the press goes to the katana's slide-up (the katana class's slide-up
sees it, the left grip on the scabbard)` (or `the standoff's kick`, `Mushin's kick`, `the miss
mark`, `the game`).

**To test in the headset:** the left grip on the scabbard, L3: the hilt slides up as before, and
the `l3:` line names the slide-up. In a standoff's wait: the line names the standoff's kick, and
the hilt still comes up.

## W0: the truth at each take and release (logs only)

No behaviour changes. Each fresh sample of the hands (not the right eye's repeat of the AER
pair) now has a number and a time (`g_handSampleSeq`, `SampleHands`), and each hand's joint in
the world is kept for the last 8 distinct samples (`weapon::HandHistory`, `TrackThrowHands`).

- **At each take** (draw, pass, catch, pick-up, pull), after the `grip:` line: `weapon: the
  katana taken by the left hand: along -0.84 (forward pose 147 deg off, reverse 33); its last
  grip FORWARD; the one rule would give REVERSE; given REVERSE (drawn from its scabbard)`.
- **At each release** (katana and tanto, not on Jin's death): `throw: the katana from the right
  hand: the filter 183 cm/s, the hand's fit 240 (a parabola 262; 5 samples over 89 ms; 50% of
  samples were repeats), at its centre of mass 281; spin: the hand 6.1 rad/s, the shown blade
  4.2`.
- **At each catch:** `throw: the katana's catch glide 0.23 s from a standstill (its flight 310
  cm/s)`.

**To read in the headset test:** toss each blade between the hands a few times. The `throw:`
lines say how much the old filter lost against the hand's own motion, and the repeats share
confirms the AER duplicate (about 50%).

## Sheathing by the hand's hold, not the grip button (bout 227)

**Why:** "I just tried to sheathe the katana, and I was expecting it to sheathe, and I wasn't
able to do it. It was pretty janky." The log (12:33:29 to 12:33:31): the katana was in the hand
with the right grip up (`draw: HELD hold=1/0 ... grips=1/0`), and at the mouth, in line, it was
refused `NO-GRIP` (56 to 74 cm along, 2 to 7 cm off, 20 to 44 degrees). The gate asked for the
grip button, not for the weapon being in the hand.

**Now:** a weapon in the hand (`State::Held`, either hand: the left plays the hilt's part) passes
the grip part of the gate whether its grip is pressed or not. Held without the grip, it goes in
on the hand's hold (`stickyInsert`): it follows the hand in, and once it is deep enough (`kDeep`,
as a let-go would need) it is put away; pulled back out it stays in the hand; pressing the grip
on the way in makes it the usual gripped insert (put away when let go deep). The other gates are
unchanged (not away yet, 24 cm off, the window along, the angle: 90 degrees with the scabbard in
the left hand, the slow speed): bouts 160 to 171 had wider angles and the owner's "it will
instantly sheath". The fumbling at 63 to 108 degrees came with `OFF` (22 to 34 cm off) as well.
In a block or a parry, and 0.3 s after (`kKatanaGuardHold`; the tanto's is 1.5 s), the katana
does not go in either (`SheatheGuard.h`; 2026-12-11: at 1.5 s a group fight's guards kept it out
for 9 s, so no Iai Flash): `draw: sheathe refused: in a block/parry (the katana at the mouth in line, ...)`.

**Log:** `draw: the katana goes in held by the right hand's hold, its grip not pressed: in once
it is 34 cm out or less`.

**To test in the headset:** with the katana held and the grip let go (when it stays in the hand),
bring it to the mouth in line and push it in: it goes in. With the grip held, as before: let go
when deep.

## Two hands on any weapon (bout 227)

**Why:** "we still need to account for two-handing everything that can be two-handed. If the
hands fit and you can grip them, you should be able to two-hand it, even if it's a little tanto.
Right now, all the two-handing is broken." The only two-hand grip was the katana's in the RIGHT
hand with the left as its second (`HiltAnchor.h LeftHold`). With `grab_system.txt`'s selection on
(it is in the owner's folder), a new left press took the hilt only when the grab core hovered the
katana for the left hand, and the core seldom hovers a blade the other hand already holds: the
bout 227 log has three takes in ten minutes. The katana in the left hand, and the tanto in either,
had no second hand at all.

**Now** (`weapon::TwoHand`), one rule whichever hand holds it first:

- each weapon has its handle span along its Z (the katana's hilt -20 to 6 cm, the tanto's handle
  -9.4 to its guard at 0) and the main hand's place on it;
- the other hand's grip going down with its palm (the controller's grip) within 12 cm of the
  span joins as the support hand, at its own spot: at least 4.8 cm from the main hand's middle
  (a support fist may cup the main one) and up to 6 cm past the pommel end, so two hands fit on
  the tanto too;
- it stays while that grip is held, the weapon stays in the main hand, and the palm within 40 cm
  of its spot; it glides on in 0.15 s and off in 0.25 s, so either hand letting go goes back to
  one hand smoothly (the main hand letting go hands it over, grip roles below);
- the main hand alone places and turns the weapon: the support hand goes on the handle at its
  spot and never steers it (grip roles, below);
- the weight uses `NativeWeight.h`'s both-hands share (`kBothHands` 0.6), for the tanto too, and
  real hits count it as two hands.

The katana in the right hand with the left as its second keeps the verified `LeftHold` path for
the left hand's place on the hilt; its press is now refused only when the core hovers something
else.

**Log:** `two-hand: the tanto right + left at -11.4 cm along the handle (the main hand at -4.7)`;
`two-hand: the tanto right + left: one hand again (the support hand let go)`; for the katana's
left second: `two-hand: the katana right + left at -13.3 cm along the handle` and `... lets go:`.

### Grip roles: the first hand real, the second fake (bout 229)

**Why:** "Two-handing is back, but it has the original bug." The owner's rule: the FIRST hand to
grip a weapon is its REAL grip; it owns and drives it (place, turn, swing, forward or reverse
grip, sheathe, drop, throw). The SECOND is a FAKE grip: the hand is only posed on the handle, and
never takes, re-grips, snaps the grip, force pulls, drops or moves the weapon to itself. By grip
order, never right = real and left = fake, decided again on every equip. (2026-12-01, the first
left hand on the hilt: "the left hand must NEVER steer the blade, only make it lighter".)

**The original bug, two halves:** the support hand turned the main hand toward itself (`AimMain`,
up to 69 degrees), so the second grip steered the blade; and the other hand's press within 12 cm
of a held weapon's handle took it over (`DualWield.h PassTo`: the weapon jumped to the second
hand, its grip decided again), so with the left hand first, the right could never be the second
hand: its press took the katana or the tanto.

**Now** (`TwoHand.h weapon::GripRoles`, `two_hand_selftest`): each weapon's roles each image, the
holder the real grip and the hand on its handle (TwoHand or LeftHold) the fake one, published as
`g_gripReal` / `g_gripFake`. `Allows(hand, act)`: loose, any hand may take or pull it; held, the
real hand may grip, steer, drop, sheathe, reparent; the other hand may only be posed. No
`AimMain` on a support hand; no pass by a press (katana or tanto); a fake hand is busy for the
force pull. The roles reset when either hand lets go; when the REAL hand lets go while the fake
one still grips (`HandOver`), the fake one becomes the real grip and holds the weapon (no fall,
no throw), its grip read from how that hand lies along the blade (`GripAtTake`, the nearer way:
no flip). For the katana that grip counts as the sword's while it stays down, whatever its press
was claimed for as the fake grip.

**Log:** `grip roles: the katana: equipped: the right hand the REAL grip`; `grip roles: the
katana: a fake grip on: the right hand the REAL grip, the left the FAKE one (...)`;
`grip roles: the tanto: handed over: ...`; `dual: the katana HANDED OVER to the right hand
(...)`, `dual: the tanto HANDED OVER to the left hand (...)`, `dual: the katana PASSED to the
left hand (the right, its real grip, let go ...)`.

**To test in the headset:** the katana in the right hand, the left grips below it: the blade
follows the right hand only. The katana caught or drawn in the left hand, the right grips its
hilt: two hands, the katana stays in the left (no jump, no flip). The tanto in either hand, the
other grips its pommel end: the same. Let go with the first hand while the second grips: the
second holds it, no drop. `no_two_hand.txt`: only the katana's left second, as before (with the
core's hover gate).

## The second hand stays as the first (2026-12-18, second_grip.txt)

The owner, 2026-12-18: "We need to improve two handing so the 2nd grip stays on the hilt as good
as the first grip."

Why it let go (the live log of 2026-12-18 09:00 and bout 378): 14 of 20 let-gos of the katana's
left hand were LeftHold's 40 cm limit, the player's left wrist from its place on the hilt *as
shown*, in swings (09:00:14.367 54.2 cm in a 2833 cm/s heavy swing; 09:00:40.742 43.1 cm just
after the blade-in-body held the shown blade 12 cm back). That place turns with the right hand
only, about 15 cm down the handle, and two controllers are never one hilt (up to 42 cm apart in a
swing with both grips held). 4 were the grip up for a moment (bout 378 13:25:49.205 down again 0.20
s later, 13:29:55.097 0.15 s later; 09:00:05.842 and 09:00:19.088 in a jump and a cut), one image
up being enough. One was the death's (13:26:24.113).

The first hand lets go only when its grip goes up, never by a distance or a lost hand
(`NativeDraw.h` Held). `SecondGrip.h` gives the second hand the same, for LeftHold (the katana in
the right hand) and TwoHand (every other pair; a pole's pull apart is its palm from its slid
spot):

- its grip is down while the pad says so or its analog value is 0.3 or more (a press is 0.5), and
  lets go only after 0.25 s up;
- pulled apart: the player's two hands (never the shown handle, so no swing, blade-in-body,
  shield stop or arm reach counts) over 80 cm apart for 0.12 s (under 70 starts again);
- a lost hand, or an image PoseJinArms did not reach: held;
- the game's arms (a pair, a finisher, a roll): held, up to 2 s; no join then;
- the main hand's let-go (the sword left it, went in, a force pull): at once, as before.

The both-hands read of real hits (`body.twoHands`: the left on the hilt AND its wrist within 12 cm)
is unchanged.

`second_grip.txt` (not shipped; no file is these numbers), live words: `old` (the rule before),
`apart <cm>` (80), `apart_for <s>` (0.12), `release <0..1>` (0.3), `debounce <s>` (0.25),
`game_arms <s>` (2).

**Log:** `second grip: the second hand stays as the first: ...` (the rule, at start and on a
change); each let-go of the katana's left hand: `second grip: the left hand lets go of the katana's
hilt (the right hand's): its grip let go (0.25 s); held 3.10 s, the player's hands 21.3 cm apart,
...`, and `two-hand: the katana right + left lets go: -15.4 cm along the handle (its grip let go:
0.25 s)`; every other pair: `two-hand: ... one hand again (the hands pulled apart: 84.00 cm; ...)`;
every 10 s while a second hand held: `second grip: 10 s: held 6.2 s, 3 taken, 1 let go (its grip
let go 1 up to 0.27 s); kept through 2 grip dip(s) up to 0.18 s, 4 time(s) past the old 40 cm from
its place (up to 54 cm), ...`.

**To test in the headset:** the katana in the right hand, the left grips below it; swing hard
two-handed ten times: no `lets go` unless the left grip is opened. Open the left grip: it lets
go about a quarter second later. Pull the hands wide apart (over 80 cm): it lets go.

## W1: the core (not wired: nothing changes)

- **`src/game/HandAttach.h`** (namespace `tsv::attach`): the shared core for anything a hand
  holds at a relative grip point, the weapons now and the reins next. A hand's joint through its
  calibration is its grip frame; a held thing sits at an offset in it (`Attach`, `OffsetOf`,
  `GripFor`, `HandFor`); `SnapAlong` picks one of two authored offsets by the way along the
  handle, or the caller's fallback; `Blend` brings a thing into the hand eased, or along a
  Hermite curve that starts at its own speed; `GlideSeconds` is a catch's glide time.
- **`src/game/Weapon.h`** (namespace `tsv::weapon`): `WeaponDef` (the geometry `heldblade::Spec`,
  the class (`ThumbPress.h`), two `GripPose`s with `snapCos` 0.2 and `blend` 0.1 s, the
  default grip, the handle span (`TwoHand.h`), `meetReach` 15 cm, `throwScale` 1), `KatanaDef`
  and `TantoDef`, `WeaponState` (hand, grip, last grip), `FrameFromHand` and `HandOnWeapon`, and
  `DecideGrip`: the grip frame's Z along the weapon's, forward at 0.2 or more, reverse at -0.2 or
  less, else (across, not known, or a pull from afar that never met the handle) the weapon's
  last grip. No side in the rule.
- The poses are today's (made from `heldblade::InGrip`): over 7,200 random hands, both hands,
  both grips and the hilt's slides, `FrameFromHand` is `heldblade::FromHand` within 1.5e-7.

## W2: one grip rule for both hands, and the last grip

**Why (the owner, 2026-12-07):** "the force pull should respect the last grip you had on both
the katana and the tanto. And any other weapons that we add", and no "left hand, right hand
magic". Every pick-up from further than 45 cm (each force pull) took the hand's own default (the
katana forward in the right hand and reverse in the left, the tanto reverse in either), and the
dead band (within 60 degrees of across the handle) did the same.

**Now:**

- `g_weapons[2]` (the katana's and the tanto's `hand`, `grip` and `lastGrip`) replaces
  `g_katanaSide`, `g_katanaWay`, `g_tantoSide` and `g_tantoWay`. The last grip starts at the
  weapon's default (the katana forward, the tanto reverse) and is kept across release, drop,
  sheathe, pull, death and load; every take sets it.
- `GripAtTake` asks `weapon::DecideGrip`: the grip frame's Z along the blade at least 0.2
  (`snapCos`, the grab core's `across`; was `grip_axis` 0.5) is forward, at most -0.2 reverse;
  across, not known, or a hand that never met the handle is the weapon's **last grip**. A
  pick-up meets the handle only if caught or within `meetReach` 15 cm (was 45): a pull from
  further always brings it back in its last grip. No side in the rule (`OwnGripOf` is only the
  switch's fallback now; `dual_wield.txt off` and `nogripchoice` are unchanged).

**Log:** `grip: the katana TAKEN by the left hand: reverse (the hand never met the handle: its
last grip REVERSE; force pulled from afar)`, and `weapon: the katana taken by the left hand:
along 0.91 (forward pose 24 deg off, reverse 156); its last grip REVERSE; given REVERSE (force
pulled from afar)`.

**To test in the headset:** take the katana reverse (left hand, thumb toward the pommel), drop
it, force pull it with the right hand: it arrives reverse. Take it forward, sheathe, drop, pull:
forward. The same with the tanto. A hand across the handle at a take keeps the last grip.
`no_weapon_grip.txt`: the old hand defaults.

## W4: the release from the hand's real motion, and the catch at its flight's speed

**Why (bout 226):** "When you throw weapons between your hands, they float a little
unrealistically. They should have a bit more velocity [...] make sure that we're applying force
relative to the force of the user's hand."

**Now**, for every weapon (not on Jin's death, which keeps its fling):

- **Velocity:** fitted from the hand's last distinct samples (W0's history: the second eye's
  repeat is never a sample), a parabola over up to 5 samples within 110 ms, its slope at the
  newest sample, and never less than 0.9 of the fastest two-sample speed in the last 60 ms.
- **Spin:** the hand's own turn over the same samples, not the shown blade's (which Jin's arm,
  walls and his body hold back).
- **At the centre of mass:** the launch is `v + w x r` from the hand to the weapon's frame origin;
  the rigid body adds its own `w x com`, so its centre leaves at the hand's speed there (a reverse
  grip puts the centre on the other side). `WeaponPhysics.h` is unchanged.
- **Per weapon:** `WeaponDef throwScale` (1.0 for both now) times the speed and the spin. Gravity
  stays real (981 cm/s^2).
- **The catch:** the katana glides into the catching hand along a Hermite curve that leaves at
  its flight's speed, in `clamp(d / max(speed, 300), 0.04, 0.08)` s (was a standstill and at least
  0.23 s); the tanto goes on along its flight, the speed fading as it turns into the hand (its
  turn at least 0.05 s, was 0.16). A force pull from beyond 45 cm keeps its own glide.
- **The snap** (2026-12-07, the owner: "a little quicker when you hit the grab button"): a weapon
  taken within 45 cm (the katana, its scabbard, the tanto, its sheath) comes into the hand in 50
  ms (at the hand) to 80 ms (at 45 cm), `ForcePull.h SnapSeconds`, not over the pull's law (as
  long from 68 cm as from nearer: 0.16 to 0.23 s). A toss within the catch reach (25 cm, and 5
  more: it is coming) of a free hand makes that hand's press the catch's, whatever the grab
  hovers or a gadget's reach (`CatchTakesPress`). The CAUGHT line says how long the grip had been
  down: `toss: ... CAUGHT (its handle 18 cm from the wrist, 0.21 s after it was let go; the grip
  down 9 ms before the take)` (", held before it was let go" when it was).

**Log:** `throw: the katana released from the right hand at 412 cm/s at its centre of mass (the
hand 365, 5 samples over 89 ms), spin 7.9 rad/s, throw scale 1.00`; `throw: the katana's catch
glide 0.06 s, keeping its flight's 330 cm/s`; `throw: the tanto's catch glide 0.05 s (at least 0.05
to turn into the hand), keeping its flight's 290 cm/s`. W0's `throw: ... the filter ...` line still
comes with each release, for the comparison.

**To test in the headset:** toss each blade from hand to hand, gently and hard: it should leave
at the hand's speed and spin, arc under real gravity, and glide into the catching hand without
stopping in the air. `no_throw_release.txt`: the old filters and glides.

Not built: the catch assist (`catch_assist`, off by default in the design) and `XrSpaceVelocity`
(W4b).

## The collision layer: weapons meet, and every held weapon stops

**Why (the owner, 2026-12-07):** "make sure we have some sort of physics layer that allows weapons
to collide with each other even when you're dual wielding them, and they should also follow the
same rules that we've already built. They shouldn't pass through our own body, so on and so forth."
Before, only the FIRST held blade (`DualWield.h FirstBlade`: the katana whenever it is in a hand)
stopped at Jin (`SwordBody.h`) and at the world (`BladeTouch.h`, `physical_sword.txt`); the
second (the tanto beside it) passed through Jin, walls and the katana.

**Now** (`WeaponCollide.h`, no per-weapon code):

- **A shape for every WeaponDef:** its handle (pommel to guard) and three pieces of blade (guard to
  tip), capsules with the def's radii, its mass, its hand point (`ShapeOf`).
- **Two held weapons are a pair** (one in each hand). Each image the nearest pieces (blade on blade,
  or blade on the other's handle; never the two handles, the player's own fists) are pushed apart
  where they overlap, each by its share: the lighter weapon, and one in one hand rather than two
  (`kBothHands` 1.6), gives more (the tanto, 0.35 of the katana, about three quarters). The push is
  a plane for each weapon, solved as the world's stop is (turned round the hand, `physical_sword.txt`
  turn length, and moved), so the hand is drawn where its stopped weapon is.
- **Each on its own side:** the pair remembers which side of the other each blade was on, so a fast
  swing that would carry a blade through the other in one image stops at its near side. A push of
  more than 30 cm (or 69 degrees) lets them pass, as Jin's body does; taken across each other, they
  are not stopped until apart. Letting go glides back to the hands (0.12 s).
- **Clash or touch:** a new contact at 150 cm/s or more together is a clash: sparks where they met
  (`sparks.txt`), the clash ring in both controllers (`Clash.h`), and a recoil for each (`Recoil.h`,
  `recoil.txt`; the lighter and one-handed one more). Slower, a touch: the contact buzz in both hands.
  Off in the game's moves, a finisher, a pull, at a sheath, and when Jin is dead.
- **The same rules for every held weapon:** the stop at Jin, his scabbard, the tanto's sheath and a
  lying blade, and the stop at the world (walls, trees, props, the ground, `blade_layers.txt`) with
  its sparks, are each weapon's own now (`kKatanaSlot`, `kTantoSlot`), so the second held weapon
  has them too, in either hand. The arm rule is one for any weapon in either hand
  (`ArmStopsFor`): never the forearm of the hand that holds it or of its second hand (two hands, the
  katana's left on its hilt), never its own upper arm in reverse. A blade longer than the katana's
  lets Jin's body through only further (`swordbody::Shape most`; the katana and tanto unchanged).
- **A lying weapon:** a held tanto stops at the katana lying in the world, as the katana did at the
  lying tanto (bout 169). The lying one is not moved (`WeaponPhysics.h` unchanged).
- **Two-handing is untouched:** one weapon in both hands is no pair; its support hand never stops it.

**Log:** `collide: the katana x the tanto at 42 cm along, push 1.8 cm, clash (520 cm/s together)` for
each new contact (at most one in 250 ms; `along` from the katana's hand), and once a second while
held against each other (`... touch (held against each other; N lines held back)`);
`collide: the katana x the tanto: ON` / `off, <why>`; `collide: ...: let through, ...`. The second
blade's stops log as the first's: `swordbody: the blade stops at Jin himself: ON (the tanto)`,
`swordtouch: ON (the tanto)`, `swordtouch: the tanto: touching in ...`.

**To test in the headset** (with `dual_wield.txt` on, the katana in one hand and the tanto in the
other; `physical_sword.txt` for the world):

1. Cross the blades slowly: they stop at each other, the tanto gives more, both controllers buzz.
   Read `collide: ... touch`.
2. Strike the tanto with the katana, hard: sparks, the clash in both hands, both blades kick back
   and return. Read `collide: ... clash` and its speed.
3. Swing fast through the other blade: it stops on the near side, not through. Push on hard, far
   past it: it lets through (`let through`), and stops again from the other side once apart.
4. The tanto in either hand: bring it into Jin's belly, legs and the other forearm: it stops
   (`swordbody: ... (the tanto)`); into a wall or a tree: it stops (`swordtouch: the tanto:`).
5. Drop the katana, hold the tanto, push the tanto into the lying katana: it stops
   (`swordbody: the tanto met the other blade`); the katana does not move.
6. Two hands on one weapon (either): nothing changes from before; the support hand's forearm does
   not push the blade.
7. `no_weapon_collide.txt` in the game folder: the blades pass through each other, and only the
   katana (the first blade) stops at Jin and the world, as before; and none of the collision
   layer's (CollisionLayer.h): no enemy weapon in a pair, no lying enemy weapon in the way,
   today's thin shields and heavies.

## Scabbards as data: the tanto's sheath held as the katana's scabbard is

**Why (the owner, 2026-12-07):** "The tanto scabbard needs the same grip pose that the katana
scabbard has, and we can make that a part of the weapon system as we start to pull in kinds of
scabbards... The tanto scabbard should be gripped up close to the guard the same way the katana
is." The katana's scabbard snaps into the game's own left-hand grip (`NativeDraw.h HoldHand`,
measured 2026-12-01, verified); the tanto's sheath stayed wherever the hand happened to take it
(`Scabbard.h SheathHold`).

**Now** (`ScabbardDef.h`, next to `WeaponDef`): a scabbard is data: its mouth (0 on its Z, +Z in
toward its end), length, thickness, holster joint (the katana's 592, the tanto's 594) and the
hand's grip on it (the hand's joint in its space: wrist, fingers' way, how deep in the palm).

- **The katana's scabbard:** the verified grip, moved here unchanged (`NativeDraw.h`'s `kHold*` and
  `HoldHand` now read it; `native_draw_selftest` unchanged): the middle of the fingers 16.7 cm
  from the mouth.
- **The tanto's sheath:** the same grip scaled to it: the fingers' middle as far down its length
  as on the katana's (about 5.3 cm on a 28 cm sheath; never nearer the mouth than the fist's half
  width plus 0.5 cm, so the fist sits below the tanto's guard), the wrist nearer its axis by how
  much thinner it is (0.6 cm). Taken, it glides from where the hand took it into that grip in
  0.25 s (the katana scabbard's glide); picked up or pulled from the ground, it arrives in it.
- **One rule for both hands** (`Weapon.h ScabbardInHand`): the grip is authored as the left hand's
  (the game's); any hand gets the same place in its grip frame through its calibration (the left
  exactly as measured).

**Log:** `grip: scabbard the tanto's sheath by the right hand at 5.3 cm from the mouth (the katana
scabbard's grip, scaled: it glides there; the hand took it at 12.0)`; `grip: scabbard the katana's
scabbard by the left hand at 16.7 cm from the mouth (the game's grip: it glides there)`.

**To test in the headset:** take the tanto's sheath off the belt with the left hand, then with the
right: it settles in the fist up near its mouth, below the tanto's guard, as the katana's scabbard
sits in the left hand. Drop it and pick it up (or force pull it): it arrives in the same grip.
Draw the tanto from the held sheath and put it back. `no_weapon_grip.txt`: the sheath stays where
it was taken, as before.

## The dropped-weapon finder (weapon_finder.txt)

**Why (the owner, 2026-12-07):** "can we add a sort of UI similar to the little dot they show and
the little glowing dots? Whenever we drop a scabbard or a weapon, because right now they're almost
impossible to find in the tall grass. When they're on the ground, that orange highlight, it should
be lit up if you are in the radius of the game scene where the object exists."

**Now** (`WeaponFinder.h`, wired in `CameraProbe.cpp LightDropped`): every weapon or scabbard
lying in the world (the katana, its scabbard, the tanto, its sheath; a later WeaponDef or
ScabbardDef takes one more of `finder::kMost`) has:

- **A marker:** a small upright orange diamond with a hot middle, a little above it (25 cm, more
  far away so it never sits on it), drawn by the highlight's own pipeline filled
  (`glow::Glow::fill`, `shaders/highlight.hlsl` `info.z`), with no depth: it shows through grass
  and terrain. Projected in each eye with that eye's camera, so it sits at one depth. Its size is
  nearly constant in the view: 3 cm, held between 0.45 and 1.1 degrees of radius. Beyond the
  force pull's reach (2 m from a hand) it is steady at 0.55; within it, brighter and pulsing
  gently (0.75 to 1, every 1.4 s). Hidden while held, sheathed or being pulled.
- **Its orange highlight** for as long as it is in the loaded scene: 1 within reach (as before),
  `dim` (0.35) beyond it. Before, only the one nearest a hand, and only within reach.
- **In the loaded scene:** from its drop until it is taken or pulled, given back by a load, fast
  travel or Jin alive again (the scene it lay in is gone), or more than 1 km from Jin (marked
  again within 900 m).

`weapon_finder.txt` (on without it), words: `off` (no marker, the highlight within reach only, as
before), `size <0.5..3>` (the marker's size), `reach_only` (the marker and the highlight within
reach only), `dim <0..1>` (the highlight beyond reach). `no_highlight.txt` still turns the
highlights off; the marker has only its own switch.

**Log:** `finder: ON, a marker of size 1.00, the highlight 0.35 beyond the force pull's reach`;
`finder: the katana marked at 1.2 m`; `finder: the katana taken, its marker off`; `finder: the
tanto's sheath out of the loaded scene (a load, fast travel or Jin alive again)`; and, as before,
`highlight: the dropped sword lit (150 cm from a hand; bright within 200, the force pull's reach)`.

**To test in the headset:** drop the katana and its scabbard in tall grass and walk 10 to 20 m
away: a small orange diamond stays over each, the same size in the view, seen through the grass,
and each item's orange outline stays faintly lit. Walk back: within 2 m of a hand the diamond
brightens and pulses and the outline is bright. Force pull one: its marker goes. Do the same with
the tanto and its sheath. Fast travel with one dropped: `finder: ... out of the loaded scene`.
Then `weapon_finder.txt` with `size 2`, `reach_only`, `dim 0.6` and `off` (each read within a
second).

## Hand-to-hand H1 and H2: the bare hands, punches and arm guards

**Why (the owner, 2026-12-07):** "start building in the hand-to-hand combat and whether we should
couple it to the weapon system, because I want to be able to block and parry with the arm
guards". The research and plan: `build/housekeeping/captures/HAND-TO-HAND-RESEARCH-2026-12-07.md`
(H1 to H4). H3 (the launch) and H4 (the charged punch) are in the next section.

**Off by default:** `hand_to_hand.txt` in the game folder turns it on (the research leaves the
default open, so it stays off until the owner's headset test). Its words: `off`, `nopunch`,
`noguard`, `always` (the forearms guard anywhere, not only in front of him), `damage 0.15` (a
punch's share of the katana's hit), `jab 1.25`, `light 300`, `firm 700`, `hard 1100` (the fist's
speed scale, cm/s: 0.6, 1 and 1.5 of it), `reach 30` (cm), `soft 300`, `perfect 600` (the arm's
parry speeds, cm/s). Real hits (`real_hits.txt`) and physical blocks (`physical_blocks.txt`) must
be on.

**Now** (`Unarmed.h`, the weapon system's one rule for both hands):

- **The hands are a WeaponDef with no blade** (`HandsDef`: `bladed` false, nothing to grip or
  throw): the knuckles are its hit segment (5 to 10 cm from the wrist along the fingers, 4.5 cm
  round), the forearms its guard surfaces (the elbow to 3 cm past the wrist, 5 cm round), from
  Jin's posed arms (what the player sees).
- **A fist per hand:** grip plus trigger on an EMPTY hand (no katana, tanto, scabbard, sheath,
  gadget, rein, bow or pull), each hand on its own: the left fist works with the katana in the
  right. Without the file, as before (both hands empty).
- **The punch:** a closed fist moving at `light` or more against Jin's own motion casts rays
  from its knuckles, as a held scabbard does, and goes through the scabbard's blunt-hit path
  with the katana's game object as the weapon (so it works sheathed): people only, never an
  ally, each person once per punch, at most four. Its amount: the katana's hit x `damage` x the
  fist's own speed scale (fists move 3 to 10 m/s, blades 16 to 53) x 1.25 for a jab along the
  fist's way x the body part (the head twice, the legs 0.75).
- **The arm guards:** each forearm in front of his torso and above his hips meets an enemy's
  attack within `reach` cm (the blade's 60 halved; a pole's 15% further). Which of his guards
  meets it is the collision layer's rule (`PickGuard`): the nearest of the blade, the held guard
  and the forearms that met it, so a blade nearer the attack keeps it. A forearm swung into the
  attack at `soft` or `perfect` cm/s where they meet is a soft or a perfect parry (the blade's
  rule: into the attack, not along it; no turn test); held still, a block. A forearm whose hand
  holds something only blocks.
- **No LB with the katana stored:** LB would draw the katana into his hand, so an arm's guard is
  met by the mod itself (no damage, sparks, the clash in the controllers; no blade is pushed
  back). With the katana in a hand and `game_parry.txt`, an arm nearer the attack than the blade
  presses LB as the blade would, for the game's own block or parry.

**Log:** `punch: right hit 1A2B3C4D at 640 cm/s, amount 5.5 (a jab to the body at 120 cm, 80.00
health; the katana's 40.0 times 0.15, the fist's scale 0.94)`; `armguard: left parried 1A2B3C4D
(14 cm along the forearm): a soft parry, 11.2 cm apart, the arm's swing 410 cm/s, the mod meets it
(the blade: none in the hand, -1.0 cm)`; `armguard: left blocked ... LB for the game's guard (the
katana is in a hand), 120 ms before they meet`; `hand-to-hand: ON (hand_to_hand.txt): punches
ON ...` at load; `armguard: the forearms guard (hand_to_hand.txt): ON ...` when it turns on.

**To test in the headset** (`hand_to_hand.txt`, `real_hits.txt`, `physical_blocks.txt`):

1. Katana sheathed. Close a fist (grip and trigger) and jab and hook an idle bandit, five punches
   with each hand: read `punch:` (speed, amount, jab or hook). A slow push does not hit.
2. Katana in the right hand: close the left fist and punch: it hits (`punch: left`).
3. Katana sheathed, raise a forearm in front of you into ten attacks, held still: `armguard: ...
   blocked`, no damage, no katana drawn. Then swing it into them: `parried`.
4. Arms hanging at your sides: an attack is not blocked by them.
5. Katana in the right hand, block with the left forearm nearer the attack than the blade: the
   `armguard:` line; with `game_parry.txt` it says LB went to the game.
6. Without `hand_to_hand.txt`: no `punch:` or `armguard:` lines, and the fist only with both
   hands empty, as before.

## Hand-to-hand H3 and H4: the charged launch punch

**Why (the owner, 2026-12-07):** "it's both triggers where the gourd is ... as long as you start
both triggers and then you move it to where the gourd is, that's when the effect starts to build,
and you'll feel the controllers vibrate ... once it hits max vibration, that's max power, and then
you need to punch with your right hand to any enemy ... it should one hit kill them ... but it
should send them flying while it does it. And this should only one hit kill normal enemies, not
elites or bosses." (`captures/HAND-TO-HAND-RESEARCH-2026-12-07.md`, "OWNER DECISION".)

**On with `hand_to_hand.txt`** (with its punches); `nocharge` turns it off. Its words:
`charge_time 1.5` (s from nothing to MAX in the zone), `zone 25` (cm round the gourd), `window 4
1.5` (s MAX waits for the punch, then s it takes to fall to nothing), `launch 6 0.6` (m the launch
pushes him, then in how many s).

**The gesture** (`Charge.h`, in this order; triggers only, no grips: nothing is rewired):

1. Both TRIGGERS down, anywhere, both hands empty: armed. Pressed with both hands already at the
   gourd, it waits until one leaves (triggers first, then the zone).
2. Both hands into the loose zone round the gourd on his right hip (`zone` cm round it, from 0.6
   of that below to 1.6 above, so it may sit higher; always right of his middle, never the clap's
   place): the charge builds over `charge_time`, both controllers buzzing harder with it, and both
   hands close into fists. Out of the zone before the top, it falls back.
3. MAX: the strongest buzz, the wind round him and a long pulse (Mushin's gust, `MushinWind.h`).
   It waits `window` s wherever the hands go, then falls over the second number (back in the zone
   it builds again).
4. A RIGHT-hand punch that lands at MAX (the H1 punch, at `light` or faster): a normal enemy dies
   of it (his health and one); an elite or a boss (`EliteBoss.h IsEliteOrBoss`: the game's elite
   and duelist flags and the named story and Legends bosses) takes a strong hit (twice the
   katana's, through his guard, and his guard broken) and no one hit kill. Both are launched. Every
   person that one punch meets (up to four) is, and no later punch. A sharp pulse marks it (the
   lightning's placeholder, as Mushin's).
5. Letting go of either trigger before the punch cancels it, as do a hand that takes something,
   riding, a menu, a cutscene and Jin downed. After a charged punch, let go of a trigger and press
   both again for the next.

**The launch** (`Launch.h`, `RoomMove.cpp`; the game has no launch call): his next position in
his own move commit gets a push along the way from Jin to him (as the finisher pull's), `launch`
m over its seconds, eased out, up to four people at once. A ray at his hips ahead of him finds a
wall (`CastSolid`, or a deferred ray on the game's threads), and the push stops 40 cm short of it;
at a ledge it goes on. The game's own knock-back is not measured yet: 6 m is the guess for about
double it, and each flight's log tells what really happened so it can be set.

**Log:** `charge: armed (triggers): ... the left palm {..}, the right IN {..} (forward, left, up cm
from his hips; the gourd {3.7, -23.3, -5.7}, the zone 25 cm)` (and once a second while armed, to
tune `zone`); `charge: charging 25%`, `50%`, `75%`; `charge: MAX: ...`; `charge: cancelled (a
trigger let go)` (or the hands left the zone, the window ran out, a hand holds something, riding,
a menu, a cutscene, Jin is down); `charge punch: right hit 1A2B3C4D (normal Skirmisher, archetype
0, flags 04000225, most health 80) at 900 cm/s: KILLED, 81.0 into 80.00 health (...)`; `launch:
1A2B3C4D (normal Skirmisher) pushed 6.0 m in 0.60 s ...`; every 0.1 s `launch: 1A2B3C4D 0.20 s:
380 cm along (the push 380, the game's 0), ... height N`; `launch: ...: a wall 3.2 m along his
way`; at the end `charge punch: 1A2B3C4D normal Skirmisher killed, travelled 5.8 m (... the push
5.6 of 6.0 m in 0.60 s; the game's own 0.2 m; the fastest 1980 cm/s; followed 1.10 s)`.

**To test in the headset** (`hand_to_hand.txt`, `real_hits.txt`; katana sheathed, hands empty):

1. Press both triggers away from the hip, then bring both hands to the gourd: `charge: armed`,
   then `charging` and the buzz rising, then `MAX` with the wind and the strongest buzz.
2. Punch an ordinary bandit with the right fist: `charge punch: ... KILLED`, he flies; read
   `travelled N m` (the owner's calibration of `launch`).
3. The same on an elite or a boss: `not killed`, `an elite or a boss: a strong hit`, launched.
4. Punch next to a wall: `a wall ... along his way` and the push stops short of it.
5. Let go of a trigger at MAX: `charge: cancelled (a trigger let go)`. Press the triggers with the
   hands already at the hip: no charge until a hand leaves and comes back. Wait out `window`:
   `the window ran out`.
6. A clap (the VR menu) and a gourd taken with the grip still work as before.

## Hand-to-hand as a weapon class (HandWeapon.h)

**Why (the owner, 2026-12-08):** "H2H combat can be added to the weapon system class; we will add
weapons for it like iron claws and gauntlets with retractable blades."

**Now** a weapon worn on the hands is a `weapon::HandWeaponDef` (`src/game/HandWeapon.h`), data
only:

- its `WeaponDef` (`WornDef`: no blade to hold, no grip, no throw);
- its **strike surfaces** (up to 4): a capsule along the fingers from the wrist, its share of the
  katana's hit, its jab bonus, edged or blunt, and the retractable blade it belongs to (or none);
- its **block surfaces** (up to 2): a capsule along the forearm, its reach, and the arm speeds of
  a soft and a perfect parry;
- its speed band (light, firm, hard: 0.6, 1 and 1.5 of a strike), its stagger (from what speed,
  one a person how often), its guard wear and its haptics (the buzz's least and span);
- its **retractable blades** (up to 2): seconds to extend and to retract, in or out at first. A
  blade's strike surface is live only while the blade is out, and only as long as it is out
  (`BladeState`: `Extend`, `Retract`, `Toggle`, `Update(dt)`; `SurfaceNow`).

One set of rules serves every hand weapon: `ScaleAt`, `StrikeAmount`, `StrikeWear`,
`StrikeStaggers`, `StrikeFeel`, `GuardGrade` (the arm guard's block, soft and perfect parry) and
`StaggerQuiet`.

- **The bare hands** are `unarmed::BareHands(config)`: the knuckles (one strike), the forearms
  (one guard), no blade, `hand_to_hand.txt`'s numbers as the def's data. The punch
  (`RealHit.cpp PunchMeet`: amount, wear, stagger, buzz), the arm guard's grade
  (`BlockHit.cpp MeetArms`) and the knuckles' and forearms' capsules (`CameraProbe.cpp`) go
  through the def. `unarmed::PunchAmount`, `PunchWear`, `PunchStaggers`, `PunchFeel`,
  `SpeedScale`, `ArmGrade` and `StaggerQuiet` are now thin calls into it. Nothing a player feels
  changed: `hand_weapon_selftest` compares the rules bit for bit with frozen copies of them as
  they were (3da9bf4) over thousands of speeds, heights, guards and crossings.
- **Stubs, not equippable** (`equippable` false, no mesh, behind no switch): `IronClawsDef` (three
  edged claws to 22 cm past the wrist, 0.8 of the katana's hit, the knuckles too, the claw's
  back guarding 35 cm) and `GauntletDef` (armoured knuckles at 0.6, a wrist blade at 1.0 that
  extends 30 cm in 0.12 s and retracts in 0.18 s, a plate guarding 40 cm that parries at 280 and
  560 cm/s). The selftest runs both through the same strike, wear, stagger, buzz, guard and
  capsule paths as the fists.

**Next:** equipping one (a mesh on the hand, a slot in the weapon state), and the blade's
extend and retract on a gesture.

## Hand-to-hand: the perfect arm parry, then Jin's launching kick (parry_kick.txt)

**Why (the owner, 2026-12-07):** "If you get a perfect parry with hand-to-hand, when you swing your
arms, Jin should do that kick that he does to launch enemies, and the enemies should get launched
with that kick." Research and plan: `build/housekeeping/captures/H2H-PARRY-KICK-RESEARCH-2026-12-07.md`
(P0: probes K0 and K1; P1: the mod's kick). Built here: the P0 probe (logs only) and P1.

**Off by default.** `parry_kick.txt` in the game folder turns on the mod's kick; the word `probe`
makes it log only. It needs `hand_to_hand.txt` (the arm guards), `real_hits.txt` and
`physical_blocks.txt`. Its words: `off`, `probe`, `ask` (with `probe`: also ask the game's kick by
key at him, probe K2), `key C558A7367555F00A` (the Typhoon Kick), `window 1200` (ms after the
parry), `after 120` (ms: the parry's own follow-through is no kick), `swing 700` (cm/s of the
fastest forearm against Jin's root), `cone 60` (degrees off him: Jin's facing and the swing's
flat way), `reach 2.5` (m), `damage 2` (of the hardest punch), `launch 4 0.5` (m, s).

**The rule** (`ParryKick.h`, `RealHit.cpp ParryKickUpdate`):

1. A **perfect arm parry** arms it (`blockhit::LastArmPerfect`, on either path: the mod meets it
   with the katana stored, or LB for the game's guard with it in a hand). A short buzz in the
   parrying hand says it is ready (not with `probe`). Only the man parried can be kicked.
2. Within `window` ms (not in the first `after` ms) a forearm swung at `swing` cm/s or faster
   toward him (a swing mostly up or down counts by Jin's facing alone) kicks, once per parry.
3. He must be alive, a person, no ally, within `reach` and in front of Jin. Not during Mushin, a
   standoff, a game move, or the game's slow motion after a blade parry.
4. **The kick** (no game move, so Jin's body stays the player's and the view does not move): the
   hand weapon's hardest strike (the bare hands' knuckles at `hard`, `HandWeapon.h`) times
   `damage`, through his guard. By his rank: a normal enemy plays his own Stun reaction and is
   launched `launch` m (the charged punch's launch, `roommove::Launch`, which stops short of
   walls); an elite's guard is broken (his Break reaction) and he flies half as far; a boss or a
   duelist only staggers (no launch). A hard pulse in the kicking hand and a short one in both.
   The swing that kicks is no punch on him too, and spends no charge.

**Log:** at load `parry kick: ON (the mod's kick) (parry_kick.txt): a swing of 700 cm/s 120 to
1200 ms after a perfect arm parry, ...`; `parry kick: ARMED by a perfect left arm parry of 1A2B3C
(the mod met it, the arm's swing 640 cm/s) ...`; once per reason `parry kick: not yet: he is
beyond reach (...)`; `parry kick: NO kick: the window ran out (... the fastest yet 520 ...)`;
`parry kick: KICKED 1A2B3C (normal Skirmisher, ...) with the right arm at 910 cm/s, 1.4 m away, 430
ms after the parry: 37.5 into 80.00 health (...); his Stun reaction; launched`, then the launch's
own `launch:` lines and its end line (still named `charge punch: ... travelled N m`). With `probe`: `parry kick (PROBE): WOULD kick ...`; with `probe ask`: `parry
kick (probe K2): asked the game's kick C558A7367555F00A at ... the game said YES (reason 123)` and,
0.5 s later, `... the katana's move ... (CHANGED / the same), the katana IN A HAND / stored`.

**To test in the headset.** Do them in this order; each step's log lines are what to read.

- **P0 / K0 (no build, flat game, pad in hand):** with `record_states.txt` and `pair_trace.txt` in
  the game folder, in the Wind stance hold Y on an enemy for the Typhoon Kick, 3 times; then do
  any other kick of Jin's you mean by "that kick", 3 times. Read the `ability: JIN asks` and
  `move: JIN starts move key` lines: is the kick's key `C558A7367555F00A`?
- **P0 / K1 (no build):** copy `mushin.txt` aside, add `strike dive` and
  `dive key C558A7367555F00A` to it, and do Mushin's draw-cut toward an enemy, 3 times in the Stone
  stance and 3 in the Wind stance. Read `Mushin: ... the dive STARTED ... Jin's move K`, or the
  asks refused. Put `mushin.txt` back afterwards.
- **P0 / K6 and the probe:** `hand_to_hand.txt` plus `parry_kick.txt` containing `probe`. Katana
  sheathed, swing a forearm hard into 10 attacks: count `parried ... a perfect` against `a soft
  parry` in the `armguard:` lines (if perfects are rare, lower `perfect` in
  `hand_to_hand.txt`). After each perfect (`parry kick: ARMED`), swing either arm at him within
  about a second: `parry kick (PROBE): WOULD kick ...`, and nothing happens to him. Swing away from
  him once, wait it out once: `not yet: the swing does not go toward him`, `NO kick: the window
  ran out`.
- **P0 / K2:** `parry_kick.txt` with `probe` and `ask` (both words). Katana sheathed, 5 perfect
  arm parries each followed by a swing: read `parry kick (probe K2): ... the game said YES/no` and
  the 0.5 s line: did Jin kick, did the katana come into his hand (`IN A HAND`), and did the view
  move? Then remove `ask`.
- **P1, the mod's kick:** `parry_kick.txt` empty (no `probe`). Perfect-parry an ordinary bandit,
  then swing an arm at him: he takes a strong hit, staggers in his own stun, and flies about 4 m
  (`parry kick: KICKED`, then the launch's end line, which is still named `charge punch: ... travelled N m`). Do it 3 times in the open, once next
  to a wall (he stops short of it) and once next to a ledge (he goes over). Then once on an elite
  (`his guard BROKEN`, about 2 m) and once on a boss or in a duel (`a stagger`, no launch).
  Check that a blade parry with the katana drawn (the game's slow motion) never kicks.
- Say how it felt: the window (1.2 s), the swing speed (700), the distance (4 m).

**Next (P3, not built):** Jin's real Typhoon Kick as a game move (`kick_move on`), only if K1 and
K2 show the game starts it without drawing the katana, and K5 shows it is comfortable.

## Either hand pulls alike: the press-aware contest (2026-12-10)

**Why (the owner, 2026-12-10):** "Like I had to do left hand to force pull it when left or right
hand should pull it", and later "Force pull needs to be as good in the right hand as it is in the
left hand ... there are some angles where it'll still fight with you."

**Evidence** (tsushimavr.log, 13:30:12 to 13:30:20): six right presses at an enemy's saber 108 to
157 cm away, every one `an enemy's saber: the other hand takes it`; at 13:30:21 the LEFT press
took it (`pull: the left grip takes enemy weapon 30FA11B8200 ... 183 cm`). `ChooseBoth` gave
each thing to the hand that scored better, pressing or not: the idle left hand pointed at the
saber a little better (15 to 21 degrees off against the right's 20 to 41), so the right hand's
press never had it. The pure rules were already mirror-exact (force_pull_selftest TestMirror);
the asymmetry was in what was fed to them.

**Now:**

- `ChooseBoth(..., pressing)` (ForcePull.h): a hand that presses always keeps its target over one
  that does not; neither pressing, each hand keeps its own best (no press takes it, and a claim
  read one image late, as the katana's and the tanto's are, is then the presser's); both pressing,
  the plain contest. Wired with this image's presses for the whole table and the mod's own four.
- One body list for both hands (`NearestOnBody`, AtBodyRegrip): the right hand counted the
  katana's hilt and the tanto's handle as "a handle on his body", the left did not. With
  dual_wield.txt's `left`, the left now counts the same two (the tanto's handle on the belt and
  LeftHold's distance to the hilt), besides its own scabbard, the sheath and the gadgets.
- `Fights` and a log line for every press that pulled nothing while a thing in reach was refused
  for the aim, the body or the other hand:
  `pull: FIGHT: the right press pulled nothing (the hand 9 cm from a handle on his body): an enemy's saber: aim too wide (154 cm; pointing 52, reach 48, best 48 over 45)`.

**Tests:** force_pull_selftest TestPressing (the 13:30 scene for each hand as the presser: the
plain contest reproduces the bug, the press-aware one gives it the presser, either hand),
TestBodyAndFight. **Headset:** untested.

## Enemy weapons inherit the weapon system (2026-12-10)

**Why (the owner, 2026-12-10):** "It should be inheriting the weapon system class, but I'm seeing
it doesn't have grips, the correct grips ... And then the grab anchors, same thing ... it should be
something that is decoupled from the actual weapon, so when we instantiate these weapons, they can
inherit those properties from the class."

**Evidence:** every enemy take today came out forward: `the right grip takes enemy weapon
30FA8C00000 (type 8, saber, 220 cm): forward grip (the hand never met the handle: its last grip,
along -0.28)`. A pull from afar keeps the weapon's last grip (W2), but every enemy weapon shared
ONE static last grip in CameraProbe.cpp's TakeLent, Forward until a near take changed it; the hand
always held it at its origin (enemy_weapons.txt `slide`), wherever it closed on the handle; and
the class numbers were three switch statements.

**Now:**

- `ForeignWeapon.h kClasses`: one row per class (katana 7, sabers 8 and 9, elite sword 49): names,
  damage and weight shares, guard and pommel, default grip, `snapCos`, meet reach, throw scale.
  `Make` turns a row and the game's box into a `weapon::WeaponDef` with both grips allowed. A new
  class is a new row; spears and the rest (E4, E5) add rows with their own geometry.
- Grab anchors are weapon-system data (`Weapon.h GrabAnchor`, `WeaponDef::anchors`), made from a
  def's handle by `DefaultAnchors` (the katana's hilt and the tanto's handle get theirs the same
  way; nothing reads those two yet, their verified paths are unchanged). `PickAnchor` gives, for
  the palm in the weapon's own frame, the anchor and the fingers' middle on it (a whole fist on
  the handle, `kGuardRoom` under the guard), or its authored place when the hand never met it.
  The enemy take holds the weapon where the hand closed (`AskTake(..., holdAt)`), and logs
  `grab: an enemy's saber anchor handle at -6.0 cm along it (where the hand closed; the palm 1.2 cm off it; its handle -22.0 to 8.0 cm)`.
- The last grip a pull falls back on (`LastGripFor`, `LentGrips`): the weapon's own once taken
  (kept per game object, eight at a time); a weapon never taken before, the grip this hand last
  took ANY blade with (the katana, the tanto, an enemy's: `g_handLastGrip`); else its class's
  default. The `pull:` line says which.

**Tests:** foreign_weapon_selftest TestInherits (every row makes a def with both grips and an
anchor; DecideGrip forward, reverse and the pull's last grip on each; PickAnchor on the handle,
under the guard, never met; the held def slid to the anchor; LastGripFor and LentGrips).
**Headset:** untested.

## Enemy weapons: forward grip by default, two-hand traits (2026-12-15)

**Why (the owner, headset):** "Some enemy weapons are grabbed wrong: big brute swords are grabbed
upside down when they should be in forward grip. Reverse grip should be an option. And it was
missing the 2-hand trait, so it's not inheriting the right class."

**Evidence** (tsushimavr.3.log): `07:53:23.445 pull: the right grip takes enemy weapon 45627FF1E00
(type 49, elite sword, 141 cm): reverse grip (the hand never met the handle: its last grip, along
-0.96; its last grip reverse, this hand's last blade grip)`; the right hand had held the tanto
(`tanto right/reverse`, its default grip), so the pull fell back on the tanto's reverse, and the
five later takes of that sword kept it (`this weapon's own`). Its axes were not flipped: drawn, a
type 49 sits in joint 632 at its origin with its X along the hand's, as a saber does, its blade
along +Z (boxes -14..77 and -27..108). No sword row was two-handed (`steersWithBoth` was only
set for poles and heavies), so a second hand on any taken sword did nothing.

**Now** (`ForeignWeapon.h`):

- Rows carry traits: `twoHand` (both hands steer it, through the poles' `PoleTwoHand`),
  `minLength` (a row for a type from that box length on) and `cls` (its weapon class). The katana
  7 and the elite sword 49 are two-handed; type 49 from 115 cm on is the brutes' greatsword
  (`kGreatswordClass`, two-handed, weight 1.8 and damage 1.3 of the katana's). Sabers 8 and 9 and
  the shields stay one-handed; every pole and heavy is two-handed by its row.
- `ChooseGrip`: the grip a take falls back on (a pull, a hand across the handle) is
  `enemy_weapons.txt grip forward|reverse|auto` (forward by default), never another blade's; this
  weapon's own last grip still holds; a hand meeting the handle clearly one way still snaps to that
  grip. `grip auto` is the old rule.
- One line per take: `pull: the right grip takes enemy weapon ... (type 49, elite sword, 135 cm box,
  from 141 cm): forward grip (the hand never met the handle: its last grip, ...; it falls back on
  forward: the forward grip (enemy_weapons.txt grip forward)); class an enemy's greatsword:
  TWO-HAND (both hands steer it), sword, ...`.

Not takeable yet (no row): hook swords 44/45, the grenadier's dagger 46, the fire lance 47, the
torch 54 (rows added the same day, below).

**Tests:** foreign_weapon_selftest TestTraitsAndGrip. **Headset:** untested.

## Enemy weapons: the remaining types, and the Oni's (2026-12-15)

**Why (the owner):** "Research and implement the Oni weapons and the remaining weapons."

**The Oni's weapons (research).** The Oni carry no weapon types of their own. The game's table of
80 carried-thing types (`WeaponTypes.h`, read from the exe) has no kanabo, Oni bow or Oni blade;
the exe's strings name Oni archetypes, kills, masks and attacks (`OniArrowMortar`,
`OniShieldMolotov`, `OniAura`, `OniCharge`), never an Oni weapon. In single player the Oni are the
game's Mongol fighters given an Oni archetype (`legends::CallOni`), so each keeps the Mongol's
weapon, and the logs show it: an OniArcher (63) died with a saber 8 and a Mongol longbow 20, an
OniBerserker (64) with a spear 15, an OniShieldman dropped a round shield 17 (`gear: ... dropped by
... (oni, OniShieldman; ... his weapon type 17)`). The OniBrute keeps the brute's mace 33 (the
kanabo class) or heavy axe 50. All of these already had rows, so the Oni's weapons drop and can be
taken exactly as the Mongols' do. The genuine Legends kinds (`brute_oni`, `oni_berserker`) never
get a person from the pools, so their own prefabs' weapons are not seen.

**Now** (`ForeignWeapon.h kClasses`), a row for every remaining enemy-held type:

| Type | Class | Hands | Hit / weight (x katana) | Collision layer |
|---|---|---|---|---|
| 44, 45 hook sword | `kHookSwordClass` | one | 0.9 / 1.0 | blade, steel |
| 46 grenadier's dagger | `kDaggerClass` | one | 0.6 / 0.4 | blade, steel; its blade runs down the fist (box -37..10), so the def is turned round (`BladeLow`, `Foreign::flipped`) |
| 47 fire lance | pole (`kPoleClass`) | two | head 0.8, thrust 1.2, haft 0.4 / 1.6 | pole, steel head on a wooden haft |
| 54 torch | `kTorchClass` | one | 0.5, every hit a blunt blow / 0.6 | blade, wood |

All default to the forward grip; the one-hand ones allow reverse. The torch sets no one alight (the
mod has no call that does; its hits are plain blows). Bows (19, 20) and thrown ammo (21, 27, 52)
stay untakeable. A gear katana still rides only on a sword (the two-word `Takeable`). The take's
line now also names its collision layer: `...; collision layer blade, wood on wood`.

**Not done:** the held VR bow and the kunai in the hand are still off the collision layer: neither
is a weapon def, and each needs its own slot in the stops (`TouchSwordWorld`, `StopSwordAtBody`),
which is a feature of its own, not a row.

**Tests:** foreign_weapon_selftest TestRemainingRows. **Headset:** untested.

## Two slots, two hands: enemy weapons (2026-12-17)

**Why (the owner, bout 368):** "got stuck in my hand when try to stow it with a weapon already
stowed". The log: a saber on the back, a round shield in the left hand. Four presses for the saber
were refused ("a weapon already taken"); letting the shield go at the shoulder swapped the saber out
of the one slot into the open left hand, where it stayed 6 s. One slot served the back and the
forearm, and one holder served both hands.

**Now** (`BackSlot.h`, `ForeignWeaponGame.cpp`):

- **Each hand has its own** (`HandState g_hand[2]`): two taken weapons at once, any two, one per
  hand, from the back or off the ground. Each has its own glide, weight, stops (`kForeignSlot`,
  `kForeignLeftSlot`), recoil pair and grip watch in CameraProbe.cpp. A pole's haft takes the other
  hand only when that hand is empty. With an enemy's blade in each hand the right one is the first
  for real hits, the left the second (`RoleOf`).
- **Two slots** (`backslot::Slot`): a weapon's and a shield's, both on the back. Slinging into one
  never touches the other. Both are let go to and taken from behind the right shoulder, as before;
  with both full the right hand takes the weapon and the left the shield (`TakeFrom`). A shield may
  also be let go behind the left shoulder (`LeftZoneDistance`): the bow there needs a press.
- **The stowed shield** lies flat across the back, its outer face out, upright (`PlaneOf`). It was on
  the left forearm first (the owner, bout 369: "its stowed backwards on the left arm, or you can just
  stow it on the back to avoid confusion of it actually being equipped"), and it does not guard
  there. A slung weapon hangs over it (`SlungFrame`'s `over`). Its axes and sizes are measured from
  the game's meshes: +Y the handle's side, X along the handle's bar, Z across; the tall shield 126 cm
  along X (the rings at +X), 83 across and a hollow 33 deep, the round one 62 with a dome 17 deep (the
  cutout at -X). By the same meshes its place clears a modeled body by 10 cm, and the bow and the
  quiver by 1 to 2 cm, on foot and in the saddle (there the tall one's lower end still reaches the
  horse's back: it is too long). Crouched it is lifted off the ground (`kOverGround`). Live words in
  back_slot.txt: `shield_offset`, `shield_lean`, `shield_saddle_offset`, `shield_saddle_lean`,
  `round_shield_offset`, `round_shield_lean`.
- **Out of the view when near** (`BowView.h` `NearView`): within 22 cm of the eye the stowed shield is
  left out of the player's own view by the bow's draw skip (its shadow stays), shown again past 28.
- **A swap in the same slot** (`SlingInto`): the new one goes on and the old one falls, as the hand
  that slung is open. It comes into that hand only if its grip is closed again.
- **Nothing stays in an open hand** (`GripHold`): every weapon that comes into a hand counts as
  gripped, so an open grip lets it go at once; and a watchdog lets go after 250 ms of an open grip
  in a tracked hand, whatever release was missed. A hand that is not tracked keeps its weapon, as
  the katana's does, until it is seen again.
- **Shields guard by side** (RealHit.cpp `g_shield`): one in each hand, each its own. With a shield
  in each hand the right one bashes.
- **The record** (`Equipment.h Snapshot::slung[2]`): both `mounted back`, two items of the same
  format; an older record's shield on `wrist_left` is read as on the back.

**Log:** `foreign: two taken weapons at once: an enemy's round shield in the left hand, an enemy's
saber to the right`; `foreign: back slot: SWAP: ... falls from the back: the right hand is open`;
`foreign: WATCHDOG: ... with its grip open for 250 ms: let go`.

**Tests:** two_slots_selftest (ForeignWeaponGame.cpp itself against stand-ins for the game's code:
bout 368 from start to end), backslot_selftest, foreign_weapon_selftest. **Headset:** untested.

## Death release: every held weapon let go at once (2026-12-10)

**Why (the owner, 13:37):** when Jin dies, every held weapon (the katana, the tanto, an enemy's
weapon) is let go at once like released grips, flying out with the hand's velocity and spin.

**Evidence** (tsushimavr.log): `13:37:26.288 real hit: Jin is DOWNED` (life state 2: the game may
still revive him; nothing changes), `13:37:30.625 real hit: Jin is dead: no hits, and his right
hand lets go` (life state 3), `13:37:31.842 game menu: screen 77 MissionFail: SHOWN`. No `drop:`
line followed: the katana stayed in his hand (`sword: 637 hand=1` at 13:37:31.014). Its machine
(NativeDraw.h State::Held) only drops on a grip release seen with the hand known, and the death
cleared the grip while his arms were the game's. W4 also skipped the death on purpose for every
weapon (no hand motion, the old fling only).

**Now:** at the death (life state 3, RealHit.cpp's `g_dead`, 1.2 s before the MissionFail
screen):

- the katana: `SwordDraw::Input::death` drops a held sword at once, whichever hand, known or not;
  its launch is W4's (the hand's fitted velocity and spin), with the bout-203 fling on top;
- the tanto: as before it falls on `dead`, now launched by W4 too;
- an enemy's weapon: `MustLetGo` lets it go on the death (as before), now launched by W4;
- one line as he dies (`ThrowRelease.h DeathEdge`, `DeathList`):
  `death: Jin died: let go of the katana (right hand), an enemy's saber (left hand) at once, each with its hand's own motion (W4)`,
  then each weapon's own `throw:` and `drop:`/`LET GO` lines.

**Tests:** native_draw_selftest (a lost hand alone keeps the sword; the death drops it, the grip
held and the hand lost), throw_release_selftest TestDeath. **Headset:** untested.
