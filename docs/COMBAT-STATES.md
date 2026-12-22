# Combat states: who raises a guard, and how it ends

2026-12-22. The beta's top known issue (README): "Combat states can get confused, and an enemy sometimes
blocks by itself." The owner's short note was "combat states confused / sometimes auto-block". Evidence: the
full logs of bouts 400, 401, 403, 405, 406, 407 and 409 (all 2026-12-18; 400 and 406 have no fights). Times
below are from those logs. Nothing here has been tried in the headset yet.

## Short answer

- **The evidence supports the enemy reading.** Two faults of the mod's make an enemy guard at the wrong
  moment. Both are proven by the logs and fixed on `fix/combat-states`:
  1. **A guard over his hurt.** The blade lands, and 67 to 152 ms later the mod starts the enemy's Blocked
     reaction: 4 of the 11 guards the mod raised that day.
  2. **The swing that is told is not the swing that hits.** A stroke that turns back while still fast is a new
     swing number, but the telling watched only "a swing is active", so a flurry counted as one swing. Enemies
     were told of its first wave and never of the cuts after it: 52 of 173 contacts (30%).
- **The samurai does not guard by itself in these logs.** Every one of their 29 guards has a cause. The log
  shows the end of 25, each within 1.2 s; the other 4 ends were not logged. One weak spot remains: the off-hand forearm (below).
- **Not settled:** whether an enemy's guard also goes up with no swing at all. The old log only looked at his
  guard during a swing. The new `states:` lines answer it.

## The evidence

Counts per bout, from the `react:`, `reaction:` and `combat:` lines:

| | 401 | 403 | 405 | 407 | 409 | all |
|---|---|---|---|---|---|---|
| Answers logged at a swing's start | 18 | 25 | 101 | 62 | 32 | 238 |
| The game's own guard was up: with contact / with none | 4 / 1 | 2 / 1 | 15 / 29 | 2 / 3 | 1 / 2 | 24 / 36 |
| Guard raised by the mod: with contact / with none | 0 / 0 | 0 / 1 | 3 / 3 | 1 / 2 | 0 / 1 | 4 / 7 |
| Soft parry by the mod: with contact / with none | 0 / 0 | 1 / 0 | 0 / 4 | 0 / 0 | 1 / 0 | 2 / 4 |
| Mod's guard started within 250 ms of a hit | 0 | 1 | 3 | 0 | 0 | 4 |
| Contacts | 20 | 32 | 49 | 53 | 19 | 173 |
| Contacts on a swing number never opened | 6 | 10 | 17 | 12 | 7 | 52 |
| Told attacks still open 1 s later | 3 | 9 | 4 | 4 | 3 | 23 of 181 |

"With contact": the blade met him within 1.5 s, on that swing or one of the next two. So 11 of the 17 guards and
parries the mod showed met no blade.

Bouts 407 and 409 ran with ae524bed4 (a swing beyond 300 cm is not told); 401 to 405 did not.

### 1. A guard over his hurt

Bout 405:

```
18:15:06.165 react: swing 134 at 37B0E433000: HURT (...)
18:15:06.234 reaction: guard, at the swing's start: 37B0E433000 PLAYS his Blocked reaction (9)
18:15:06.234 react: swing 135 ...: answers guard (the mod's): alerted (the blade on him 79 ms ago), he defends
```

The others: 403 17:57:16.618 (133 ms), 405 18:14:17.813 (152 ms) and 405 18:14:24.156 (67 ms); in the last two
the other hand's blade had hit him. How it happens:

1. The cut lands. Its tail, or the other hand's blade, is a new swing number.
2. `AnnounceGate` allows one telling in 400 ms *unless the last one met somebody*, so the hit itself lets the
   tail be told at once.
3. `Plan` calls him alerted for 4 s after the blade met him, and that same hit counts. A shield bearer then
   guards with chance 0.80.
4. `OnAsked(9)` starts his Blocked reaction in the middle of his hurt.

**Fix:** `InHurt` (EnemyAIReact.h). For 250 ms after a blow lands he answers nothing, and `Aim` does not tell the
game of the swing either, or the game's own guard would do the same. `hurt_hold <ms>` in `enemy_react.txt`
changes it; 0 is off. Why 250: the four cases are at 67 to 152 ms, and the next answer to a real second cut came
at 308 ms (403 17:57:15.650, a soft parry that met the blade). How long the game's Stumble lasts is not measured.

### 2. The swing that is told is not the swing that hits

Bout 405, one flurry:

```
18:15:11.933 combat: swing 142 told: its tip comes toward 37B072FA000 at 259 cm/s (310 cm from his chest, ...)
18:15:12.544 react: swing 145 at 37B072FA000: GUARDED (his shield's wood stops it ...); his answer at its start: none
18:15:13.180 react: swing 147 at 37B072FA000: BROKEN (...); his answer at its start: none
18:15:13.347 combat: swing 142: sword, told +0 ms, foes 1, outcome 9 Blocked, ... hits 0
```

`Swing::Update` ends a stroke that turns more than 90 degrees and starts the next in the same image, so
`active()` stays true and only `number()` changes. `Aim` looked for a rising `active()`. So 143 to 147 were never
opened: never told, their contacts were written on 142's line, and 142's fake attack stayed on the enemy after its
own stroke was over (up to `kLongestMs`, 1.5 s).

This also corrects the note in ae524bed4: 142's "Blocked with no contact" was 145 and 147 on the shield. Not
telling a swing that is out of reach is still right.

**Fix:** `arbiter::SwingEdge` (CombatArbiter.h): a swing is its number. Each stroke is opened, told and closed on
its own (still at most one telling in 400 ms), and its fake attack closes 0.25 s after the impact it foretold.
**Expect a change in play:** cuts in a flurry that enemies ignored are now told to them, so they may defend more
often against real cuts. If it is too much, lower `defend` in `enemy_react.txt` (0.8).

### 3. Looked at, and not the cause

- **How near the swing is when it is told.** The time to impact at the telling does not separate swings that hit
  from swings that do not (contact in 55, 39, 38, 65, 50, 33 and 36% of the bands from 0.0 to over 1 s), so no
  stricter gate was added. How near the tip came later was not logged; now it is.
- **Moving at an enemy.** The approach speed includes the samurai's own motion. In 39 of 210 told swings the body
  moved faster than the tip approached, but those met somebody as often as the rest (48% against 43%).
- **A reaction of the mod's read as his attack** ("he is attacking"): 2 of 70, both in bout 405. The reaction the
  guard stagger starts is not in the React part's memory. Left alone: counting it would make him guard more.
- **Kanashibari's pose.** 405 18:15:18.682: six enemies play Blocked at once, logged as "the parry kick". It is the
  jutsu's own pose, on purpose. The log line now says `kanashibari`.

## Every writer of an enemy's guard

| Writer | What it does | How it ends |
|---|---|---|
| The game: his melee node (react mode, standing set, stance) | his guard animation; the tag 0x25BD552CE3D14B is his guard window | the game's |
| `FakeAttack` `Begin` (`fake_attack.txt`) | a ring entry: an attack is coming, so the game may guard | `Drop` at the contact; `End` when its swing is over and 0.25 s past the impact, or after 1.5 s |
| `FakeAttack` `TellTarget` (`fake_events.txt`) | event 0x99, the attack ended: his class's response puts him in his react mode | the game's |
| `FakeAttack` `DeflectAtContact` (`fake_guard.txt`) | a paired deflect | not used with `enemy_guards.txt` `ai` (shipped) |
| `EnemyAIReactGame` `AtSwing` (`enemy_react.txt`) | his Blocked (9) or Reversed (10), at the swing's start | the animation's end; the memory counts it for 0.9 s |
| `RealHit` `MakeAsk` (`guard_stagger.txt`) | his Blocked (9) at a light stop, Break (1) at a break | the animation's end |
| `RealHit` `SoftParry` | his Reversed, or his Blocked, at the contact, when none was shown | the animation's end |
| `EnemyReactionGame` `OnGuarded` (`enemy_block_anim.txt`) | his Blocked at a stop | only with the guard stagger off, or in Kanashibari's realm |
| `KanashibariGame` | his Blocked, as the frozen pose | the realm closes: Stun, or let go |
| `EnemyDefend` (the fallback) | his class's react mode | 4 s and 1.5 s with no blade near, at most 12 s |

Read by the blade: `fakeattack::GuardWindow` (seen open in the last 300 ms), `enemyguard::AiUp` (400 ms),
`react::Memory` (`guardedAt` 0.8 s, alerted 4 s, the plan 0.8 s and two swings). All of it is timed by age, so a
menu, a load or a death leaves nothing behind for longer than that.

## Every writer of the samurai's guard

The guard is up while LB is down for the game, or while the mod holds a guard asked by key.

| Writer | Cause | How it ends |
|---|---|---|
| The draw's press (LB, or X then LB in the air) | the game's draw is its guard plan | LB up, 0.32 to 0.37 s in 15 of 16 (one 0.64 s) |
| `BlockHit` `GuardForGame`: a parry by the blade | an attack about to meet the blade, which swings into it | the hold's time: 0.17 s |
| the same: a forearm (`hand_to_hand.txt`) | an attack about to meet the forearm | 0.16 to 0.17 s by key; the first of a session is LB: 0.33 to 1.12 s |
| the same: an arrow | an arrow about to land | 0.10 to 0.41 s asked |
| `Mushin` | ends any hold as its focus starts | |
| downed or dead (`JinDown.h`) | refuses and ends all | |

`directblock::Hold` and the pad's hold are both a time to end at, so neither can stick. Four of the 29 guards have
no end in the log (401: a forearm's and two arrows'; 409: an arrow's): after its first 40 lines the probe writes at
most one LB line a second. The new lines time every one.

**The forearm** is the one place the samurai can seem to block alone: with the katana in one hand, the off-hand
forearm in front of the body and moving at only 143 to 214 cm/s made a "perfect parry" (6 of 7; the seventh 453).
An enemy's attack was 19 to 158 ms away each time, so it has a cause, but the player may not have meant it. The
speed it needs is `hand_to_hand.txt`'s, which is the owner's to set. Not changed.

## The new log lines (`states:`)

`CombatStates.h` (rules), `CombatStatesGame.cpp` (feeds and logs). Every 50 ms it looks at the enemies within 7 m,
with the blade drawn or not. It only reads. One line per finished guard, at most 400 a session:

```
states: <enemy> (<class>) guarded N ms: <verdict>; <the mod started it (who) | the game raised it>; his guard
window open|never open; before it: ... ; in it: ... ; the tip N cm from his chest at its nearest
```

- `ANSWERED a blade that met him`: right.
- `NO BLADE CAME`: a swing was told him, or the mod raised his guard, and nothing met him. The nearest tip says
  whether it was a near miss (fine) or a swing far away (then a reach rule on the tip is the next fix).
- `OVER HIS HURT, no blade after it`: should be gone. One within 250 ms of a hit means the fix failed.
- `BY ITSELF, no swing`: the game raised it with no swing of the player's.

A shield bearer's guard is up by nature: `BY ITSELF` is only counted for them. Every 10 s: `states: the last 10 s:
N enemy guard(s) over: ...`. For the samurai: `states: the samurai guarded N ms: asked for <what>`, and `STILL UP
after 3000 ms` if one ever sticks.

## Self-tests

`combat_states_selftest` (the verdicts, on the logs' sequences), `enemy_react_selftest` (`HurtHold`: bout 405's
swings 134 and 135), `combat_arbiter_selftest` (`TestSwingEdge`: bout 405's flurry of 142 to 147).
