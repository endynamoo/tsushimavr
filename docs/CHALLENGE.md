# The challenge

2026-12-08, branch `feat/challenge` (from `test/rolling-11`). It replaces the scripted standoff.
Not tested in the headset yet.

## Why

The owner, bout 232 (13:02), after a standoff in the headset:

> "It was all wrong. I ended up turned around, I couldn't pull the sword all the way out. It
> should just be very natural. We don't need to make it scripted. When we hit standoff, just
> send the enemies toward Jin normally. No cutscene. Let's rip that out."

> "How we'll replicate it with our system: we'll use the Iai Flash. When you do a standoff, any
> weapon pull does the flash, and you get the same kind of slowdown effect after the slash hits.
> That way you can chain those hits together."

## How it plays

1. **Start.** Hold the scabbard with the left grip, the katana in it, and rest the left thumb
   on the thumb rest for a moment (the same gesture as the old standoff). With an enemy within
   `radius` (any way since bout 237; in front only with `front`), the challenge starts: a short
   buzz, and the enemies in front (or, with none in front, everyone near) are alerted the game's
   own way (their encounter's alarm is raised), so they come at Jin and
   fight as they normally would. No camera, no walk-up, no kick, no held Y, and the game's own
   standoff is never started. With nobody near, a long weak buzz: nothing starts.
2. **Flash.** While the challenge lasts, any weapon coming into your hand is an Iai Flash,
   however fast or slow: the katana drawn from the scabbard, the tanto drawn from its sheath,
   an enemy's weapon picked up, or a weapon force-pulled or caught into the hand. The flash is
   Iai rework 2's own cut (`strike own`) on the enemy in front of you within `reach`, one you
   have not cut yet in this challenge first. A sharp buzz in both hands. **The first flash**
   (until a cut lands) always goes: the nearest enemy within `first` (the whole `radius`), 90
   degrees either side of your gaze first, else the nearest any way, and it is never refused
   for a game move. The cuts kill (enough damage for his health, up to 40x the weapon's; a boss
   is heavily hurt); `nokill` gives Iai's own damage instead.
3. **Slow beat.** When the cut lands, time slows to x`slow` for `window` seconds (the old
   standoff chain's beat), with the focus sounds.
4. **Chain.** Draw or pull again (sheathe and draw, draw the tanto, pull a weapon) to flash the
   next enemy, in the beat or after it. Up to `chain` cuts.
5. **End.** When no enemy is within `radius` for 4 s (the fight is over), after `time` seconds
   with no flash, once `chain` cuts landed (after the last beat), or on Jin's death, a cutscene
   or a menu.

Outside a challenge the Iai Flash works as before (`iai.txt`: a fast draw across the draw line).

## challenge.txt

On with no file. Words on any line:

| Word | Default | What |
| --- | --- | --- |
| `off` | | Turns it off |
| `radius 15` | 15 m (3 to 40) | Who is alerted at the start, and who keeps the fight going |
| `window 1.5` | 1.5 s (0.2 to 6) | The slow beat after a cut lands, real seconds |
| `slow 0.2` | 0.2 (0.05 to 1) | The time scale in the beat |
| `chain 5` | 5 (1 to 20) | The most cuts in one challenge |
| `time 30` | 30 s (5 to 600) | No flash this long ends it |
| `reach 2.5` | 2.5 m (1 to 4) | How far the flash's cut reaches |
| `stick` | | The left stick's touch starts it, not the thumb rest |
| `first 15` | `radius` (1 to 40) | How far the first flash (until a cut lands) reaches, in metres |
| `front` | | The start needs an enemy in front (before bout 237) |
| `nokill` | | The cuts do Iai's damage (`iai.txt` `damage`), not a sure kill |

## standoffs.txt is retired

`standoffs.txt` is no longer read; the mod logs once that it is ignored. The uninstall script
still removes it. Removed with it (2026-12-08): the game's standoff started by D-pad up
(`CStandoffHelper`), the ghost standoff, the walk-up turn and the held view, the face-off
cameras kept in Jin's eyes, the kick (L3 or the stick pushed up) and its slow time, the held Y
and its draw-cut, the game's chained kills, and the standoff's dash chain. Their code was
`Standoff.cpp`, `Standoff.h`, `StandoffInput.h`, `StandoffKick.h`, `StandoffGhost.h`,
`StandoffDash.h` and `StandoffChain.h`, with `tests/standoff_input_selftest.cpp`. The thumb-rest
gesture moved to `src/game/ThumbRest.h`, the dash pull (still Mushin's and Kage-Kubi's) to
`src/game/OwnDash.h`. The standoff probe (`standoff_probe.txt`, logging only) stays.
[STANDOFF-STATUS.md](STANDOFF-STATUS.md) and [STANDOFF-PLAN.md](STANDOFF-PLAN.md) are history.

## The code

- `src/game/Challenge.h`: the rules (settings, the target, the run), tested in
  `tests/challenge_selftest.cpp`.
- `src/game/ChallengeGame.cpp`: the game's side. The gesture and the run on the pose job
  (`CameraProbe.cpp` DriveDraw); the draws noted where they happen (the katana's draw and
  pick-up, the tanto's draw and pick-up, an enemy's weapon taken); the cut sent through
  `iai::SendChallengeStrike` and made by RealHit's `IaiOwnStrike`, which answers through
  `iai::StrikeOver`; the slow beat in the focus slot (`clockslot::WantStandoff`); the alert on
  the game's thread (`fortress::RaiseAlarmFor`, the encounters' alarm setter at +0xA59240).
- While the beat runs, no game move starts (its real-ms timings would run short in slowed time):
  the own hit instead, as in Mushin's focus.

## Not known yet

- Whether raising the encounter's alarm sends every enemy in front at Jin, or only puts them on
  guard. Enemies in no encounter the mod reads are not alerted; they come as they would.
- Whether the cut lands from every draw angle (it uses Iai's fan of rays and his own collision
  part when no ray reaches him).
