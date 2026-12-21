# The challenge

> **Status (2026-12-10):** ✅ confirmed in the headset (README). The chain-slash is part of it.

2026-12-08, branch `feat/challenge` (from `test/rolling-11`). It replaces the scripted standoff.
In 0.2 (2026-12-09) with the bout 265 and 266 hotfixes: the first flash dashes in past 2 m, a
2.0 s chain window, a 200 cm/s slash, and the enemies watching Jin spot him at the start. It has
been confirmed in the headset since (see the status line).


> **2026-12-18 (`mode call`, the default, UNTESTED IN GAME):** the owner: "Challenge at this point can
> be just a thumbrest trigger to call all enemies toward you and give you one extra ki and fill it for
> the iai flash, after the flash max ki goes back to what it was before." The start alerts the enemies
> as before and gives one more Ki slot, filled, for the Iai Flash's own chain (docs/IAI-FLASH.md); the
> slot goes back when the chain's slow motion is over, or with no kill by a flash within `time`. No
> challenge run: no flashes, chain-slash, beat or terror of its own. `mode classic` in challenge.txt
> is everything below, as it was.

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

## The challenge overhaul (2026-12-16, feat/challenge-overhaul, UNTESTED IN GAME)

Items 1, 5 and 6 of the owner's list (BETA-WEEK-PLAN.md). The rules are in
`src/game/ChallengeOverhaul.h` (tested in `challenge_selftest`). Each part has its own word in
`challenge.txt`, and all three are on with an empty file.

### The war horn (`horn`)

Put the horn to your lips: hold a free hand (not the one with the drawn katana; with no katana
out, either hand) in front of your mouth, under the headset, with the other hand at least 30 cm
away, for a second. After 0.2 s a light tick says it is armed; at 1 s the horn sounds (a low,
synthesized horn, played with the jutsu sounds and their volume) and both hands buzz. Lower it
sooner and nothing happens. The katana's hand, both hands on a hilt, a swing passing the face and a
hand over the head never count; nor a hand holding anything (the gourd at the mouth, a gadget),
a thumb on its rest or stick (that is the horse call's whistle), or while the jutsu clap, a seal or
the whistle has the hands (the gesture guard, GestureGuard.h; a horn held holds them off in turn) (the old gesture, a raise over the head and a clap, fired by
accident in fights: bout 377). No microphone is used. Every enemy within 200 m
hears it: the game's own alarm setter raises every encounter with a member there to critical (3),
and the game's spotting is forced for 20 s (sneak.txt's forced notice), so the camps near come at
you. The game puts a written alarm back when nobody in the camp is aware of you (bout 407: 2 -> 1
within half a second), so for those 20 s the horn writes it again each second and logs each time
it had fallen back. One horn every 30 s at most.

The mod has no "go to this place" order for a roster. The game's alarm is what sends them. Whether
critical sends a far camp across 200 m or only puts it on guard is the headset test.

Words: `horn off`, `horn 150` (m, 50 to 300), `horn_every 30` (s).

### The challenge calls the Oni (`oni`)

When a challenge starts inside a fortified place (the Mongols', fortress_react level 1 or more,
within liberation.txt's clear range of 120 m), its Oni garrison and its leader come as a boss wave:
level x `oni_per_level` Oni, and one leader (the Legends `oni_lord`, else `oni_lord_elite`, else
`oni_brute_elite`, else an Oni in its place). They are made through the one spawn system
(caller Fortress) in the place's own rosters, as fortress_react's garrison growth is, NOT through
oni.txt's groups, so oni.txt's pacing (one group every 900 s) never holds them back. Their encounters
go critical once the wave is made. When every member is down, the place is won through the same path
the war table's "won" takes: a camp asks the game to complete its liberation (open tasks first)
and the book frees it only if the game takes it (`fortress_react: won: ...`); any other place is
freed in the book. A death, riding 400 m away, a load, or 15 minutes drops the wave. It needs
fortress_react.txt on (and not `probe`), and liberation.txt.

Words: `oni off`, `oni_per_level 1` (1 to 3), `leader off`.

### Terror (`terror`)

A challenge is won when every cut of its chain lands (`max`), when its Oni wave is beaten, or when
it ends (not by a death, a scene or a menu) with 3 cuts or more landed. Then:

- The enemies left within 15 m stagger away from you: the game's own Stumble (the head punch's
  `knockdown::RequestStumble`). The share that stagger is 40% at the slowest win and everyone at the
  fastest.
- For 20 s the game's own terrify on kills is raised: the hero's stats `KillTerrifyChance` (0x68),
  `ShowdownTerrifyChance` (0xAB) and `StandoffFearChance` (0xB1) read as the terror's strength,
  through Jin's buffs' stat getter hook (`jinbuffs::SetExtra`, "the challenge's terror"). The game's
  own scripts then roll the fear on each kill: enemies run, cower or drop their weapons as the game
  plays it.

The strength comes from the pace: 2 s a cut or faster is the most (1.0), 8 s a cut or slower the
least (0.25).

Words: `terror off`, `terror 15` (m, 3 to 60), `terror_time 20` (s, 3 to 120).

### What was found about the game's fear (static, build v1053.9.1110.1020)

- The fear is the scripts'. Its names: the script events `FearEvent` and `Flee` (the event-name
  table at .data `+0x17BAD88`), the AI's `CFleeBehaviorNode` / `FLEE_BEHAVIOR` and `CFearHelper` /
  `FEAR_HELPER`, the script property `TRIGGER_FEAR_EVENT` (a property at offset 0xF0, registered at
  `+0x108BC9`, not a native function), and `FEAR_NORMAL` / `FEAR_LEADER` / `LAST_FEAR_TIME`.
- The hero's terrify stats (the names at `+0x17C57A0`): `KillTerrifyChance` 0x68,
  `ShowdownTerrifyChance` 0xAB, `StandoffFearChance` 0xB1, `TerrifyScale` 0xC5, `HeadshotFearChance`
  0x5B, `DismemberFearChance` 0x27, and others. No native code reads `KillTerrifyChance` by a fixed
  offset, so the scripts read it through the stat getter (`STAT_VALUE`), which is why the stat
  getter hook is the lever. Whether they do is the headset test.
- The hit-reaction name `FleeInFear` (0x100, named by `+0x82B3A0`) belongs to the hero's perk flags
  (`+0x8647E0`), not to a hit record's stun flags, so a hit cannot ask for a flight.
- Dropping a living enemy's weapon on purpose is not built: `DROP_GADGET` (`+0xB0C490`, the
  holder at person `+0x9C8`) is the lead, but the weapon's gadget kind is not known yet.

### Its log

`challenge: the war horn ARMED: the <side> hand at the lips ...`, `the war horn: the <side> hand lowered
after N s ...: not blown`, `the WAR HORN blown (the <side> hand at the lips N s; its sound posted) ...`,
`jutsu sounds: war_horn (pan ...)`, `the war horn: N encounter(s) had fallen back ...`, `the war horn's hold
over: ...`, `the war horn HEARD: the game's
alarm critical on N encounter(s) ...`; `the challenge CALLS THE ONI at <place> (level n) ...` or
`no Oni wave: <why>`; `fortress_react: the Oni wave CALLED ...`, `... its LEADER made ...`,
`... N of it made ...`, `... it stands ...`, `... BEATEN after ...`, then `fortress_react: won:
...`; `challenge: a WIN (...) ...: TERROR 0.xx: N of M foe(s) ... stagger away`, `the terror: the
game's Stumble asked on N foe(s), N taken`, `the terror is over ...`.
