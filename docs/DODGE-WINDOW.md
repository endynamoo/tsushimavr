# The perfect dodge's window (dodge_window, 2026-12-10)

> **Status (2026-12-10):** 🧪 experimental (README: perfect parries twice as easy, perfect dodges 15% easier). Static research plus a build; not confirmed in the headset.

The owner: "Can you make dodges 15% easier to be able to do more perfect dodges?"

Static RE of the game build on disk (GhostOfTsushima.exe size 29413840, v1053.9.1110.1020), our
own disassembly of the game we own. Nothing here is live-verified yet.

## Who presses B

The player presses B (the mod's emulated pad, or the game's own button); the mod does not time
the dodge, unlike the arrow parry (`ArrowPath.h kDeflectLead`, LB 200 ms before an arrow lands).
The game grades the dodge itself, and the mod only reacts to the result (the slow motion,
`SlowMotion.h`; the dash strike, `DodgeCounter.h`). So the place to make perfect dodges easier is
the game's own grade.

## Where "perfect" is decided

1. **Jin's dodge is announced to his attackers.** A dodge animation fires the event
   `0xDE152D7E7785D189` (the person's handler `+0x693F30`, kind 3; RE-NOTES "Announce"). `+0xB14F90`
   puts it in Jin's ring with a time (from his animation, `+0xA22750`) and asks every enemy
   attacking him, `+0xB14EDB -> +0xB20F30(attackerComp, jin, event)`. A second caller,
   `+0x8EA7AD`, asks the same question with kind 3 and the time at Jin `+0x1684` and wants a 5
   from any attacker (a "was it perfect" check); two more callers at `+0xB2124E`, `+0xB2243C`.
2. **`+0xB20F30` grades it** (answers -1, 4 dodged, 5 perfectly dodged): the attacker's move
   state must be 0 to 2 and aimed at Jin; then `+0xB119E0(attackerComp, jin, &win)` gives the
   attack's windows. The dodge counts at all if `event.time >= win[2]`; it is **perfect** (5) if
   it is kind 3, `win[3]` is set, and `event.time >= win[3]` (or the attacker's animation has the
   tag `0xAA150691F2E79884`: always perfect). Otherwise 4. With 5 the attacker's move gets
   PerfectMiss (8) (`+0x86F135`: the target's comp `+0x508 == 5`), which is the slow motion and
   the counter window.
3. **`+0xB119E0` builds the windows** (game time in 1/1440 s, `+0x149EDF4`). From the impact
   (`+0xB20D00`), minus seconds from a table of 4 rows by difficulty (`+0x51F3A0`), 6 floats each,
   one of two tables by a flag (`+0x51F120`): `+0x126B6D0` or `+0x126B730`:

   | win | what | from the impact, s (table 6D0, rows 0..3) | table 730 | Jin's stat added |
   |---|---|---|---|---|
   | 0 | parry | 0.683 0.483 0.283 0.183 | 0.617 0.383 0.217 0.150 | 0x85 ParryWindowMod |
   | 1 | perfect parry | 0.183 0.083 0.050 0.050 | same | 0x87 PerfectParryWindowMod |
   | 2 | dodge | 1.517 1.017 0.683 0.517 | 1.350 0.917 0.617 0.450 | - |
   | 3 | **perfect dodge** | **0.183 0.083 0.050 0.050** | same | **0x8D PerfectDodgeWindowMod** |
   | 4 | the impact itself | | | |

   (Floats 4 and 5, 0.05 and 0.01, scale a charm's stat 0x1E against the parry windows.) The
   stats are added only when the defender is the player (`+0x8E8A30`: person == `[+0x34DBC30]`),
   through the stat getter `+0x8EB220` (the names at `+0x17C57A0`, JinBuffs.h). Each start is
   clamped to "now" (`+0xB11DB7`); win[1] needs permission 0x2A and win[3] permission 0x2B
   (`+0x8E87A0`), else -14400 (none).
4. **Who reads the windows:** only `+0xB119E0` reads the two tables (one xref each). Its four
   callers: the parry grade `+0x86F0F0` and `+0x87AE20` (win 0, 1, 4), the dodge grade
   `+0xB20F30` (win 2, 3, 4) and `+0xB17C07`, which hands all five to the script (key
   `F67CE92AECCBFF7B`). So win[3] is the perfect dodge's and nothing else's.

So the game's perfect-dodge window is the last 0.183 / 0.083 / 0.050 / 0.050 s before the strike
lands (by difficulty), plus PerfectDodgeWindowMod seconds from Jin's skills and charms.

## The change

`dodge_window <x>` in dodge_counter.txt (0.5 to 3; default 1.15; 1 = the game's own). A mid hook
at `+0xB11C94` (`mov edx, 0x20`, 5 bytes, just after win[3] is computed, in the branch that runs
only for the player) multiplies win[3]'s length: `start = impact - round((impact - start) * x)`,
with r14d the start and r15d the impact, both in 1/1440 s, before the clamp to now. Skills and
charms are inside the multiplied length, so they grow by the same 15%. Enemies, the parry windows
and the dodge window are untouched. No game data is written; with dodge_window 1 the hook does
nothing.

The log: a mid hook at `+0xB21114` (just after `+0xB119E0` answered) keeps the event's kind and
time and win[3], win[4] (the grade later writes a key over win[4], `+0xB21148`), and two at
`+0xB21181` (`mov eax, 5`) and `+0xB2118B` (`mov eax, 4`), the two ends of `+0xB20F30`, write the
line, for kind 3 with win[3] set, once per attacker, event time and caller (at most 400 a run).
The game's own length comes from the widening hook on the same thread (same impact):

    dodge: perfect (0.090 s before the strike; window x1.15: 0.096 s, the game's 0.083; by the widening); Jin's dodge announced; attacker <comp>
    dodge: not perfect (0.310 s before the strike; window x1.15: 0.096 s, the game's 0.083); Jin's dodge announced; attacker <comp>

"by the widening": the game's own window would have said no. The caller is named ("Jin's dodge
announced" `+0xB14EE0`, "the game's perfect-dodge check" `+0x8EA7B2`, or the address).

The fallback the brief allowed (the mod triggers the outcome itself) is not needed: the window is
a computed value in one function, and changing it for that call alone is safe.

## Checks at the start

Every hook's bytes are compared first (`+0xB11C8F` `F2 44 0F 2C F7 BA 20 00 00 00`, `+0xB21181`
`B8 05 00 00 00 E9`, `+0xB2118B` `B8 04 00 00 00 E9`, `+0xB21114` `8B 45 D7 39 47 08 7C A5 83 3F 03 75`); with any one
different, nothing is hooked and the boot line says so: "dodge window: the game's perfect-dodge
window code NOT as expected ...". When found: "dodge window: the game's perfect-dodge window found
(+0xB119E0, win[3]); x1.15".

## Live test (untested)

1. Boot: "dodge window: ... found" and "dodge counter: ... perfect-dodge window x1.15".
2. Dodge a few attacks late and early; each gives a `dodge: perfect` / `dodge: not perfect` line.
   A "by the widening" line followed by the slow motion is the change working.
3. `dodge_window 1` in dodge_counter.txt (live): no "by the widening" lines.

## Parries (parry_window, 2026-12-10)

The owner: "Let's also make perfect parries 20% easier." `parry_window <x>` in dodge_counter.txt
(0.5 to 3, default 1.2; `src/game/ParryWindow.h`).

**The game's own** [static]: the parry grade `+0x86F0F0` (and `+0x87AE20`) takes the guard's start
(the time under `0x1B556B413945E72F` in Jin's animation state) against the same `+0xB119E0`
windows: a parry (Reversed, 10) inside [win[0], win[4]], **perfect** (PerfectReversed, 11) at or
after win[1] (or with the tag `0xCE3075532C30CC0D` on Jin). win[1] = the impact minus 0.183 /
0.083 / 0.050 / 0.050 s (float 1 of the same table rows) minus Jin's stat 0x87
PerfectParryWindowMod, minus a charm's stat 0x1E times float 5 (`+0xB11CBF`..`+0xB11D45`).
A mid hook at `+0xB11D4E` (where both paths join, before the clamp to now) multiplies win[1]'s
length by x when the defender (r13) is the player (`[+0x34DBC30]`). Log hooks at `+0x86F308`
(perfect) and `+0x86F316` (in the window, not perfect):

    parry: perfect (0.090 s before the strike; window x1.20: 0.100 s, the game's 0.083; by the widening); the guard's start, the attacker's weapon <ptr>

Boot: "parry window: the game's perfect-parry window found (+0xB119E0, win[1]); x1.20", or "NOT
as expected (...)" (then only the mod's own grades are eased).

**The mod's own grades** of a physical parry, eased at the place they grade:
- the katana (BlockHit.cpp, BladeBlock.h ClassifySwing): the perfect swing (parry_swing.txt,
  1680 cm/s) / x, never below the soft one; the wrist's turn (31.5 deg) / x; the angle (45.5 deg,
  already capped by the block's 45) times x;
- a pole (pole_parry.txt): its flick's speed and turn / x, its angle times x (at most its
  widest guard);
- the arm guards (hand_to_hand.txt, perfect 600 cm/s) / x, never below the soft one;
- the arrow swat (arrow_deflect.txt, perfect 1500 cm/s) / x, never below a swat.

**Not scaled: the lead times** (parry_timing.txt's 100 ms, a pole's 120 ms, the arrow's 100 ms
for a perfect). They say how early LB goes down, and the game's perfect needs the guard to start
LATE (at or after win[1]); a longer lead presses earlier and would lose perfects. The wider game
window is the timing's 20%.

## Live 2026-12-10 17:16: no perfect parries; the mod's perfect made the game's

The owner: "I can't perfect parry anything right now." The mod judged perfects; the game gave
none, and none of the grade lines (`+0x86F308`/`+0x86F316`) came: the game's grade never reached
its window test with Jin's guard inside the window. Two cases in the log: the guard by key went
down 263 ms before the hit and was let go after 150 ms (kTapMs), so no guard was up when the
attack was graded; and "the mod meets it" (no guard of the game's at all, the hit dropped).

The permission list (the exe's names, from `+0x17BCBB8` index 0x1D07): 0x29 Reversal, 0x2A
PerfectReversal, 0x2B PerfectDodge: the parry, perfect parry and perfect dodge skills.

Changes:
- `perfect_speed <cm/s>` (dodge_counter.txt, default 100, the owner's; 0 each file's own): the
  swing of a perfect parry for the katana/tanto/enemy weapons in the hand (BlockHit
  PerfectSwing), a pole's flick and the arm guards. The arrow swat keeps arrow_deflect.txt's.
  parry_window now scales the game's window and the mod's angles and turns only.
- A perfect's guard is held through the hit: the mod's predicted meeting plus 150 ms (150 to
  700 ms), then let go for the counter.
- A perfect the mod judged is noted for that attacker's weapon (NoteGuard, 1.5 s). A mid hook at
  `+0x86F2DA` (the window test, `cmp ebx, [rbp-0x11]; jl`; ebx the guard's start) puts the
  guard's start inside [win[1], win[4]] for that weapon, once: the game's own PerfectReversed, its
  slow motion and counter window, whenever the game's guard is up as it grades.
- Probes, one line per weapon, step and second (at most 300): `parry grade: the attack of weapon
  <w> on Jin: graded` (`+0x86F0F0`), `his guard is up and the attack blockable` (`+0x86F21A`), `a
  block only: he may not parry (no Reversal permission)` (`+0x86F27B`), `a block only: no parry
  window` (`+0x86F2D1`), `the window test (step 3): his guard started X s before the strike (parry
  from, perfect from, now) ...` (`+0x86F2DA`). They show where a parry stops.
- Not done: the mod's own meeting ("the rest of it is the mod's") drops the hit before the game
  sees it, so it cannot become the game's perfect yet; the probes will show whether the game
  grades those attacks at all.

## Live 2026-12-10 20:15: still no perfect parries; the root cause, Jin's missing technique

The owner: "Why am I not getting perfect parries right now?" The mod judged perfects, and every
window-test line of the day said `perfect from -1.000` (win[1] = -14400), with and without the
mod's judgment (20:07:15, none judged, the same).

**Root cause** [static, from the exe; the log agrees]: `+0xB119E0` writes -14400 into win[1] in one
place only, `+0xB11DF0..+0xB11E01`: when the defender is none, or `+0x8E87A0(person, 0x2A)` says no.
For the player that is a byte of his permission list (`person +0x4260 + 0x28 + id`,
`+0xA6A790`), 0x2A PerfectReversal: the Perfect Parry technique. 0x2A is read nowhere else in the
exe (every `+0x8E87A0` call scanned), so it gates the perfect-parry window alone. Jin's 0x29
Reversal is held (the grade passed `+0x86F27B` every time). Also no `dodge: perfect/not perfect`
line in any log of the day: win[3] was -14400 too, so 0x2B PerfectDodge is missing as well. So on
this save Jin has not learned Perfect Parry (nor Perfect Dodge); the game's own window test
(`+0x86F2E7`, win[1] -14400) goes straight to the plain parry and can never give PerfectReversed.
The old fix put the guard's start into [win[1], win[4]] and did nothing with no win[1] ("already
inside (or no perfect window)").

Two more, seen in the same lines:
- The guard is held for 20 to 34 s (its start that long before the strike), far before win[0]:
  a plain block. The forced start covers it (put at win[1]).
- The old judgment was taken by the first grade of the attack; the game grades one attack several
  times (at its move start, its state changes, the hit), so the later grades were the game's own.
- "No LB in time, so the mod meets it": the hit was dropped, the game never graded it.

**Fix** (ParryWindow.h ForceGrade/Intents, DodgeWindowGame.cpp, BlockHit.cpp):
- For an attack the mod judged perfect only, with no win[1] of the game's: one granted in the
  grade's frame (`rbp-0xD`), max(win[0], win[4] - 0.05 s), and the guard's start put in it. The
  game's own LB grades are untouched (no perfect without the technique, as before).
- The judgment stands for every grade of that strike (bound to its win[4], within 0.25 s, until
  0.25 s after it), not a later strike.
- `+0xB119E0` said no (no strike time) for a judged attack: esi 1 at `+0x86F2D1`, the perfect
  branch's own value.
- A perfect met by the mod while the game's guard is up (the asked guard held, or LB down) goes to
  the game instead, so the game grades it.
- Log, once per judged attack: `parry: perfect (mod) -> the game's perfect: yes (...)` or `no
  (why)`, and once (and on a change) `parry: Jin's techniques: Perfect Parry (permission 0x2A
  PerfectReversal) NOT learned, Perfect Dodge (0x2B) NOT learned: ...`.

**Live check**: the techniques line (it confirms the cause); after each perfect the mod judges, a
`-> the game's perfect: yes` line and the game's slow motion / stagger. `dodge_window` cannot help
perfect dodges while 0x2B is missing (learning Perfect Dodge in the game's technique menu would).

## Live 2026-12-10 20:39: the grant never ran; the game grades before the strike

The log (`tsushimavr.log`, 20:38:07 run): every `parry: perfect (mod) -> the game's perfect` said
no. Read against the `move:` lines and the probes:

- **When the game grades** [log]: `+0x86F0F0` runs while the attack winds up (at `starts move`,
  then on through states 0 and 1; the probes print the first of each second, so it looks like
  one a second) and about 10 ms after the mod's guard is asked (20:15 run), never at the hit
  (state 4/5). Its outcome is fixed before the strike; a hit request handed to the game later
  only plays it out.
- **20:39:28.073**: LB for a perfect 176 ms before the predicted meeting, held 326 ms; the hit
  window opened 669 ms after LB. Every grade found the guard down ("graded with his guard down").
- **20:39:33.777, :36.653, :36.663, :44.794**: judged against enemies that were not attacking
  (no `starts move`, or one called off): nothing to grade ("never graded").
- **20:39:37.720, :40.450, :42.203, :45.320**: judged inside the attack's hit window (state 5
  already): after its last grade.
- **20:39:40.227**: a soft parry's guard 812 ms before the strike, let go; at the strike the
  mod met it as a perfect, no guard of the game's up.
- **20:39:45.330, :45.943**: the guard up at the hit but never at a grade; handed to the game,
  the hit landed (Jin died at :46.249).

**Fix** (ParryWindow.h, DodgeWindowGame.cpp, BlockHit.cpp):
- A perfect's guard is held until its strike: while the game grades that attack on Jin and its
  window has not opened, the hold is kept 80 ms ahead (at most 1 s after the press), then 150 ms
  past the window's opening, then let go (`PerfectGuardMoreMs`, `HoldPerfect`). The judgment's
  thresholds and leads are unchanged.
- A parry whose guard was let go before its window opened may be pressed again for a perfect only,
  at least 0.3 s after the first press (`MayPressAgainForPerfect`). Blocks and soft parries as
  before.
- The hit of a perfect goes to the game only when a grade of it saw Jin's guard up and the attack
  blockable (`GuardSeen`); otherwise the mod meets it (the game's outcome would hit him):
  `parry: ... the game's grades never saw that guard (...): the mod meets it`.
- A new probe at `+0x86F1F8` (`4D 8B C7 48 8B D3 49 8B CD`, reached with Jin's guard tag on, before
  the unblockable test) tells an unblockable attack (guard up, never blockable) from a guard down.
- A judgment again for the same attack keeps the grades so far (`NoteAgain`).
- The answer's reasons: the mod met it (no guard of the game's at the strike); judged inside the
  hit window (too late); its hit came but no grade; no attack came (not attacking, or a miss);
  every grade found the guard down; the attack is unblockable; guarded, but another strike.

**Live check**: after a perfect against a real attack, `parry grade: ... the window test (step 3)
... a perfect window granted` then `parry: perfect (mod) -> the game's perfect: yes`, the game's
slow motion and stagger. "No" lines should be mostly "no attack came" (swings at idle enemies) or
"too late" (judged inside the window). Untested live.

## The mod's own counter when the game refuses the perfect (parry_counter, 2026-12-11)

The owner: "I got a perfect parry, but it didn't kick off the actual attack." Live log 11:19:48 to
11:19:54: perfect parries the mod judged against poles and red (unblockable) attacks were refused
by the game's grades (`the game's perfect: no (the attack is unblockable ...: a dodge only)`, `...
(no attack of that enemy came at Jin then ...: nothing to grade)`). With no perfect of the game's
there is no slow motion, so no counter window, and no swing becomes the game's counter. When the
game does honour it (11:19:45.844 `the game's perfect: yes`), its counter plays: the slow motion
opens and the first swing that meets him presses X (11:19:47.358 `X for the game's counter`,
landed 266 ms later). Nothing in the mod suppresses it; swings that miss him do not ask it.

`parry_counter own` (dodge_counter.txt, the default; `game` or `off`: the game's counter alone):
the mod's perfect parry with the katana arms the mod's own counter window (ParryCounter.h,
DefenseEvents.h ModWindow, as the tanto's own). The game's own perfect (its slow motion)
supersedes it, and while the game's grade of a judged attack is forced toward its perfect the
window waits. Else from 400 to 1900 ms after the parry the first swing of `speed` cm/s (600) or
more, not the parry's own swing, strikes the attacker within `parry_counter_reach` cm (350; else
the nearest enemy within reach and 70 degrees of the view): the Iai Flash's own cut,
`parry_counter_damage` (2) times the katana's hit through his guard, with his own hit reaction.
Log lines start `parry counter:`.

### The dash-kill (2026-12-11, after the headset test)

The owner: "The parry felt good, but the attack didn't want to connect ... It should just always
hit the enemy ... like how we handled Mushin ... dash towards the enemy and just automatically
kill him ... the dismemberment angles and the decapitation angles ... the same thing for perfect
dodges." Log 13:10:51 to 13:11:00: the game's counter needed swing 894 to meet him and landed
704 ms after it; the own cut did 50 into 56 health.

Now the counter window is the game's slow motion after a perfect parry or dodge, or 150 to 1500 ms
after the mod's perfect parry with the katana (honoured or not). The first swing of
`counter_speed` (400 cm/s) in any direction, not the parry's own, dashes Jin (Mushin's own dash:
pulled in real time, no game move) to the attacker within `parry_counter_reach` (500 cm), else
the nearest in reach and 70 degrees of the view, and the mod's hit as he arrives kills him
through his guard (the Iai own cut if no ray reaches him, so it always connects). Elites and
bosses take `parry_counter_damage` (4) times the katana's hit instead: heavy damage, no guard
break. The game's window is spent at once, so its X counter never doubles it. The swing's height
and side on Jin's body are put on his, and its blade and motion go to dismember.txt as a
full-power cut: `across` and `head_across` decide a limb or the head as for any cut.
`parry_counter game` and `dodge_dash game`: the game's counter and dive alone, as before. The
tanto keeps the tanto impale.

## The slow motion back, and the player's own counter (perfect_slow, 2026-12-17)

> 🧪 Built, not tried in the headset yet.

The owner (bout 370): "We need to bring the games perfect parry and perfect dodge back where it does
slow down and allows you to attack", and "Make the magnetic attacking need a higher threshold, when I
parry with sparks, it triggers a magnetic attack and kills the enemies too easily."

**What bouts 368 to 370 show** [log]:
- 23 perfect parries in sparks, 0 slow motions. Nearly all of them the mod met itself: the game grades
  an attack while it winds up, and a blade is known to meet it perfectly only at the strike, so no
  earlier guard can give the game's own every time. The one the game did call perfect (08:46:03.452)
  had its guard let go 0.86 s before the strike, and gave no slow motion either.
- The game's own perfect dodge is 0.10 from its first image, for about 1 s (08:39:34.870). Every other
  "counter window" of the day was a kill's shallow slowdown (0.50 to 0.85, a third of a second) that
  came just after B or LB (10:12:01, 10:12:02, 08:47:27): no perfect, yet it armed the dash.
- Dodges: of 103 presses of B in bouts 369 and 370 the game graded 9 against a strike: 0.029, 0.078,
  0.169, 0.205, 0.242, 0.342, 0.380, 0.438 and 0.649 s before it. The window was 0.075 s (0.050 x1.5):
  one perfect. Most of the rest were steps with no strike near, or too early even for a plain dodge.

**Now** (`src/game/PerfectSlow.h`, tested in `parry_counter_selftest`):
- Every perfect parry in a shower of sparks, whatever made it (katana, tanto, a taken weapon, a shield,
  a forearm), slows the world: the game's own if it comes, else the mod's at the same 0.1 for 1 s, back
  over 0.45 s. At once when the mod met the hit; when the game's guard took it, 350 ms after LB at the
  latest. The same for a dodge the game graded perfect. Not in Mushin, Kage-Kubi's slowdown or a
  challenge's slow beat (they have the world's time already).
- It is the focus slot of the game's clock (`clockslot::WantPerfect`), which takes the LEAST of its
  slots: two at once never multiply. You keep your real speed in it, as in Mushin's focus, in the
  game's own too. The sound is the game's slow-motion mix (`gamesound::SlowMix`). The game's screen
  effect is not there: its object was not found to ask for.
- The attacker reels (the game's Stumble, else a blocked-tag stagger; a shield's parry its own recoil).
- The counter is the player's own blade: from 300 ms after the sparks, the first clean hit of a new
  swing kills a normal enemy and does `parry_counter_damage` times the weapon's hit to an elite or a boss
  (damage.txt's `special` cap), through his guard; the cut's angle still decides a limb or the head. A
  full fist's punch and a shield bash count. Never the game's X in it.
- The dash-kill after a parry and after a dodge, only by a fresh swing: the blade under 300 cm/s after the
  perfect, then 900 or more from 300 ms after it, not away from him, at an enemy more than 1.7 m away.
- **The kill is a finisher** (`counter_finisher game`, bout 372: "the perfect counters and dodges should turn
  into animations/finishers. Then we can tune them to be harder after"): the slow motion ends as he arrives (or
  as the blade lands by itself) and the game's finisher plays in real time, the tanto's its assassination, with
  the mod's killing hit behind it. A swing that takes a head or a limb off stays the player's own kill; an elite
  or a boss takes the heavy hit. `counter_finisher own`: never the game's. Harder: `counter_speed`, `counter_wait`.
- One of the game's own kills, never one of the last two (KatanaFinish.h, docs/KATANA-FINISHERS.md): about forty
  for the katana, the leader's beheading among them; for the tanto the hidden tanto's, the stomach stab among them.
  The plunge only when nothing else is taken. Nobody's strike breaks a counter's kill or hurts in it (`lock break: ...
  in a perfect counter's kill`). The view blinks twice: out and back (`move_follow_mid` in head_view.txt), and in
  between the eye stands still behind the middle of the two, along the player's own gaze (MoveFollow.h StillEye).
- A brute counts as an elite here (bout 375: "it shouldn't carve out easy kills for brutes"): `parry_counter_damage`
  times the weapon's hit, and the finisher only when that kills. The Iai Flash's dash never takes the finisher. A wind-up is waited out (200 ms), not judged: bout 373 threw 15 counters of 16
  away as "the swing goes away from him". The attacker staggers now, no longer the Stumble onto his hands and knees.
- Until bout 372 a perfect dodge's window never stood open: the game's slow motion was taken for the mod's own
  every second image (`UpdateSlowMotion` read the clock after the mod's share was out of it).
- **The tanto** (`tanto_counter own`, bout 371: three perfect parries with it, no counter landed: he reels
  2 m away and its blade is 35 cm): the dash-kill after a perfect parry AND a perfect dodge, at any distance
  within 5 m, by a fresh swing of `tanto_speed` 450 cm/s (the blade under 300 first). It kills a normal enemy
  through his guard, and the swing's own height and angle take the limb or the head. `tanto_counter game`:
  the blade alone after a parry, the dive after a dodge, as before.
- The perfect-dodge window is at least `dodge_least` 0.25 s.

**Words** in dodge_counter.txt, live: `perfect_slow own|game`, `slow_depth 0.1`, `slow_time 1`,
`slow_return 0.45`, `dodge_least 0.25`, `parry_counter own|game`, `dodge_dash own|game`,
`counter_speed 900`, `counter_rest 300`, `counter_wait 300`, `counter_finisher game|own`, `parry_counter_damage 4`, `tanto_counter own|game`,
`tanto_speed 450`.

**Log**: `perfect slow: #N judged`, then `OPENED by the mod (why)` or `GRANTED by the game`, `the attacker
... REELS`, `perfect counter: #N ... a kill`, `ENDED after ... the counter: landed`.
