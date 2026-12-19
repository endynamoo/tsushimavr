# Raids and retaking (Big Crunch 0.2c)

**Status (2026-12-10): built for the pre-beta, NOT run in the game or the headset.** Branch
`feat/crunch-raids`. Part of the Big Crunch ([BIG-CRUNCH-0.2.md](BIG-CRUNCH-0.2.md)); it
generalises the fortress loop's counter-attack ([FORTRESS.md](FORTRESS.md)).

## The loop

A place you freed is raided now and then. The design rule is "raids must not become a chore":

- **Rare.** At most one raid at a time, about every 25 minutes of play (each wait 0.6x to 1.4x of
  that), none in the first 8 minutes after a load, none on a place freed less than 10 minutes ago,
  and never while Jin is in a fight.
- **Within reach, never on top of you.** Only a freed place 250 m to 1.5 km from Jin.
- **Picked by threat** (2026-12-18, docs/MACRO-LOOP.md 2.2), not at random: a freed place's threat
  is the Mongol-held places (occupied, being cleared, retaken) within 1.5 km (`threat <m>`), times its
  worth (1 + its restore stage: a thriving village is a richer target), plus the heat left there by a
  loud fall in the last 30 minutes. The highest threat is raided; a place whose surroundings are
  cleared is left alone. The War page shows the place most at risk. `random_pick` brings the old
  pick back.
- **Telegraphed.** The mod's ink banner ("Raid on Farmstead, 926 m north-east: defend it within 6
  min"; shipped on since 2026-12-18, the owner's gate G0: before, `no_alert` was shipped and raids
  were lost unseen)
  and a smoke column at the place (the game's own smoke bombs, a silent column of three, made again
  every 20 s while Jin is 120 to 800 m away and never nearer; docs/EFFECTS.md). The attackers arrive after a 90 s warning.
- **Answerable by choice.** Go there (within 150 m): the attackers come in waves (the fortress
  loop's counter-attack: 2 waves of 4, 30 s apart, drawn from the nearest Mongol group and alarmed
  so they come at you). Beat them all and the place is **held**, which is what the war table can
  turn into a reward. Stay away: 5 minutes after the warning the place is **lost**, retaken
  off-screen (no spawns far away), and the camp goes back under Mongol control on the map.
- **Exploring is not punished more than it must be.** The deadline waits while Jin is fighting
  somewhere else; a raid saved mid-way comes back freed on the next load.

## The map model

Raids read and write the territory book (`src/game/Territory.h`): Freed -> Raided (warned) ->
Freed ("raid beaten", or "raid fizzled" with no reward) or Lost ("raid lost"). The war table
(0.2d) listens to those changes. Until 0.2b's book (`territory::Global()` in TerritoryGame.cpp)
is linked, `RaidsGame.cpp` uses its own: every 30 s of play it lists the camps (farmstead,
roadblock, warcamp) the map reads free, keyed by their liberation task id, as fortress.txt keys
them.

## `raids.txt`

Shipped `on` (pre-beta). Off without the file.

| Word | What |
|---|---|
| `off` | As if there were no file. |
| `probe` | Log only: nothing moved, spawned, signalled or retaken. |
| `every <min>` | Mean time between raids (25). |
| `start <min>` | No raid in the first minutes after a load (8). |
| `first <min>` | No raid on a place freed less than this ago (10). |
| `warn <s>` | The warning before the attackers arrive (90). |
| `answer <s>` | After the warning, how long before the place falls (300). |
| `near <m>` | Jin this near is there to fight (150). |
| `away <m>`, `reach <m>` | Only places this far from Jin (250 to 1500). |
| `waves <n>`, `size <n>`, `gap <s>` | The attack (2 waves of 4, 30 s apart). |
| `no_retake` | A lost camp stays free on the map (the book still says lost). |
| `allow_original_save` | The retake may write the game's own save (else only the mod's save). |
| `no_smoke`, `smoke_ammo <n>`, `smoke_range <m>`, `smoke_near <m>` | The signal (on, 19 the smoke bomb, 800 m, none nearer than 120 m). |
| `no_alert` | No ink banner. |
| `random_pick` | The raided place picked at random, as before 2026-12-18. |
| `threat <m>` | The threat's reach (1500). |
| `test` | For trying it: start 0, first 0, every 3 min, warn 30 s, answer 90 s. |

## What it writes to the log

Lines start `raids:`: `raids: <place> (0x...) raid warned / attackers arrived / held / fizzled /
lost (why), N m from Jin` (the warning's why gives the pick: `threat 6 (3 Mongol place(s) within 1.5
km, worth 2, heat 0)`); `raids: banner: "..."` for each ink banner; the first smoke column of each raid (made or not); the retake
(`retaking the camp` or `NOT retaken (why)`); an `idle` line at most every 10 minutes (freed
places, raids so far, the next look). The fight's own lines are the fortress loop's
(`fortress: raid on ...`, `fortress: counter-attack on ..., wave 1 of 2: 4 of 4 Mongols made`).

## How it is built

- `src/game/Raids.h`: the director (pure, `raids_selftest`): the pick, the warning, the waiting,
  held, fizzled, lost, and the book's moves.
- `src/game/RaidsGame.cpp`: the game side: play time, Jin's place, `roommove::InFight()`, the
  smoke (`smokeatpoint::Spawn`), the ink banner (`quests::ShowBanner`), and the hand
  over to the fortress loop.
- `src/game/FortressGame.cpp`: `StartRaid` starts a counter-attack with the raid's own numbers
  (`Fortress.h` `Counter::StartRaid`, `ForCounter`), for real whatever fortress.txt says (it ships
  `probe`); its waves' donor rosters count towards "every wave beaten"; `RetakeForRaid` queues the
  re-occupation (FORTRESS.md "Re-occupation") through the task graph's gate. A raid works with
  fortress.txt off; the fortress loop's own lines then stay quiet.

## Not known until it runs (untested)

- Whether the smoke bomb made far from Jin shows (or shows from afar), and whether it is safe to
  make on the image call (it was found for Kage-Kubi's run in the camera update).
- Whether the donor Mongols reach the place; a raid on a place with no Mongol group within 300 m
  cannot send attackers and ends "fizzled" (freed, no reward).
- The retake is FORTRESS.md's re-occupation, never run in the game yet: whether the garrison
  comes back. Towns and castles are never retaken on the map (story missions); the book still
  says lost.
- The compass words assume the game's +x is east and +y north.
- Held may come early (10 s after the last wave with no Mongol standing within 80 m of the
  place, counting the donor groups).
