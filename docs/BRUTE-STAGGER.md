# Brutes and shields: guard wear, reactions, the break and the finisher (2026-12-17)

The owner, headset, bout 369: "Brutes guard too much or too unrealistically, perhaps it's code we put
on their shield, but we apply no stagger damage. We need to re-implement stagger and force animation
reacts when we hit shields. I tried to do finishers on them as well but didn't work."

Status: built, **untested in the headset**. Addresses are of build v1053.9.1110.1020. [static] = read
from the code, [log] = from a log, [guess] = not confirmed.

## What was found

### 1. What the game does, and what our hits gave it

- The game keeps guard points next to a person's health: the most at `+0x197C`, what is left at
  `+0x1980` (`Broken.h`). A heavy attack takes block damage; at 0 the damage step runs its guard-break
  branch (`+0x854E37`), which puts the status Staggered on him (3 s) [static]. A HeavyShieldman has 200
  health and 175 guard points [log].
- **A blade wore nothing.** `guard_break.txt`, the switch for wearing a guard with the blade, has not
  shipped since the revert of 2026-12-15. Only Jin's heavy swing wore a guard, and only when the guard
  stopped it; punches and bashes wore theirs. In bout 369 a brute's guard read 175 of 175 all through,
  but for one punch (166) [log].
- **Nothing was played.** With `enemy_guards.txt` `ai`, a stopped swing asked for no reaction at all
  (`no block of his own: ... no forced pose`) [log]. In the game an enemy's guard-hit reaction is the
  other half of Jin's own move, which a VR swing does not run (RE-NOTES "The outcome decides the block"),
  so nothing of the game's came by itself either.
- **The game's Stumble and knock-down were refused every time, since they were added on 2026-12-09.**
  The line at 08:34:00 says `knockdown: +0x6A37A0 is not as expected`. The mod did that itself:
  `HitLog.cpp` installs a hook on the first bytes of `+0x6A37A0` at every start, and
  `KnockDownGame.cpp` then compared those bytes with the game's. So the head punch's knock-down, the
  shield bash's bump and launch, and the lock break's stagger of the samurai all ran on their
  fallbacks. Fixed: an entry that begins with a hook's jump is accepted, because the rest of the same
  function is still checked byte for byte.
- A Stumble's start is visible. The stun node's start (`+0xAA1100`) puts a new number in the person's
  `+0x16D0` (through `+0xACEC00`) [static], the field the mod already reads on Jin as his "action". The
  mod reads it before an ask and 150 ms after, and says whether he did anything.

### 2. How often he guards

All the blade's meetings with a shield in the logs of 12-16 and 12-17 (the line is limited to one each
200 ms):

| His guard window | Meetings | What happened |
|---|---|---|
| Closed | 11 | the cut landed on his health, though the blade met the shield |
| Open, power under x1 | 6 | stopped: no wear, no reaction |
| Open, power x1 or more | 4 | cut straight through the shield for full damage |

(One of the 4 was at x0.40: that one was Mushin's, which cuts through everything.)

So by the numbers he did not guard too much. The same shield was a wall, air, or a thing that does
nothing, with no visible difference between them, and never gave way. That is the unrealistic part.

A brute's guard is driven by the swings the mod tells him of (`fake_attack.txt`): his class has no
response to being hit (`hears hits: NO`), one always-on set of reactions, and no react sets [log]. So
telling him fewer swings is what makes him guard less.

### 3. Why no finisher

- In bout 369 **no finisher was even tried on a brute**: there is no `finisher:` line for any of them
  [log]. The one killing blow on a brute from the blade was taken by the decapitation, the other brute
  died to the Iai Flash.
- The mod asks for one only when the swing would kill, or for a stab into a **broken** guard. His guard
  never broke (1), so the second never came.
- After a guard stops a swing, the mod keeps the finisher away for 1.5 s (`kGuardedMs`: X into a raised
  shield is blocked). The swing that breaks a guard counts as one it stopped, so the finisher was also
  barred for the first half of the opening.

## What was built

`src/game/GuardStagger.h` (the rules, `guard_stagger_selftest`), the "Guard stagger" part of
`RealHit.cpp`, `KnockDownGame.cpp` (the fix, and a Flinch by the game's own setter `+0x850B10`), and
`EnemyReactionGame.cpp` (`OnAsked`). The switch is `guard_stagger.txt`, shipped. Without it everything
is as before.

1. **Wear.** Each meant blade hit on a raised guard wears `share x power` of his whole guard, times
   `heavy` for Jin's heavy swing. A cut that goes through a weapon's guard wears the same. A hit that
   lands past a guard wears `landed` (half) of it, as the game's heavy hits do.
2. **Shields hold.** A raised shield is not cut through any more, however hard the swing
   (`shield_cut`); it wears instead. Mushin still cuts through, and a weapon's guard is still cut
   through from x1. A heavy swing no longer breaks a shield's guard at once: it takes 2 or 3.
3. **Reactions.** Each solid hit on a guard asks the game for a reaction by its grade:
   - light: his own guard-hit reaction (code 9), else a Flinch;
   - heavy: the game's Stumble away from you, else the guard-hit reaction, else the blocked-tag hit;
   - the break: his own guard-break reaction (code 1), else a Stumble, else the blocked-tag hit.

   The asks are tried in order until the game takes one, and a Stumble or Flinch that starts nothing
   within 150 ms counts as a no. Never a pair: the samurai's body is not touched.
   Nothing is asked of him while a move of the game's has him (a finisher, any pair).
4. **The break.** The breaking swing is a hit with enough block damage for the game's own guard break.
   For `open` ms nothing stops a cut; then the guard is whole again.
5. **The finisher.** With his guard broken, the 1.5 s bar does not apply, and a solid swing finishes him
   at 35% health or less (his health is lowered for the game's own attack, as for any killing swing).
   A stab into the broken guard is still the game's execution, at any health. What the game then plays
   is watched as before (LockBreak.h: a finisher counts only once it has really started).
6. **Guarding less.** After a heavy reaction his guard is down for `down` ms, and he is told of no
   swing. A shield bearer or a brute reads `reads` of your swings, and none once his guard has been up
   for `hold` ms. A shield covers `arc` degrees either side of where he holds it.
7. **Recovery.** Left alone for `rest` ms, `recover` of the guard comes back each second.

## Live words (`guard_stagger.txt`)

| Word | Default | What it does |
|---|---|---|
| `brute` `normal` `elite` `boss` | 0.20 0.34 0.17 0.10 | the share of his guard a x1 swing wears (lower: more swings to break) |
| `heavy` | 1.5 | times that for a heavy swing |
| `landed` | 0.5 | of it for a hit past his guard |
| `solid` | 0.5 | the power from which a hit gets a reaction |
| `heavy_at` | 1.3 | the power that gets the heavy reaction |
| `gap` | 500 | ms between two reactions of the same grade |
| `down` | 900 | ms his guard stays down after a heavy reaction |
| `open` | 3000 | ms a broken guard stays open |
| `rest` `recover` | 4000 0.06 | ms left alone, then the share a second that comes back |
| `shield_cut` | 0 | the power that cuts through a raised shield (0: none) |
| `arc` | 80 | degrees either side of the shield |
| `reads` | 0.7 | of your swings a shield bearer reads |
| `hold` | 2500 | ms of guarding after which he reads none |
| `finish` | 0.35 | of his health at which a broken guard is finished |
| `light` `strong` `break` | see above | the ladders: `blocked flinch stumble breakanim tag none` |

Swings to break a brute (175 points) with the defaults: 5 at x1, 6 at x0.8, 4 at x1.2, 12 at a tap's
x0.4; heavy two-handed swings (x1.25 to x2.0) 3, or 2 from x1.6. A normal enemy: 3, or 2 heavy ones.

## The log

- `guard stagger: ON; ...` the numbers, at start and whenever the file changes.
- `guard stagger: swing N at E (brute HeavyShieldman, <how it met him>): power xP; guard A -> B
  of M; <grade>: <what was asked and the game's answer>`: one for each blade hit.
- `guard stagger: E: <ask> for the <grade>: his action A -> B after T ms: he REACTS | nothing started`.
- `guard stagger: E: his guard is BROKEN: open for N ms` and `... whole again`.
- `guard stagger: the last 10 s: ...`: how much of the time shield bearers' guards were up, the swings
  read and not read, and the hits by grade.

## Not known until the headset

- How code 1 and code 9 look when played alone on a brute. If one looks wrong: `break stumble tag` or
  `light flinch` in the file, live.
- Whether a brute's class has a Stumble and a Flinch in his stun map (`+0xB4F180` looks them up by
  class). The `nothing started` lines tell.
- `hit_react.txt`'s body give never took a brute, nor anybody else. Since 2026-12-17 it takes every rig, and
  a blow his guard stops knocks the arm that holds it aside (HIT-REACTIONS.md "The give").

## The shield is solid (2026-12-17, `shield_stop.txt`, `src/game/ShieldStop.h`)

The owner, bout 370: "You can slowly pass the katana through it when it should be blocked but when a fast
swing approaches it is correctly blocked." Only swings that count ever met an enemy's shield. Now the drawn
blade is held at its face, or its rim, at any speed, and the hand with it, as at a wall. No damage and no wear
from it: the swing is still judged by where the player has the blade. It does not stand (and a swing goes
through) in slow motion, Mushin, Kanashibari's realm or a pair, or while his guard is broken or knocked away.
With his guard merely down a real swing (300 cm/s or more at the tip) goes by the shield and lands, as before: the
owner found the guarding fair. A slow blade stops on the wood all the same. `low 1`: the wood stops that swing too.

Words: `low 0`, `most 60` (cm past it before it lets go), `thick 5`, `face <cm>` (where the board is along the
shield's Y; without it, a guess from its box), `grow 1`, `off`. Log: `shield stop:`.

The player's own shield against the player's own blade had the same fault for another reason
(`src/game/WeaponCollide.h`, "A shield is a PLATE").
