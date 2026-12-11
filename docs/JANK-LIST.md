# The jank list (2026-12-03 to 2026-12-06, bouts 94 to 217)

> **Status (2026-12-10):** Historical record of bouts 94 to 217 (2026-12-03 to 12-06). Many items are fixed since; see CHANGELOG.md.

The README says: "Their guard is not all the way wired yet, so you will run into animation
locks, and crashes on animations I haven't found yet." This is everything in the bout logs
that matches: each L3 mark, each time the game held Jin's body over about 1 s, and each
crash. Ranked by how much it hurts a player, grouped by cause.

Sources: `build\clips\bout94_log.txt` to `bout123_log.txt` (copies; bouts 94 and 101 have
no log). Bouts 109 to 123 were gadget and bow tests: no game move, pair or crash in them.
Where a cause needs more cases, bouts 59 to 93 were read too. Scripts that pull these numbers
out of the logs are easy to rerun: grep `finisher: START|END`, `body: owner`, `move: JIN`,
`miss mark`, `CRASH`.

## Open and fixed after 2026-12-06 (bouts 200 to 217)

**Fixed** marks a fix that is built; "tested" says whether the headset has seen it since.

### Fixed

| Jank | Bout | Fix | Tested |
|---|---|---|---|
| The sword put itself away (L3's koiguchi was a draw, a hand on the raised hilt took the sticky bomb, the put-away escape in a fight) | 208 | Below, "Bout 208": causes A, B and D | Not yet |
| One left press took the bow and the scabbard; letting go of the bow dropped the scabbard with the sword | 208 | Cause C (`GripClaim`) | Not yet |
| Mushin locked mid-game by a fight taken for the intro battle (7 kicks refused) | 208 | The new-game lock is off (ef43a12) | Yes, Mushin kicked in bouts 209 to 213 |
| Sheathing did not end a toggled Mushin (the owner wanted it to) | 210 | Sheathing ends it again (8208f9c) | Not yet |
| Mushin's strikes held Jin 2 to 2.4 s, the chain re-armed on a fixed 1.5 s, the sound popped mid-strike, a dash to a dead enemy | 210, 212 | The dive build (4383b49): the strike ends with Jin's move, the next target is alive | Partly: the game refused the dive, the strike is X |
| Jin too fast in Mushin (17 to 22 m/s), then too slow ("speed completely gone") | 211, 213 | Each step judged dilated or slowed (d9fa9c0) | Not yet |
| Momentum built while turning; too little ground at full momentum | 212 | Turns bleed it, only straight running builds it; it stretches the steps too | Not yet |
| The strike dash looked like a leap | 213 | It follows the ground 5 cm over it (`dash lift`) | Not yet |
| Kage-Kubi: the tanto "smacked into holster", the enemy not killed, no smoke, Resolve spent with infinite Resolve on | 213 | The cut is a stab, the killing hit repeated until he dies, nothing spent with `infinite_resolve.txt` | Not yet |
| The game's moves took the animation back too fast | 215 | Handed back over 1.3 s (it was 0.9), a strike takes Jin in 0.1 s | Not yet |
| The HUD's red cards when Jin is hit, the bow's banners cut, no low-health or revive prompt in a fight | 202 | docs/FLOATING-UI.md "Jin hit, the bow's names, the prompt line" | Not yet |
| Downed at no health taken for dead (the sword dropped); swings while downed | 202, 207 | The game's life state decides; downed, the game has his body | Not yet |
| The sword stayed in Jin's hand when he died | 203 | It flies out of his hand | Not yet |
| Gadgets shown with none left (the count check compared bytes the mod's own hook had changed) | 202 | The path from the game's own count getter | Yes (PR #49) |
| The splash movie before the title (24 s) | - | Skipped in the boot | Yes (PR #49) |
| Load Game to Quit Game took two pushes (Options in between); back from Options went to Quit Game | 195, 198 | Title menu pass 5 | Yes (PR #49) |
| Enemies never counted real hits toward guarding | 156 to 183 | The first fix (inert in bout 206), then the second: the tag, the context-0 raise, the react-mode fallback | Not yet (the second) |

### Open

- **Mushin's dive strike is refused by the game.** The ask goes, nothing starts, and the strike
  falls back to X after 300 ms. Why is open (docs/MUSHIN.md "The dive strike").
- **The game's X can go to another enemy** than the one the swing hit (item 2 below).
- **Enemies' paired blocks and evades** play for few classes (items 4 and 5 below).
- **The guiding wind's "PIN" and the objective marker** are only in the eyes out of a fight; the
  game's fight flag stayed up through all of bout 202 once the bow was drawn.
- **Mushin's breath and the leaves' ring** do nothing yet: no effect ID is known for either.
- **Mushin's other layers** (leaves, particles, enemies, projectiles, clouds, scripted weather)
  are not separable yet (docs/MUSHIN.md "Layers").
- **Kage-Kubi's head cut** waits for the head's fragment row (logged at each kill); an aware
  enemy's assassination needs Vanish, which the mod cannot set yet.
- From bout 208: a left press 29 cm from the bow's spot took the bow (its 45 cm reach may be wide
  in front of the chest); the hilt's palm way is always "palm down"; a sticky bomb let go under
  1.2 m/s is put back.
- **Jin's head is missing from his shadow** (research: docs/HEAD-MASK-HELMET-RESEARCH.md on
  `research/head-mask-helmet`).

## Bout 208 (2026-12-06): the sword put itself away, weapons gone (fix/sword-sheathe-jank)

The owner, after bout 208: "check all the jank it was pretty bad this time around: bunch of
auto sheathes and weapons disappearing." The log (`build\clips\bout208_log.txt`, the same as
the game folder's) and the recording (`bout208_part1.mp4`, starting 01:53:42.2: video seconds
are the log's time less that), frame by frame at each event. Every sheathe, put-away, drop
and vanish of the katana, the bow, the scabbard and the gadgets:

| # | Log time (video s) | What happened | Whose | Cause |
|---|---|---|---|---|
| 1 | 01:53:47.0 (4.8) | L3: Mushin begins; the hilt pops up 8 cm, and `DRAWING` then `SLIDING ... out=8 game=1`: the game was asked to draw, its put-away timer held off | the kick the player's; the game's draw the mod's | A |
| 2 | 01:53:51.3 (9.1) | Drawn by hand (`HELD`), five draw-cuts in the focus | player | - |
| 3 | 01:53:56.2-56.96 (14.0-14.8) | `SLIDING (in)` along the held scabbard with both grips, let go at the bottom: `SHEATHED`; Mushin ends "the sword was sheathed" | player (a full put-away, slow, 0.8 s) | - |
| 4 | 01:53:59.3 to 01:54:01.55 (17.1-19.4) | L3 (Mushin again, and off again at 00.4): hilt up, game drawn, no right hand for 1.7 s. RG at the chest (the sticky bomb 8 cm off a second before) took the raised hilt, the hand went on toward the scabbard, which pushed it back in, and let go: `SHEATHED`, the game's sword left drawn | mod | A |
| 5 | 01:54:26.0 to 01:54:28.46 (43.8-46.3) | One LG press, 32 cm from the bow and 17 from the scabbard: `bow: LG took the bow`, and 17 ms later `the left hand TAKES the scabbard`. The game put the sword away for the bow (`STORED`, "the put-away timer is the game's again", right for the bow). LG let go: the bow put away and `drop: the scabbard FELL ... with the sword`, 45 cm off the hip (the video at 45.9 s: the sheathed katana flies off toward the enemies); the next LG force-pulled it back from 173 cm | mod | C |
| 6 | 01:54:30.4 to 01:54:39.80 (48.2-57.6) | L3 (Mushin refused: locked): hilt up, game drawn for 9 s. RG "23 cm from the sticky bomb ... the sword goes first" took the hilt, pushed 23 cm in, let go: `SHEATHED` | mod | A |
| 7 | 01:54:40.8 to 01:54:44.01 (58.6-61.8) | The same: L3 refused, hilt up and drawn, RG (bomb 23 cm) pushed it in: `SHEATHED` | mod | A |
| 8 | 01:54:45.30 (63.1) | LG 29 cm from the bow's spot, the scabbard out of its reach (32 cm down it): the bow; the game put the sword away for it; let go 1.5 s later | ambiguous (the bow's rule as made) | not changed |
| 9 | 01:54:47.7 to 01:54:52.82 (65.5-70.6) | The same as 6: L3 refused, RG (bomb 15 cm) on the raised hilt, pushed in: `SHEATHED` | mod | A |
| 10 | 01:54:53.46 to 01:55:00.59 (71.3-78.4) | L3 refused, hilt up and drawn for 7 s while two enemies attacked. Four RG presses on the raised hilt (55.40, 56.20, 57.37, 58.22; the video shows the hand closing on the white hilt) each took the sticky bomb instead, let go at 0.3 to 1.1 m/s: "put back", the bomb gone from the hand. The fifth, at 59.75, drew it | mod | A, B |
| 11 | 01:55:06.99 (84.8) | `ESCAPE: the hilt held at the scabbard for 1000 ms`: in a fight (4 enemies, the nearest 2.5 m, real hits at 02.4 and 04.3), the scabbard in the left hand and the sword held low beside its mouth: put away. The video: two enemies coming, the katana back in the scabbard | mod | D |
| 12 | 01:55:10.19 | START: the bout ends | player | - |

The game's put-away timer went back to the game only on the two bow takes (5 and 8), as it
should; it was held off on every L3 (cause A). Nothing was hidden by the quiver, the gadgets'
depth or the downed code: no `downed`, the quiver's moves and the gadget meshes are as usual.

Earlier bouts: the put-away escape fired mid-fight in bouts 174 and 183 too (enemies 2 to 6 m
off, the sword drawn again 2.8 and 4.3 s later; the game's fight flag was off in both, the
enemy-near test on), and only in bout 170 out of a fight. The L3-starts-a-draw pattern is in
bouts 206 and 207 once each, from when Mushin's kick began to be refused.

### The causes, and one fix each

- **A. The thumb's koiguchi was a draw.** The left stick click (and Mushin's kick, which pushes
  it, whether Mushin starts or is refused) raised the hilt AND started the draw: the game drew
  its sword, the mod showed it 8 cm up in `SLIDING` with the put-away timer held off, for as
  long as the left grip held the scabbard. Any right press near the chest then took the raised
  hilt (it is 8 cm nearer the chest), and the hand's way to the bomb pushed it back in (the
  push-down); letting go left it `SHEATHED` with the game's sword drawn.
  **Fix** (`NativeDraw.h` Step, `starts`): the koiguchi asks the game for nothing; it is the
  standoff's koiguchi everywhere (put away, or shown so, with the hilt up). Only the right
  hand's own pull past it starts the draw (`kStartHeld` past the lift); a hand resting on it
  hardly moves it (`Loose` from the koiguchi); a push back down and a let go leave the game's
  sword as it was. The draw escape (both hands, 1 s) now also waits for a still blade
  (`BladeStill`, within `kPushFree`), so a push-down is not taken for being stuck.
  Tests: `native_draw_selftest` `TestKoiguchi` (no press and the timer left alone, pushed in
  and let go never drawn, 2 cm past it no draw and 5 cm a draw without a jump, the shorter pull
  after it, shown sheathed stays so) and the updated thumb, push-down, click and standoff tests.
- **B. The grab choice did not count a sliding hilt.** `DriveTanto`'s `katanaFree` was true
  only for a sword put away (or shown so): with the hilt sliding (cause A's koiguchi, or a draw
  let go of) the palm's choice had no katana, so the sticky bomb within its 12 cm won every
  press on the hilt, and `torsogadgets` was told the gadget goes first.
  **Fix** (`NativeDraw.h` `HiltFree`, used by the grab choice and the quiver's `hiltFirst`):
  the hilt can be taken whenever the sword is in the scabbard and not in the right hand
  (put away, shown so, being drawn or sliding out). Test: `TestHiltFree` (the states, and bout
  208's 15 cm hilt against the 12 cm bomb: the katana now, the bomb by the old rule).
- **C. One left press took the bow and the scabbard.** The bow decides on the controllers'
  thread with the reaches of the last pose image; the scabbard on the pose thread a moment
  later. Both took the press.
  **Fix** (`NativeDraw.h` `GripClaim`, `CameraProbe.cpp` DriveDraw): the left grip is never the
  scabbard's while the bow holds it, at any time in the press (the gadgets' and the tanto's
  claim still counts as the press starts, as before). Test: `TestGripClaim` (the claims, and
  the scabbard taken first, then the bow's claim: it stays on the hip and nothing falls).
- **D. The put-away escape fired in fights.** It is for the stuck case of bout 163 (eight
  refused put-aways, no enemy). Holding the sword low beside a held scabbard's mouth is also a
  fighting stance.
  **Fix** (`NativeDraw.h` `HiltAtMouth`, `RoomMove.cpp` `InFight`): no escape in a fight: the
  game's fight flag, or an enemy who attacked or was hit within 8 s and 15 m (the combat pace's
  own test; the flag alone missed bouts 174 and 183). In a fight the mouth still takes the
  blade (`Enters`) and the pad's gesture still works. Test: `TestSheatheEscape` (never in a
  fight, again a second after it, the mouth still takes it in a fight).

### Left

- **Mushin locked mid-game** (fixed since: the new-game lock is off, ef43a12). At 01:54:11 `horde: fight 1 is a big battle (4 allies near Jin)`
  locked Mushin as if this were the new game's intro battle (`CameraProbe.cpp`
  `enemies::HordeBigBattle`), and every kick after was refused (7 times). Its own fix: the lock
  should need the intro itself, not any fight with four allies.
- Event 8: a left press 29 cm from the bow's spot took the bow with the scabbard 32 cm away;
  the bow's 45 cm reach may be wide for a hand in front of the chest.
- The hilt's palm way in the grab choice is always "palm down", also with the scabbard held
  across the body.
- A sticky bomb let go under 1.2 m/s is put back (four of bout 208's were presses meant for
  the hilt, which cause B gives back to it).

## What was fixed in this branch (feat/jank-locks)

| # | Cause | Fix | Test |
|---|-------|-----|------|
| 1 | A game move that misses holds Jin 1.6 to 2.3 s | Handed back 150 ms after Jin's own move ends | `native_climb_selftest`, 12 new checks |
| 6 | Miss-mark verdict printed `18446744073709552.00 s before L3` | Signed seconds | `debug_tools_selftest`, 2 new checks |
| 7 | The crash guard's line blamed "an enemy's" move for Jin's own dodge | Says whose it is | log only (check_formats) |

## Ranked list

### 1. A game move that does not land holds Jin's body 1.6 to 2.3 s (lock) - FIXED

The mod hands a killing swing (or a swing in the game's slow motion) to the game's own move:
it presses X, and the game has Jin's body until the move lands and plays out, or until it
has clearly missed (`GameMove.h`). A miss was only called after `kStartedLandMs` (1.6 s) once
X had started his action, so a miss held his body for 1.60 to 2.29 s with nothing happening.

Evidence, bouts 94 to 123 (all five holds over 1 s were game moves; every pair was under 0.9 s):

| Bout, time | Move | Swing's enemy | Where the game's move went | Result | Jin's own move ended | Body back |
|---|---|---|---|---|---|---|
| 95, 14:26:44.84 | finisher, key 74BF08798839B183 | DualSword DDB000 (0.33 hp) | SpikeShieldman DF9000 | did not land | +1.16 s | +1.78 s |
| 95, 14:26:49.07 | finisher, key 74BF08798839B184 | SpikeShieldman DF9000 (5.83 hp) | the same (his shield took it) | did not land; the DualSword killed Jin at +0.96 s, inside the hold | +0.91 s | +1.78 s |
| 108, 19:04:57.84 | dash strike, key 9D0BD26E2ABECFEF | Halberdman 1DB000 | HeavyAxeman 1EA000 (took 187 to 61 hp, uncounted) | did not land; the katana was sheathed (cause 3); L3 mark 3 at 19:05:01 | +0.86 s | +1.62 s |
| 108, 19:06:28.23 | counter | Halberdman 414000 | the same | landed 219 ms | - | +1.27 s (normal) |
| 108, 19:06:33.81 | finisher | EliteSwordman 43C000 | the same | landed 266 ms | - | +1.76 s (normal) |

Over bouts 59 to 108: 17 finishers, counters and dash strikes did not land (43 landed). In
the 15 misses whose move trace was on, Jin's own melee move (his melee component +0x500,
the `move: JIN ... state` lines) had ended 0.22 to 1.47 s after X, 0.3 to 1.5 s before the
body came back. In every landing the hit came 0.22 to 0.47 s after X, while his move still
ran (where traced, it ended 1.24 s or more after X).

The fix (`GameMove.h` kMoveOverMs, `RealHit.cpp`): once X has started his action and a move
of his has been seen starting since X, its end (state -1 for 150 ms, never before 400 ms
after X) is the miss, and his body goes back then (log: `finisher: the game's ...: it did
not land: Jin's own move ended N ms after X`). Only the finisher, the counter and the dash
strike; the end-suffering (he walks to the enemy first), the execution and the standoff
strike keep the old timing. If no move of his is seen starting (only the one before X), the
old 1.6 s applies. Replayed on the logged timelines (times from the swing, as in the
table), the three misses above come back at +1.31, +1.06 and +1.01 s instead of +1.78, +1.78
and +1.62 s; the early ones of bouts 88 and 89 (his move over 0.22 s after the swing) about
0.4 s after X instead of 1.76 s after the swing.

### 2. The game's X goes to another enemy than the one the swing hit - OPEN

6 of the 17 misses (bouts 67, 68, 71, 81, 95, 108): `finisher: X aimed at A` but `move: JIN
... starts move key ... at enemy B`. The mod writes X's target (Jin's holder +0x530) back
39 to 50 times while it waits, and the game still picks B. The mod watches only A's health,
so it calls a miss although B took the hit (bout 108: the HeavyAxeman lost 126 hp, and it
counted for nothing), and the enemy the player cut (bout 95: a DualSword at 0.33 hp) lives.

Proposed fix: at the move's start, read whom Jin's move is aimed at (his holder +0x510, the
spec the `move: JIN ... at enemy` line reads) and, if it is not the swing's enemy, either
watch that enemy's health for the landing too, or cancel X (`input::ReleaseAttack`) at once
and make the player's own hit on A. The second keeps the swing's meaning; it needs the spec's
target read outside HitLog (SpecTarget). Not done blind: test it in a bout with two enemies
close together.

### 3. The katana sheathed itself after a game move (bout 108, L3 mark 3) - FIXED (f8141be)

The dash strike of cause 1 swept the blade to the scabbard mouth with the grip held: `draw:
SLIDING (in)` 190 ms into the strike, `draw: SHEATHED` the moment the move ended
(19:04:59.454), while the game still had the katana in his hand (`sword: 637 hand=1`). The
player had no blade (`0 blade images` at the L3 3.3 s later). Already on main: no sheathing
while the game has his body (`HeroInFinisher`, `NativeDraw.h` Enters). Cause 1 shortens the
window as well.

### 4. Enemies' guards: the paired block plays for few of them - OPEN (the README's "not all the way wired")

- A blade meeting an open guard: `deflect: ... his paired deflect STARTED` 3 times
  (HeavyShieldman 2, SpikeShieldman 1), `the game planned no pair for him` 11 times
  (SpikeShieldman 4, DualSword 2, Halberdman 3, HeavyShieldman 2). The plan of Jin's ability
  was refused with 0 rows (`fake attack: pair: plan of ... refused, 0 rows`, 33 lines). Those
  enemies take the contact with no block animation.
- `guard: swing N ... not blocked by his guard window: it is closed` 27 times.
- Pairs that did play held Jin 0.27 to 0.89 s (14 holds, bouts 96 and 106): the 0.8 s limit,
  the break-out and the cooldown work (`combat: body: ... (limit, ended by us)`). Five times
  the player broke out of the game's own block (`broken out, the game's own: left to end
  itself`): his arms came back while the game's block animation went on.

Proposed: capture the deflect per enemy class as the HeavyShieldman's was (`guard: pair:
captured class N's reaction`), so the plan is not needed; for the game's own block, end it
on break-out as ours are (SetPairState -1), after a test that this does not crash.

- **Research next (the owner, 2026-12-05): enemies take too many hits before they decide to defend.** It sorta works now, but an enemy should start guarding after the first one or two real hits, as the game's own fights do against the pad. To find: how the game's AI decides to block (its guard decision, a "times hit" or threat counter, the defend chance per archetype and difficulty, the reaction rules in the node lists the dodge code already reads), and whether real hits feed that decision at all (a real hit may skip the event the AI counts). Then raise the defend rate against real swings without making guards unbreakable.
  - **Found and fixed on feat/enemy-defend (2026-12-05, untested in the headset):**
    [ENEMY-DEFEND.md](ENEMY-DEFEND.md). The game decides it per response of the enemy's melee
    node (`+0xA7DD30`): a hit counter and a chance per response to being hit, keyed to the
    hit's tags. Real hits reached it (event 0x24) with only the blade's tags, without the
    attack's tag the game's hit adds (`+0x871442`), so they did not count; bouts 156 to 183:
    23 of 35 enemies who took 2 or more real hits never guarded. Now each real hit carries the
    light or heavy attack's tag, and a response to being hit fires after at most 2 real hits
    (`enemy_defend.txt`, on by default; `off`, `game`, or 1 to 9).
  - **Inert in bout 206; the second fix (2026-12-06, untested in the headset):** the melee
    classes never heard a real hit, and the katana's opener rows hold no tag. Now the tag of the
    game's own hits is used, responses to Jin's attack ending on him (context 0) are raised too,
    and his class's react mode is the fallback ([ENEMY-DEFEND.md](ENEMY-DEFEND.md) "Bout 206").

### 5. Enemies never evade - OPEN

`dodge: X is asked to evade` 130 times, played 0: `his node had no reactions at all (its list
was empty)` 61, `0 rule(s) of type 0, 0 direction(s) tried` 67. Not a lock (they simply do
not evade). Needs the evade set found per enemy class (`EnemyDodge.cpp`).

### 6. Miss-mark verdicts with 18446744073709552 s - FIXED

Bout 95 mark 3 and bout 108 marks 2 and 7 said `18446744073709552.00 s before L3`: the nearest
image came 50 ms after L3 and the unsigned difference wrapped (`DebugFormat.h`). Now `-0.05 s`.

### 7. Crashes - none in bouts 94 to 123; the four before are guarded

| Bout | Where | What | Guard (on main) | Fired in bouts 94-123 |
|---|---|---|---|---|
| 80 (in 81's log), 86 | +0xB1E620 (+0xB1E130 before the port), reading 0x9C8 | a move update whose spec has no person; 86: Jin's B dodge, key 0000000006336454, aimed at nobody | `RealHit.cpp` OnSpecUpdate skips that update | in 6 bouts (95 to 108; 96 and 108 passed 500 skips), no crash |
| 84 | +0xB12044, reading 0x30 | a finisher cut short by an enemy's hit: an open ring entry whose +0x510 is null (key 74BF08798839B184) | `FakeAttack.cpp` skips that attack check | 80 lines, no crash |
| 90 | +0xB205B8, reading 0x9C8 | an enemy's plan reset Jin's move (B dodge, key 0000000006336454) while marked paired with no target person | `HitLog.cpp` GuardPairReset clears the stale mark | 0 (bouts 92, 93: once each) |

Notes:
- The skip line says `an enemy's move update skipped`, but in all six bouts it fired as Jin
  himself started an untargeted move: the B dodge (0000000006336454) or the X draw-strike
  from the air (F8956FE92F6CD9D3), `at other 0` (bout 98: 95611255EF4E58CC). His move still
  ran its phases (1, 4, 5, -1), so the skip froze nothing. The line now says whose it was
  (`guard: Jin's move update skipped`).
- `launch: the last start ... did NOT close normally` is on all 50 starts without a crash:
  the game is ended without DLL_PROCESS_DETACH (killed, or it terminates itself), so the line
  says nothing. Only `, crashed: ...` after it is a crash. Proposed: say "no crash recorded"
  when there was none, and keep "did NOT close normally" out of the launcher's report.

### 8. Other long holds that are the game's own (not locks)

- Jin paired with an enemy over 1 s: 13 times; 2.26 s ones are his deaths (bouts 95, 97, 98,
  `amounts -3.4e38`), 0.93 to 1.25 s are hit reactions, and bout 98 15:40:56 was a horse's
  kick (3.43 s, the player kept his arms). Normal game animations.
- Enemies in one move 3.2 to 4.8 s: HeavyShieldman 46E000, HeavyAxeman 1EA000, SpikeShieldman
  DF9000 (bouts 95 to 108): brutes' combos. Watch for one that does not end.

## The L3 marks (bouts 95 to 108; none in 109 to 123)

29 presses: 9 while riding (the reins press L3, not marks). The 20 marks:

| Verdict | Marks | Cause above |
|---|---|---|
| The game's dash strike, then no katana | 108 #3 | 1, 2, 3 |
| Right after a paired block held Jin 812 ms (limit) | 96 #4 (a hit was made) | 4 |
| Right after Jin was hit (his hit reaction) | 96 #6 (ray miss, 43 cm) | 8 |
| No swing images (no katana in hand) | 95 #1, 98 #3 (Jin dead), 107 #1 | - |
| Rays cast, no enemy known near | 96 #2, 97 #2, 98 #5, 106 #3 | first swings after a draw |
| The blade never came near (1.9 to 10.5 m) | 95 #3, 96 #3, 108 #2, #6, #7 | swings out of reach |
| Refused: only a flick | 96 #5, 106 #4 | Swing.h rules |
| Too slow for a cut (501 cm/s) | 106 #5 | Swing.h rules |
| Refused: Jin's own horse; no health | 108 #5, #8 | as meant |

Most marks were missed swings, as miss_mark.txt is meant for. Only bout 96 #4 and bout 108 #3
point at a lock, and both are causes above.

## What to test next bout

Record, then:
1. Kill swings (finishers) into a SpikeShieldman or HeavyShieldman with his shield up, and
   slow-motion counters or dash strikes with two enemies close together. Each game move that
   does not land should give the body back about 0.15 s after Jin's strike ends: look for
   `it did not land: Jin's own move ended N ms after X` and `finisher: END` within 1.3 s of
   `finisher: START`. Ask: did Jin ever freeze after a missed finisher? Did a landed finisher
   ever get cut short (it would say `did not land` while the enemy died)?
2. The same dash strike as bout 108: the katana must stay in the hand after it.
3. Note any game move that went to another enemy (`X aimed at A` then `at enemy B`): cause 2.
4. B dodges and X draws near enemies: no crash, `guard: ... skipped` lines are expected.
