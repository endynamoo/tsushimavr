# The challenge

> **Status (2026-12-10):** ✅ confirmed in the headset (README). The chain-slash is part of it.

2026-12-08, branch `feat/challenge` (from `test/rolling-11`). It replaces the scripted standoff.
In 0.2 (2026-12-09) with the bout 265 and 266 hotfixes: the first flash dashes in past 2 m, a
2.0 s chain window, a 200 cm/s slash, and the enemies watching Jin spot him at the start. It has
been confirmed in the headset since (see the status line).

## Why

The owner, bout 232 (13:02), after a standoff in the headset:

> "It was all wrong. I ended up turned around, I couldn't pull the sword all the way out. It
> should just be very natural. We don't need to make it scripted. When we hit standoff, just
> send the enemies toward Jin normally. No cutscene. Let's rip that out."

> "How we'll replicate it with our system: we'll use the Iai Flash. When you do a standoff, any
> weapon pull does the flash, and you get the same kind of slowdown effect after the slash hits.
> That way you can chain those hits together."

## How it plays

1. **Start.** Hold the scabbard with the left grip and rest the left thumb on the thumb rest
   (or, on controllers without one, resting on the left stick: `ThumbSense.h`, `thumb_rest.txt`)
   for 0.4 s (`rest`) with the katana in the scabbard, or for 1 s with the katana drawn in the
   hand (since 2026-12-15; `sheathed` asks for the scabbard's katana only). A thumb lifted or the
   hold lost for up to 0.25 s is forgiven (`grace`). With an enemy within
   `radius` (any way since bout 237; in front only with `front`), the challenge starts: a firm
   buzz in both hands, and the enemies in front (or, with none in front, everyone near) are alerted the game's
   own way (their encounter's alarm is raised), so they come at Jin and
   fight as they normally would. For 8 s after the start, every awareness meter filling for Jin
   fills at once (the sneak notice hook, `sneak::ForceNoticeUntil`; hotfix 2026-12-09, bout 265:
   an enemy in no encounter the mod can alarm stayed put), so loose enemies come too. It is not
   limited to the challenge's enemies yet. No camera, no walk-up, no kick, no held Y, and the game's own
   standoff is never started. Refused (a short, weak buzz and one log line with the reason):
   nobody near, the training yard running, the left grip closed near the scabbard but not on it
   (it is taken only by a grip pressed at it: let go and grip again), or no katana to draw.
2. **Flash.** While the challenge lasts, any weapon coming into your hand is an Iai Flash,
   however fast or slow: the katana drawn from the scabbard, the tanto drawn from its sheath,
   an enemy's weapon picked up, or a weapon force-pulled or caught into the hand. The flash is
   Iai rework 2's own cut (`strike own`) on the enemy in front of you within `reach`, one you
   have not cut yet in this challenge first. A sharp buzz in both hands. **The first flash**
   (until a cut lands) always goes: the nearest enemy within `first` (the whole `radius`), 90
   degrees either side of your gaze first, else the nearest any way, and it is never refused
   for a game move. When that enemy is more than 2 m away (and within `dash`), the first flash is
   the chain's own dash and cut: Jin flies in, as a chain link does (hotfix 2026-12-09, bout 266:
   a first draw cut an enemy 3.5 m away without moving Jin); closer, Iai's cut where he stands.
   The cuts kill (enough damage for his health, up to 40x the weapon's; a boss
   is heavily hurt); `nokill` gives Iai's own damage instead.
3. **Chain-slash (2026-12-09).** When a cut lands, slash again within `window` (2.0 s) and Jin
   dashes to the next enemy and cuts him: Mushin's own dash (pulled to him at up to 22 m/s, the
   mod's own hit as he arrives, through his guard), in real time: **no slow motion**. Then slash
   again for the next, and the next, up to `max` cuts. The slash is lenient: a moderate new swing
   of the right hand (the wrist about 200 cm/s against Jin's body; the last cut's follow-through
   never counts: the hand must slow first). The next enemy: the nearest within `dash` (8 m), 90
   degrees either side of your gaze, one not cut yet. No slash in the window, a slash with nobody
   to go to, or a link that misses, and the chain ends; the fight goes on normally.
4. **Draws still flash.** Draw or pull again (sheathe and draw, draw the tanto, pull a weapon)
   to flash the enemy in front, at any time. Up to `max` cuts in all. A slow beat after each cut
   (the old standoff's x0.2) only with `slow`.
5. **End.** When no enemy is within `radius` for 4 s (the fight is over), after `time` seconds
   with no flash, once `chain` cuts landed (after the last beat), or on Jin's death, a cutscene
   or a menu.

Outside a challenge the Iai Flash works as before (`iai.txt`: a fast draw across the draw line).

## challenge.txt

On with no file. Words on any line:

| Word | Default | What |
| --- | --- | --- |
| `off` | | Turns it off |
| `radius 40` | 40 m (3 to 60) | Who is alerted at the start, and who keeps the fight going |
| `chain on` / `chain off` | on | The chain-slash |
| `window 2` | 2.0 s (0.2 to 5; 1.2 until 2026-12-09) | A slash this soon after a cut lands chains to the next enemy |
| `max 5` | 5 (1 to 20) | The most cuts in one challenge (`chain 5` still works) |
| `dash 8` | 8 m (2 to 20) | How far a chain link reaches |
| `slash 200` | 200 cm/s (100 to 2000; 250 until 2026-12-09) | The right wrist's speed against Jin's body that is a slash |
| `slow 0.2` | 1: none (0.05 to 1) | A slow beat after each cut, at this time scale |
| `beat 1.5` | 1.5 s (0.2 to 6) | The slow beat's length (`window` until 2026-12-09) |
| `time 30` | 30 s (5 to 600) | No flash this long ends it |
| `reach 2.5` | 2.5 m (1 to 4) | How far the flash's cut reaches |
| `stick` | | The left stick's touch starts it, not the thumb rest |
| `rest 0.4` | 0.4 s (0.2 to 3) | How long the thumb rests to start it (with the katana drawn: 1 s at least) |
| `grace 0.25` | 0.25 s (0 to 1) | A thumb lift or a lost hold this short is forgiven |
| `sheathed` | | Only the katana in its scabbard starts it (before 2026-12-15) |
| `first 15` | `radius` (1 to 60) | How far the first flash (until a cut lands) reaches, in metres |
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

## Why the gesture did not start (2026-12-15)

The owner: "Challenge was not triggering by gestures when I tried it earlier." The morning's
log (tsushimavr.1.log): the scabbard held for 7 s at 08:57:57 with the katana drawn in the right
hand and the thumb rested three times (2.1, 1.4 and 1.3 s): refused without a word, because only
the scabbard's katana counted. Sheathed, it started at once (08:58:10). Every refusal is logged
now (`challenge: the gesture REFUSED after ... : <why>`), and the drawn katana starts it after
a 1 s rest. Also seen: the thumb rest read untouched for 150 ms in a steady rest (now forgiven),
and the left stick's touch reads 0 even while the stick is clicked on this Quest 3, so a thumb on
the stick is never seen there (the thumb rest is).

## The chain-slash's log

Each link: `challenge: CHAIN LINK n of max: a slash (cm/s) s after the last cut landed (s since the
last link's slash): the dash to <who>, m away`, then `chain-slash: the dash to ...` and the strike
line (`STRIKE on ... as he arrived`), then `the chain-slash's cut LANDED`. Its end: `no slash
within 2.0 s`, `nobody to go to`, or `the link's cut did not land`.

Why not the game's own standoff chain (its upgrade chains 2 to 4 kills by Y taps): it needs the
game's standoff running, which the challenge never starts (it was removed with the scripted
standoff), and its kills play the game's slowed animations. Mushin's own dash is real time.

## Not known yet

- How the chain feels at real time: whether 2.0 s and 200 cm/s are right (`window`, `slash`).

- Whether raising the encounter's alarm sends every enemy in front at Jin, or only puts them on
  guard. Enemies in no encounter the mod reads are not alerted; they come as they would.
- Whether the cut lands from every draw angle (it uses Iai's fan of rays and his own collision
  part when no ray reaches him).

## The first flash looks where you look (2026-12-15, fix/iai-flash, UNTESTED IN GAME)

12-15 08:58:16: the first flash cut an Oni 17.5 m away "by a ray from above him", with no dash
(the first flash dashed only within the chain's `dash`, 8 m). Now the first flash takes the enemy
looked at within 90 degrees (not merely the nearest), one within 20 m before one beyond it, and
dashes to anyone past 2 m up to 20 m (`Challenge.h` `PickFirstLooked`, `kFirstDashCm`). The rest
(any way when nobody is in front, never a plain draw) is unchanged.
