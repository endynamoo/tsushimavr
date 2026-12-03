# Hands and surfaces: plan

2026-12-02. Alpha item, not started: "big rocks and carriages stop hands in empty air,
metal ornaments do not stop them, and hands sink a little into flat things"
(ALPHA-CRITERIA.md, STATUS.md known limits). Only static reading, the exe's filters and
the bout logs in `build/` were used. Nothing here was run. Marks: **[static]** read in the
code or the exe, **[log]** in a bout log, **[guess]** inferred and not yet seen.

## How a hand stops today

- **The hand is five spheres** (`HandTouch.h`): wrist r 4 cm, knuckles r 3 at 9 cm along
  the fingers, fingertip r 1.5 at 17 cm, and both palm edges r 1.8 at 8.5 cm along and
  3.6 cm across. All five lie on one plane through the wrist target, along its `fingers` and
  `thumb` directions (`TouchHand`, CameraProbe.cpp ~2247). The thumb, the index and little
  fingertips and the palm's skin are not points [static].
- **Rays, not sweeps.** In the camera update (`TouchHands`, ~4413), each point casts one
  ray from its last free place to its new place, made longer by its radius + 8 cm
  (`kAhead`). A hit gives a plane (the hit, the normal). `Resolve` moves the whole hand,
  without turning it, until every point is its radius away from its planes. 3 rounds,
  15 planes at most. It lets go past 60 cm, or past 12 cm when the shoulder-to-hand path is
  clear [static].
- **Planes have no end.** The pose thread (`TouchHand`) applies the last planes to the newer
  pose (`Apply`). If they are older than 100 ms, it makes no correction at all [static].
- **What a ray meets:** the game's `Ray` (`+0x594F80`) through `groundray::CastTouch`. The
  mod's filter keeps entries whose flags (`[entry]+0x68`) have **0x2**, and leaves out Jin and
  what he carries. A second ray (`CastHard`, through `NearerHard`) keeps entries **without**
  0x2, 0x200 (grass) or 0x4 (water) that are not people, horses or carried. It stops only at
  a hard surface type (Stone, SolidMetal, Ice, Bamboo, Wood, Tile, RiverRock) and goes on
  through the others, up to 3 times (`GroundRay.cpp`) [static].
- **The fingers** have their own check only with `fingers.txt` (`TouchFingers`) [static].

## What the flags are (filter census of the exe) [static]

- Flag **0x1** is what the game's ground and most of its ray filters test: `+0x594D50`
  (18 uses), `+0x594DC0` (0x1 or 0x4, Jin's ground and the dropped katana), `+0x594F20`,
  `+0x594E90`, `+0xA6A000`.
- Flag **0x2** is tested by only 4 filters: `+0xA8AED0` (used at `+0xA8B170`, `+0xC0EA00`),
  `+0x690EC0`, `+0xC9E8B0`, and `+0x87F790` with 0x100. What it is for is not known.
- **0x800** (rocks, 0x83B) and **0x1000** (trees, 0x103B) are tested together only by the
  box search `+0x5D5460` (with `[+0xA4] & 0xF0000000`).

## Evidence in the bout logs [log]

- 149 `touch:` lines in 51 logs. 65 of them held a hand 10 cm or more from the player's,
  52 by 3 to 10 cm. The line has no surface or place, so none can be tied to a rock.
- The hands' second ray logged only in bouts 41 and 62: foliage gone through
  (Unspecified and Leaves, flags 0x520). No hard thing was met, so no railing was reached.
- The sword's second ray (bout 33) met **Wood with flags 0x1 and no 0x2**, 27 times. So
  some solid things lack 0x2, and only the second ray stops at them.
- RE-NOTES "What hands do not stop at": at the ornaments, rays with each of the 32 flags
  met nothing; at a wall, five flags met the same place.

## 1. Rocks and carriages stop the hand in the air

Likely causes, most likely first:
1. **A collision hull, not the drawn mesh** [guess]. Big rocks and carriages usually get a
   simple convex hull or box that is bigger than what is drawn (a box over the wheels and
   the load). Walls are boxes, which is why the wall test matched.
2. **A second, invisible blocker with 0x2** around them, for the horse or the camera
   [guess]. Its surface type would be Unspecified (0), as for the invisible wall.
3. **Endless planes** [static]: a plane from one face still holds the hand after it has
   moved past that face's edge. This lasts until the next rays miss, up to 100 ms on the pose
   thread. It is short, but adds up along carriage corners and round rocks.

Fixes: (a) if another flag meets the drawn surface, `hand_touch.txt` takes a mask as
`physical_sword.txt` does; (b) skip Unspecified hits on big objects; (c) end a plane when
its point is more than 6 cm beside where it was found, the rule `TouchHand` already uses for
the buzz (`kBeside`). (c) can be tested in `hand_touch_selftest`. If the hull is the only
shape, the only choice is to let hands go a few cm into 0x800 objects, or to accept it.

## 2. Metal railing ornaments do not stop the hand

1. **No collision shape** [guess, most likely]: the 32-flag test met nothing there.
2. **Flags 0 and surface Unspecified** [guess]: the second ray lets flags-0 entries through,
   but it stops only at hard types. An ornament that is Unspecified is gone through, and
   would be logged as `Unspecified gone through (flags 0x0)`. That line has not been seen.
3. **Thin and between the rays** [static]: a 1 cm bar between the wrist's line and a palm
   edge's line (3.6 cm apart), or under the outer fingers or the thumb, is met by no ray.

Fixes: for 2, stop at flags-0 entries of non-pawns whatever their type (but not 0x520
foliage). For 3, add the index and little fingertips and the thumb tip as points, and rays
between the points (1 to 2 us each [log]). For 1, nothing the game's rays can do: a known
limit.

## 3. Hands sink a little into flat things

1. **The points do not cover the hand** [static]: no thumb, no outer fingertips. The fingers
   of the default (closed) pose curl below the straight line to the tip point. Palm skin is
   about 1.5 to 2 cm below the bone line [guess], against radii of 1.8 at the palm edges.
2. **The target is not the posed hand** [static]: the wrist target is moved, but the arm
   solve and wrist limits can put the hand joint elsewhere (a hand was more than 1 cm short
   in 2 of 82 readings, STATUS.md).
3. **Old contact** [static]: with no new planes for 100 ms, the pose gets no correction.
4. **The collision is under the drawn surface** of floors, tables or ground [guess].

Fixes: more points (as in 2.3), points from the posed joints after the arm solve (wrist
513/561, fingertips from `FingerPose::kChain` + `kTip`), keeping the last offset when the
contact is old, and a "skin" (cm added to every radius) in `hand_touch.txt`.

## Logging for one headset bout (`touch_probe.txt`, logging only)

- `touchwhy:` once a second while a hand is held 3 cm or more: for each plane, the point,
  how far it is from the hit, the surface type (`SurfaceOf` on the ray's object), the
  entry's flags and its owner's vtable, and Jin's place. Then the same segment cast once
  with each of 0x1, 0x8, 0x20, 0x400 and 0x800: where each one hits, or "none".
- `touchcensus:` a filter that notes every entry the ray asks about and keeps none, for the
  rays of a still hand: count, flags (0 too), owner vtable. Answers whether ornaments have
  an entry at all, and whether the game asks about flags-0 entries.
- `touchgap:` while a plane faces up (normal Z > 0.7): the gap to it of each point after the
  correction, and of the posed wrist and fingertip joints after the arm solve; how old the
  contact was, and how many poses had none.

**The bout:** with `hand_touch.txt` and the probe, and a recording: (1) a wall, as control;
(2) a big rock, palm slowly onto its side and its top; (3) a carriage: side, wheel, bed;
(4) a railing ornament, palm and fingertips; (5) a table or floor, palm flat, then
fingertips, then thumb. Say on the video where each hand stopped or went in.

**What decides it:** another flag hitting deeper (fix 1a); Unspecified at rocks (1b); no
census entry at the ornament (2.1), or a flags-0 entry gone through (2.2); joints below a
plane whose points are out (3.1, 3.2); everything out but a visible sink (3.4: the skin).

## Recommended first change

The probe above, plus two settings with today's defaults: `hand_touch.txt` "<mask> <skin
cm>" and the planes-with-an-end rule behind a third number. One bout then answers all
three problems, and the settings let the fix be tried in the same bout without a build. The
first behaviour change after it: the thumb and outer fingertip points (helps 2.3 and 3.1,
pure logic, selftest first).
