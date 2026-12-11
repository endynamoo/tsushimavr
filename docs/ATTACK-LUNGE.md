# The attack lunge (lunge.txt)

> **Status (2026-12-10):** ✅ confirmed in the headset (README). On by default (`lunge.txt`).

The owner, 2026-12-10: "when you swing, you get a soft push towards your target whenever you
attack. Except not with the bow ... whether it's your hands or any other weapon ... the raycast
that we're engaged on for the enemy, that's where we want to move when we swing."

Status: built on feat/attack-lunge, **not headset-tested**. Shipped on (`lunge.txt` = `on`).

## What it does

Each melee swing pushes Jin along the ground, eased out (fast first, slowing to a stop):

| swing | push | time |
|---|---|---|
| the slowest that lunges (blade tip 1,000 cm/s, fist 300) | 0.50 m | 0.15 s |
| hard (blade 3,000 cm/s, fist 1,100) or more | 1.00 m | 0.25 s |

In between, both scale linearly with the swing's peak speed. The push starts as soon as the swing
is fast enough and grows while the same swing gets faster (`Trigger` Raise).

Where to, in order (`lunge::Choose`):
1. Jin's attack target (the census's TARGET: his holder +0x530, which a VR swing's aim also sets),
   if alive, within `reach` (3.5 m) and within 75 degrees of the gaze;
2. else the nearest living foe within reach and 45 degrees of the gaze (Iai's cone);
3. else along the gaze (a blade or the scabbard only).

A fist (2026-12-11) takes a foe within 60 degrees of the gaze, and with none in reach does not
lunge at all (bout 292: every running arm swing was a punch lunge along the gaze). No fist punches
or lunges while the arm sprint drives his steps, and an open or half-closed hand punches only with
an enemy within `assist_reach` in front (src/game/PunchAssist.h). A lunge is still refused while
"a pair moves him": that is the game's own synced block or parry reaction (his pair state 0),
during which room scale waits too; pushing him then would fight the game's pair.

The punch dash (2026-12-11, src/game/PunchDash.h, hand_to_hand.txt `dash`, `dash_reach`,
`dash_speed`, `dash_cone`, `dash_chain`): a punch whose peak reaches `dash_speed` (300 cm/s) at an
enemy between 1.2 m and `dash_reach` (5 m) and within `dash_cone` (40 degrees) of the gaze or of the
fist's own way takes over from the lunge: Mushin's own dash (roommove::SetDash) pulls Jin to him in
real time and the punch lands as he arrives (PunchMeet, through his guard, its peak and closure as
any punch). After a landed dash punch the next one within `dash_chain` (1.5 s) goes to another
enemy if there is one. Never during the arm sprint, a game's move or pair, another dash, or off his
feet. Logged "punch dash:". The magnet (`assist`) is 3 by default since then: three times its volume.

It follows the target as he moves, and never brings Jin nearer than `stop_short` (0.9 m for a blade or the
scabbard, 0.45 m for a fist, inside a punch's reach) to his middle. A target already that close gets no lunge.

## Sources

- The held blade's main track (RealHit `FollowTrack`): the katana, the tanto, a taken enemy weapon.
  Speeds are the tip's peak (`Swing::peak`). The second hand's blade (dual wield) does not lunge.
- Each fist (`FistUpdate`), from the knuckles' speed against Jin's root; a punch is from
  `min_speed` until it falls under 35% of it (`lunge::Episode`). Each fist has its own swings.
- The held scabbard (`BluntUpdate`), at the blade's speeds.

Never: with the bow in the left grip (`xr::BowGripHeld`), within 0.7 s of a guard press (LB or B:
the blade or arm on its way to a block, Swing.h kAfterGuardMs), gadgets and throws (no free fist,
no blade track). One lunge per swing; none within `cooldown` (0.35 s) of the last, whatever swung.

## Where it is made

The push is the mod's own add to Jin's next position in the move commit (RoomMove.cpp `OnCopy`,
+0x93FBE5), after the game's wall check, as the finisher pull and the own dash are. It is added
last, after every other add, so the stop short counts them. Refused, or cut short mid-way, when:
he rides or climbs (`SetOnFoot`), a pair moves him (the pace's pair pause), a finisher, the own
dash or Mushin's strike dash, any solve since the last update was not the walk/run's or the
default's or ran the gravity branch (`movesolve::TakeSteady`: air, jump, vault, dodge, roll, game
move), or strict room scale is blocked by a wall that way.

Walls: at the start, one ray from his hips along the way, `distance max` + 40 cm long (CastSolid
in the camera update, or a deferred ray an image later, RayBatch.h, where a hit on the target
himself is no wall). The push stops 40 cm short of what it meets (Launch.h's stand-off).

## Log

    lunge: on: each melee swing pushes Jin 0.50 to 1.00 m toward his target over 0.15 to 0.25 s ...
    lunge: swing 12 (1450 cm/s) -> 0.41 m toward 1A2B3C40 (his attack target) over 0.13 s (stopped 0.9 m short; asked 0.42 m over 0.17 s)
    lunge: right punch 4 (820 cm/s) -> none toward ... : riding or climbing
    lunge: swing 13 (2100 cm/s) -> none: 1A2B3C40 is already 0.72 m away (stop_short 0.90 m)

## lunge.txt

    on | off
    distance <min> <max>         m (0.5 1.0)
    time <light> <hard>          s (0.15 0.25); one number for both
    min_speed <blade> [<fist>]   cm/s (1000 300)
    hard_speed <blade> [<fist>]  cm/s (3000 1100)
    stop_short <blade> [<fist>]  m (0.9 0.45); one number is the blade's only
    cooldown <s>                 (0.35)
    reach <m>                    (3.5)

Logic: src/game/Lunge.h (tests/lunge_selftest.cpp). Settings: src/game/LungeGame.cpp (feature row
`lunge`). Asks: src/game/RealHit.cpp `LungeSwing`. Push: src/game/RoomMove.cpp `LungeStep`.

## To test in the headset

- Standing, cut at an enemy 2 m away: Jin moves toward him and stops about 0.9 m from him.
- A light cut vs a hard one: a short push vs a longer one.
- Punches (hand_to_hand.txt), each fist.
- With the bow, a guard (LB), riding, Mushin's dash: no push.
- With no enemy near: a push along the gaze.
- Against a wall: no clipping into it.
