# Iai Flash (居合): the draw that is the cut

> **Status (2026-12-10):** 🟡 built and on, not confirmed in the headset (README). In a challenge every draw is a flash (✅).

In a challenge every draw is a flash, whatever its speed: [CHALLENGE.md](CHALLENGE.md).

**Reworked 2026-12-07** on branch `feat/iai-rework` (from main e940c00): phase 1 of
`build/housekeeping/captures/IAI-REWORK-RESEARCH-2026-12-07.md`. **UNTESTED IN GAME**: built
and checked offline (`iai_selftest`, `native_climb_selftest`).

The owner, 2026-12-07: "Iai Flash, this skill should be reworked. Right now it's almost like a
quick toggle for motion, but with all of the jank that the previous one had with the
locomotion... What this should do instead is just replace or look for the address for the
perfect parry slash and just do one of those, but in real-time speed instead of slow down."

So a fast draw now gives the game's own perfect-parry counter slash on the enemy, at the
world's own speed, with no parry first. The mod adds no dash, no pull, no hitch and no slowed
time.

## Reach and the dash (2026-12-10, fix/iai-reach-dash, UNTESTED IN GAME)

The owner: "sometimes I do it and sometimes I don't ... see when I'm trying to do it and I can't,
and just make it so I can do it at those times". The day's log had 19 draws that were not
flashes: 18 `no enemy within 2.5 m in front` (three with one or two enemies near: 13:36:37,
13:48:14 `(2 near, 1 alive on the flat)`, 13:48:29), one `pulled straight along the scabbard ...
16 deg; needs 30` (14:13:58), one inside Mushin (kept). The challenge's first flash, which dashes
in (`challenge: the first flash: 2.3 m away, so Jin dashes in`), always worked. So:

- **The dash** (`dash on`, the default): with no enemy within `reach` and 45 degrees, the nearest
  living enemy within `dash_reach` (8 m) and `dash_cone` (60 degrees either side of the gaze) gets
  Mushin's own dash and cut, as the challenge's first flash and chain-slash (RealHit.cpp
  `IaiDashStart`, `OwnDashStep`): Jin pulled to him in real time, the mod's hit as he arrives,
  `damage` times the weapon's, through his guard. Missed: the cooldown is given back. Within
  `reach` it is the own cut where he stands, as before (Iai.h `Choose`).
- `across` 10 and `reach` 3 by default (the owner's live tune); `reach` up to 10 m.
- `#` starts a comment (the live iai.txt's comment "needs the dash (queued)" was read as the old
  word `dash`).
- Every draw that is not a flash logs the nearest living enemy: `...; the nearest alive: 4.2 m,
  35 deg off the gaze` (or `no enemy alive on the flat within 20 m`).

Log: `Iai: FLASH by ... on X 5.1 m (...): the dash and cut (Mushin's own dash, real time)`, then
`Iai: the dash to X, 5.0 m away ...`, `Iai: STRIKE on X as he arrived ...`, `Iai: the dash and
cut; N flash(es) this start: ... N dash cut(s) ...`.

## Rework 2 (2026-12-08, bout 230)

The one flash of bout 230 (12:06:36, exit 794 cm/s, an enemy 1.7 m away) was refused: the
parry counter (reasons 123 and 117 both "no") exists only inside a perfect parry's window, and a
flash comes outside one. The fallback then FAILED at 0.8 m, "no ray reached him" (one ray from
Jin's chest). Now:

- **`strike own` (the default):** no game move is asked. The mod's own cut lands on him at once
  (`RealHit.cpp IaiCut`): a fan of five rays (from Jin's chest, his hips, his chest 80 cm behind
  him, above him at the enemy's waist, and from 1.2 m beyond the enemy back at him), the first
  that meets his collision part; if none does, his own first collision part with no ray, at his
  chest. `damage` times the weapon's, through his guard: the game's hit and its hit reaction.
  Jin keeps his body.
- **`strike dive`:** the perfect dodge's dash strike (`C35806AF2D079700`, as Mushin's dive, the
  dodge counter and the tanto impale ask it) at him first, the own cut if it starts nothing.
- **`strike counter`:** the rework-1 way: the parry counter, the own cut if it starts nothing.
- **Speed 300** by default then (35 cm/s since 2026-12-08, the owner: "bring that all the way
  down"; `Iai.h` `kSpeedDefault`): bout 230's casual draws left the scabbard at 30 to 252 cm/s, the
  meant ones at 411 to 794. **Reach 2.5 m**; the own cut after an ask goes to the reach + 0.5 m.
  The cooldown (if one is set) stays.
- The log: `Iai: FLASH by ...: the mod's own cut at once (no game move); cooldown 6.0 s, ...`,
  then `Iai: the OWN CUT on X 1.7 m by a ray from his chest (no game move: Jin keeps his body):
  100.0 damage ... a kill (0.00 left), his reaction the game's own to the hit` (or `... by no ray
  reached him: his own collision part, at his chest`), or `Iai: the own cut on X: FAILED (why)`;
  the tally line counts `own cut(s)`.

## What changed from the first Iai Flash (2026-12-06)

| Gone | Now |
|---|---|
| The mod's dash to him beyond 1.6 m (`roommove::SetDash`) and its own hit (`TryOwnDash`, `DashDamage::Iai`) | The game's counter, asked by key (no movement of the mod's) |
| The hitch: the world at x0.25 for 0.2 s, the focus slot's third owner (`clockslot::WantHitch`, `Owner::Iai`) | Nothing: the counter plays at the world's own speed |
| 4x damage, 8x for a PERFECT draw | The game's counter's own damage; `kill` optional |
| Reach 2.5 m, 3 m for a strong draw | Reach 2 m (1 to 3): the counter covers no distance |
| `dash`, `strong`, `nodash`, `hitch`, `slow`, `perfect`, `aim` | Ignored, with one log line naming them |

Kept: the trigger (a fast draw across the draw line, either hand), the gates and the 6 s
cooldown.

## How it triggers (unchanged)

1. **The draw.** The blade comes free of the scabbard (NativeDraw: Sliding to Held). The
   drawing hand is measured against Jin, from 60 ms before it comes free to 150 ms after.
2. **Fast.** At least `speed` (800 cm/s).
3. **Across.** At least `across` (30) degrees off the draw line. A pull straight up the line
   is a plain draw.
4. **Either hand.** The left hand's draw is the reverse one.
5. **May it strike?** Not inside Mushin or a standoff (there the draw is their draw-cut), not
   dead or down, in a cutscene or menu, on horseback, or while something has Jin's body (a game
   move, a finisher, Kage-Kubi, Mushin's strike). **New:** not while the game's own counter
   window is open (after a real perfect parry or dodge, the swing there is the game's counter
   already). Then the cooldown, then the cost.
6. **An enemy.** The nearest living enemy on the flat, 45 degrees either side of the gaze,
   within `reach` (2 m). **New:** one whose attack is coming at Jin is picked before a nearer
   one who is not. No enemy: a plain draw, and no cooldown spent.

## What it does

1. **The ask.** RealHit.cpp `IaiStep` writes him into Jin's attack target (holder +0x530) and
   asks Jin's katana for the parry counter's ability `C35806AF769BB7FF` at him. This is
   `+0x873320`, through `AskDive`, the same byte-checked call Mushin's dive uses. It asks with
   reason 123 (by its key, from any of the katana's moves), then 117 (the perfect dodge's
   window). It asks again while nothing has started, for up to 200 ms or 8 asks (`AskDiveAgain`).
2. **The move.** Jin's body goes to the game's move as `gamemove::Kind::IaiCounter`: the
   counter's timing (lands by 0.8 s, ends by Jin's action 0.8 to 1.8 s after), its start
   checked at 300 ms, no pull. A miss hands the body back when Jin's own move ends.
3. **If the game starts nothing**, `fallback own` (the default) makes the mod's own hit, but
   only if he is within the blade's 1.6 m. There is no pull. It does `damage` (4) times the
   weapon's damage, through his guard. Beyond 1.6 m, or with `fallback none`, nothing happens
   and the cooldown is given back.
4. **The time scale.** It is read every camera update while the counter runs, and logged at
   the end. The slow motion after a real perfect parry belongs to the parry (it starts 90 to
   300 ms after LB, before any X), so the asked counter should run at 1.00. If the log shows less,
   phase 2 compensates (the research's section 2.6).
5. **A sharp pulse** in both hands (70 ms) at the flash.
6. **The cooldown:** `cooldown` s (default 0 since 2026-12-11: none) from a flash that struck (`cooldown`). It is given back when nothing at
   all happened. `cost 1` makes it spend Resolve too (none while infinite_resolve.txt is on).

An ask that throws turns the ask off until the game restarts, for Mushin's dive too (as
before: `g_diveCode = 0`).

Not done yet:
- **LB.** The game may refuse while LB is down (the mod's block hold). The ask line says
  `LB down` then; the ask-again window may cover it.
- **Plan B.** Faking the parry state for reason 117 (phase 3) is not built.
- **Real time.** Compensating a slowed time scale (phase 2) is not built.
- **The edge flash.** The white edge flash on the blade (phase 4) is not built.

## Settings (`iai.txt`)

A development switch: on with no file; `off` in it turns it off. Words on any line:

| Word | Default | Range | What |
|---|---|---|---|
| `speed` | 35 (300 until 2026-12-08) | 10 to 4000 cm/s | the drawing hand's speed at the exit |
| `across` | 10 (30 until 2026-12-10) | 0 to 90 deg | off the draw line |
| `reach` | 3 (2.5 until 2026-12-10) | 1 to 10 m | how far the enemy may be for the cut where he stands |
| `dash` | on | on, off (or `dash <m>`: on, and its reach) | beyond `reach`: the dash and cut |
| `dash_reach` | 8 | 2 to 20 m | how far the dash goes |
| `dash_cone` | 60 | 10 to 90 deg | either side of the gaze, for the dash |
| `strike` | own | own, dive, counter | the own cut at once; or the dash strike, or the parry counter, asked first |
| `cooldown` | 0 (none, 2026-12-11) | 0 to 120 s | after a flash that struck |
| `cost` | 0 | 0 to 10 | Resolve per flash |
| `key` | the strike's | hex, not 0 | the ability asked with `strike dive` or `counter` (a bad one keeps the default, logged) |
| `kill` | off | | his health lowered just before the ask so the counter kills, only if `damage` times the weapon's would kill him too (a brute keeps his) |
| `fallback` | own | own, none | the mod's own cut within the reach + 0.5 m if the game starts nothing |
| `damage` | 4 | 1 to 100 | the own cut, times the weapon's |
| `probe` | off | | every 100 ms for 1.5 s after the ask: the time scale, the katana's move, his health, how far apart |

## What to look for in the log

- `Iai: iai.txt (none: the defaults): Iai Flash ON: ...` once at the start.
- Each draw that is not one: `Iai: not a flash by the right hand: exit 640 cm/s, across 12 deg:
  too slow ...`.
- `Iai: FLASH by the right hand: exit 1340 cm/s, across 62 deg, on 1A2B... 1.4 m (8 deg off the
  gaze): the game's perfect-parry counter asked at him, ...`.
- **The ask:** `Iai: counter asked (reason 123): yes (by its key; C35806AF769BB7FF at 1A2B...
  1.4 m, the katana's move ...)`. If 123 says no, there is a second line: `Iai: counter asked
  (reason 117): yes|no (...)`.
- `Iai: the counter STARTED 0 ms after its first ask (...): Jin's move 598BA50B2450B1AC at
  1A2B... (the parry counter's own)`.
- `finisher: the game's Iai counter landed N ms after X ...`, then `Iai: the counter on 1A2B...:
  LANDED N ms after the ask; H health left (B before)`.
- **The fallback:** `Iai: fallback hit on 1A2B... 1.2 m (the game started no counter: ...): ...`.
  Or `Iai: no counter and no fallback hit on 1A2B...: ... 1.9 m is beyond the blade's 1.6 m`.
- **The time scale:** `Iai: time scale during the counter: 1.00 (the least of N read(s) over M
  ms): real time`. If it says `the game SLOWED time during it`, note the number: phase 2.
- `Iai: the game's counter; 3 flash(es) this start: 2 counter(s) started, 2 landed, ...` as each
  ends.

## Headset test (phase 1)

Deploy a build of this branch (v0.1.425 or later: the deployed asi of 2026-12-06 22:38 predates
any Iai Flash). Start the game from the launcher, record, and read the log.

1. **6 draws at 1 to 2 m:** 4 at aware enemies, 2 at unaware ones. Snap the katana out across
   the body. Expect the counter slash at normal speed with no dash. Read `counter asked (reason
   123): yes`, `the counter STARTED ... 598BA50B2450B1AC` (or B9EA921BFD74396D), `LANDED`, and
   `time scale during the counter: 1.00 ... real time`.
2. **2 draws at about 3 m:** expect a plain draw, `no enemy within 2.0 m in front: a plain draw,
   no cooldown spent`.
3. **1 draw inside Mushin:** expect Mushin's own draw-cut, `... is a flash's, but inside
   Mushin`.
4. **A plain draw:** nothing new, one `not a flash` line.
5. **One perfect parry and a swing**, to check the real counter still works: the draw is
   refused there (`the game's own counter window is open`).

What each result means:
- **123 says no every time** (`no to reasons 123 and 117`, then the fallback hit): phase 3 (the
  faked parry state) becomes the route.
- **The time scale is under 1.00**: phase 2.
- **The enemy snaps or slides to Jin** at 2 m: lower `reach`.
- **He blocks it** (the counter starts, no health lost): note it; the research lists the fix as
  a deeper change.

With `probe` in iai.txt the same draws also log the time scale every 100 ms.

## Every fast draw flashes (2026-12-11)

The owner: "Iai Flash should always trigger when you draw fast no matter what, even in the air."

- `across` is 0 by default (was 10): the exit speed alone decides. A live iai.txt that still says
  `across 10` keeps the old test.
- The game's counter window and a dash already out no longer refuse the draw (the window's swing
  is the dash-kill now, ParryCounter.h; a dash already out gives the cooldown back). A finisher
  or Kage-Kubi that holds Jin's body still does, with its log line.
- `strike own` (the default) is the dash-kill, near or far: Mushin's own dash to him (no distance
  inside the blade's reach), a sure kill (`damage` times the weapon's on an elite or a boss),
  always connecting (the own cut finds him if no ray does), and the draw's own blade and motion
  put on his body for dismember.txt's `across` and `head_across`.
- In the air: the census takes enemies up to 15 m below Jin's feet (a jump, a fall, a leap off a
  roof); the dash pulls him across while the game keeps his fall and landing (jump.txt: no fall
  damage). Not tried in the headset yet.
- No enemy in reach: an empty flash, a glint off the blade's tip and a sharp pulse; no cooldown.
