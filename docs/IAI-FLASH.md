# Iai Flash (居合): the draw that is the cut

> **Status (2026-12-18):** 🟡 built and on, the detection and targeting rework of 2026-12-15 not confirmed in the headset; its own look and sound (2026-12-18) untested. In a challenge every draw is a flash (✅).

In a challenge every draw is a flash, whatever its speed: [CHALLENGE.md](CHALLENGE.md).

## Sword style: pulls in hand, impact frame, slow motion, the Ki chain (2026-12-18, second round, UNTESTED IN GAME)

The owner: "Iai flash should do an impact frame and a bit of slowmo for 3 seconds or 2 seconds and it
needs a synthesized close lightning sound, so like a electromagnetic Zap hitting mixed with unsheathing
sound. Also has some weird threshold that doesn't let you re do until you resheathe the weapon. Any
fast pull should trigger it so it's more of a sword style." Then: "Let the slomo and iai flash chain
cost 1 ki per kill so it can replace the stand off system of more of a natural fast draw that is
always accessible." And: "Challenge at this point can be just a thumbrest trigger to call all enemies
toward you and give you one extra ki and fill it for the iai flash, after the flash max ki goes back
to what it was before."

**The threshold** was the trigger itself: a flash was decided only as the blade left the scabbard
(Sliding -> Held), so a second one needed a sheathe. Now (`Iai.h PullWatch`), with the katana in hand:

| Stroke | What counts | A flash? |
|---|---|---|
| a draw | the blade leaves the scabbard (as before) | yes |
| a **PULL** | the drawing wrist was within `pull_zone` (35 cm) of the hilt's place at the hip (learned where the hand holds the sheathed hilt), and within `pull_time` (0.3 s) of last being there it reaches `speed`, at least half of it **away** from the hip | yes, `pull_cooldown` (1 s) after the last flash; back into the zone for the next |
| a **CHAIN** stroke | inside the slow motion after a paid kill: any new fast stroke (the wrist under half of `speed` since the last flash), from anywhere | yes, `chain_gap` (0.3 s) apart |
| a swing | anything else at `speed` or more (a cut from the guard, a stroke toward the hip, too long after the hip) | no (counted in a 10 s line) |

**The chain and Ki:** a flash that **kills** pays `cost iai` Ki (1, ki.txt; the shipped default is now
1, per kill) and starts the slow motion (or begins it again): the world at `slow_depth` (0.3) for `slow_time`
(2 s, the last 0.5 s easing back), the samurai at real speed (the focus slot, beside Mushin's, the air
dash's and the perfect parry's: the least wins). In it every fast stroke flashes at the one looked at.
With less than the cost the kill stands, but nothing is charged and no slow motion starts (one running
is not begun again). A flash that does not kill costs nothing and slows nothing.

**The impact frame:** at the cut, a white flash over the whole view for 22 ms, then an ink (near black)
frame for 22 ms, then the pale edge pulse (the comfort vignette's sting ring stretched over the view;
an empty flash: a weaker white only). Nothing of the headset's image is held or repeated.

**The sound:** the cut is now a close ZAP (a broadband snap, a flickering 110 Hz arc buzz with crackles,
a sizzle tail) over the deep thump, mixed with the steel's shing; the draw keeps its steel ring.

**The challenge** (challenge.txt `mode call`, the default; `mode classic` the old one): the thumb-rest
start alerts the enemies as before and gives ONE more Ki slot, filled; it goes back (Ki over the old
most trimmed) when the chain's slow motion is over, or with no kill by a flash within the challenge's
`time` (30 s). No flashes or chain-slash of its own.

New iai.txt words: `impact on|off`, `pull on|off`, `pull_zone <cm>` (0: every fast stroke is a pull),
`pull_time <s>`, `pull_cooldown <s>`, `slow_time <s>` (0 none, 1 to 3; not `slow`, an old word still ignored), `slow_depth <0.05..0.9>`,
`chain on|off`, `chain_gap <s>`.

Log: `Iai: the hilt's place at the hip learned ...`; each flash `Iai: draw #N by the right hand: FLASH:
a PULL in hand: 412 cm/s, 380 away from the hip, 12 cm from it 140 ms before, on ...` (or `from the
scabbard: ...`, `a CHAIN stroke in the slow motion: ...`); refusals `Iai: a PULL in hand ...: NOT a
flash: the pull's cooldown (pull_cooldown) (0.4 s since the last)`; `Iai: 10 s: N fast stroke(s) in
hand that were not pulls ...`; the chain `Iai: CHAIN link 1: a kill on X: 1.0 Ki paid (3.00 -> 2.00);
the slow motion STARTS (0.30 for 2.0 s ...)`, `Iai: the slow motion: the world at 0.30 ...`, `Iai: the
slow motion ENDS after 2000 ms: the chain had N paid kill(s) ...`; not enough `Iai: a kill by the flash
on X, but 0.40 Ki of 1.0: nothing charged, no slow motion`; the challenge `ki: an EXTRA SLOT for the
challenge ...: most 5 -> 6, filled (...)` and `ki: the extra slot taken back (...): most 6 -> 5, Ki
... trimmed`.

## Its own look and sound (2026-12-18, feat/iai-feedback, UNTESTED IN GAME)

The owner: "Iai flash needs some audio and visual feedback to show it's different." Until now a
flash played like any cut. Now, on every flash (and every empty flash):

- **The draw's ring** (`src/game/IaiSynth.h`, synthesized, no recorded audio): a bright scrape as
  the blade clears the scabbard, then a shimmering steel ring (four inharmonic partials from
  1.48 kHz, about 0.8 s), panned to the drawing hand.
- **The arc** (`src/game/IaiFx.h`, drawn by Ikazuchi's bolt painter in its own steel colour): the
  blade tip's own path from 60 ms before the flash to 200 ms after it, a bright thin trail that
  fades from its tail (each piece 0.3 s), with a fainter inner line nearer the hilt.
- **The edge pulse:** a pale steel ring at the view's edges (30 to 60 degrees out), up in 30 ms
  and gone by 250 ms, at most 0.3 alpha (the comfort vignette's sting ring; nothing fills the view).
- **A dash** beyond `reach`: a straight line from where the onryō stood to the one dashed to,
  1 m up, drawn out in 60 ms, gone by 0.45 s.
- **The cut** (where the blade met him, the dash-kill's or the own cut's): the deep **shing**
  (a whoosh swept down, a low thump, a higher ring), a 1.6 m slash through him along the draw's
  motion (thickest in the middle, cut in over 40 ms, gone by 0.45 s), a four-armed glint facing
  the eye (0.25 s), and a strong pulse in the drawing hand (the flash's own pulse in both hands is
  kept).

Both eyes see one effect: its points are made once in the world for each stereo pair and each eye
projects them with its own camera; frame generation holds them by their keys (FgOverlayHold.h
HoldBolt). The pieces are added to the bolt's scene after Ikazuchi's: if a cast of Ikazuchi fills
it at the same moment, the rest is not drawn (the log says so). The samples use their own
millisecond clock (the performance counter), not GetTickCount64's 16 ms steps.

Words in iai.txt (all on by default): `fx off` (no look), `sound off`, `fx_strength <0..2>` (1),
`sound_volume <0..1>` (0.8, its own, not hand_signs.txt's jutsu_volume; the Iai's sounds play
whatever the hand signs' switch says). `fx off` and `sound off` never turn the flash itself off.

Log: at the start `Iai: iai.txt: the flash's own look ON (...); its sound ON (...)`. Per flash:
`Iai fx: draw #N (a FLASH): the draw's ring at 0.80 (pan +0.3); drawn: the arc along the blade
(K point(s) ...), the edge pulse (0.30) ...`, then `jutsu sounds: the Iai Flash: the draw's ring at
0.80 (pan +0.3)` as it plays; a dash `Iai fx: drawn: the dash line, 12.3 m to him`; the cut `Iai
fx: the cut (the Iai Flash's dash-kill, a kill): the cut's shing at 0.80 (pan +0.3), a pulse in the
right hand; drawn: the slash (160 cm, along the draw's motion) and the glint at (...)`; and when
the look is over `Iai fx: draw #N's look ended: drawn in P stereo pair(s), at most Q piece(s) at
once (the arc A, its inner line I, the dash D, the cut C, the glint G)`.

Self-test: `build\bin\iai_fx_selftest.exe` (`--write-wavs <dir>` writes iai_draw.wav and
iai_cut.wav).

## Detection and usability (2026-12-15, fix/iai-flash, UNTESTED IN GAME)

The owner: "Work on Iai flash to improve its detection and usability." The logs of 12-14 and
12-15 (every `tsushimavr*.log` in the game folder; none older is kept) had **17 draws** from the
scabbard. Every one was decided (each Sliding -> Held edge has its Iai line), and at `speed 35`
**every one flashed**:

| What | Draws | Exit cm/s | Blade out in (ms) | Notes |
|---|---|---|---|---|
| Flash with an enemy cut (regular) | 6 | 138 to 447 | 93 to 321 | 2 cut where he stood (0.9 m at 59 deg, 2.5 m at 35 deg), 4 dashes (8.5, 9.4, 11.8 m at 29 deg, **19.5 m**) |
| Empty flash (nobody within 20 m) | 11 | 88 to 273 | 220 to 536 | the glint and pulse on draws with no fight: false triggers |
| Inside Mushin (its draw-cut) | 2 | 71, 102 | | kept |
| Challenge's first flash | 1 | 242 | | the Oni cut **17.5 m away with no dash** ("by a ray from above him": the first flash dashed only to 8 m) |
| Missed (a meant draw that did not flash) | 0 | | | none: the speed gate passed everything |

So detection was not missing draws; it was taking every draw, and the far targets needed only a
60-degree cone (a 19.5 m dash at 15 deg, 11.8 m at 29 deg).

What changed:

- **The gesture.** The hilt taken at the scabbard, the blade **out within `draw_time` (0.8 s)**
  of starting to slide, the hand at `speed` 35 cm/s or more as it comes free (the owner's
  12-08 tune, kept). Every logged draw passes (93 to 536 ms); a slow, deliberate draw over 0.8 s is
  a plain draw: the one way to draw the katana with no flash (before, every draw flashed).
  Stricter, from the log: `draw_time 0.45` and `speed 100` would keep all six meant draws (138 to
  447 cm/s, 93 to 321 ms) and drop three of the eleven empty ones. `across` stays 0.
- **The target is the one looked at.** `cone` 60 deg either side of the gaze within `reach`, then
  narrowing from `dash_cone` (60) at `reach` to `far_cone` (15) at `dash_reach`. Among those inside,
  the best fit: the least share of his cone off the gaze, plus half the share of the most distance;
  an attacker within `reach` first. With no gaze known, only within `reach` (never a blind dash).
  Every logged flash is still taken with the live iai.txt; 19.5 m at 25 deg, 12 m at 45 deg and
  6 m at 55 deg are not.
- **The challenge's first flash** takes the one looked at (within 90 deg, as before), one within
  20 m before one beyond, and **dashes** to anyone past 2 m up to 20 m (was 8 m): no more cuts from
  17.5 m away. The difficulty caps (damage.txt `special 3`) are unchanged.
- **The ready tick.** With the hand on the hilt of the sheathed katana, every 200 ms: would a draw
  now strike someone? A subtle tick (0.2) in the right hand as it becomes so (at most every
  0.6 s). No tick: a draw now is an empty flash (or refused), and the log says why, once a grip.
- **On a flash:** the sharp pulse in both hands (as before). **On a miss:** one log line with the
  reason; `miss_pulse on` adds a weak tick (0.12).
- **One line per draw**, numbered: `Iai: draw #N by the right hand: FLASH | NOT a flash | an EMPTY
  flash: exit 221 cm/s, across 40 deg, out in 234 ms ...`.

New words: `draw_time <s>` (0.1 to 3, 0 any), `cone <deg>` (20 to 90), `far_cone <deg>` (5 to 90),
`ready_tick on|off`, `miss_pulse on|off`. iai.txt now ships (empty: the defaults).

Headset test: (1) hold the hilt facing an enemy within 8 m: one soft tick, `Iai: READY`; look away:
no new tick; (2) snap the draw: `draw #N ... FLASH`; (3) draw slowly, over a second: `NOT a flash:
... drawn too slowly`; (4) an enemy 12 m away 45 deg aside: no tick, a draw is an `EMPTY flash`;
(5) a challenge with the nearest 10+ m away: `challenge: the first flash: N m away, so Jin dashes in`.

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
| `draw_time` | 0.8 | 0.1 to 3 s, 0 any | the blade out this soon after it starts to slide |
| `cone` | 60 | 20 to 90 deg | either side of the gaze, within `reach` |
| `far_cone` | 15 | 5 to 90 deg | either side of the gaze at `dash_reach` (from `dash_cone` at `reach`) |
| `ready_tick` | on | on, off | a soft tick with the hand on the hilt when a draw would strike |
| `miss_pulse` | off | on, off | a weak tick when a draw is not a flash |
| `fx` | on | on, off | the flash's own look: the arc, the dash's line, the slash and glint, the edge pulse (2026-12-18) |
| `sound` | on | on, off | the flash's own sounds: the draw's ring, the cut's shing (2026-12-18) |
| `fx_strength` | 1 | 0 to 2 | the look's brightness (and the edge pulse's) |
| `sound_volume` | 0.8 | 0 to 1 | the flash's sounds' volume (its own) |
| `across` | 10 (30 until 2026-12-10) | 0 to 90 deg | off the draw line |
| `reach` | 3 (2.5 until 2026-12-10) | 1 to 10 m | how far the enemy may be for the cut where he stands |
| `dash` | on | on, off (or `dash <m>`: on, and its reach) | beyond `reach`: the dash and cut |
| `dash_reach` | 8 | 2 to 20 m | how far the dash goes |
| `dash_cone` | 60 | 10 to 90 deg | either side of the gaze at `reach`, narrowing to `far_cone` |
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
