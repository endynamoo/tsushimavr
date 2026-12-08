# Defense events: parries, blocks and dodges on one bus

2026-12-08, after bout 237. The owner: "the perfect parry and the perfect dodge for the tanto
might be struggling to execute. I don't know if we need to reduce thresholds to make it easier
to do, or give it a fallback like we did with the katana. If we aren't decoupling parries, we
need to start doing that. Same with dodges. Everything needs to be decoupled so it can be
modular and fed to the next one if the next one needs it."

Code: `src/game/DefenseEvents.h` (pure, tested by `tests/defense_events_selftest.cpp`), wired in
`BlockHit.cpp` (the detectors) and `RealHit.cpp` (the tanto's consumer).

## 1. Research: where each defense is detected

| Detector | Where | What it decides | Thresholds |
|---|---|---|---|
| The mod's grade at LB ("parry: LB for ...") | `BlockHit.cpp` Press | block / soft / perfect, then LB down that many ms before the blades meet | `BladeBlock.h` ClassifySwing: soft 840 cm/s, perfect 1680 cm/s, turned 31.5 deg, within 45.5 deg of a right angle, block up to 45 deg; `blade::kNear` 60 cm; poles `PoleParry.h` (perfect flick 450 cm/s, 8 deg turn, 50 deg off; soft 500 cm/s or across within 45 deg). LB leads (`parry_timing.txt`) 100 / 250 / 1200 ms; poles 120 / 200 ms. One table for every blade before this change. |
| The mod meets the attack itself ("block: an attack by ...") | `BlockHit.cpp` (no LB in time) | the same grade, no LB | the same |
| An arm guard ("armguard: ...") | `BlockHit.cpp` PressArm / MeetArms, `Unarmed.h` | block / soft / perfect by the arm's swing | `hand_to_hand.txt`: soft 300, perfect 600 cm/s (`HandWeapon.h` BlockSurface) |
| The game's perfect parry or dodge (its slow motion) | `BlockHit.cpp` UpdateSlowMotion, `SlowMotion.h` | the counter window: the time scale under 0.95 within 400 ms of LB or B; a dodge's when the last press was B (`CounterIsDodge`) | 0.1 for about 1 s, back to 1 over 0.45 s; starts 90 to 300 ms after the press |
| A dodge (B) | `xr/ViGEmGamepad` LastGuardPress / LastGuardWasDodge | only the press; the game decides | none |

`g_perfectTick` (the mod's perfect) is used ONLY when the time scale cannot be read; otherwise
the mod's own "perfect parry" reaches nothing but the LB press.

## 2. Research: who consumes them

| Consumer | Reads | Weapon | Fallback when the game refuses |
|---|---|---|---|
| The katana's counter / dash strike (a swing that MEETS him in the window) | `CounterWindow`, `CounterIsDodge` -> `gamemove::Choose` Counter / DodgeDash, X | katana only (`tanto::AllowsGameMove` false for the tanto) | the swing's own hit is handed back if X does not land |
| The dodge counter (`DodgeCounter.h`, `dodge_counter.txt`) | a dodge's window; swing 600 cm/s, 5 m, 70 deg | ANY blade (the dive asked as `Kind::MushinDive`: the katana's) | the dive asked on every image through the window, then **X** (the katana's dash strike) |
| The tanto impale (`TantoImpale.h`, `tanto_impale.txt`) | a PARRY's window only; swing 500 cm/s, 5 m, 45 deg, grace 300 ms | tanto only | X while the slow motion lasts (the parry's counter), else nothing |
| Mushin's dive (`Mushin.h`) | its own focus; the same dive ability | katana | X, with the pending hit behind it |
| Iai (`Iai.h`, `IaiGame.cpp`) | `CounterWindow` only to stand aside ("a swing there is its counter") | katana | `fallback own`: the mod's own cut (`IaiCut`) within 1.6 m |
| The parry kick (`ParryKick.h`) | `blockhit::LastArmPerfect` (the MOD's perfect arm parry, no game window needed) | hands | its own mod kick |
| FakeAttack, CombatArbiter | none of these | | |

What the katana gets that the tanto did not: (1) a perfect DODGE's window (the dodge counter
asked the katana's dash for any blade, so with the tanto the game's move took the tanto out of
the hand: "tanto: one of the game's moves has Jin's body: the tanto is its"); (2) a fallback
that always does something (X, then the pending hit), where the tanto's parry fallback was
"nothing" once the slow motion ended; (3) Iai's "own strike" path existed but only Iai used it.

## 3. Research: the log of bout 237 (16:30 to 16:45)

- `tanto_impale.txt` in the game folder is **0 bytes**: an empty file is ON (TantoImpale.h
  Parse), not probe. The "tanto impale: probe: ..." lines are TantoImpaleWatch's Phase-0 probe,
  which logs in any mode but off; the impale really asked (16:38:46 and 16:38:49 "dive ASKED (it
  started at once ...)", both landed). It does not only log.
- The game honoured **3** perfect parries in the whole stretch, and none of the mod's
  "perfect" ones: 21 presses the mod graded perfect (20 by LB, 1 met by the mod) brought **no**
  slow motion; the 3 slow motions after LB (16:37:09 katana, 16:38:46 and 16:38:49 tanto) came
  after LB presses the mod graded SOFT (10, 82 and 145 ms before the blades met). The mod's
  grade and the game's verdict do not agree; the game's perfect parry is its own timing.
- 16:39:50 "parry: LB for a pole's attack ... perfect parry (41.3 cm apart, 48.4 deg, swing 699
  cm/s, turned 73 deg) (reverse grip) (pole: a flick into the shaft)": no slow motion, nothing
  followed. 16:39:56 "block: ... perfect parry (57.5 cm apart, 12.2 deg)": the mod met it (no LB),
  no slow motion, nothing followed. These are the "struggling" tanto parries: the tanto had no
  counter without the game's window.
- Perfect dodges with the tanto: 16:39:10 (89 asks refused, X: the katana's dash), 16:39:42 (the
  dive started 313 ms after its first ask: the katana's "Mushin dive strike"), 16:40:16 (B at
  16:40:16.279, slow motion 218 ms later; "tanto impale: probe: counter window OPEN, a perfect
  dodge's ... the main blade the tanto"; the dodge counter's dive asked 72 times in 906 ms, all
  refused while Jin was still in his dodge (action 7620); X at 16:40:17.765 started the katana's
  dash strike E67A4894AAAB7606 in 24 ms; the window closed after 1297 ms; no tanto impale,
  since the impale took only a parry's window). So the game honours X in a dodge's slow motion
  where it refuses the dive.

## 4. Design

**The bus** (`defense::Event`, `defense::Global()`): `{kind: PerfectParry / Parry / Block /
PerfectDodge / Dodge, source: the mod's grade or the game's, weapon: katana / tanto / hands /
foreign, time, attacker, hand, quality 0..1, cm apart, degrees off, swing, the game's window
open, the time scale, id}`. A ring of 64 behind a mutex. Detectors publish once; a consumer
subscribes with a mask of kinds (`Cursor`) and reads each event once, in order (`Next`), or
asks for the newest (`Latest`). Published now by:
- `BlockHit.cpp` Press (the mod's grade at LB), the mod-meets path and `LogArm` (arm guards,
  weapon hands): source Mod;
- `UpdateSlowMotion`: the game's PerfectParry / PerfectDodge when its window opens (source
  Game, gameWindow true), and a Dodge for each B press.

**One table of rules per weapon** (`defense::Rules`, `RulesFor`): grading scales (swing, angle,
turn, distance: the measured value is divided by the scale before the old thresholds judge it),
the counter's speed, reach, cone and grace, whether it takes a dodge's window, its fallback, and
the mod's own window.

| | katana | tanto | hands | foreign |
|---|---|---|---|---|
| swing needed | x1 (840 / 1680 cm/s) | x0.45 (378 / 756) | (own surfaces) | x1 |
| turn needed | x1 (31.5 deg) | x0.8 (25.2) | | x1 |
| angles | x1 (13 / 32.5 / 45 deg) | 25% wider | | x1 |
| blades meet within | x1 (60 cm) | x1.3 (78 cm) | | x1 |
| counter swing / reach / cone | 600 cm/s, 5 m, 70 deg | 500 cm/s, 5 m, 45 deg, grace 300 ms | | |
| takes a perfect dodge's window | (the dodge counter's) | yes | | |
| fallback when the game refuses | X (as before) | X in the slow motion with the own strike behind it, then the own strike within 2.5 m at 2x | none | none |
| the mod's own window after its own perfect parry | none | 1.2 s, from 400 ms after | | |

The katana's row is exactly the old numbers (x / 1.0 is x in floating point), so its grading,
its counters and its fallbacks are unchanged; the selftest checks the katana's grade against
the old one over a grid of 7,000+ angle, swing and turn triples, for swords and poles.

**The fallback decision** (`defense::AfterRefusal`, `tantoimpale::AfterRefusal`):
- katana (`Fallback::X`): X, always (Mushin's dive and the dodge counter, as before);
- tanto (`Fallback::Own`): X while the game's slow motion lasts (the game honoured X at
  16:40:17 after refusing 72 dive asks), the tanto kept in the hand, and the mod's own strike as
  X's own fallback hit; once the slow motion is over, the mod's own counter strike (`IaiCut`:
  rays from Jin to him, his collision part if none reaches; 2x the weapon's hit through his
  guard) if he is within 2.5 m; else nothing;
- `fallback x` in `tanto_impale.txt`: the old tanto way (X in the slow motion, else nothing).

**The mod's own counter window** (`defense::ModWindow`): a perfect parry the MOD graded with the
tanto arms it; the game's own perfect parry or dodge cancels it (its counter is the real one).
From 400 ms after the parry (the game's slow motion would have started by then) for 1.2 s, a
new swing of the counter's speed (not the parry's own swing) strikes the nearest enemy within
2.5 m and 45 deg of the view with the mod's own counter strike, once.

## 5. What changed for the tanto

1. Its parries are graded by its own row (looser: 45% of the swing, 80% of the turn, 25% wider
   angles, 30% more distance). Logged once: "parry: the tanto grades its parries by its own row".
2. A perfect DODGE's window with the tanto in the hand is the tanto impale's: the dodge counter
   yields ("dive not asked (the tanto's: the tanto impale takes a perfect dodge's window)"), and
   the impale asks the dive as `Kind::TantoImpale` (the tanto stays in the hand), on every image
   through the window as the dodge counter does; refused, X for the dodge's dash strike with the
   tanto kept in the hand.
3. Refused after the slow motion: the mod's own counter strike within 2.5 m (was: nothing).
4. A perfect parry the mod graded but the game did not honour (16:39:50, 16:39:56): the mod's
   own counter window, 1.2 s, a swing strikes.

Log lines to look for: "tanto impale: a perfect dodge's counter window opened", "tanto impale:
the mod's perfect parry (event #N ...) armed the tanto's own counter", "tanto impale: the
game's own perfect parry (event #N): its window, not the mod's", "tanto impale: the own counter
strike (...) at ... MADE", "tanto impale: X pressed at ... (the dodge's dash strike); the mod's
own strike behind it".

## 6. Switches (`tanto_impale.txt`, the tanto's row)

No file: off. An empty file: on, every default above. Words: `off`, `on`, `probe` (log only:
the mod's window and the dive say what they would do), `speed`, `reach`, `cone`, `grace`,
`thrust_only`, `key` (as before), and new: `dodge` / `no_dodge` (the dodge's window; default
dodge), `fallback own|x|none` (default own), `mod_window <ms>` (0 to 3000, default 1200; 0
off), `damage <x>` (0 to 10, default 2), `fallback_reach <cm>` (0 to 600, default 250). The
grading scales are in the table (`DefenseEvents.h kTanto`), not a file.

## 7. Not done yet (next)

- The katana's counter, the dodge counter, Iai and the parry kick still read
  `blockhit::CounterWindow` / `LastArmPerfect` directly (identical behaviour was asked); each
  can move to a bus cursor as the tanto's did.
- The katana could get the mod's own window too (its row's `modWindowMs`, 0 now): the log says
  the game honours few of the mod's perfect parries with any blade.
- Why the game honoured three SOFT presses and none of 21 PERFECT ones is open: the leads
  (`parry_timing.txt` 100 / 250 ms) may suit the game's window better at the soft lead.
- The second hand's tanto is graded by its row; its swings never counter (no game moves from
  the second hand).
