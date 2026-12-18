# Mushin (無心): Jin's first ability

> **Status (2026-12-10):** ✅ confirmed in the headset (README), including the normal-speed Jin and the Resolve drain. The "untested" notes below are from before those headset runs.

2026-12-04, branch `feat/mushin` (from `feat/alpha-next`). Nothing here has run in the game yet:
everything is **UNTESTED IN GAME**, built and checked offline (`mushin_selftest`, 96 checks).

**The name.** Mushin, "no-mind": the samurai's calm, clear focus in combat, the mind that does
not stop on anything, so that time seems to slow. It is proposed to the owner; the name is one
constant (`mushin::kName` in `src/game/Mushin.h`), so a rename is one line for the log (the file
`mushin.txt`, the launcher's label and the controls row say it too).

## The stance (2026-12-18, UNTESTED IN GAME)

> "We need to change the button for Mushin to a gesture similar to raiken where you hold the
> weapon and do the same stance to enter Mushin that way sprint gets a dedicated button."

Mushin no longer begins by the kick (the left grip on the scabbard and L3). A left stick click is
always the game's run; with the left grip on the scabbard it also pushes the hilt up (the
koiguchi, [KOIGUCHI.md](KOIGUCHI.md), its own verified animation, unchanged), which in combat
fills Ki faster (ki.txt `koiguchi_regen`, below). `kick l3` in `mushin.txt` brings the old kick
back for a test.

**The pose** (`src/game/MushinStance.h`, tested by `mushin_stance_selftest`): Raiken's chamber
([RAIKEN.md](RAIKEN.md)) with a weapon held.

- A melee weapon in a hand as its real grip: the katana, the tanto or an enemy's weapon (never
  the scabbard, a gadget or a pull still on its way; `camera::HandHoldsWeapon`).
- The other hand: a closed free fist (grip and trigger past 0.6), or the second grip on the same
  handle (two hands, TwoHand.h), or a second weapon (dual wield).
- Both thumbs on the thumb rests (or resting on the sticks on controllers without one,
  ThumbSense.h).
- At the ribs, by Raiken's ranges (raiken.txt `forward` `side` `below`, defaults -10 to 20 cm
  ahead of the head, 10 to 36 cm out to each hand's own side, 28 to 60 cm below the head, scaled
  by calibration.ini's height): both hands; with two hands on one handle, the weapon's hand, and
  the second hand within 25 cm of it.
- Optional (`stance upright <deg>`, 0 by default: not asked): the weapon hand's controller
  pointing within that of straight up or down.

Held 0.3 s (`stance hold`) it begins Mushin (its cost, 1 Ki; refusals are said as before); while
Mushin runs, held 1 s (`stance end`) it ends it; sheathing still ends it. A guard out in front
never counts (the hands must be at the ribs, out to their sides). Raiken asks for both hands
free, this for a weapon: neither takes the other's.

**The gesture guard** ([GESTURES.md](GESTURES.md), GestureGuard.h): while held (Owner `Blade`)
it holds off the horse call, the map scroll, the focus grip (and 0.5 s after) and a belt gadget's
take; the jutsu clap and a seal (0.5 s after) and the horse call's whistle hold it off.

**The log** (to capture the owner's real pose, as RAIKEN-POSE): `Mushin: the stance TAKEN (...;
left F ahead, S out, B below; right ...; N cm apart; the weapon hand (right) T deg from
upright; thumb rests 1/1; grips, triggers; xK for the height): holding 0.3 s to begin`,
`Mushin: the stance HELD 0.30 s: Mushin begins (its cost)`, `Mushin: BEGINS by the stance (a
weapon held, the hands at the ribs): ...`, `Mushin: the stance let go after 0.12 s (why)`, and
for a try that is not the stance (the hands ready but not at the ribs, held 0.25 s; at most one
every 3 s) `Mushin: the stance tried, not taken: a hand not at its side of the ribs (...the same
places...)`.

## The owner's design (2026-12-04, after bout 151)

> "Make it easier: you can cut through the enemy's guard. This is a buff for Jin; right now
> Jin's pretty nerfed. We'll make it harder later."
>
> "This is the first ability. Name it from the lore, something a samurai would do, signifying
> focus and slowed-down time. Whenever your hand is at your scabbard and you push the hilt up
> with the left stick, you get a few seconds of focus."
>
> "Matter of fact, make it the dash strike that we use. And make it always hit. Make it strong."
>
> "The Mushin dash strike should do the game's dismemberment." "Mushin in normal combat costs
> the game's Resolve, so it can't be used with no Resolve. In a standoff it's free."

## How it plays

1. **The kick** (until 2026-12-18; now the stance, above, and the kick only with `kick l3`). The left grip on the scabbard, the sword in it, and L3 or a firm push up of the
   left stick (over 0.7, after it was under 0.3: walking already pushed is no kick). The hilt
   pops up (NativeDraw's thumb push, the koiguchi; only the hilt: the game is asked to draw when
   the right hand pulls, since bout 208), both controllers give a deep pulse, and the
   world slows to `slow` (0.3) for `time` (3) real seconds. The player's hands and view stay real
   time.
2. **Draw and cut.** Drawing the katana in the focus is the point. The first draw-cut (the drawn
   blade in the right hand, the wrist over 300 cm/s, as the standoff's draw-cut) is the **Mushin
   strike**: the nearest living enemy within `reach` (8 m) and 45 degrees of the head's heading
   is the target. Since bout 220 the mod pulls Jin to him and makes its own hit as he arrives,
   with no game animation (below, "No game animation in the focus"); until then X went to the
   game aimed at him (his `+0x530` attack target), Jin was handed to the game's move
   (`GameMove.h Kind::Mushin`, the finisher's hand-over), and the two were pulled together
   (`CombatPace.h Pull`, up to 6 m/s): **the dash** (`strike dive|x` still does). If the blade
   touches an enemy first (or nobody was in front for the dash), that hit is the strike instead,
   on him.
3. **It always lands.** His health is lowered just before X so that X's own hit does `damage`
   (6) times the weapon's (a kill for a basic enemy: a katana's 25 times 6 is 150). If X does
   not land, the mod's own hit is made (from the blade's ray, or for the dash a ray from Jin's
   chest to his), even when Jin's move had started (then once that move is over, 0 to 400 ms
   later). It goes through his guard (never stamped Blocked).
4. **The focus's other hits** also cut through guards and do `damage` times.
5. **The end.** Time comes back at the end of `time`, 1.5 s after the strike went to the game
   (the strike's slow motion outlasts `time`), on sheathing (after a draw in the focus), a
   cutscene, a menu, Jin's death, a standoff starting (its kick owns the focus there), or
   `mushin.txt` removed; never later than 12 s. A light tick on the right controller.
6. **The cooldown.** `cooldown` (default 0 since 2026-12-11: none) after the end: a kick before that gets a light buzz and the
   log line `Mushin: the kick refused: still cooling down`.
7. **Resolve.** Outside a standoff it needs `resolve` (1) of the game's Resolve to begin; with too
   little, a light buzz and no focus. Then it drains (below, "The drain and the speed"); with
   `drain 0` it spends `resolve` once at the start instead. Resolve is Jin `+0x43A4` (found statically on 2026-12-06, below;
   not seen in the game yet), used when the game's code matched at the start. In a standoff, and
   while `infinite_resolve.txt` keeps Resolve full, it is free; `resolve 0` makes it free too.

## No game animation in the focus (after bout 220, UNTESTED IN GAME)

Branch `fix/mushin-no-anim`. The owner after bout 220 (2026-12-06): "When I was using the
skill, it worked good, but the moment I went to attack the enemy, it kept trying to lock me in
this blocking animation. So I think it's better if we just don't have animations and are just
able to keep slicing through the enemy without getting locked into an animation or a finisher."

**What locked Jin.** In Mushin (20:58:17 to :33) every strike went to the game: the dive was
asked and refused, then X aimed at him, and the game's move held Jin 1.3 to 1.9 s a strike
(`finisher: START, the game has his body` ... `END`); each real swing in it was `the game's move
is playing: no hit`. Before Mushin (20:57:32 to :34) four `the game's own pair (an enemy's attack
at him) (9 Blocked)` held him 266 to 421 ms each: a dual swordsman's combo met while the mod held
LB for the game (`game_parry.txt`: the blade's block holds LB 1.6 s, `BlockHit.cpp kHoldMs`), so
each attack was the game's block and its paired reaction. Not our real hits and no pair of ours
(the `finisher: START ... (a pair of ours)` label was wrong for those; it now names the game's own).

**Now, in the focus** (`strike own`, the default; `Mushin.h RouteStrike`): no game move (no dive,
no X), no finisher, no game move for the end of a downed enemy's suffering (the blade's own blow ends
it; a kill in the focus is a true death, RAGDOLL.md "Downed is not dead"), no killing swing handed to the game, no
paired reaction (no deflect, no `pair_react.txt` block, and no LB pressed for the game: the
blade's blocks are the mod's own, and an LB hold of the mod's is let go as the focus begins).
- **The blade's strike** and every swing that connects is the mod's own hit, through his guard,
  on every enemy the blade passes through (a stab stays in the first, `SecondTarget.h`), at
  `MushinHitAmount`: `damage` times the weapon's (the strike's, 150 for a katana at 6) or
  `damage` times the swing's own if that is more; a kill whenever it suffices.
- **The draw-cut's dash** is the mod moving Jin: he alone is pulled to the enemy
  (`roommove::SetDash`, the standoff chain's `DashPull`, the ground lift as before), his body
  the player's, and the mod's hit is made as they are 1.6 m apart, or at 0.45 s at the latest
  (`StepOwnDash`); the pull lets go at the hit (missed at 0.65 s if nothing could be hit).
  Since 2026-12-06 it is one dash with the standoff's (`OwnDash.h`, `RealHit.cpp`
  `TryOwnDash`; docs/STANDOFF-STATUS.md "No game animation").
  `nodash` leaves it out (then the blade's own hit is the strike).
- Kept: the slowed world, Jin's real speed and momentum, the wind, the chain (re-armed 0.4 s
  after the hit), enemies' own hit reactions.
- `strike dive` / `strike x` bring the game's move back for the strike, as before.

**Outside Mushin** nothing changes; the game's own pairs are logged with their cause
(`CombatArbiter.h CauseOfGamePair`).

**Log.** `Mushin: mushin.txt: the strike is the mod's own hit (no game move): ...`, `Mushin:
STRIKE (the draw-cut's dash) on X, D m away: the mod's own dash ... Jin keeps his body`, `Mushin:
STRIKE on X as he arrived N ms after the draw-cut (...): the mod's own hit, Jin keeps his body:
150.0 damage ...`, `Mushin: STRIKE (the blade's own hit) on X: the mod's own hit, Jin keeps his
body ...`, `damage: Mushin's focus: N (was M; at least 6.0 times the weapon's 25)`, `parry: in
Mushin's focus no LB for the game against X ...`, `Mushin: the mod's LB for the game let go`,
`combat: body: the game's own pair ... ; cause: X's attack met Jin's guard, LB down for the game
from the mod's held LB (game_parry.txt ...)` (with `IN MUSHIN'S FOCUS` if one ever happens there).

**To check in the headset:** no `finisher: START` and no `combat: body:` line between `Mushin:
BEGINS` and `ENDS`; does the dash look right without the game's run (if it slides badly,
`nodash` in `mushin.txt`); does every connecting swing kill a basic enemy.

## The dive strike and a smooth chain (after bouts 210 and 212, UNTESTED IN GAME)

Branch `fix/mushin-dive-strike` (from `test/rolling-3`). The owner after bout 210: "we have too
much control of attack animation used but I recommend dive strike." After bout 212: "Give it a
bit more animation control too", and "Swinging at those guards should've been much smoother."

**What bouts 210 and 212 showed.** Every strike was X (Jin's light combo,
`74BF08798839B183`/`84`) started "at other 0": no target of the game's, 4 to 8 m short, so it
swung in the air. The mod judged "did not land" only after 2 s, held Jin's body all that time,
then made its own hit 0.4 s later. A strike that did land (bout 212, 297 ms after X) still held
the body 2.4 s, since Jin's action never changed after it. Each strike also popped Mushin's sound
(`gamesound: focus end (Mushin had stopped without asking: popped)`) 0.45 s in, because the focus
went stale while the game had his arms. And the chain re-armed on a fixed 1.5 s, before the late
hit, so the next draw-cut could dash to the same enemy.

**The dive: the game's own gap-closer** [static and logs, build v1053.9.1110.1020; confidence
high that the ask is the game's own call, medium that the game starts it outside a perfect
dodge]. The candidates, with their keys (from the `ability: JIN asks` and `move: JIN starts`
lines of bouts 59 to 212, and the exe):

| Candidate | Asked | Move | Why (not) |
|---|---|---|---|
| **The perfect dodge's dash strike (the dive)** | `C35806AF2D079700`, reason 117, a spec at the enemy | `9D0BD26E2ABECFEF` | **Picked.** A lunging strike at a target: it started in the frame of its ask and hit 337 ms later for 126 (bout 108, 19:04:57.854 to 58.192; bout 71, 08:54:04.513). Its permission is `DashAttack` (the exe's list at `+0x17CB580`) |
| The standoff's strike | `D7D440FC6D06B4B3` (CStandoffHelper `+0x73A00B`, reason 117) | `D7CBEA709BDF3A9C` | Needs the standoff's paired enemy |
| The parry counter | `C35806AF769BB7FF` | `598BA50B2450B1AC` (or `B9EA921BFD74396D`) | Covers no distance |
| X, the light combo (the old strike) | none (X) | `74BF08798839B183`/`84` | Started at no target in bout 210 |
| Y, the heavy | reason 118 | `522BABA1B8C7943C`/`D`/`E` | Covers no distance |
| SprintAttack, JumpAttack (the plunge), RunBash, ChargingBull, DescendingTalons | not known | not known | Only permission names in the exe (`+0x17CB4F8` on); their ability keys are data and never logged |

**How the dive is asked.** `+0x873320(gadget, {keys, int32 n}*, 1, reason, spec, -1)` is the call
the game's own reactions use: it asks one of the gadget's abilities for its holder through
`+0xB12630` (the plan and SetMoveState in the same call). The mod calls it on the game's thread
(the camera update) with Jin's katana, the key, reason 117 and a target spec of its own, the
kind-0 person spec of `+0x87E490` (vtable `+0x12099F0`, kind at `+0x30`, the person at `+0x38`,
as the game's own spec in the logged asks), built once with its count pinned and moved to each
target through the person's weak list (`+0x8427A0`, `+0x842890`), as FakeAttack.cpp's. Its
`+0x150` (the impact's tick) is the game's "now" during the ask, so the game describes the move
and plans the enemy's half. All four sites' bytes are checked first; every call is SEH-guarded
(an exception turns the dive off until the game restarts). Jin's body is the game's from the
ask (`GameMove.h Kind::MushinDive`, no pull of both: the roommove dash still closes the gap).

**When the game does not start it, X goes.** The ask is made again on each camera update while
Jin starts nothing, for up to 200 ms or 8 asks (`Mushin.h AskDiveAgain`), as the game asks its
own each frame (18 times in 120 ms in bout 71). A new move of Jin's (`HitLog.cpp OnMoveState`,
always on now) is its start. If nothing started 300 ms after the ask, X goes on him as before,
with the same fallback hit (`Mushin: the dive: its ask started nothing ...: X instead`). With LB
down (Jin in his guard) the strike is X at once (it lets go of LB first).

**Asked by its key, reason 123 (bout 219, UNTESTED IN GAME).** The owner after bout 219: "it
should just slash through the enemy and do a dive strike. If we don't have a dive strike, then we
don't have the skill." The game said no to every one of the mod's asks with reason 117: 66 of 66
in the logs of bouts 213 to 219, so every strike was X, and X on an unaware enemy was the game's
assassination, which stopped Jin dead. Why [static, build v1053.9.1110.1020; confidence high on
the branch, medium that the dive's own conditions pass outside a perfect dodge]: with a reason
other than 122 and 123, the evaluator (`+0xB0EDD0`) looks for the key only among the moves that
lead on from the katana's current move (`[katana+0x5E8]+0x30`, through `+0xB114C0`), in a group
whose reasons hold the one asked and whose script conditions pass (`+0xC879B0`): the perfect
dodge's window. With reason 123 (`+0xB0F01D: cmp reason, 0x7B`) it takes the key straight from
the katana's own moves (`+0x872E00`), whatever he is doing, and checks only the move's own
conditions. The game asks so itself (`00006F0921F7FEBD`, answered yes from three different current
moves in bouts 69 to 108). So each ask is now reason 123, then 117 if the game says no to it
(`Mushin.h kDiveReason`, `kDiveReasonDodge`); the retries and X behind them are as before, and X
is never the game's assassination any more (`docs/TANTO.md` "The game's assassinations": the
press goes on to the katana's own X). Log: `Mushin: STRIKE ... the game's DIVE (its dash strike
C35806AF2D079700 asked at him, reasons 123 then 117, the katana's move K: the game said yes to
reason 123 | yes to reason 117 | no to both ...)`, `Mushin: the dive STARTED N ms after its first
ask (A ask(s), the game said yes to reason 123): Jin's move 9D0BD26E2ABECFEF at X (the dash
strike's own)`, or `Mushin: the dive: its ask started nothing ... (the game said no to reasons
123 and 117; the katana's move was K at the first): X instead`. K (the katana's current move) is
what to look at if both are refused.

**A landed strike counts.** The damage step's hook (`HitLog.cpp OnDamage`, always on) tells
realhit of every hit by Jin; the game's own (not the mod's, which carry flag `0x10000000`) on
the move's target is its landing, whatever it did to his health (a blocked hit leaves it the
same). A hit on another enemy is said in the log and not counted. The late hit is only the
fallback: when the move missed, at once if Jin's own move had ended (Mushin's kinds now end with
his move, `GameMove.h EndsWithJinsMove`), and after the move when it landed but left a strike
meant to kill standing.

**The chain, smooth.** Mushin's strikes (the dive and X) end as Jin's own move ends after the
hit, at least 0.25 s after it (`kMushinAfterMs`), not by a 2.4 s wait for his action; X's miss
waits 1.2 s, not 2 s (Jin plays at his real speed in the focus; with `jin 0` every time of the
move is stretched by `MoveStretch`, 1/slow). The chain re-arms as soon as the strike, its move
and its late hit are over (`realhit::MushinStrikeBusy`), at least 0.4 s after it (`kRearmMs`),
not on a fixed 1.5 s. In timer mode time comes back only once it is over too.

**The next target: never a dead or dying one.** A strike meant to kill puts its enemy on the
focus's struck list (`Mushin.h StruckList`, cleared as the focus begins): the next draw-cut picks
the nearest of the others (`PickNextDashTarget`). Each candidate is read again as the draw-cut
picks (`realhit::StrikableNow`: a person, health above 0, life state 0, not an ally), and the
dash refuses a target that is dead or dying by the time it goes (bout 212). A survivor of a
strike that was not meant to kill (a brute) may be struck again.

**More of the game's animation.** As a strike starts (the dive or X) the game takes Jin's arms
and body in 0.15 s, as for a pair of ours (`NativeFinisher.h SetQuickLetGo`), and gives them back
over the same 0.9 s glide as a finisher. Nothing of the player's blade hits, guards or sheathes
while it has them (`realhit::Finishing`), as before.

**Mushin's sound through the strike.** While the game has Jin's arms (a finisher, the strike, a
climb) the pose job did not run Mushin's `Drive`, so after 0.2 s the focus looked stopped and
GameSound popped its state. `PoseJinArms` now runs it then without the hands (known false: no
draw-cut, no sheathing, L3 kept as it was), so the focus, its sound and its hits go on, and the
sound is popped only as Mushin ends.

**Log.** `Mushin: mushin.txt: the strike's move is the game's dive ...`, `Mushin: the dive: the
game's ability ask (+0x873320) and target spec (+0x87E490) found`, `Mushin: STRIKE (...) on X: the
game's DIVE (its dash strike C35806AF2D079700 asked at him, reason 117: the game said yes|no
...)`, `Mushin: the dive STARTED N ms after its first ask (K ask(s)): Jin's move 9D0BD26E2ABECFEF
at X (the dash strike's own)`, `finisher: the game's Mushin dive strike landed N ms after X (...):
the game's own hit on him`, `finisher: the game's Mushin dive strike ended as Jin's own move ended
after its hit`, `finisher: the game's ... hit Y, not its enemy X`, `Mushin: the game's ... landed
but left X standing ...: the player's hit now`, `Mushin: DRAW-CUT ... (N dead or down, K struck
already: left out ...)`.

**To check in the headset** (`strike x` in `mushin.txt` brings X back): does the dive start (the
`STARTED` line, Jin lunging at him), from how far does it reach him, does it land (`landed ...`)
and kill, does the next draw-cut go to the next living enemy at once, does the sound stay slowed
through the strike.

## Every enemy near, and the ghost standoff (after bout 156, UNTESTED IN GAME)

- **The dash's target is every enemy near, aware of Jin or not.** In bout 156 (17:15:47) each
  draw-cut said `no enemy within 8.0 m in front (0 living of 0 in the roster)` with two archers
  and a brute in front: the census only knows those who fight Jin. The draw-cut now takes its
  target from `debugtools::AllFoesNear` (src/debug/AllFoes.h, docs/STANDOFF-STATUS.md "Every
  enemy near"): every living hostile person the game has in its world within 20 m, from its own
  add and take functions, the census's first. Those over 2.5 m above or below Jin (a tower's
  archer) are not dashed to. The log: `Mushin: DRAW-CUT at N cm/s: the dash strike on X, D m away
  (N near, K for a dash: A aware, U unaware; W in the world; ...)`.
- **The ghost standoff** (StandoffGhost.h) is Mushin's twin for when the game refuses a
  standoff (archers, alerted groups): its kick is the same focus (the standoff's slot, free of
  Resolve), and its draw-cut and each hard swing after it dash-strike the nearest, then the
  next, enemy (the standoff's dash chain, up to 5). While it runs Mushin's kick waits
  (`standoff::GhostOn`).
- **One stab, one body** (src/game/SecondTarget.h). "I stabbed somebody really easily twice and
  it killed 2 people both times": a stab went on through the first enemy into the one behind
  him by the blade's reach (90 cm past the tip), at 6 times in the focus. A bug, not the
  intended cleave: after the first person in a swing, a thrust hits nobody else, and a cut only
  with the drawn blade itself. The focus's cleave with the real blade stays.

## One ability with the standoff's kick

The standoff's kick (StandoffKick.h) and Mushin are the same ability:

- **One kick.** `Mushin.h KickEdge` is the L3-or-push-up edge for both; `standoff::Kick` uses it.
- **One clock slot, one owner.** The game's clock (`+0x149EDF0`) has 28 time-scale slots; the
  game's scale (`+0x149EE00`) is the least of those under 1 (times those over 1). The focus slot
  is picked once from 3, 1, 5 (free: exactly 1, no callback), never the cutscene skip's (5, 3,
  1). `clockslot::WantFocus(owner, scale)` takes both wants; `Mushin.h Arbitrate` gives the slot
  to the standoff while it wants slow time, else to Mushin. Set on the game's thread through the
  byte-checked `SetTimeScaleSlot` (`+0x56F440`), as before (docs/CUTSCENE-SKIP.md).
- **The standoff keeps its own numbers:** its 6 s draw-cut window (`cut wait`) and its scale
  (`slow` in standoffs.txt, 0.2). A Mushin running when a standoff starts ends (`a standoff`).
- **The game's own slow motion is still seen.** BlockHit's counter window (SlowMotion.h) read
  the game's scale; the focus would have looked like the game's slow motion and hidden a perfect
  parry or dodge. It now sees only a scale clearly under the focus's (`Mushin.h GameOwnScale`):
  a perfect parry's 0.1 under Mushin's 0.3 still opens the counter. (Under the standoff's 0.2 it
  is 0.1 too, so it is seen; a `slow` of 0.1 or less would hide it.)

## What scales with the game's clock (checked)

- VR tracking, the view, the hands, NativeDraw, the sword's physics, the swing speeds and the
  room scale all use real time (QueryPerformanceCounter or GetTickCount64): they stay real time.
- The game's moves (`GameMove.h`) are timed in real ms. In the focus the game's X lands about 3
  times later than its 0.25 s, so the Mushin kind waits 2 s, and has no early "nothing started"
  check. **No finisher, counter or execution starts in the focus**: the first hit in it is the
  Mushin strike, and any later hit in it is the player's own (at `damage` times), as those
  moves' real-ms times would cut them short in slowed time. After the focus they are as before.
- **Combat pace** (`combat_pace.txt`, CombatPace.h) stretches Jin's slow combat walk by real
  time, up to 3 times: in a fight in the focus the stick walk is partly brought back toward the
  pace, outside a fight it slows with the world. Since bout 165 Jin keeps his real speed in
  Mushin (below, "Jin at real speed"), so the pace sees real-speed steps there.
- The arrows (ArrowDeflect) read the game's scale for their own flight: they slow with the world.

## Jin at real speed (bout 165, UNTESTED IN GAME)

> "When Mushin starts, Jin is slowed down too. He should run at regular speed." The owner chose
> "do the inverse": Jin's own time sped up by 1/scale while the world is slowed.

**What controls Jin's speed** [static, build v1053.9.1110.1020; confidence: high that the
mechanism exists and is the game's own per-character time; medium-high that it covers his walk
and run as well as his animations, until the headset says so]:

- **The game's clock** (`+0x149EDF0`, docs/CUTSCENE-SKIP.md) steps five time channels each frame
  (`+0x56EE80`): the real frame time times each scale, `+0x08` (scale `+0x10`, slots up to 0x1A,
  the game's), `+0x18` (`+0x20`, slots up to 9), `+0x28` (`+0x30`, slot 0 only: real time),
  `+0x38` (`+0x40`) and `+0x48` (`+0x50`). The focus slot (3, 1 or 5) is in every channel but
  real time, so it slows everything, Jin too.
- **The time step of a character's animation** (`+0x9B9BE0`, used at `+0x9BBB48` and
  `+0x9C029A`) picks its channel by a byte (`[obj+0x660]+0xF4`: 1 the `+0x18` channel, 2 real
  time, else the game's) or a flag (`[obj+0x668]+0x2D9` bit 0x10: real time), and is then
  **multiplied by the character's own time dilation**.
- **The time dilation** is a list at `+0x34ED968`. An entry: `{entity, start (the real-time
  clock, 1/1440 s), id, factor, ramp in, hold, ramp out (s)}`; its factor ramps 1 -> factor ->
  1 over real seconds (`+0x9A9160`). `+0x9A8FC0` adds a global one (the perfect parry's 0.1, read
  into clock slot 0x16), **`+0x9A9080(list, entity, params)` adds one to one character** (his
  chain `[entity+0x2F8]+0x6F8`, next `+0x20`, id `+0xC`) and returns its id, **`+0x9A9580(list,
  id)`** takes one away (nothing for an unknown id), `+0x9A9320` clears all (a load).
  `+0x9A92B0` multiplies a character's chain; its five callers are his animation step
  (`+0x9BBAC4`, `+0x9C02B1`) and three velocity paths (`+0x9E8453`, `+0x9E8BD3`, `+0x9EED61`).
- **The game uses it itself:** every hit's hit-stop (`+0x85AD89`, `+0x85ADA5`) puts `{0.2, 1/30,
  1/30, 1/15}` on both fighters (the hit's `+0x48` attacker, Jin when he hits, and `+0x30`), and
  a script native (`+0x98C4E0`) exposes it. Jin's pointer (`+0x34DBC30`) is that same entity.
- **The perfect parry** (`+0x6AFDE0`) slows the world through a global dilation into slot 0x16,
  which is **not** in the `+0x18` channel (slots up to 9): whatever runs on that channel keeps
  its speed in a parry's slow motion. That may be why Jin feels quicker then. It adds nothing on
  the hero himself. Mushin's slot (up to 5) is in that channel, so the parry's trick does not
  help here; the per-character dilation does.

**What the mod does:** on the game's thread, right after the focus slot is set
(`cutsceneskip::NoteImage`), `mushin::JinTime` puts one dilation on Jin of `1 / scale` (x10 at
the default `slow` 0.1, at most x20), for Mushin's focus only (not the standoff's: its paired
moves are the game's). Each entry holds 2 s and is renewed every second (taken away and added
again in the same frame), so if the mod ever stops calling, the game drops it by itself within
2 s. At the end it is taken away by its id in the same frame as the slot goes back to 1. Before
taking it away the mod checks that the id is still in **this** Jin's chain: after a load (the
game clears the list) or with another Jin, it is only forgotten, never touched. The three
functions' first bytes and the hit-stop's reference to the list are checked first
(`Mushin: the game's time dilation per character found ...`); on a mismatch Jin is simply
slowed with the world. Every call is SEH-guarded. `jin <0..1>` in `mushin.txt` is the share of
the slowdown he escapes (1, the default: his real speed; 0.5: halfway; 0: off).

**What follows from it:** the stick walk and run, his attacks, the game's Mushin dash strike
(X) and his dodges play at his normal speed; the enemies, arrows and the world stay slowed.
Combat pace (CombatPace.h) judges his steps in real time, so it now acts as outside the focus.
A perfect parry inside the focus still slows him with the world (the clock takes the least
slot, 0.1). His cloth does not follow the dilation (found later: `+0x57E080` has no
`+0x9A92B0`), so the layers give it the same factor (below, "Layers"). Not known [guess]:
whether the game's physics of his sword in a hit follows the dilation; whether a game's paired move (a finisher) desyncs
with him at x10 and his foe at x0.1 (the Mushin strike is one: watch it).

Log: `Mushin: Jin at real speed: his own time x10.00 against the world's x0.10 (the game's time
dilation N on Jin ...)`, `Mushin: Jin's time back to x1 (the game's dilation N taken away)`,
`Mushin: Jin's time dilation N is gone (a load|the game cleared it): forgotten`.

## The effects (UNTESTED IN GAME)

One hook each: the start (`Mushin.cpp Drive`, `out.started`), the end (the time restored, above)
and each dash strike as it lands (`mushin::NoteDashStrike`: Mushin's strike in `RealHit.cpp
MushinStrike`, and each chain strike in `ChainDashHit`).

- **The wind burst** at the start (`wind <0..1>`, 1; 0 for none): a long, strong pulse in both
  hands (250 to 700 ms) and **a gust of the game's own wind** along Jin's gaze (below, "The
  wind"; `mushin_wind.txt`). `wind` scales the gust too.
  `wind trail <0..1>` (1): as he moves, the wind trails behind him (below, "The wake").
- **Lightning** on the enemy of every `lightning every`-th dash strike (3), with chance
  `lightning <0..1>` (0.33). The count runs over the whole game start (Mushin's single strike
  counts too). **A placeholder:** a sharp double pulse and `Mushin: effect: LIGHTNING on X
  (dash strike N, ...)`; a miss logs `lightning rolled r, not under c`. The game has a storm's
  `LightningStrikeChance` (a weather field) and `Thunder`, but no way to call a strike on a
  place is found. The storm (below) brings lightning of its own all through the focus.

## The storm (`mushin.txt`'s `storm` and `bolts` words, UNTESTED IN GAME)

The owner (2026-12-06): "When mushin activates make it cloudy and stormy, and make lightning
strikes hit very close to where all the action is. And then once the sword gets put back in, or
it gets disabled, everything goes back to normal."

- **As the focus begins** (beside the wind's burst): the sky closes over 1 s (`storm rise`).
  The game's own clouds thicken to full cover and race (25 m/s), the sun, the sky and the
  ambient light dim, a haze comes in, the colours go grey, and the world turns wet: the
  ground, the walls, the characters, puddles with rain ripples. And the game's own weather is
  asked for **Thunder** (its rain and its storm, if the place has one; `storm rain off`: not
  asked), below.
- **While it lasts:** lightning near the action every 1 to 3 real seconds (`bolts every`; the
  slowed world does not slow it). Each strike lands 1.5 to 4.5 m beside one of the enemies
  within 15 m of Jin (`bolts near`), or round Jin on a ring when none is near, and **never
  within 4 m of Jin** (`bolts clear`; a place too close is pushed out). The first comes as the
  sky is closed (0.6 of the way). A strike is the game's light: a double flash of the sky, the
  clouds and the ambient light over 0.4 s, and a rumble in both hands (0.6 at 4 m, 0.2 at 15 m).
  With `bolts effect <hex>`, the game's particle effect of that ID is played at its place too.
- **As the focus ends** (sheathed, kicked off, the timer, the strike over): the game's weather
  comes back over 2.5 s (`storm ease`). **At once** (0.4 s) for a cutscene, a menu, Jin's
  death, a standoff or mushin.txt removed. If the focus ever goes without its end (stale for
  0.6 s), the storm eases out by itself.
- **The restore is exact by construction.** The storm is written into the environment's
  blended set right after the game's blend copies it (the steady hook, as the wind): the game
  copies its own values again every blend, and the storm writes nothing once its weight is 0.
  Nothing is saved or put back; whatever the game's weather did meanwhile (a scripted change,
  the time of day) is what returns. `mushin_storm_selftest` checks the set byte for byte.

**How it was found [static, build v1053.9.1110.1020].** The weather the player sees is the
environment's 353 blended parameters (SteadyRender.h; their names at `+0x181E2D0`, the exe's
defaults at `+0x181F9F0` and its notes beside them). The storm's: `CLOUD_DENSITY` (244, "full
coverage happens around 0.62"; to at least 0.8), `CLOUD_BREAK_DENSITY_BIAS` (251, closes the
sun's gap; at least 0.5), `CLOUD_OPACITY` (256, x2), `CLOUD_SPEED` (243, cm/s; at least 2500),
`CLOUD_BRIGHTNESS` (157, x0.35), `SKY_BRIGHTNESS` (8, x0.5), `SCALE_DIRECTIONAL_LIGHT_BRIGHTNESS`
(6, x0.3), `AMBIENT_LIGHT_BRIGHTNESS` (7, x0.7), `VOLFOG_SCATTERING` (9, +2 log units),
`DESATURATION` (37, at least 0.25) and the wetness: `WETNESS` (47), `_WALL` (48), `_PUDDLE`
(49, 0.7), `_STREAK` (50), `_RIPPLES` (51), `WETNESS_CHARACTER` (156, 0.8). A storm only darkens
and wets: a game sky already darker or wetter keeps its own. The flash multiplies the sky (x6 at
its peak), the clouds (x10) and the ambient light (x3.5).

**Checked at the start:** each parameter by its name in the exe's own table (`Mushin: storm:
found all 16 of the weather's parameters by name ...`, or `N of 16 ... NOT found: NAME(id)`; a
missing one is left out, none found means no storm), each entry's number and type (a Float) at
every blend, and the particle spawn's 16 bytes (`+0x5B5C70`, MushinWind.h) before any effect.

**The game's Thunder [static; a research agent's reading, the bytes and callers checked
again].** The rain's particles and the storm's own bolts belong to the weather maker
(`CWeatherMaker`, its kinds in its names' order: `Clear` 0, `Fog` 1, `Fog_Heavy` 2, `SunBreak` 3,
`Overcast` 4, `Precipitation` 5, `Precipitation_Heavy` 6, `Thunder` 7). `SET_WEATHER` is script
only (docs/MAIN-MENU.md), but the maker takes requests from code: one maker, its pointer at
`[+0x34D7A80]` (its constructor `+0x7FD350` stores it at `+0x7FD5A0`); `+0x800490
Add(maker, priority, kind, blend, mode, Tag**)` returns a request id (-1: full, 8 at most) and
`+0x7FF6F0 Remove(maker, id)` takes it away; the highest priority wins (the game's own callers
ask 1 or 2). The storm asks **Thunder at priority 100, blended, mode 2** on the game's thread as
the sky closes, and takes it away as soon as the ease begins (the game blends back to its own in
its own time). Checked at the start: Add's 28 bytes, Remove's 16 and the pointer's store (7, its
displacement to `+0x34D7A80`); any differs: `Mushin: storm: the game's weather maker: ... NOT
found ...: no Thunder asked`, and the sky and the flashes still come. A load that makes a new
maker forgets the request (never removed on another maker). **Not known yet:** whether Thunder
shows rain and bolts where the player fights (a place whose weather has no Thunder state keeps
its weather: not an error); whether the maker's update runs on the same thread as the
environment's blend (the request list has no lock; the call is made from the steady hook, the
game's thread as far as is known); and whether a mission's scripted weather fights it.

**Not found:** a lightning strike at a place. No code reads `LightningStrikeChance` (a Legends
stat beside the `Cursed...` curses and `BrutalLightning`, not a weather field); the bolts are the
weather's and the Legends abilities' data, their effects' IDs in the archives (the hash of their
names is not a known one). A bolt's effect ID, once seen in the game, goes into `bolts effect`.

**What to look for in the headset:** the sky going dark grey and fast within a second of the
kick; the log's `the game's weather maker ... asked for Thunder ...: request N` and then real
rain (and the game's own lightning far off) or not; `the Thunder request N taken away` as the
focus ends; wet, shiny ground and puddle ripples; flashes lighting the clouds and the ground every 1
to 3 s with a rumble, the log's `Mushin: storm: LIGHTNING N, D m from Jin, ... beside enemy X`
never under 4 m; after sheathing, the sky clearing over 2 to 3 s and the log's `Mushin: storm:
the game's weather is its own again after N s (M strikes)`. Worth a look: whether the clouds
follow at once (they step on the game's slowed ticks, MushinLayers.h) and whether the flash is
too bright or too dim (the `flash` column of MushinStorm.h `kLook`).

| Word (mushin.txt) | Default | Range |
|---|---|---|
| `storm off` / `storm on` | on | |
| `storm <x>` (how far toward the storm's look) | 1 | 0 to 1 |
| `storm rise <s>` / `storm ease <s>` | 1 / 2.5 | 0 to 10 |
| `storm rain off` / `storm rain on` (the game's Thunder asked for) | on | |
| `bolts off` / `bolts on` (the sky only, or with lightning) | on | |
| `bolts every <least> <most>` (s between strikes) | 1 3 | 0.3 to 30, most not under least |
| `bolts near <m>` (the enemies this near are the action) | 15 | 5 to 50 |
| `bolts clear <m>` (never closer to Jin) | 4 | 2 to 20, at most half of near |
| `bolts effect <hex>` (the game's effect at each strike) | none | |

## The night (`mushin.txt`'s `night` words, UNTESTED IN GAME)

The owner (2026-12-06), about the storm: "Can it be a darker storm? Or make it night time?"

- **As the focus begins:** the sun goes down to midnight over 1 s (`night hour`, `night rise`),
  the shorter way round the clock (from 14:00 forward through the evening, from 08:00 back
  through the dawn). With the storm on too (both are on by default): a dark stormy night, and
  each lightning flash's gain is up to 4 times larger against it (`MushinNight.h FlashGain`).
- **As the focus ends:** the sun comes back to where the game's clock has it over 2.5 s
  (`night ease`; 0.4 s for a cutscene, a menu, Jin's death, a standoff or mushin.txt removed;
  by itself if the focus goes stale for 0.6 s), and the game's sun is its own again.
- **Visual only.** The world's clock is not touched: no time passes for the world, and the
  period-change events, the timed-event schedule, the weather per period, the save and the
  night sounds all keep the real time of day. Only the sun's place (and with it the
  directional light, the moon's turn, the sky and the auto exposure, all physically based on
  it) is the night's.
- **The restore is exact.** The game's own sun override (its photo mode's, most likely) is taken
  only when it is off; its byte and hour are kept and put back as they were when the ease is
  over, and at that moment the night's hour is the clock's own, so letting go does not move the
  sun. `night dark`'s values are written into the environment's blended set as the storm's are,
  so at weight 0 the game's values are back bit for bit. `mushin_night_selftest` checks both.

**How it was found [static, build v1053.9.1110.1020;
build/housekeeping/captures/MUSHIN-NIGHT-2026-12-06.md].** The time of day is one static state
at `+0x14AD970`: `+0xE0` the clock (a fraction of the day), stepped each tick (`+0x65A5C0`) and
set by `+0x65A1B0` (which posts the period-change events). Setting the hour for real
(`ForceHourOfDay` `+0xD09600`, the script's `+0xBC5D30`) moves the world: rejected. The sun's
update (`+0x65B290`, from `+0x4C4E50`) reads, at `+0x65B3EE`, `cmp byte [state], 0` and then
either the clock or the hour at `state+4` (times 1/24). The game's UI handlers
`SetOverrideSunPosition` (`+0xD0A890` -> `+0x996690`) and `OverrideSunTime` (`+0xD0A980` ->
`+0x993820`) are the only writers (names matched by the handler hash `+0x4E0870`). The moon is
the game's own (its own date and time, `+0x65AD30`); the directional light is blended from the
sun to the moon by the sun's height (`+0x65A830`).

**Checked at the start** (`Mushin: night: the sun's override read (+0x65B3EE) found, ...`): the
sun's read byte for byte, and the two setters, the sun's update call and the clock's getter
(`+0x98BBA0`) each naming the same state through its rip-relative address; any differs: no night.
`night dark`'s values by their names in the exe's table. The game's own override already on
(photo mode?) as the focus begins: `the game's own sun override is on ...: no night this time`.

**Not known (static):** how dark it comes out. The weather maker still picks the real period's
weather, so a day's weather is lit by a night sun; the game's auto exposure should take it to
its own night look, and the night's first line logs the exposure values it found
(`Mushin: night: the game's values as it begins: EXPOSURE ... EXPOSURE_MAX ... MOON_BRIGHTNESS
...`). `night dark` lowers the exposure's ceiling 2 stops and the moonlight to 0.35. Whether the
moon is up is the game's (no moon: starlight only).

**What to look for in the headset:** the sun sinking and the sky going to night within a second
of the kick, the log's `Mushin: night: the game's sun override taken (it was 0, ...): the sun goes
from the clock's HH:MM to 00:00`; the moon's light, or how dark it is (then `night dark`, or
`night off`); with the storm, the flashes lighting the night field; after sheathing, the day
coming back over 2 to 3 s and `the sun's override given back as it was ... the game's sun is its
own again at the clock's HH:MM`, and the time of day the same as before the focus (minus the
focus's few slowed seconds).

| Word (mushin.txt) | Default | Range |
|---|---|---|
| `night off` / `night on` | on | |
| `night moonlit` / `night dark` | moonlit | |
| `night hour <h>` (the sun's hour at full night) | 0 (midnight) | 0 to 24 |
| `night rise <s>` / `night ease <s>` | 1 / 2.5 | 0 to 10 |

## The wind (`mushin_wind.txt`, UNTESTED IN GAME)

The owner (2026-12-06): "For Mushin, we should create an effect that blows wind out your mouth
and all the wind around you starts blowing the trees once you engage it."

**What it does.** As the focus begins, the world's wind turns to blow along Jin's level gaze (the
head's heading, else the eye pose's) and grows: its speed `speed` times (4) and at least `least`
(6; the exe's default speed is 1), its gusts `gust` times (2). It rises over `rise` (0.5 s), is
held for `hold` (4 s) and eases back to the game's own wind over `ease` (3 s), smoothly at each
edge, the way turned along the shorter arc. The game's wind is one direction for the whole world,
so the gust blows from Jin along his gaze, not outward in every direction. Its length and its z
are the game's; it is never made calmer than the game's. `wind` in `mushin.txt` scales it (0:
none). Logged as `Mushin: effect: WIND from Jin along his gaze (N deg) ...`, `Mushin: wind: the
game's wind (x, y, z), speed s, gusts g: pushed toward N deg`, `Mushin: wind: full: ...` and
`Mushin: wind: back to the game's own after N s`.

**The wake** (the owner, 2026-12-06 23:50: "For Mushin, wind should also trail behind him").
While Jin moves in the focus, the wind also streams behind him, opposite his travel, so the
grass, the cloth and the leaves bend back like a wake. There are no local wind sources (the
guiding wind's own vector is read by nothing the vegetation draws), so it is a blend of the one
world wind: its way eases from the gaze's gust (swirling) toward behind his travel as his speed
rises, none below 50 cm/s, all from 400 cm/s up, and its rise above the game's speed grows up to
x1.5. The two ways are mixed as unit vectors, so the swirl never flips as it passes the far side.
His travel is his position (+0x120) over real time, smoothed over 0.25 s (a jump over 30 m/s is a
teleport, ignored); the blend eases over the same 0.25 s, and to none as the focus ends, so the
gust's ease and the exact return to the game's wind are as before. Standing, today's gaze gust and
swirl. `wind trail <0..1>` in `mushin.txt` (1; 0 for none) scales it. Logged at most every 2 s as
`Mushin: wind: trailing behind Jin at N cm/s (blend B, toward N deg)`.

**How (static, build 1110.1020; confidence high on the values, medium on the look).** The
world's wind is three of the environment's 353 blended values (SteadyRender.h): `+0x61B5A0`
blends them and copies the set to its owner `+0x33A85B0` at `+0x110`, so the set is
`+0x33A86C0`, 0x20 bytes each in the order of the name table `+0x181E2D0`:

| # | Name | Type, the exe's default | Read by |
|---|---|---|---|
| 108 | `WIND_DIRECTION` (`+0x33A9440`) | Vector, (0, 0, 0) | `+0x65A5C0` (the world's wind state `+0x14AD970` +0x210, the previous at +0x290), `+0x5678B0` (the vegetation's wind constants, normalised), the guiding wind's sound `+0x968FA0` |
| 109 | `WIND_SPEED` (`+0x33A9460`) | Float, 1 | `+0x65A5C0` (+0x200), then the materials (`+0x56D320`) |
| 111 | `GUST_AMPLITUDE` (`+0x33A94A0`) | Float, 1 | `+0x56D320`, from the set |

Proof of the layout: `+0x65A5C0` reads indices 108 to 116, 136 (`WIND_Z_VELOCITY`) and 184 to
187 (the high-frequency gusts), and multiplies 187 (`GUST_MAP_ROTATION_HIGH_FREQ`, "degrees") by
pi/180; the defaults (`+0x181F9F0`, 24 bytes each) are 1 for the speed and the amplitude. The
blend copies the whole set each time, so the mod writes the three right after the copy (the
steady hook, `CameraProbe.cpp OnSteadyBlend`, already in for `steady_render.txt`) and reads the
game's values fresh each time: nothing is restored, and without a gust nothing is written. Each
entry's number and type are checked first (`steady::EntryIs`: 108 a Vector, 109 and 111
Floats), and values that are not finite or out of range are left alone. Without the steady hook
(other bytes) the gust is only the pulse. **Not known:** how strong the trees look at x4, and
whether the gust map (its travel scales with the speed) jumps as the speed rises; tune `speed`,
`least`, `gust` and `rise` in the headset.

**The guiding wind** (the touchpad swipe) is the game's "hero destination" (`+0x180F530`,
filled by `REGISTER_HERO_DESTINATION_PARAMETERS` `+0x659990` → `+0x966B00`; its update
`+0x968460` turns its own wind vector `+0x180F530`+0x3B10 toward the target from Jin at
`+0x34DBC30` and drives its sounds and its leaves). Nothing outside `+0x968460` reads that
vector, so the mod does not use it; the world's wind above is what the vegetation reads.

**The breath (off until an effect is named).** `+0x5B5C70` is the game's one-shot particle
spawn: `TriggerAt(owner, const Tag* const* tag, uint64 effect, const float4* worldPos)` (the
callers in water.cpp and bullet.cpp do it so; it calls `+0x5B4600` Spawn with no entity and
joint -1, and stops a looping effect at once). The effect is a 64-bit ID looked up in the
loaded library (`[+0x20B6818]`). The mod calls it once a gust on the game's thread (the blend
hook), SEH-guarded, its first 16 bytes checked, with Jin as the owner, a static tag (refcount
0, never freed) and the mouth: the eye pose's position, `mouth` 12 cm along the gaze and 9 cm
lower. **Which ID is a breath, the guiding wind's leaves or the Ghost stance's smoke is not
known**, so no breath is played until `breath <hex>` names one (`Mushin: wind: no breath ...`
once). Next step, a live probe: list the library's IDs (`[[lib+0x28]+0x50]`, 16 bytes each,
count at `+0x58`) while swiping the guiding wind, in the cold north and in the Ghost stance,
then try each with `breath`.

| Word in `mushin_wind.txt` | Default | Range |
|---|---|---|
| `off` | on (also without the file) | |
| `speed <x>` (the game's speed times this at the peak; 4 until 2026-12-07, "tune the visual wind vortexes down just a tiny bit") | 3.5 | 1 to 20 |
| `least <x>` (the peak's least speed) | 6 | 0 to 100 |
| `gust <x>` (the gusts' amplitude times this; 2 until 2026-12-07) | 1.6 | 1 to 10 |
| `rise <s>`, `hold <s>`, `ease <s>` | 0.5, 4, 3 | 0 to 30 |
| `breath <hex>` (the effect's 64-bit ID) | none | |
| `mouth <forward> <down>` (cm from the eyes) | 12 9 | 0 to 50 |
| `hold fixed` (the hold does not wait for the focus's end) | the hold lasts while the focus is on | |
| `swirl <s>` (one turn of the wind round Jin; `swirl 0` or `swirl off`: none) | 1.5 | 0.2 to 30 |
| `leaves <hex>` (an effect for the ring; up to 4) | none | |
| `leaves every <s>` (the ring's spawns) | 0.15 | 0.03 and up |
| `radius <m>` (the ring round Jin) | 3 | 0.5 to 20 |
| `ring <m>` (the ring below the eyes) | 1 | 0 to 3 |

### The swirl, the leaves' ring and a held gust (after bout 207, UNTESTED IN GAME)

The owner (bout 207): "Wind look good but we need more magic, maybe spin leaves and the
environment around us like a tornado."

- **The swirl.** While the gust runs, the world's wind direction turns round Jin from his gaze,
  one turn every `swirl` (1.5) real seconds, at the gust's speed and gusts: the grass and the
  trees swing in a circle. The world's wind is one direction, so this is the whole world's wind
  going round, not a vortex at Jin. While the swirl runs the direction is not blended with the
  game's (a blend toward a way that goes round would flip at the far side): it takes the gaze at
  the gust's first frame and leaves it at its last, both when the speed is the game's own.
- **The held gust.** The hold lasts at least `hold` (4 s) and as long as the focus is on
  (`mushin::Active()`), then eases back over `ease`: a toggled Mushin keeps its wind until it is
  turned off. `hold fixed` brings back the fixed hold. The gust's timing (rise, hold, ease,
  swirl) is in real milliseconds (GetTickCount64), never the game's slowed clock: checked.
- **The leaves' ring.** Every `leaves every` while the gust is at least half, three of the
  game's effects are spawned round Jin (`radius` away, `ring` below the eyes, a third of a turn
  apart) at the swirl's angle, so the ring turns with the wind (`TriggerAt +0x5B5C70`, bytes
  checked, SEH-guarded, the game's thread). **No leaf effect's ID is known yet**, so it is off
  until `leaves <hex>` names one. Static search (build 1110.1020): the guiding wind's leaves are
  persistent particle systems at `wind+0xC0`, `+0xC8`, `+0xD0` (`+0x968460`; `+0x93F0B0` places
  `+0xD0`, `+0x74CA70` sets a float parameter `0x8EC6BFF6B61907D0`), assigned from data: no ID
  in code. The effect IDs that are in code (`+0x5B4600` Spawn callers) are not leaves:
  `0xE21FBA0B9378E526` (step.cpp), `0xDAD0FC01BDF77981` and `0xBC32FB268FD4DA81` (aware.cpp),
  `0xBEC8C1DA3C341B99` (blood_shot.cpp) and a few more. Next step: the library probe of "The
  wind" above, while swiping the guiding wind. A looping effect is refused by TriggerAt (it
  checks `[[ret+0x28]+0x78]`), so the ring needs one-shot effects.

## Layers: what keeps real time in the focus (`mushin_layers.txt`, UNTESTED IN GAME)

Bout 206 (01:31:24 to 01:31:39): the gust ran and Jin was at real speed (x10 against the
world's x0.10), but the owner did not see the wind. The cause: the focus slowed the wind's own
clock too, so the gust played in slow motion. The owner: "for mushin then we need layers of
exclusion or inclusion and we need to separate the wind and Jin from everything."

**The table.** `mushin_layers.txt` (a development switch: the defaults without it), one line per
layer, `<layer> slow|real`; `#` starts a comment; `off` alone: every layer slowed (Jin too).
Other words: `vegetation`/`grass`/`trees` (wind), `debris` (leaves), `vfx` (particles),
`hair`/`banners` (cloth), `clouds`/`sky` (weather), `sound`/`pitch` (audio), `arrows`
(projectiles). A line not understood is logged and left out.

| Layer | Default | In this build |
|---|---|---|
| `jin` | real | **Separated**: the game's dilation on Jin (above, "Jin at real speed"), his moves on his own clock in the move solve (`solve`, below), else his travel stretched (below), and his own cloth; with the momentum |
| `wind` | real | **Separated**: the wind state's time step x1/scale (below) |
| `leaves` | real | **Not separable yet**: leaves are particles (below) |
| `particles` | slow | **Not separable yet** (below) |
| `cloth` | slow | **Separated**: the cloth's time step x1/scale (hair most likely in it) |
| `weather` | slow | **Partly**: the time of day's step; not the clouds or the scripted weather blends |
| `audio` | slow | **Separated**: the sound's clock-speed RTPCs |
| `enemies` | slow | **Not separable yet** (below) |
| `projectiles` | slow | **Not separable yet** (below) |

**How a layer gets real time** [static, build v1053.9.1110.1020; confidence high on the reads,
the look untested]: the game's clock (`+0x149EDF0`, stepped by `+0x56EE80`) keeps five channels,
each `{int ticks (1/1440 s), float dt, float frac, float scale}`: the game's (dt `+0x149EDF8`,
slots 0 to 26), B (`+0x149EE08`, slots 0 to 9), real (`+0x149EE18`, slot 0 only), D
(`+0x149EE28`, all 28) and E (`+0x149EE38`, slots 0 to 24). The focus slot (3, 1 or 5) is in
every channel but the real one. For each separated layer a mid hook sits where that system has
its dt (or its scale) in a register, and multiplies it by the same factor as Jin's, 1/scale
(at most 20), only in Mushin's focus (not the standoff's), only while the game's thread renews
the factors each image (stale after 0.5 s: the game's own time). 16 bytes are checked at each
site first; on a mismatch that layer stays slowed and the log says so. A perfect parry inside
the focus (slot 0x16, 0.1 under the focus's 0.3) still slows a real layer to 0.33, as Jin.

| Site | What | Hooked at, register |
|---|---|---|
| `+0x65C2D9` `movss xmm11, [E dt]` | the wind (`+0x65C0E0`, the state `+0x14AD970`): its time `+0x1E0` (the vegetation's sway: `+0x5678B0` puts it in the shaders' constants at +8), the gusts' time `+0x1E4` (+0xC), the gust map's offset `+0x1C0` (speed x `GUST_TRAVEL_SPEED` x dt along `WIND_DIRECTION`) and the high-frequency map's `+0x1D0` | `+0x65C2E2`, xmm11 |
| `+0x65C3B5` the same load | the other branch, while one of `WIND_TIME_OVERRIDE`, `GUST_TIME_OVERRIDE`, `GUST_OFFSET_OVERRIDE`, `GUST_OFFSET_HIGH_FREQ_OVERRIDE` (the environment's values 128 to 131) is set | `+0x65C3BE`, xmm11 |
| `+0x65A75A` `movss xmm2, [game dt]` | the time of day (`+0x65A5C0`: `+0xE0` stepped by dt x the rate `+0xE8`; 0 while `[+0x3497D90]` is set) | `+0x65A762`, xmm2 |
| `+0x57E0E9` `movss xmm14, [E dt]`, joined at `+0x57E100` by the other channels (`+0x9B9BE0`) | the cloth (`+0x57E080`, each cloth of the list `+0x1EF2360`, called from `+0x579D97`); the owner's time object in rbx. Jin's dilation does not reach it (no `+0x9A92B0` there), so Jin's own cloth (rbx = `[Jin+0x2F8]`) gets the jin layer's factor; a cloth already on real dt is left | `+0x57E100`, xmm14 |
| `+0x5BA8E5`, `+0x5BA925` `mulss xmm0, xmm7` | the sound: the game channel's scale (`+0x56F140`) x 100 goes each frame (`+0x5BA890` from the sound update `+0x5B3FC0`) to the Wwise RTPCs `global_clock_speed` (`0xB8A9787F`) and `cutscene_clock_speed` (`0x3BFEA1C6`) through the cache `+0x5B7B90`; with the layer real they get 100. What the RTPCs do is in the sound banks (most likely the slow motion's pitch) | there, xmm0 |

### Jin's travel and the momentum (bout 209, UNTESTED IN GAME)

Bout 209 (02:07:22 to 02:07:33): the layers ran (wind 984, cloth 5155, audio 984 steps) and Jin's
dilation was x10, but the owner: "Jin needs to be in the same layer as the wind, he's being
slowed down." The dilation speeds his animation (and the root-motion velocities read through
`+0x9A92B0`), but **his steps through the world stay slowed**: the entity move (`+0x93FA80`,
through its vtable `+0x1B8`) works out his next place `+0x220` from his velocity and the slowed
dt (the move family `+0x93D2E0` ... `+0x93FCC0` takes the game's dt, or the real one when the
entity's byte `+0x148` is 1), and copies it over `+0x120`. [static; which of his paths sets the
velocity, and why the dilated velocities do not show in it, is not known: the headset said
slowed.]

**What the mod does:** in the move's hook (RoomMove.cpp, `+0x93FBE5`, the one room scale and the
combat pace use), in Mushin's focus with the jin layer real, the game's own step (X and Y) is
made `1/scale` times longer, times the momentum, held to 30 m/s (`MushinLayers.h Travel`). On
foot (not riding or climbing; rolls and dodges included), and **not** while a pair holds him
(the game's block, parry or paired moves), in a finisher or the Mushin strike's pull, or in the
standoff's dash chain: those are the game's own alignment or the mod's real-time pulls, so the
X move and the dash are not doubled. The combat pace waits meanwhile (it would judge the slowed
steps and stretch them again). Room scale's own moves are never multiplied. The height is the
game's. Log, once a second in the focus: `Mushin: Jin's travel: the game's steps N cm/s (real
time), made up to xF (his real speed xR, momentum xM): S cm/s`. If S is far over his usual
run (about 600 cm/s) with the momentum at 1, the game's steps were not slowed after all
(doubled): then `momentum 0` and tell.

**The momentum** (the owner: "make it so the longer you keep advancing the faster you get"):
while Jin keeps advancing (his travel in real time, the stick's or room scale's, at 100 cm/s or
more, within 45 degrees of the way he has kept over about 0.6 s), his speed factor rises
smoothly from his real speed to `cap` times it over `seconds` (1.8 over 3 s). It drops back to 1
within 0.3 s once he stops (under 50 cm/s) or turns hard (over 60 degrees: the new way is then
his heading), and is held in between. It multiplies both his steps and his dilation (his
animation; in steps of 0.1, as each change re-adds the game's dilation). `momentum <cap>
<seconds>` in `mushin_layers.txt` (cap 1 to 3, seconds 0.2 to 30); `momentum 0` or `momentum
off`: none. Log: `Mushin: momentum: building (Jin advancing at N cm/s)`, `Mushin: Jin's time
x10.00 -> x11.00 (momentum x1.1)`, `Mushin: momentum: FULL x1.80 after 3.0 s of advance`,
`Mushin: momentum: dropping from x1.80 (he stopped|he turned)`.

**A sway is no turn (after bout 223, UNTESTED IN GAME).** The turn that bleeds the momentum was
the unsigned angle between two updates' ways, so a run's sway (his gait, each update's jitter)
read 20 to 40 deg/s: on a straight run at full speed the ramp went dropping and building every
other update (bout 223: 209 `dropping (he turned)` and 85 `FULL` lines in 12 s, the dilation
x15 -> x14 -> x15 -> x14 in 33 ms at 21:27:00.741), and in a real curve it still rose. The rate
is now signed and smoothed over 0.15 s (`MushinLayers.h kTurnWindow`): a sway cancels out, a
held turn bleeds as before. In the headset: one `dropping` line per real turn or stop.

### Two paths: each step judged dilated or slowed (bouts 211 to 213; replaced after bout 223, below)

With the same x10 dilation on Jin, the game's steps for him were already at real speed in bout
211 (173 cm/s of real time at a walk; the 1/scale stretch sent him at 17 to 22 m/s) and slowed
in bout 213 (26 to 43 cm/s: "speed completely gone"). So the game moves him by two paths, most
likely his animation's root motion (the dilation speeds it) and the controller's velocity times
the slowed dt (it does not); which plays when (the combat stance, the sword drawn) is not known
statically. Each step is now judged in the move's hook (`MushinLayers.h PathJudge`):

- **The sign:** his speed in the game's own time, that is his real-time speed times 1/scale
  over 0.1 s. A slowed step is his natural speed there (his run about 750 cm/s, bout 212): never
  over 900. A dilated one is 1/scale times it (at x10 a 100 cm/s walk is 1000). The game's
  velocity (`+0x200`, cm/s in its time) over 900 also says dilated.
- **Safe first:** dilated (left as the game's) within 0.05 s of any sign, and from standing;
  slowed (made 1/scale times longer) only after 0.3 s of slowed walking steps (150 to 630 cm/s
  in the game's time); standing 0.5 s forgets the verdict. Between the two bands it keeps what
  it had. The momentum multiplies on top either way.
- **Log:** `Mushin: Jin's steps: dilated|slowed (N cm/s in the game's time, its velocity V): left
  at the game's | made 1/scale times longer` as the verdict changes, and each second `Mushin:
  Jin's travel: the game's steps N cm/s (real time; G in its own), DILATED, left | SLOWED,
  stretched (dilated A%, slowed B%, not judged C%), made up to xF ...`.
- **Where it may err:** at a focus of 0.3 the bands are closer (a dilated shuffle under 270 cm/s
  in its time is in the slowed band); at 0.1 they are apart by 10 times. A slowed dodge over 900
  in the game's time is taken as dilated (left: it plays short, never too far).

### One continuous stretch (after bout 223, UNTESTED IN GAME)

The owner, 2026-12-06 (after bout 223): "Mushin still has too much jank, check log. For all
jank." The audit (`build/housekeeping/captures/JANK-AUDIT-2026-12-06.md`) found the band judge
above flipping the stretch between x1 and x10 in one step: in bout 223 a slowed verdict during
the game's draw (21:27:08.692) was still on as Jin landed at a run (21:27:09.033, "advancing at
1209 cm/s"), a lurch of a metre or more. Of the 40 "slowed" verdicts in bouts 215 to 223, 13 had
the game's velocity at about the step's real speed (472 cm/s in the game's time, velocity 62):
dilated shuffles stretched x10 into a run. And the momentum was counted twice (on his dilation
and again on the stretch): 1374 cm/s at full momentum (bout 223 21:27:06), not about 760.

**What the game does** [static, build v1053.9.1110.1020; corrected 2026-12-06 by the movement
research, `build/housekeeping/captures/MOVEMENT-CONTROL-RESEARCH-2026-12-06.md`]: this section
first said Jin moves by two step setters, `+0x93DA40` (a step timed by the game's dt) and
`+0x93DAA0` (root motion). **That was wrong.** `+0x93DA40` is not one of Jin's paths: its
callers are the horse (`+0x9CAB99`), ladders and other movers (`+0xA1382B`, `+0xB98E6C`,
`+0xBB9181`, `+0xC34FA5` ...). Jin on foot always goes through the move solve `+0x6A1720` and
its one call to `+0x93DAA0` (`+0x6A2D68`), which writes the next position `+0x220`, the velocity
`+0x200` and the step's rate `+0x240` ((next - current) x 1/the game's dt; the byte `+0x148`
only changes `+0x240`, and nothing in the solve or the skills reads it). What differs from step
to step is how much of it came from the dilated root motion and how much from terms on the
game's dt inside the solve (a skill's velocity x dt, gravity, the moving ground's carry, the
acceleration limit's correction), and `+0x200` lags because the acceleration limit lets it
change only by `accel x the game's dt` an update ("The move solve", below).

**Now** (`MushinLayers.h TravelBlend`, `TravelBudget`): each step's stretch is (m / scale) x
`|+0x200|` / `|+0x240|`, held to 1 .. m / scale: about 1 for root motion, m / scale for a
game-time step, between for a blend. No bands and no verdict; the momentum once (x1.8 at full,
as designed; `momentum <cap> <seconds>` raises it if it now covers too little ground). It rises
eased in log space (a full swing in no less than 0.3 s) and falls within about 0.1 s, and the
step made is held to his velocity's distance times the momentum and 1.1 (only an update with
no step carries its share on), so he never goes faster than his natural speed whatever the
ease. Under 20 cm/s of velocity it is not judged (kept), and the step is the game's.

**Log**, once a second in the focus: `Mushin: Jin's travel: the game's steps N cm/s (real time),
his own velocity V cm/s; stretched xA on average (xL to xH, at most xJ in one update; target now
xT), held to his velocity in U of W updates, made up to xM (...): S cm/s`. S should be about V
times the momentum; xJ near 1 (no jumps). The `Jin's steps: dilated|slowed` lines are gone.

### The move solve: Jin's moves on his own clock (after bout 224, UNTESTED IN GAME)

The owner, 2026-12-06: "Mushin is almost perfect, moving is still sticky since we tried a few
times already ... see if we can't find any addresses that let us completely control movement."
The research (`build/housekeeping/captures/MOVEMENT-CONTROL-RESEARCH-2026-12-06.md`) found every
on-foot move of Jin's in one function, the move solve `+0x6A1720(request, flags)`: a skill fills
a move request, and the solve adds the animation's root motion, carries him on moving ground,
sweeps his capsule, finds and smooths the ground or integrates gravity, limits his acceleration
and writes the result (`+0x93DAA0`). **It reads the game's dt once** (`+0x6A179B`, kept at
`[rsp+0x50]`), and Jin's dilation never reaches it. So in the focus his root motion ran at real
speed while his falls floated (bout 223: 63 cm in 0.9 s), his velocity `+0x200` took ten times
longer to follow (the stretch above read it: a sticky start, a slide at the stop), and his turns
(the walk skill's turn spring, also on the game's dt) ran at the world's speed. And the stretch
acts after the sweep and the ground: a wall answers it a frame late, a slope keeps the old height.

**Now** (`MoveSolve.h`, `MoveSolveGame.cpp`; `solve` in `mushin_layers.txt`, on unless `solve
off`):

- **The solve's dt on his clock.** A mid hook at `+0x6A17A4` (after the dt's load, before it is
  kept): for Jin only, on foot, in no pair (his pair state, a pair the combat arbiter follows, or
  the paired-move caller), the dt is multiplied by his clock, the dilation the mod holds on him
  (1/scale times the momentum, x1.8 at most by default: `momentum <cap> <seconds>`), held to three
  real dts and 0.1 s. For the walk/run skill, the default solve, the animation skills and the
  land skill (their travel is root motion plus the solve's own terms). The jump stays on the
  world's (its planned step is timed by the game's clock: real gravity against it would flatten
  it), as do pairs, the horse and callers not known yet. The walk skill's own step (request
  `+0x20`, its velocity x the game's dt; mostly 0) is put on his clock in the same hook.
- **Falls at real time.** In the gravity branch (`+0x6A2D06`; the research named `+0x6A2D01`, the
  no-ground entry; `+0x6A2D06` is where the forced-air entry joins it, and no jump lands inside
  the bytes the hook takes there) the dt is his real time without the momentum.
- **Turns on his clock.** The walk skill's dt at its turn spring (`+0xC152DF`, hooked `+0xC152E8`,
  xmm9) and in its sub-mode 7 (`+0xC155C3`/`+0xC154CF` joined at `+0xC155D6`, xmm1; `+0xC15756`,
  hooked `+0xC1575E`, xmm7): x his clock when the skill (vtable `+0x129AA60`, class 0x21F) is
  Jin's. Sub-mode 6's own velocity steering (`+0xC1586A`, `+0xC15999`, `+0xC15A3F`) is not
  hooked yet: the probe says when sub-mode 6 plays.
- **No stretch after the collision** for an update whose solves were all the walk/run skill's or
  the default's with the dt on his clock (`movesolve::TakeCovered` in RoomMove.cpp): the dilation
  already made the step at his real speed times the momentum, and the game's own sweep and ground
  answered it. Any other update (a jump, a vault, an animation skill ...) keeps the old stretch
  above, which also still runs everything when `solve off` or a check fails.
- **Checks** (each logged found or not found at start, `solve:` lines): 16 bytes at each of the
  six sites (two windows for the solve's start, through its store to `[rsp+0x50]`, and for the
  sub-mode 7 join); the E8 calls to the solve at the twelve known callers' return addresses; the
  walk and hero skills' vtables by their class getters (`mov eax, 0x21F; ret`, `0x21E`). If the
  solve's start does not match, `solve` is off and today's stretch runs (`solve: ... OFF: <why>`).
  Every dt replaced is first checked to be the game's dt as just loaded.
- **Not covered:** the moving ground's carry (ground velocity x dt) is on his clock too, so on a
  moving boat or cart in the focus he may drift (rare). Jumps (research 4.7) are a second step.

**The draw that slows a run (jank #5).** Bouts 221 to 224 do not settle it. In bout 223 the draw
(21:27:08.072, the ability `002C301D55FDBF56`) came as he left a ledge (his root fell 63 cm in the
next 0.9 s, the float of jank #4), so the slowing there was the fall's; in bout 224 (21:58:22 to
21:58:24) the combat walk with the sword out made 61 to 66 cm/s with the stick at 0.6 to 0.9. No
log of the bouts has the controller mode, so whether the draw takes the controller to mode 16
(GoTVR: refusing it at `+0x8F7AB0` keeps the walk/run skill) is not known: the mode-16 refusal is
**not** built. The probe logs each change of the mode (`move probe: <time> Jin's controller mode
1 -> 16 (anim, flags .., his velocity N cm/s, in the focus)`); a draw at a run in the next bout
answers it.

**The probe** (`movement_probe.txt`, read only): one CSV line per solve for Jin to
`movement_probe_<date>.csv` in the game's folder, every one in the focus and 2 s around it, one in
ten elsewhere (written 2 s late, from a ring, by a thread of its own): the local time (to join
the log), the game's frame id and the thread, the caller (`walk`, `default`, `anim`, `land`,
`jump`, `vault`, `swim`, `pair`, `horse`, `stun`, `other` with the return address), the flags,
the game's dt and the one used, the real dt and the game's scale, the focus, his clock and the
momentum, on foot, pair, scaled, covered, air; the request (`+0x08`, `+0x0C`, `+0x20`, `+0x40`,
`+0x60`, `+0x80`, `+0xC0`, `+0xE0`, `+0xE8` set); the root motion (`[[Jin+0x2F8]+0x900]`, `+0x920`,
`+0x940`); Jin's `+0x120`, `+0x1E0`, `+0x200`, `+0x240`, `+0x6C8`, `+0x6CC`; the walk skill's
`+0x60`, `+0x100`, `+0x108`, `+0x168`, `+0x16C`, `+0xF0`, `[+0x80]+0x18` (its caller only); the
controller mode (the hero skill's `+0x658`); the new position and velocity (`[rbp-0x50]`,
`[rbp-0x30]` before `+0x93DAA0`).

**Log**, as the focus begins: `Mushin: solve: the move solve's dt on Jin's clock (his dilation,
xC now: real xR, the momentum on top) ... turns at N of 3 sites ...` (or `Mushin: solve: OFF
(<why>)`); each second in it: `Mushin: solve: A of Jin's B solves on his clock xC (walk a/b,
default ..., anim ..., land ...; left on the world's: jump .., vault .., swim .., pair ..,
horse .., stun .., other ..); F in the air (G at real time); turns T; the old stretch skipped in
S of U updates`. In the headset: walk/run starts and stops crisp (no slide), turns at his speed,
a fall off a ledge at real speed, walls and slopes without a stall; `walk a/b` with a = b and S
near U while running.

### The strike dash runs, it does not slide or leap (after bout 213, UNTESTED IN GAME)

The owner: "When travelling in Mushin with sword strikes, use a raycast to keep Jin a little bit
above the ground so it looks more like he's running", then "he shouldn't look like he's leaping".
While Mushin's strike dash pulls him (the finisher pull of the Mushin strike and the dive
strike, the standoff's dash chain) his height follows the ground under him plus `dash lift`
(5 cm), eased in and out over 0.1 s (`MushinLayers.h DashZ`, `LiftWeight`). No arc. The camera
update casts two rays down (`groundray::CastSolid`, not people, grass or water; from 60 cm over
his feet to 150 cm under them) at where he will be and 25 cm ahead along the dash, and takes the
higher ground, so he never dips into rising ground; the move's hook writes his next height
(`+0x228`) from it. A ground more than 1 m from the game's height (another floor, a bridge) or
older than 0.1 s is not used. Once the pull is done (he has met the enemy and the strike's move
has him) it eases back to the game's height, so the hit lines up. `dash lift <cm>` in
`mushin_layers.txt` (0 to 30; `dash lift 0` or `off`: the game's height). Log: `dash: Mushin's
strike dash: Jin 5 cm over the ground under him ...` and `dash: done: 0.42 s, the ground known in
36 of 38 frames, at most 5.0 cm over it (4.6 on average), 12 cm of rising ground followed; the
game's height again`.

**Not separable yet, and why** (each logged so as Mushin begins):

- **Leaves and particles.** A particle system's clock is a byte of its effect's definition
  (`[def+0xC1]`, the def at `[psys+0x40]`: 1 B, 2 real, 3 the game's, else channel E, the
  default), read inline at about 13 places by tick counts (spawn, age, the emitter's last tick:
  `+0x7437FC`, `+0x7439B3`, `+0x746ED8`, `+0x74D347`, `+0x74DCEF`, `+0x74DD8A`, `+0x74E0FC`,
  `+0x74E65B`, `+0x74E7C2`, `+0x74F6B9`, `+0x74F790`, `+0x752308`, `+0x75271C`; GetDt `+0x743230`;
  the GPU block `[psys+0x70]+0x200..0x210` and the frame constants at `+0x74F6B9`). Switching
  them to the real channel would age every live particle at once (E lags real by all the slow
  motion so far). The way: a particle clock of the mod's own, equal to E until the first focus
  and kept ahead of it for good, patched into those reads; or for leaves alone, their effects'
  byte set to 2 before they are spawned (their IDs are not known). Not built.
- **Enemies.** The game's dilation (`+0x9A9080`, as Jin's; the game's hit-stop already puts one
  on both fighters) would speed their bodies, but their minds' timers read the game's clock
  (`+0x149EDF4` about 2,120 places, `+0x149EDF8` about 300): fast bodies that think slowly. Not
  built.
- **Projectiles.** An entity's flight step (`+0x93D2E0` and its kin) takes the real dt when its
  byte `+0x148` is 1, else the game's; but the ammo tick (`+0xBAC9B0`, `CMissile` `+0xC4B010`)
  times a guided arrow's path in the game's ticks. Not built.
- **The clouds** (`+0x775470`, the object `+0x349F490`) step on the game's ticks
  (`+0x775794`) against stamps (`[+0x11A0]`): real time needs a tick offset of their own that
  never goes back. **The scripted weather blends** have a selector of their own (`CLOCK_KIND`
  `+0x2D5C`, 2 is real) with stamps to rebase. Neither built (the time of day is).

**The log.** At the start, for each layer: `Mushin: layer wind real: REAL time (...)`,
`Mushin: layer leaves real: real wanted, NOT SEPARABLE YET: slowed with the world (...)`, and
each site `Mushin: layers: the wind's own clock ... hooked at +0x65C2E2 (the wind layer)` (or
`NOT hooked (other bytes)`). As the focus begins: `Mushin: layers: the world x0.10; at real time
(x10.00): wind (and Jin's cloth); slowed: particles, cloth, ...; real wanted but not split:
leaves`; as it ends: `Mushin: layers: back to the world's time (the steps seen in the focus:
wind 1350, wind 0, weather 0, cloth 4100, audio 0, audio 0)` (the hooks' calls: a 0 for a real
layer means that site was not on the game's path).

## The chain's pace: settle, then look and slice (2026-12-07, UNTESTED IN GAME)

The owner, after four dashes in 1.3 s (12:58:25: 16.5 m, then 4.6, 5.0 and 1.7 m, each
follow-through over 350 cm/s set off the next): "you jump around too fast to even react. It
should be like you jump, you slice, you give it a second, you look to the next guy, and you slice.
The slice should make you jump, but the first entry should jump you in after that."
(`Mushin.h Focus`, `PlanDash`.)

- **The first entry:** the first draw-cut of a focus dashes in (`reach first`, above), as before.
- **The settle:** once a strike is over (its dash and hit done), no new dash for `settle` s (1.0;
  0 to 5). Swings meanwhile are the blade's own hits on whoever is in reach.
- **A new slice:** after the settle the hand must first come under 120 cm/s against his body; the
  last swing's follow-through and recoil never dash.
- **The one he looks at:** the next dash goes to the enemy within 25 degrees of the head's gaze and
  `reach` (8 m), the nearest to the gaze line; only with no one there, the nearest in front.

**Log:** `Mushin: settle: dash refused (N ms left; ...)` or `(the last swing's follow-through:
...)`, at most twice a second; `Mushin: next target by gaze (A deg off, D m)` or `Mushin: next
target: fallback nearest in front (...)`.

## The strike's kill effects (after bout 227, UNTESTED IN GAME)

The owner, 2026-12-07: "I didn't notice any difference with dismemberment, gashes, or blood ...
double check that the code is actually doing something." In bout 227 every kill was a Mushin
STRIKE (the mod's own dash hit), and its death said "no real hit of the mod's in the last 2 s":
the own dash hit (RealHit.cpp OwnDashStep, and the standoff's ChainDashTry) never went to
`ToDismember`, so no dismemberment, no gashes, and the death counted as the game's.

**Now** (`Mushin.h PlanKillEffects`, `RealHit.cpp OwnDashEffects`): every own dash hit that was
made goes the real hit's way (dismember.txt, gash.txt, the death probe's owner) as a cut along the
dash at 3000 cm/s or the blade tip's speed if faster: over a firm cut's power, so a killing strike
may cut a part off (dismember.txt still judges it, and cuts as he dies). **Log**, one line per
strike: `Mushin: kill effects: dismember <part> asked (power P, H cm up; cut as he dies)|none
(<why>), gash yes|no (N spot(s)), blood xB; his death is the mod's hit's` (B: blood.txt's body
factor); the standoff's says `standoff:` or `standoff chain:`. Then the death line should read
`KILLED by the mod (Mushin's strike, ...)`, and dismember.txt's own lines say whether the part
came off.

## The first dash and groups (2026-12-07, UNTESTED IN GAME)

The owner, 2026-12-07: "the auto-dash range to the enemy ... the threshold is kind of short right
now. You kind of expect it to kick off earlier. So go ahead and double it or triple it ... But
account for enemies that are closely grouped together. This is really only more for the first
dash in to close the distance." (`Mushin.h PlanDash`.)

- The **first** dash of a focus reaches `reach first` (20 m); the later ones `reach` (8 m). The
  enemy list is read out to that distance plus 3 m.
- **An enemy on the way** (within 3 m of the line to the target, met before it; outside the 45
  degree cone, or he would be the target) is the group's edge: the first dash strikes him instead.
- **A target beyond `reach` with another enemy within 3 m of him** would land Jin inside the
  group: the first dash stops 3.5 m short of him with no hit; the draw-cut is spent and the chain
  re-arms, so the next draw-cut (now within `reach`) is the strike. With `timer` instead of the
  toggle, the focus ends 1.5 s after it, as after a strike.
- A long dash is given the pull's time past 8 m (2200 cm/s: 0.55 s more for 20 m) before the
  hit's 0.45 s and the miss's 0.65 s count (`OwnDash.h SlackMs`): no hit from far away.

**Log:** `Mushin: the first dash (reach first 20.0 m, later 8.0 m): the strike|the strike on the
group's edge ...|stops short of the group ..., N m away; K other(s) within 3.0 m of him`; for the
short one `Mushin: DASH (the first, to close the distance) toward X, N m away: it stops 3.5 m short
of him, outside his group, no hit` and `Mushin: DASH toward X: stopped N m from him after T ms
(outside his group|its time|he is gone): the next draw-cut strikes`.

## Footing in the focus (2026-12-07, UNTESTED IN GAME)

The owner, 2026-12-07 (bout 226): "Mushin, when I activate motion, it makes the movement very ice
skatey when it should be better than the default movement. You should have more friction and be
able to move easier and have more control. If it means ramping the momentum and clamping it so it
doesn't break the physics in the game, let's do that." The research:
`build/housekeeping/captures/MUSHIN-GRIP-RESEARCH-2026-12-07.md`. In short: the build of bout 226
had no move solve (no `solve:` line in its log), so the walk/run's acceleration limit and its turn
ran on the world's clock while his legs ran at real speed, and the momentum (x1.8) multiplied his
root motion on top; nothing of the mod's stopped him when the stick was let go.

What is built (`MushinGrip.h`, all in the focus, on foot, out of pairs and the strike's dash):

- **grip** (`grip <x>`, 3): the walk/run move's acceleration limit (the request's `+0x08`, the
  game's 2250 cm/s^2) times `grip`, at most 30000, in the move solve's hook (`MoveSolveGame.cpp`),
  only while its dt is on his clock. His velocity follows his run, stop and turn clips that much
  sooner; the game's capsule sweep and ground still answer every step.
- **turn** (`turn <x>`, 2): the walk skill's turn spring dt times `turn` on top of his clock, at
  most 0.05 s: he faces where the stick points twice as fast as a normal run.
- **stop** (`stop <s>`, 0.08): once the stick is let go after it was pushed (0.3, let go under
  0.15), his walk/run step (every step when the solve is off) is shortened by `exp(-t/stop)`
  until the game's step is under 50 cm/s, the stick is pushed again, or 1.5 s: from a 600 cm/s
  run he stops within about 45 cm instead of the game's slide. A dodge, a jump or a vault is not
  braked. `stop 0`: the game's slide.
- **top** (`top <cm/s>`, 900): every step in the focus held to it. The momentum still ramps up
  smoothly under it (`mushin_layers.txt`'s `momentum <cap> <seconds>`, x1.8 over 3 s) and is
  lost with the stop (his speed under 50 cm/s).

The stop and the top only ever shorten the game's step (`RoomMove.cpp`, after the stretch), so
they never move Jin anywhere the game's sweep did not. `grip 1 turn 1 stop 0 top 3000` is the
footing as before.

**Log**, once a second while he moves in the focus: `Mushin: move: N cm/s (most M; top 900: held
in H of U updates); stops S (braked B updates, stop 0.08 s); grip x3.0: the walk/run's
acceleration limit 2250 -> 6750 cm/s^2 in K solves; turns x2.0 in T` (`no walk/run solve on his
clock (the solve off?)` when the solve did not run). At start: `Mushin: mushin.txt: footing in the
focus: grip x3.0 ..., turns x2.0, the stop 0.08 s ..., top speed 900 cm/s`.

**In the headset:** in the focus, run and let go of the stick: he stops within about half a metre;
run and swing the stick 90 degrees: he turns at once, no drift; hold a run for 3 s: the momentum
builds and the `move` line's `most` stays at or under 900. With the solve off (`solve off` in
`mushin_layers.txt`) the grip and the turn say "no walk/run solve", the stop and the top still work.

## Native locomotion (`locomotion native`, 2026-12-08, UNTESTED IN GAME)

The owner, bout 231: "Mushin still needs to be less sticky. Currently it's way too sticky ...
research the locomotion system, figure out how we can manipulate it for that skill, and then reset
it back when we're done." The research: `build/housekeeping/captures/MUSHIN-LOCOMOTION-RESEARCH-2026-12-08.md`.

**What was wrong** [static and bout 231's log]: the move solve is only the last step of Jin's
walk/run. Before it, the walk/run skill reads the stick, steers a velocity toward the wanted one
(`accel x dt`), turns (`turn rate x dt`), sweeps the path ahead and runs its clip machine, reading
the game's dt straight from the clock in 17 places that his dilation never reaches. Only the solve
and four turn places were on his clock, and the four never ran (`turns 0` in all 42 seconds of bout
231's foci: they are on edge paths; the velocity-steered sub-mode 6 was not hooked at all). With the
sword drawn the combat pace was off in the focus, so Jin walked at the game's bare strafe (120 to 300
cm/s at full stick) where outside the focus he made 420. And the layers fought: the momentum flipped
every 10 to 40 ms on strafes, the top speed held a straight run while the legs ran at x1.8.

**What native does** (`MushinLoco.h`, `MushinLocoGame.cpp`):

- **One clock.** While Jin's own skill manager runs (its think walk `+0x88BB90` and move walk
  `+0x88C8F0`, inline-hooked: a thread-local scope for his manager only), the walk/run skill's 12
  other game-dt loads (sub-mode 6's steer, the clip machine, the input, their helpers) are multiplied
  by his clock, 1/scale, as the solve's already is; the three turn places use the same scope.
- **Nothing on top.** No grip, no extra turn, no stop brake, no top speed, no momentum: his clock is
  exactly his real time, and his animation, solve and steering agree as at normal speed.
- **The combat pace** acts in the focus as outside it (for his walk/run steps).
- **Nothing of the game's is written** (registers scaled in flight, inside the scope, in the focus).
  As the focus begins the walk skill's parameters are read and logged; as it ends (sheathed, toggled
  off, death, a cutscene or menu, mushin.txt removed, a load) they are read again and compared:
  `restored exactly`, or the game's own changes named. An exception reading a walk's owner trips
  native off until the game restarts.

**Log:** at start `Mushin: locomotion: the skills' think walk (+0x88BB90) hooked, ...` and `... N of
12 of the walk/run skill's dt reads hooked ...; native READY`; from mushin.txt `Mushin: mushin.txt:
locomotion native: ...`; as the focus begins `Mushin: locomotion NATIVE: Jin's walk/run on his own
clock x10.00 ... Before: accel A cm/s^2, turn rates ..., speeds R/W/S cm/s ...`; each second
`Mushin: locomotion: native x10.00: his skill manager's think N and move M times; R dt reads on his
clock (steer s, clip c, input i, helpers h)`; as it ends `Mushin: locomotion: back to the game's own
clock (the focus ended) after N s: after: ...` and `Mushin: locomotion: restored exactly: ...`.

**In the headset** (with `locomotion native` in mushin.txt): in the focus, sheathed, push and let go
of the stick, swing it 90 and 180 degrees: Jin starts, stops and turns as at normal speed. Draw near
enemies and strafe: as quick as outside the focus. The second line's `steer` count says whether the
run steers by velocity (sub-mode 6) or by clips.

| Word (mushin.txt) | Default | |
|---|---|---|
| `locomotion native` / `locomotion layered` | layered | native: the above; layered: the solve on his clock with grip, turn, stop, top and momentum |

## The jump on his clock (2026-12-14, UNTESTED IN GAME)

The owner, 2026-12-14: "Mushin needs the same speed fix for when Jin is in the air. Right now when
he jumps he slows down while using Mushin." Code: [JumpClock.h](../src/game/JumpClock.h) (the
sites and the arithmetic, tested in `jump_clock_selftest`), the hooks in
[MoveSolveGame.cpp](../src/game/MoveSolveGame.cpp).

**Why he slowed [static].** On the ground the move solve's dt is on his clock (above). A jump never
goes through the solve while he flies: the jump skill (CJumpSkill, vtable `+0x129ADD0`, its move
`+0xC21340` by the state `+0x108`) integrates its own flight with the game channel's dt (the world's
x0.1): state 2 (`+0xC213AD`, the plain jump) loads it at `+0xC213E1` for the air steer and the
ballistic step `+0xC1B450`; state 3 (`+0xC23CD0`) at `+0xC23D4E`, `+0xC2400C`, `+0xC24081` and
`+0xC241F5`. Its ramps (the air steer's pull and others) read the time since the jump and the state
began from the game's clock (1440 a second) against the skill's `+0x4B0` and `+0x10C`.

**The fix.** For Jin's jump skill only, in the focus, on foot and out of pairs, with the solve layer
on (`mushin_layers.txt` `solve`): each of those dt reads is his real time (1/scale, no momentum, so
the height and the distance are the jump's without Mushin), and the jump's two clocks are moved
back by the time he gained each update (whole ticks, the rest carried), so its ramps and timers
read his elapsed time. Out of the focus nothing is touched. The flight's updates count as covered
moves (no after-collision stretch on top) and as moves that are no walk (Mushin's speed and the
lunge leave them). With it in, Onryō's Leap (`jump.txt`: x2.5, the carry, the double jump) works in
the focus as outside it (BigJumpGame.cpp `Free`); without it (a hook not in) the focus keeps the
game's jump as before.

**Log:** at start `solve: jump: ... hooked` for the five sites and `solve: jump: 5 of 5 ...
READY`; in the focus, each jump `Mushin: air: Jin's jump (state 2) on his clock: dt 0.0011 ->
0.0111 s (x10.00 ...)`, and every 10 s while he flew `Mushin: air: N of Jin's M flight updates on
his clock x10.00 (state 3: n; r more dt reads; the jump's clocks moved back t s); not: ...`.

**In the headset:** jump and leap (the double jump too) without Mushin, then the same in the focus:
the same height, the same time in the air, the same distance. Look for the lines above, and
`jump: x2.5 launch` in the focus (no `kept (... Mushin ...)`).

## The hand on the hilt (2026-12-07, UNTESTED IN GAME)

The owner, 2026-12-07: "if I put my hand on the sword while I'm running, because I don't want to
release and trigger the dive attack, it auto unsheaths the katana, which it shouldn't do. It
should let me hold it for as long as I want." Two causes in bout 226 (the research above):

- **NativeDraw.h's one-second escape** ("both hands held it at the scabbard for 1000 ms: drawn
  without the pull", 12:13:26.224) drew a sword both hands only rested on.
- **The draw-cut read the wrist's speed in the world**, where Jin's running counts: 16 ms later
  "a draw-cut at 594 cm/s" with the hand still (Jin at 618 cm/s); with an enemy in reach, that is
  the dash strike. After a strike the chain fired again from his own travel (12:02:56, 1031 and
  1277 cm/s).

**Now** (`MushinHilt.h`; `NativeDraw.h` `Input::restOnHilt`, set by CameraProbe unless
`hilt escape`): a hand may rest on the hilt, running or standing, for as long as the player likes:
no escape draw, and a pull starts a draw only while it moves out along the scabbard (its frame:
running is no pull) at 30 cm/s or more past the usual 2.7 cm, so the hands' bob or a slow creep
never draws. Letting go does nothing. Mushin's draw-cut reads the wrist's speed **against Jin's
root** (both filtered alike, 0.04 s), so running, the dash or a pull is no draw-cut; a swing is.
`hilt escape` in `mushin.txt` brings the one-second escape draw back.

**Log:** `Mushin: hilt held N s, no draw (relative speed X cm/s at most)` once the hand has rested
a second, every 5 s while it does, and `...: let go, nothing happens`; `Mushin: DRAW-CUT at N cm/s
against his body (M in the world): ...`; at start `Mushin: mushin.txt: the hilt: a hand may rest
on it as long as the player likes; only a pull draws`.

**In the headset:** in the focus, run with the left hand on the scabbard and the right resting on
the hilt for 5 s or more: no draw, no dash, the `hilt held` lines; let go: nothing. Draw with a
pull while running: it draws at once; hold the drawn sword still while running: no `DRAW-CUT`;
swing: the dash.

## Cutting through guards (`no_guard_cut.txt`)

What the mod's guard model does with a real hit (RealHit.cpp `Meet`), and what changed:

- **Before:** a hit that an enemy's drawn weapon or shield stopped (EnemyGuard.h, the rays),
  or that met his guard window from in front (`fake_guard.txt`'s paired deflect, or
  `guard_window_block.txt`), made no damage: sparks, recoil and a block (and with
  `guard_break.txt` it wore his block points).
- **Now, on by default:** such a hit is made as damage, as if nothing were in the way. The
  paired deflect is not started for it, and its request is never stamped Blocked (kind 9, which
  the game's script cancels: `pair_react.txt`, `react_solo.txt`). The log says
  `guard: swing N at X: a thing of type T would stop it, but it cuts through his guard (guard
  cut)`. `no_guard_cut.txt` brings the old guard back. **In Mushin always**, whatever the file.
- **2026-12-15** (the owner: "I can hit enemies too easily"): the mod now ships
  `enemy_guards.txt` (`cut 1.0`) and `guard_break.txt`, and the guard cut asks a **firm swing**:
  power x`cut` or more (DamagePower.h: x1 is a cut at 2500 cm/s; two hands and the heavy swing
  lift it). A softer swing into his weapon, shield or open guard window is stopped (sparks,
  recoil, no damage) and wears his guard down. `cut 0`: every swing cuts through, as before.
  Log: `guard: swing N at X: power xP is under the cut's xC (enemy_guards.txt): his guard ...
  holds`. **Reverted the same day** (the owner, headset: "the enemies are guarding
  unrealistically, between two states"): neither file ships, `cut` defaults to 0 again; see
  docs/ENEMY-DEFEND.md "The guard rework".
- **Confidence: high** that the mod's own block is gone: the mod's hit goes through the game's
  own damage request (`+0x84BA70` ... `+0x85AA40`), which the game does not block by itself
  (RE-NOTES "Broken guards": an enemy's block is played by his side, not by a hit; the mod's
  guard is its own decision before the request). **Medium** that it looks
  right: the enemy may still raise his guard (his own AI, `fake_attack.txt`'s reactions) and
  take the damage behind it. If the game ever refuses such a hit, the next step is the guard
  break on every hit (`guard_break.txt`'s WearGuard with the whole block points).

## Settings: `mushin.txt`

On in the launcher's tested settings; begun by the stance since 2026-12-18 ("The stance" above);
read again while playing. Words
on any line:

| Word | Default | Range |
|---|---|---|
| `slow <x>` | 0.3 | 0.05 to 1 |
| `time <s>` | 3 | 0.5 to 10 |
| `cooldown <s>` | 0 (none, 2026-12-11) | 0 to 120 |
| `damage <x>` (times the weapon's) | 6 | 1 to 100 |
| `resolve <n>` (spent outside standoffs) | 1 | 0 to 10 |
| `resolve at <hex>` (Jin's offset of Resolve) | `43A4` (the game's, when its code matched) | 1 to FFFF |
| `resolve int` (Resolve is an int32 there) | a float | |
| `resolve probe` (log what a heal changes) | off | |
| `reach <m>` (the later dashes of a focus) | 8 | 1 to 20 |
| `settle <s>` (after each strike of the chain, no new dash this long) | 1 | 0 to 5 |
| `reach first <m>` (the first dash of a focus, to close the distance; below "The first dash") | 20 | 1 to 30 |
| `nodash` (the strike is the player's own hit at that damage) | the dash | |
| `strike own` / `strike dive` / `strike x` (the mod's own pull and hit; or the game's move: the dive, or X, as until bout 220) | `own` | |
| `dive key <hex>` (the ability the dive asks) | `C35806AF2D079700` | not 0 |
| `tag <hex>` (one more tag on the strike's hit) | none | |
| `jin <x>` (the share of the slowdown Jin escapes) | 1 (his real speed) | 0 to 1 |
| `wind <x>` (the burst at the start, 0: none) | 1 | 0 to 1 |
| `lightning <x>` (the chance on a dash strike) | 0.33 | 0 to 1 |
| `lightning every <n>` (which dash strikes may) | 3 | 1 to 20 |
| `storm ...`, `bolts ...` (the storm, below "The storm") | on | |
| `night ...` (the night, below "The night") | on | |
| `grip <x>` (the walk/run's acceleration limit in the focus, below "Footing") | 3 | 1 to 8 |
| `turn <x>` (his turn in the focus, on top of his clock) | 2 | 1 to 4 |
| `stop <s>` (the quick stop once the stick is let go; 0: the game's slide) | 0.08 | 0 to 1 |
| `top <cm/s>` (his fastest step in the focus) | 900 | 300 to 3000 |
| `hilt escape` (both hands resting on the hilt a second draw it, as before 2026-12-07) | off | |
| `drain <s>` (real s per Resolve while it runs; 0: the old one-time cost) | 3 | 0, 0.5 to 60 |
| `swing <n>` (Resolve more per draw-cut) | 0.35 | 0 to 5 |
| `swing_rate <pct>` (each draw-cut makes the drain this much faster, compounding) | 0 | 0 to 100 |
| `speed <x>` (his ground run in the focus, times the game's sprint; 1: off) | 2 | 1 to 4 |
| `locomotion native` (Jin's whole walk/run on his own clock in the focus, no layers; above, "Native locomotion") / `locomotion layered` | layered | |
| `stance off` / `stance on` (the stance that begins and ends it, "The stance" above) | on | |
| `stance hold <s>` (held this long to begin) | 0.3 | 0.1 to 3 |
| `stance end <s>` (held this long to end, while it runs) | 1 | 0.1 to 3 |
| `stance upright <deg>` (the weapon hand pointing within this of straight up or down; 0: not asked) | 0 | 0 to 80 |
| `kick l3` (the old kick, the left grip on the scabbard and L3, begins and ends it too) | off | |

## The drain and the speed (2026-12-08, UNTESTED IN GAME)

The owner: "When it turns on, it ticks at a rate where one full Resolve drains in about 3 seconds,
and each swing takes a small percentage more, maybe 2 to 3% more per swing. So you can use it, but
it drains. Five swings should take about 5 Resolve, maybe 4 if you're fast enough." And: "In
Mushin, give Jin twice the sprint speed he would have had if he was sprinting, then back to normal
once it ends. Account for jumping, dodging, anything like that, so it doesn't break the Mushin
flow."

- **The drain** (Mushin.h `ResolveDrain`): 1 Resolve per `drain` (3) real seconds plus `swing`
  (0.35) per draw-cut handed on, taken from Jin `+0x43A4` in 0.1 steps; at 0 the focus ends ("Resolve
  ran out"). Bout 240's chain (five kills in about 9.5 s) costs 9.5 / 3 + 5 x 0.35 = 4.9; a fast one
  (a kill every 1.4 s, about 6.5 s) 2.2 + 1.75 = 3.9. "2 to 3% per swing" read as a faster drain
  (`swing_rate 2.5`) would give only 3.3; `swing_rate 22` alone gives 5 too. Free in a standoff and
  with `infinite_resolve.txt` (its tally is still logged). The log at each end: `Mushin: Resolve: <s>
  and <n> draw-cut(s): <by time> + <by draw-cuts> = <total>; <spent>`.
- **The speed** (`MushinSpeed.h`, RoomMove.cpp's move hook): his ground step in the focus is made
  `speed` x the lift to the sprint (the walk/run skill's sprint / max(his speed, its run), at most
  sprint / run) longer, eased in over 0.15 s. Only when every move solve of his since the last
  update was the walk/run skill's and none fell (`movesolve::TakeWalkGround`): jumps, vaults, falls,
  landings, dodges and rolls, climbs, the horse, pairs and finishers, the strike dash and any single
  step over 1.3 x the sprint are left alone. Nothing of the game's is written; it is 1 from the
  first update after the focus ends, whatever ended it. `Mushin: speed ...` once a second.

## Resolve shown in real time (2026-12-10, UNTESTED IN GAME)

The owner: "The resolve drop is a little bit confusing because you don't see it in real time."
The game's meter hears of Resolve only from its setter `+0x8FB680(hero, new, reason, flag,
delta)`, which stores `+0x43A4`, copies it to the save and posts the HUD's event 0xF0 on every
call (disassembled 2026-12-10: no test before the post). The mod's spends write `+0x43A4`
directly, so the meter waited for the game's next change. Now (`src/game/ResolveHud.h`,
`InfiniteResolveGame.cpp SyncHud`, on the game's thread each image):

- the setter's hook notes every value it stores; when Jin's Resolve differs (the mod changed it),
  the old value is put back (compare-and-swap, so a spend in between is not lost) and the setter is
  called with the new one and the delta (reason 0, flag 0), as a game spend would: the meter moves
  at once. A drain is played at most every 250 ms, a jump of 0.2 or more at once. The setter's
  first bytes are checked at the start (`resolve hud: the game's Resolve setter (+0x8FB680)
  matched`); a fault stops the calls for the session.
- the mod's own pips (`Resolve [##+-] 2.6`) on the item banner's strip while Mushin or
  Chi-Homura runs and for 2 s after a change of the mod's or their end; never over an item's
  banner.

`resolve_hud on` (default: both), `game` (the meter only), `pips` (the pips only), `off`, in
mushin.txt. Log: `resolve hud: the mod's Resolve change played through the game's setter: 3.00
-> 2.00 (the HUD's meter told; ...)`, `resolve hud: the pips up (...)`, `the pips down`.

## Resolve: found statically (2026-12-06), not seen in the game yet

The game calls it the "ultimate": a float on Jin at `+0x43A4`, in Resolve units, his most 3 plus
the float `+0x4644` (docs/RE-NOTES.md "Jin's Resolve", with every address). It was past the
probe's old 0x4000 bytes, which is why the probe could not find it; the probe now compares
0x4800. Mushin reads and spends it there by default, when the game's code matched at the start
(the log's `resolve: Jin's Resolve is +0x43A4 ... its setter hooked`); `resolve at <hex>` still
overrides it. **Confidence: high, static only.**

- **Mushin's spend is written straight to Jin** (the mod's thread): the game's HUD and the save's
  copy follow at the game's next change of Resolve. Next: spend through the game's adjust
  (`+0x8E28E0`) on the game's thread, so that both follow at once.
- **To confirm it in the game:** with `infinite_resolve.txt` off, heal (D-pad down): the log
  says `resolve: Jin's Resolve 3.00 -> 2.00 of 3.00 (reason ...)`. With `resolve probe` in
  `mushin.txt` the probe should list `Jin +0x43A4 fell: float 3.000 -> 2.000` as well.
- **While `infinite_resolve.txt` is on, Mushin is free** (the log: `costs free
  (infinite_resolve.txt)`).

## Dismemberment: not found (plan)

Update 2026-12-04: the static search (docs/STANDOFF-STATUS.md, "Dismemberment") found no hit
field that asks for it: three script natives do it (`+0x6A1010`, `+0x68F3D0`, `+0x68FC80`), and
the game's trigger is a damage tag in the script data, not found. The two next routes are there.
The older plan follows.

The game has a `CDismemberFragment` class (docs/BLADE-TREES.md, the breakable kinds) and its own
dismembering kills (late-game techniques and some finishers), but how a hit asks for it is not
known: none of the hit-reaction flags (RE-NOTES "Guard breaks": Flinch ... DebuffBleed) is one.
What is built is the experiment: `tag <hex>` in `mushin.txt` adds one tag to the strike's hit
(`+0x8594A0`, as `hit_tag.txt` does for every hit). **To find it:** with `hit_log.txt` and
`melee_tags.txt` on, kill enemies with the game's own moves until one is dismembered (a heavy
finisher, or the Ghost stance once unlocked), and compare that hit's flags and tags with the
other kills; then try its tag with `tag`. Until then the strike is a strong kill, not a
dismemberment.

## The log

`Mushin: mushin.txt: ON ...`, `Mushin: BEGINS by L3|the left stick pushed up: the world x0.30 for
3.0 s ...`, `focus: the game's clock slot 3 1.00 -> 0.30 for Mushin ...`, `Mushin: DRAW-CUT at N
cm/s: the dash strike on X, D m away`, `Mushin: STRIKE (the draw-cut's dash) on X: the game's
dash strike ..., 150.0 damage ...: a kill; his health lowered to ...`, `finisher: the game's
Mushin dash strike landed N ms after X` (or `... handed back, the player's hit is made`, or `...
it always lands: the player's hit in N ms`), `Mushin: ENDS (why) after N s: time restored`,
`Mushin: effect: STORM: the sky closes in 1.0 s`, `Mushin: storm: LIGHTNING N, D m from Jin, ...`,
`Mushin: storm: the game's weather is its own again after N s`, `Mushin: the kick refused: (still cooling down|not enough Resolve)`, `guard: ... cuts through his
guard (guard cut|Mushin)`, `damage: Mushin's focus: N (was M)`, `real hit: swing N at X not
taken: it already hit 1 this swing, and a stab stays in the first body (...)`.

## Future work

- **Resolve** (above), then the cost tuned with the owner.
- **Dismemberment** (above).
- Harder later (the owner): the guard cut off outside Mushin, or only for heavy swings.
- A clip for the controls page: `mushin.gif` (docs/CONTROL-CLIPS.md); the stance needs a new one (2026-12-18).

## Every kill dismembers, 2026-12-14 (feat/mushin-dismember)

The owner: "Mushin should dismember every time." With dismember.txt's `mushin always` (the
default) every kill in the focus takes the head or an arm off: the neck or above the shoulders the
head, near an arm that arm (the game's own row), anywhere else the head; no power, angle, thrust,
brute, boss, `head_gap` or `max` refusal. docs/DISMEMBER.md "Mushin dismembers every kill" has the
rules and the log line (`mushin-dismember: kill ...`).
