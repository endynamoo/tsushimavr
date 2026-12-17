# The grab system: one rule for both hands

> **Status (2026-12-10):** Built. The selection (`grab_system.txt`) is on in the shipped defaults since 0.2 (2026-12-09). Not separately confirmed in the headset; the grips it drives are ✅ in the README.

The owner, 2026-12-06: "For the physical gripping system, you need to research and implement a
system that gives modern VR equipping controls. We can't fake this system. With left hand,
right hand magic."

Today's grabs are many special cases, most of them tied to one hand: the right grip chooses
among the katana, the tanto and a gadget, the left among the scabbard, the sheath, the bow and a
gadget, each with its own list, order and reach; the katana's draw knows its hands by index;
the left hand's draw from the scabbard needs its own test of where its fist is; the default
grip is a rule per hand. The grab system replaces them, in phases, with one model and one rule
for either hand. The research and the design are in
`build/housekeeping/captures/VR-EQUIP-RESEARCH-2026-12-06.md` (section 1 maps today's code and
every hand-specific rule, section 3 is the design, 3.9 the phases). This page is what is built
from it, in our own words.

**Clean room.** The design note was written from public sources only (talks, interviews,
official and modding docs, permissively licensed frameworks' documentation). This code was
written from that note only: no other game's files or code were looked at.

**Status (2026-12-06): phases 0 to 3 are built and selftested; none of it has been in the
headset yet.** By default nothing a player does changes: the shadow only logs. The selection is
behind `grab_system.txt`. (Since 0.2, 2026-12-09, `grab_system.txt` is in the shipped defaults,
so the selection is on.)

## The model (`src/game/Grab.h`, pure, `grab_selftest`)

Space: Jin's model space, cm, +X forward, +Y to his left, +Z up.

- **Item**: a thing that can be held (the katana, its scabbard, the tanto, its sheath, the bow,
  the quiver, the gourd, the kunai, the sticky bomb, the smoke bomb). Its frame, its state
  (`Absent`, `InSlot`, `Held`, `Loose`, `Pulling`, `Consumed`), the body part its slot rides on,
  which hand holds it, whether a second hand may hold it too, and up to three handles.
- **Handle**: a segment in the item's own space (a point is a segment of length 0) with a radius;
  the ways it may be held (forward, reverse) and its default way for a fist that lies across it;
  a roll rule (fixed: the katana's oval hilt keeps the edge on the knuckles' side; free: the
  item keeps the roll it had in the hand); a slide range; a role (primary, secondary, pinch,
  action); a reach; a priority (a tie-breaker only); a context bias (data, e.g. the tanto while
  crouched); and a hand mask that is only ever a declared **engine limit** (the bow: the game
  shows it only in the left hand). Its `to` end is the guard's: a thumb toward it is forward.
- **Hand**: the same struct for both hands: the palm's centre (where a held handle's axis
  passes through the fist), the fist's axis (from the little finger to the thumb), the palm's
  normal, the speed, what it holds. It is built once per side from that hand's own measured
  grip (`MakeHand`; the wiring uses `DualWield.h GripFrame`: the right hand's grip is the game's
  own, the left's the game's two-hand left grip), so the left and right joints' different axis
  conventions are mirrored in one place, and the rule itself has no side in it.
- **Slot**: where an item rides on the body, what it accepts, how it goes in (snap or rail), a
  return radius, whether it dispenses (the quiver, the gadgets). A slot on a forearm cannot be
  reached by that arm's own hand: the physical reason for today's "the kunai only by the right
  hand".

The catalogue (`Katana`, `Scabbard`, `Tanto`, `Sheath`, `AtPlace`) puts Jin's handles in as
data: the hilt from -18 to 7 on the katana's Z (the guard at 9), the scabbard's mouth from 10 to
26, the tanto's handle (reverse by default, the crouch bias), the sheath's body, the bow's grip
(forward only, left hand only), the quiver's arrows and the gadgets' places (the kunai as a
stretch along the forearm).

## The rules

### The hover

Each image, each free hand measures every handle it may take: the nearest point of the segment
to the palm's centre, the distance to its surface, how the fist lies along it (`along`, the dot
of the fist's axis and the handle's way, +1 the thumb toward the guard) and how the palm faces
it (`facing`). It may take a handle within its reach, of an item in a slot it can reach, lying
loose, or held by the other hand (as its second hand if the item is two-handed, else taking it
over); never what it holds already, never with something else in it.

The score, lower is better:

    distance / reach + along_w * (1 - |along|) + facing_w * (1 - facing) / 2
                     - priority * priority_w - bias (while on)

The **hover** keeps its handle until a challenger is better by `margin` (0.15) for `dwell`
(100 ms), or until it leaves its reach by `exit` times (1.2). A hand faster than `fast`
(100 cm/s) changes nothing: a hand sweeping past the gadgets on its way to the hilt keeps what
it had (bouts 71 and 103). **The press takes the hover**, and nothing else; with no hover yet
(the hand still too fast, or just arrived), the best handle within reach.

The old per-item palm rule (the katana palm down, the tanto palm up) is not in it: `along` and
`facing` measure how the hand really meets each handle, wherever the handle lies.

### The take

- **The way**: the sign of `along`: the thumb toward the guard is forward, toward the pommel
  reverse. Only a fist that lies across the handle (|along| below `across`, 0.2, much narrower
  than today's 0.5) takes the handle's own default (the katana forward, the tanto reverse). A
  handle that allows one way takes that way. Never changed while held.
- **The slide**: where the palm met the handle, kept to its range.
- **The roll**: fixed by the handle, or kept from the hand.
- **The grip offset**: the item in the palm's frame. Each image the item is `palm * offset`
  (the item follows the hand), or, on a rail or in a slot, the palm is `item * inverse(offset)`
  (the hand follows the item): today's `HeldBlade.h FromHand` / `HandFor`, for any item and any
  hand.

## The phases

### Phase 0: the recorded presses (`tools/grab_fixtures.py`, `tests/grab_fixtures.inc`)

`python tools/grab_fixtures.py` reads the mod's logs (by default the game folder's
`tsushimavr*.log`, read only) and writes one row per:

- **press**: what one hand's grip took, else nothing, with every old chooser's reason and the
  distances it measured (the lines of one press within 0.3 s are merged: the draw's "took
  nothing", the gadgets' "pressed ... and took nothing", the bow's "left to the other thing");
- **decision**: what a grip would take, as the old choosers logged it (the right hand's
  AMBIGUOUS scores with the palm's up, the left hand's sheath-or-scabbard line, the gadgets'
  "the sword goes first");
- **way**: the grip a blade was taken in, with the hand's way along its handle;
- **fist**: the left fist's place on the katana when it took the hilt or the mouth;
- **catch**, **pickup**, and (from phase 2 on) **shadow**: the shadow's own lines.

From today's 14 logs: 950 rows, 386 presses. The logs keep distances but no frames of the hands,
so the fixtures test the rules that need no frame; the shadow's lines add the frames from the
next bout on (`--selftest` checks the parser).

### Phase 1: the core (`src/game/Grab.h`, `tests/grab_selftest.cpp`)

The model and the rules above, with 107 checks:

- **Mirror** (the test that there is no hand magic): 4000 random hands near Jin's things, and a
  long random walk of the hover, against their mirror images (Jin's Y negated, the other hand,
  the items mirrored, the bow's engine limit mirrored with them): the same thing every time,
  the same way, the same score.
- **The hover**: nearer wins; a fist along a handle 10 cm off beats one across it 5 cm off; a
  challenger within the margin never takes it; a clearly better one only after the dwell, and a
  broken dwell starts again; a sweeping hand keeps its hover until it slows; enter at the reach,
  let go beyond 1.2 times it; the forearm slot, the engine limit, the other hand's two-handed
  katana (second hand) and one-handed gourd (taken over), absent and thrown things.
- **The take**: the ways, the default across the handle, the one-way bow, the slide's range,
  the grip offset (the handle on the palm's axis, the point taken in the palm's centre,
  `palm * offset` and back), a fixed roll whatever the palm, a free roll kept, a point handle
  kept where it is.
- **Hilt or mouth for the left hand** (the case `LeftFistOnHilt` was written for): for a fist on
  the line (within 5 cm of it, 2 cm or more from the guard where the two handles meet), the
  nearest handle gives exactly what `LeftFistOnHilt` gives, 1200 of 1200, and the right hand gets
  the same answer as the left. Further off the line (6 to 9 cm) the two reaches decide, which
  `LeftFistOnHilt`'s 10 cm band did not (2062 of 2140 agree over the whole grid).
- **The owner's defaults from the geometry**: every recorded draw from the body (9: the left
  hand's katana draw at -0.90, the right hand's katana draws at 0.62 to 0.96, the right hand's
  tanto draws at -0.51 and -0.67) gets the owner's default (left katana reverse, right katana
  forward, tanto reverse) from the sign of the hand's way along the handle alone: **the defaults
  fall out of where the hilts sit on the body**, no hand rule needed. Not shown by the logs: a
  left-hand tanto draw (there is none recorded), so the tanto's reverse stays explicit data on
  its handle (`defaultWay`), and the katana's handle defaults to forward. With the narrower
  across band, 2 recorded right-hand pick-ups from the ground (-0.26 and -0.45) would come out
  REVERSE where today's per-hand rule gave forward: a decision for phase 4 (keep 0.2, or widen
  the band for pick-ups).
- **The recorded presses replayed** with only the old code's own distances and reaches (no frame
  of the hand is in the logs): 328 of 518 logged decisions and 49 of 154 presses agree on
  nearness and priority alone; the rest needs the hand's way, which the shadow logs.

### Phase 2: the shadow (on by default)

Each image after the gadgets are measured (`GrabShadow` in `CameraProbe.cpp`), the core builds
Jin's things from what the old code saw this image (DriveDraw's katana and scabbard, DriveTanto's
tanto and sheath, MeasureBowReach's bow and quiver, MeasureGadgets' places) and both hands from
their own grips, and runs the hover. A thing lying on the ground or flying is `Absent` (the old
pick-ups, catches and force pulls stay as they are until phase 7). Not while riding (the reins are
not items yet) or dead.

At each press it notes what the core would take; then what the old code took with that hand in
the next 400 ms (the first thing it holds that it did not hold at the press), or nothing. One
line per press:

    grab shadow: DISAGREE: the left hand: old took scabbard, new would take katana (score 0.31,
      4 cm, along 0.95, facing 0.80; runner-up scabbard 0.35; the old one's mouth 12 cm (reach
      18), along 0.20, facing 0.50, score 0.85; the palm at (12.3 14.5 95.2) axis (...) normal
      (...), 45 cm/s)

`agree:` when both took the same, `not compared:` when the hand held something at the press, or
the old code took a thing the core does not model yet (from the ground or the air). Every 20
presses a count: `grab shadow: 20 presses: 17 agree, 2 DISAGREE, 1 not compared`. The palm's
frame in each line is what the next fixtures need (`tools/grab_fixtures.py` reads these lines).

**How to read a bout**: grep `grab shadow:`; for each DISAGREE, ask the owner which he meant
(the test form), and tune `grab_system.txt` (the weights, the reaches) until the presses he meant
agree. Then turn the selection on.

### Phase 3: the selection (`grab_system.txt`, on in the shipped defaults since 0.2)

With `grab_system.txt` in the game folder, a press takes **only the handle the core hovers** for
that hand, through the old paths, which still do the taking and the holding:

| Old chooser | With the selection on |
|---|---|
| DriveDraw's claim of a press for the sword (`GripClaim`'s `other`) | the sword's only when the core hovers the hilt (either hand), or the scabbard (the left; not the hilt of a katana in the right hand: that is the second hand's) |
| the left hand's hilt in the scabbard (`LeftFistOnHilt`) | the hilt when the core hovers it, else the scabbard |
| the second hand on the drawn hilt (`hilt::LeftHold`) | a new press only when the core hovers the katana for the left hand |
| the right grip's blade (`tanto::Choose`) | the core's hover (the katana, the tanto, a gadget, or nothing) |
| the left grip's thing (`scabbard::ChooseLeft`) | the core's hover (the scabbard, the sheath, the bow, a gadget, or nothing) |
| the tanto by the left hand (`leftPick`) | when the core hovers its handle |
| the sheath by the right hand (`rightSheathPick`) | when the core hovers it |
| the bow and the quiver (`bowgrips::Take`'s refusals) | taken only when hovered (else "in front": no refusal buzz), and their places no longer hold off the gadgets |
| the gadgets (`SwordFirst`, `Settle`, the nearest in reach) | only the hovered gadget is in that hand's reach, at once (the hover has its own dwell and fast-hand rule); the gourd no longer holds off the quiver |

With **nothing hovered**, the old paths may take only a thing the core does not model now (a
sword, tanto or sheath on the ground or in the air: the old pick-ups, catches and pulls). With
the hover older than 200 ms (climbing, the game's arms), the old choosers decide as before.

The highlight: the gadgets' markers follow the hover (only the hovered gadget's place is in the
hand's reach, so only its marker shows). The hilt on his body stays unlit (the owner, bout 73).
With the selection on, each change of a hand's hover is logged (`grab: the left hand hovers the
scabbard's mouth (score ...)`).

### The right hand at the waist (2026-12-17, `src/game/BeltChoice.h`, UNTESTED IN GAME)

Bout 369: 246 `grab: right hand AMBIGUOUS` lines, 60 of them ending in `nothing`, on foot and riding.
What made the nothing: the hover published only its current handle, so a hand over `fast` that
pressed took nothing (the "best handle within reach" above was never handed to the old paths); the
right hand hovered the katana's scabbard, which it can never take; and in the saddle the core did not
run, so the old chooser decided by the palm's way and the wrist's distances.

Now what the RIGHT hand takes, on foot and in the saddle, is the belt's choice:

1. nothing only when the hand is out of everyone's reach (the map scroll at the hip counts too, so one
   press never takes it and a blade);
2. the nearest to the palm's centre, the katana's hilt counted `belt_hilt` cm nearer, the tanto's sheath
   5 cm further;
3. within `belt_tie` cm of the nearest: the blade whose handle the fingers close round (crouched: the
   tanto first), then the last one under the hand, then the nearest;
4. a hand over `belt_fast` cm/s takes no bomb while a blade is within its reach and `belt_guard` cm.

In the saddle only this runs: the katana, the reins, the bow and the gadgets keep their own rules
there, and read the choice as they read the old chooser's. The reins count the tanto under the hand as
they count the hilt, so a press at the waist is not kept from it. The left hand is as before.

One line per press: `belt: the right grip in the saddle takes the tanto (3 cm) over the sticky (6 cm):
the nearest to the palm (the hand 40 cm/s)`.

Known limits of this phase: the old paths' own reaches still apply where they attach (the
katana's draw needs the wrist within 19.8 cm of its grab place, the bow 45 cm from the wrist,
...): a press the core gives to a handle the old path finds out of its reach takes nothing; the
left hand at the quiver is hovered but the bow's code gives arrows to the right grip only; no
haptic tick on a hover change yet (the controllers' pulses are per category, not per hand, except
the touch buzz, which the self-touch writes every image).

### `grab_system.txt`

The shadow runs without the file. The file there turns the selection on. Words, in any order, a
number after those that take one (out of range keeps the default):

| Word | Default | Meaning |
|---|---|---|
| `off` / `on` | on with the file | the selection |
| `noshadow` | | no shadow lines |
| `distance`, `along`, `facing`, `priority` | 1, 0.5, 0.5, 0.1 | the score's weights (0 to 5) |
| `margin` | 0.15 | a challenger must be better by this (0 to 2) |
| `exit` | 1.2 | the hover lets go beyond this times its reach (1 to 3) |
| `dwell` | 100 | ms a challenger must stay best (0 to 1000) |
| `fast` | 100 | cm/s above which a hand changes nothing (20 to 1000) |
| `across` | 0.2 | a fist more across a handle than this takes its default way (0 to 1) |
| `onhandle` | 0.3 | off the katana hilt's score while the palm lies within its span (0 to 2) |
| `belt_nearest` / `belt_score` | nearest | the right hand at the waist by the rule above, or by the score (and the old chooser in the saddle) |
| `belt_tie`, `belt_round`, `belt_hilt` | 4, 0.5, 3 | cm of a near tie (0 to 15); the fist along a handle to close round it (0 to 1); cm the hilt counts nearer (0 to 10) |
| `belt_fast`, `belt_guard` | 100, 10 | cm/s over which the hand draws (20 to 1000); cm past a blade's reach it still goes for it (0 to 30) |
| `hilt`, `mouth`, `tanto`, `sheath`, `bow`, `quiver`, `gadget` | 16, 18, 9, 9, 35, 26, 12 | each handle's reach, cm from the palm's centre to its surface (2 to 100; the gourd 5 more) |

The reaches are the old ones (measured from the wrist, or the controller's grip for the gadgets)
made a little shorter for the palm's centre and a segment; the shadow's lines will tune them.

The katana's hilt (2026-12-10, the left hand at it with a saber in the right): either facing counts
(a palm turned away is a reverse grip on its way; the take snaps forward or reverse by the fist),
a palm within the hilt's span gets `onhandle` off (the hilt, not the scabbard's mouth past its
guard), and the bow's reach is 35 (40 took hip grabs from 34 cm). The same for either hand. A hand
that holds an enemy's weapon hovers nothing. The hover line names the runner-up when it was within
0.3.

## What is next (not started)

Each is one branch with its own headset test (record every test).

- **Phase 4, the take**: the grip offset from the handle's frame (`GripOffset`) instead of
  `GripAtTake` / `dualwield::GripFrame(0)` vs `hilt::SwordFromHand`; one palm frame per side as
  the calibration (`hilt::kWrist`, `kLeftWrist` become that); finger poses by handle shape (a
  cylinder of the handle's radius, a pinch, a string hook) mirrored per side, the measured
  per-side poses (`kRightHilt`, `kLeftHilt`, `kLeftScabbard`) kept as overrides, the contact curl
  for the fit. Needs: the shadow's bouts to agree; the across band decided (the two pick-ups
  above); a test that every held blade's frame matches today's within a few mm.
- **Phase 5, two hands and the pass**: a second hand on any two-handed item (the right hand on a
  left-held katana, two hands on the tanto), the item's axis aimed from the primary's grip to the
  secondary's, the pass as "the primary lets go"; one-handed items taken over at once. Removes
  `PassTo` and `LeftHold`'s right-hand-only check. Needs: the secondary's grip offset (phase 4)
  and the release order.
- **Phase 6, slots**: the scabbard and the sheath as items and as slots (a rail for their
  blade), the gadget places and the quiver as dispensers, the back for the bow; `SwordDraw` given
  "the hilt's hand" and "the scabbard's hand" by role, not by index 0/1 (its game sync, escapes
  and watchdogs untouched). Needs: the slot table (research note 3.7) wired to the carried
  things' joints; the carrier-joint allocator (637, 639) for shown items.
- **Phase 7, release, toss, catch, pull**: one release rule (into a slot, thrown above the item's
  throw speed, else dropped), the toss and catch and the force pull for every loose item, the
  pull's target locked at the press. Then loose things are `Loose` items in the core, not
  `Absent`, and the old pick-up paths go. Needs: every loose thing's frame in the core
  (`NativeDrop::Fallen` places), the hand's velocity history.
- **Phase 8, remove the old paths**: `tanto::Choose`, `scabbard::ChooseLeft`, `GrabChoice.h`,
  `LeftFistOnHilt`, `OwnGripOf`, the claims and the ~20 hand flags; update `docs/DUAL-WIELD.md`,
  `docs/TANTO.md`, `docs/TORSO-GADGETS.md`. Needs: phases 4 to 7 in the headset.

## Tests

- `build/bin/grab_selftest.exe` (the core and the fixtures).
- `python tools/grab_fixtures.py --selftest` (the log parser).
- The existing grab selftests keep passing until phase 8 retires what they test.
