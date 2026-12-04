# Standoffs in VR: status

2026-12-04, branch `feat/standoffs-3` (from `feat/alpha-next`, after bout 146). The plan is
[STANDOFF-PLAN.md](STANDOFF-PLAN.md). This page follows the owner's design of 2026-12-04,
reworked after the bout of 15:44 (bout 146):

> "Walk up, grip the scabbard, hit the standoff thing. Good. The blade should NOT kick up
> automatically. You have to kick it up with the left stick, and that slows down time. If you
> do it perfectly, right when the enemy starts to attack, that's the bonus: time slows down,
> and then you grip the blade and cut the enemy down. That way it's super satisfying."

What bout 146 showed: the start worked ("The beginning was perfect": the scabbard grip plus
the thumb rest, with `any`, sent D-pad up and the helper went to phase 2). Then the hilt came
up by itself (the start's koiguchi), Y was held through phases 3 and 4, and the helper went
back to -1 after 7.6 s with Y still held: no strike (`the wait ended with Y held 7609 ms
(phase -1): Y let go, no strike`). The kick below replaces that.

Everything after the start is built and tested offline only. What the feature reads from the
game is still the static reading, marked **[guess]** below. Each part says whether it is
**UNTESTED IN GAME** and whether it **NEEDS A PROBE BOUT** before it can be trusted.

## How it plays

1. **Start** (tested in bout 146). Walk up to enemies. Hold the scabbard with the left grip
   and rest the left thumb on the thumb rest (touch it, do not click anything). After 0.4 s,
   if enemies who allow a standoff are in front (or always, with `any`), the mod presses the
   game's D-pad up and the game starts its standoff. **The hilt stays seated**: the start no
   longer pushes it up. L3 never starts one.
2. **In VR.** The standoff's cameras stay in Jin's eyes in the headset.
3. **The wait.** Y is held for the player from the start of the wait (the game's standoff
   needs it held); the right hand need not be on the hilt. The controllers tick at each step
   of the standoff, and pulse hard when the enemy attacks.
4. **The kick.** With the left hand on the scabbard, click the left stick (L3) or push it up
   firmly: the thumb pushes the hilt up (the koiguchi). Its timing is everything:
   - **perfect**: within 600 ms (`kick window`) after the enemy's attack began (the hard
     pulse). The game's time slows to x0.2 (`slow`), Y stays held, and the player grips the
     hilt and draws-and-cuts for real (fast, up to 3 s real: `cut wait`). The draw-cut lets Y
     go: the game strikes, its window still open thanks to the slow motion, and the kill plays
     slowed. Time comes back when the strike is over (at most 1.5 s after the cut);
   - **early** (no attack yet), **feint** (an attack was seen, but nobody is in Jin's ring
     now) or **late** (past the window): Y goes up at once, and the game judges it, a loss as
     in the flat game;
   - **no kick**: Y stays held, and the game resolves the standoff as it does. A draw-cut
     without a kick still lets Y go (the old way, judged by the game, no slow motion).
5. **The chain**, only after a perfect kick's kill. The next enemies of the game's chain come
   one at a time (if Jin has the chain skill). Each is cut by a real swing of the right hand:
   fast, and a cut (any direction), not a thrust. Each swing taps Y for the game, which plays
   its own chained kill, and the game has Jin's body for it as for a finisher. Up to 3.

## The dash chain (after bout 153, branch `feat/standoff-chain`, UNTESTED IN GAME)

The owner after the live standoff of bout 153: "It's glitchy and janky, but it's there and it
feels really good." "Keeping the camera forward worked ... But then the enemies sort of
teleported in front of me" (the game's chain, one enemy stepping up at a time). "Make all of them
come at the same time ... Make it so we cut through all of them, like the Legends samurai
ultimate ... a hard swing and you swan-dive, a really cool dash strike that ... kills enemies
like butter." "Give it a chance to dismember."

`StandoffDash.h` (pure, tested), `Standoff.cpp` `Drive` (the life, the pick, the roll),
`RealHit.cpp` `ChainDashStep` (the pull and the hit), `RoomMove.cpp` `SetDash` (the pull).

- **The game's one-by-one chain is no longer asked for.** It needs Y taps; the dash chain sends
  none. Whether the game still steps its next enemy up by itself is for the bout (then the dash
  goes to him like any other). `gamechain` in `standoffs.txt` brings the old Y-tap chain back.
- **Armed** by the perfect kick's draw-cut (as before). It opens 400 ms later (`kDashGapMs`), and
  not while the game's first strike still has Jin's body.
- **A strike**: each hard swing of the right hand (`SwingWatch`, 500 cm/s, a cut, not a thrust)
  picks the NEXT nearest living enemy within 8 m and +-90 degrees of the head's heading, never
  one already struck (`PickNext`). Jin alone is pulled to him in real time, fast (`DashPull`:
  up to 22 m/s, 8 m in about 0.35 s), and the mod's own hit is made on arrival (160 cm) or at
  450 ms at the latest, from a ray from Jin's chest to his (`RayHitOn`, shared with Mushin's
  dash), at Mushin's damage (`damage` in mushin.txt, 6 times the weapon's), through his guard,
  raised to his health plus 1 when it is meant to kill: a basic enemy always dies. A strike is
  over after 650 ms; from 400 ms the next swing may already strike (a quick chain).
- **No X.** The game's attack plays 5 times slower in the slowed time (Mushin's dash waits 2 s
  real for it); the 0.4 to 0.7 s per strike the owner wants is only possible with the player's
  own swing as the swing and the mod's hit. The game never has Jin's body in the chain.
- **Never into a game's move**: if one is playing, the hit waits, and the strike misses at the
  end of its 650 ms (bout 23's crash).
- **Its life**: up to `chain N` (default 5) strikes; it closes 3 s after its last strike (or
  its opening) with no new one (a swing at nobody does not keep it open), after the last strike,
  on Jin's death, a menu or a cutscene, or at 20 s. **It outlives the game's standoff** (the
  phase going back to -1 does not end it), and **keeps the time slowed** (the focus slot at the
  standoff's `slow`) while it lives. Mushin cannot start while it lives.
- **The blade's own hits** in the chain do Mushin's damage, and start no game move (as in
  Mushin's focus).
- **The other enemies coming in at once: not done.** No way to make the game's standoff
  enemies advance is known. The dash goes to them instead, which is the point.

### Dismemberment (`dismember p`, default 0.35): a logged hook, not done

Each strike rolls a seeded xorshift32 (`DismemberRoll`, seeded from the clock when the chain
arms; the seed is logged). On a kill the log says `dismember: rolled 0.21 under 0.35 on X (chain
strike 2): would dismember, but the game's mechanism is unknown: nothing sent`, or `... a plain
kill`. Nothing is sent to the game.

**What the static search found (2026-12-04, on a copy of the exe):**

- **No field of a hit request asks for it** (confidence medium-high). No flag bit, kill type or
  damage threshold in the exe leads to a dismemberment. It is done only by three script natives,
  which the exe itself never calls (only their thunks reference them):
  - `SETUP_DISMEMBERMENT(slot, fragmentName)` -> `+0x6A1010(person, slot 0..2, u64 name)`: puts
    a fragment-data pointer in `person+0x4028+slot*8`, chosen by name from the 16-byte `{key,
    ptr}` rows at `[person+0x28]+0x398` (count `+0x3A0`);
  - `DISMEMBER(slot [, joint])` -> `+0x68F3D0(person, slot, u64 joint or -1)`: hides the
    piece's bones on the body, spawns the cut piece, and attaches it to a joint or (with -1)
    flings it off with random velocities. It reads no hit;
  - `DROP_DISMEMBER_FRAGMENT(slot)` -> `+0x68FC80(person, slot)`: drops pieces still attached
    (children of kind 0x24, `CDismemberFragment`).
  (Confidence high on what they do, from the disassembly; never run.)
- So the game's own trigger is a script reading a damage tag (`HAS_*_DAMAGE_TAG` natives over
  `+0x84E180`/`+0x84E1F0`). Its hash lives in the script data: **not found** (confidence none).
  The script-name hash is not FNV, xxh or CRC, so tag names cannot be hashed offline.

**Next (a probe bout, then build):**

1. Route A, the game's tag: log `+0x6A1010`, `+0x68F3D0`, `+0x68FC80` (rcx, edx, r8, return
   addresses, the person's fragment rows) and every tag hash queried at `+0x84E060`,
   `+0x84E180`, `+0x84E1F0`, `+0x84E320` while the flat game dismembers (late-game technique
   kills, a heavy kill on a staggered enemy). The hashes queried just before are the candidates
   for `tag <hex>` in mushin.txt (`+0x8594A0` adds it to the hit).
2. Route B, direct: after a chain kill, on the enemy, write or set up slot 0 from one of his
   fragment rows (`+0x6A1010(person, 0, row.key)`), then `+0x68F3D0(person, 0, -1)`: the limb
   falls. Byte-checked offsets, on the game's own thread, behind a switch. Only enemies whose
   data has rows can be cut. The roll already says when.

### The dash chain's log

`standoff chain: up to 5 dash strikes ...` (the settings), `standoff chain: ARMED by the perfect
kick's kill ... dismember roll seeded XXXXXXXX`, `standoff chain: OPEN ...`, `standoff chain:
STRIKE n of N on X, d m away: the dash (a swing ... at N cm/s ...)`, `pull: Jin dashes to X (the
standoff chain)`, `dismember: rolled ...`, `standoff chain: STRIKE n of N on X d m: hit on
arrival N ms after the swing, A damage (6.0 times the weapon's 25.0) into H health through his
guard: killed (0.00 left)`, `... MISSED after N ms (why)`, `standoff chain: a swing at N cm/s,
but no living enemy not yet struck within 8 m in front ...`, `standoff chain: the chain keeps
the time slowed` / `lets the time go`, `standoff chain: over after N strike(s): why`.

### The dash chain's headset test

`standoffs.txt` with `any` (and, to try the roll's log, `dismember 1`). Deploy, start the game
from the launcher, start the recording. Meet a group of 3 to 6 enemies.

1. Start the standoff, kick perfectly, draw-cut: `standoff chain: ARMED`, then `OPEN`. Is the
   time still slowed after the first kill (`the chain keeps the time slowed`)?
2. Swing hard (a cut) toward the next enemy: `STRIKE 1 of 5 on X, d m away`. Does Jin fly to him
   fast (under half a second), and does he die (`... killed`)? Does the game step a next enemy
   up by itself, or do they come at Jin?
3. Swing again, quickly, at others: STRIKE 2, 3 ... up to 5, never the same enemy twice. One to
   the side (up to 90 degrees) should be picked; one behind never.
4. Stop swinging: 3 s later `over after N strike(s): no strike for 3 s` and the time back.
5. With `dismember 1`: every chain kill logs `dismember: rolled ... would dismember`. Nothing
   flies off yet (the hook only).
6. After it: fight normally, real hits, Mushin's kick: as before; the time normal.

**What to send back**: every `standoff chain:`, `pull:` and `dismember:` line; whether the dash
feels snappy (each strike about 0.4 to 0.7 s), whether the pull goes through walls or enemies,
and any `MISSED` with its reason. **If it goes wrong**: `gamechain` in `standoffs.txt` brings
the old chain back; `chain 0` turns the chain off.

## What is done

### The kick and its slow motion (UNTESTED IN GAME)

`StandoffKick.h` `Kick` (pure, tested); `Standoff.cpp` `Drive`; the hilt's push through
`TakeKickPush` in CameraProbe.cpp `DriveDraw`; the clock slot in `CutsceneSkipGame.cpp`
(`clockslot::WantStandoff`).

- **No push at the start.** `DriveDraw` no longer turns the start into a thumb push. In the
  wait, `Hold` holds Y at once (`Input::fromStart`), whatever the right hand does.
- **The kick** is L3 going down, or the left stick going over 0.7 up (it must come back under
  0.3 first: a stick already pushed from walking is no kick), while a standoff waits with Y
  held, the left grip on the scabbard and the sword in it, and before the first strike. Once a
  standoff. On the next image NativeDraw is told of a thumb push (the standoff's freeze is
  on), so the hilt comes up 8 cm and no draw starts.
- **The grade** is from the newest hard pulse (an enemy entered Jin's attack ring, the cue's
  signal): none yet is `early`; a pulse but nobody in the ring now is `feint`; within the
  window `perfect`; past it `late`. [guess]: whether a feint enters the ring at all, and
  whether the ring's entry is the attack's start as the game times it.
- **Not perfect**: `Hold::LetGo` (the game strikes, and has his body as for a release) and
  `input::ReleaseY` at once.
- **Perfect**: the standoff's clock slot is set to the `slow` scale on the game's thread
  (`NoteImage`), through the byte-checked `SetTimeScaleSlot` (`+0x56F440`), the skip's own
  path (docs/CUTSCENE-SKIP.md, "The game's fast-forward"). The slot is its own: picked once
  from 3, 1, 5 (exactly 1, with no callback), never the skip's (which looks at 5, 3, 1 and
  skips the standoff's). Y stays held; `Hold`'s draw-cut detector (unchanged: 300 cm/s, 15 cm
  in 150 ms) lets it go. Time is put back to 1 when the strike is over (`StrikeEnd`), 1.5 s
  after the cut (`kSlowAfterCutMs`), after the cut wait with no cut (Y then stays held: the
  game resolves), when the standoff ends, or at 8 s whatever happens (`kSlowCapMs`); with
  `standoffs.txt` removed at once. If the game's thread is quiet for a second, the 1 is put
  back from the pose job.
- **L3 and miss_mark.txt.** While a kick would count (`KickTakesL3`), the pad's thread logs
  `input: L3 is the standoff's kick: no miss mark` instead of a miss mark. L3 still reaches
  the game (it does nothing in a standoff [guess]). The left stick also still reaches the game
  (in a standoff it should not move Jin [guess]).
- **The log**: `standoff: KICK (perfect|early|feint|late) by L3|the left stick pushed up, N
  ms after the attack began ...`, `standoff: Y up after N ms held: the early kick's strike`,
  `standoff: slow time x0.20 (perfect kick) ...`, `standoff: the game's clock slot 3 1.00 ->
  0.20 (the game's thread) ...`, `standoff: DRAW-CUT, Y released after N ms held ...`,
  `standoff: time restored (why) ...`.
- **The chain** arms only after a perfect kick's draw-cut. With `hold`, Y is held again after
  the first strike only after a perfect one.

### One ability with Mushin (2026-12-04, UNTESTED IN GAME)

The kick is Mushin's kick ([MUSHIN.md](MUSHIN.md)): one edge (`Mushin.h KickEdge`) and one clock
slot, the focus slot, with one owner at a time (`Mushin.h Arbitrate`: the standoff while it wants
slow time, else Mushin; `clockslot::WantFocus`). The standoff keeps its own `cut wait` and `slow`,
and is free of Resolve. A Mushin running when a standoff starts ends. The log line of the slot is
now `focus: the game's clock slot 3 1.00 -> 0.20 for the standoff ...`.

### The switch

`standoffs.txt` turns it on. It is on by default (in the launcher's tested settings,
`src/launcher/LauncherCore.h`, the Combat tab), following the owner's rule that every
gameplay feature ships on. `tools/uninstall.ps1` removes it, and LAUNCHER-SETTINGS.md lists
it. The file is read again while playing. Its words, on any line:

- `phases 2 3`: only those phases of the helper are the wait;
- `screen`: the standoff's camera stays on the virtual screen;
- `any`: the thumb's start sends D-pad up with no enemy known in front, and the game decides
  (for when the mod's roster does not see unaware enemies);
- `stick`: start with the thumb resting on the left stick (touched, not clicked), even on a
  controller with a thumb rest;
- `chain N`: at most N chained strikes by swings, 0 to 5 (default 5; 0: none);
- `gamechain`: the game's own one-by-one chain by Y taps instead of the dash chain;
- `dismember p`: the chance (0 to 1, default 0.35) a dash chain kill dismembers (a logged hook
  for now);
- `hold`: the chain as the first strike (a still hand holds Y, a swing lets it go) instead of
  a swing tapping Y (see "The chain" below);
- `slowonly`: a chained swing counts only while the game's own time is slowed;
- `kick window 600`: how long (ms) after the enemy's attack began a kick is perfect (100 to
  3000);
- `slow 0.2`: the game's time after a perfect kick (0.05 to 1);
- `cut wait 3`: how long (real seconds) the slowed time waits for the draw-cut (0.5 to 10).

### The start: the thumb rest (UNTESTED IN GAME)

`StandoffInput.h` `RestBeat`, `FoesAhead`, `Starter`; `Standoff.cpp` `ThumbRest`; called each
image in CameraProbe.cpp `DriveDraw`; the sensors come from `xr::LeftThumbSensors`
(HeadTracking.cpp, the `lresttouch` and `lsticktouch` actions, bound to
`/user/hand/left/input/thumbrest/touch` and `.../thumbstick/touch` in the Touch profile).

- **The beat.** The left grip holds the scabbard (NativeDraw's `hold[0]`), the sword is in it,
  and the thumb rests on the thumb rest for 400 ms (`kRestBeatMs`). Then the start is asked
  once. If nobody was in front, it is asked again every second while the thumb stays
  (`kRestRetryMs`), so the player may turn to face the enemies with the thumb already down.
  Once D-pad up went out, no more until the thumb is lifted or the scabbard let go.
- **L3 is never the start.** A left stick click blocks the start for 1 s (`kClickBlockMs`) and
  restarts the beat. The click stays what it was for the draw by hand (NativeDraw's thumb
  push), outside a standoff.
- **No thumb-rest sensor.** When the thumb rest's action is not there (OpenXR reports it
  inactive, logged as -1), the thumb resting on the left stick is the start instead: touched,
  not clicked, and the stick pushed less than 0.25 (pushed further is walking). `stick` in
  `standoffs.txt` forces this.
- **Facing enemies who allow it** (unchanged): a living enemy within 15 m and 45 degrees of the
  head's heading, with `AllowStandOff` in his AI flags (when readable), and nobody attacking Jin
  within 10 m: D-pad up goes to the game for 150 ms (`input::PressDpadUp`). If the helper's
  phase leaves -1 within 3 s, the log says the start worked; otherwise that the game refused.
- **No koiguchi at the start** (since bout 146): the hilt stays seated until the kick.
- **The log**: which sensor the start reads (`the start reads the thumb rest (thumb rest 1,
  stick touch 0; -1 is not there)`), every beat's answer with the roster's counts, and L3
  while the thumb rested. The existing `thumb sensors:` line of HeadTracking still logs each
  change of the raw sensors and the controller's profile.

### The view, the wait and the first strike (as built, UNTESTED IN GAME)

Unchanged from the first build:

- **Detection** (`Watch`). The pose job reads the phase of the game's one `CStandoffHelper`
  (`+0x34983C0`, phase at `+0x98`) [static]. A standoff runs while the phase is 0 to 5 after
  it was seen at -1, and not for over 60 s. **NEEDS A PROBE BOUT**: that -1 is "no standoff"
  and which phases are the wait are [guess]es.
- **It stays in VR** (`KeepView`): from the start until the standoff and its strikes are over,
  the game's cameras count as the player's.
- **The hold** (`Hold`): since bout 146 Y is held from the start of the wait, whatever the
  hands do (`fromStart`), with a 250 ms lease renewed every image. (Without `fromStart`, the
  old way: the right hand still on the sheathed hilt for 0.2 s, or a still drawn blade.)
- **The cues**: a soft tick in both hands at each phase change, a hard pulse when an enemy
  enters Jin's ring of incoming attacks (a feint may too [guess]).
- **The release**: a draw-cut from the sheath (the pull at 300 cm/s or more, 15 cm in
  150 ms, over 3 images, no tracking jump) or a drawn swing (tip 1200 cm/s, hand 600 cm/s)
  lets Y go (`input::ReleaseY`, kept up 300 ms). A swing under 250 ms after Y went down is
  ignored. **The timing window is the game's**: the mod never judges it.
- **The strike has the body**: from the release, `realhit::Finishing` includes it (at least
  1.2 s, then until the phase is -1, at most 2.4 s, never ended in the middle).
- **Whether Y is the strike** (`ReleaseAttack2` 30 or `ReleaseTriangle` 46) is a [guess].

### The chain: swings through the next enemies (UNTESTED IN GAME, NEEDS A PROBE BOUT)

`StandoffChain.h` `SwingWatch`, `Chain`; driven in `Standoff.cpp` `Drive`.

- **The swing** (`SwingWatch`). Read from the right controller (the wrist in the world, from
  `DriveDraw`), never from the shown blade: in the chain the game's animation has the blade,
  so its tip speed is the game's, not the player's. A swing is the hand at 500 cm/s or more
  (`kChainHand`, the tip about twice that) over the newest 40 ms and at least 3 images, with
  at least 15 cm of travel. Its way is `swingaim::Classify` over the last 150 ms against
  Jin's facing (the head's heading): any of the 8 cuts counts, a thrust does not. One swing
  is one cut: the hand must slow under 200 cm/s (`kChainRearm`) before the next counts, and
  the first strike's draw-cut disarms it. A jump of over 25 cm in one image starts it over.
  Contact with the enemy is never needed: this is a QTE, not a hit.
- **The chain** (`Chain`). Armed by the first strike's release, while the standoff runs:
  - for 600 ms (`kChainGapMs`) nothing counts, so the draw-cut's follow-through is not a cut;
  - then each cut taps Y for 150 ms (`input::HoldY` with a lease that is never renewed) and
    is a `Cut`;
  - **the tween**: from the tap, the game has Jin's body (`StrikeHasBody`, so
    `realhit::Finishing`, so the finishers' `FinisherGate` and its smooth ease, the combat
    arbiter, real hits and sheathing all treat it as one of the game's moves), at least 1.2 s
    and at most 2.4 s, never ended in the middle. No new tween code: it is the finishers' own;
  - 400 ms after a tap the next swing may already cut (a quick chain, the body staying the
    game's); otherwise his body comes back between kills;
  - it closes after `chain N` cuts, after 6 s with no swing (no next enemy came), or when the
    standoff ends (a cut in progress keeps the body for its 1.2 s).
  - After the first strike, with the chain by taps, the still hand no longer holds Y in that
    standoff (a held Y there would be a press the game never asked for).
- **Slow motion.** Since `feat/standoffs-3` the perfect kick has the mod's own (above, through
  the skip's clock slots). What follows was written before, of the chain:
  `SlowMotion.h` reads the game's time scale, a float at `+0x149EE00` (0.1 after a perfect
  parry or dodge, seen in recordings), and `BlockHit.cpp` uses that reading. **Nothing writes
  it**, and no setter of it (the function the game calls to slow its time, or the stack of
  slow-motion requests it likely keeps) has been found. Writing the float itself would be a
  guess (the game probably sets it again every frame), so the mod does not. The owner's
  "kick up a slow motion" therefore relies on the game's own: the chained kills of the flat
  game play in slow motion [from the flat game, not checked in memory]. The mod logs the
  scale whenever it changes during a standoff, and at the chain's opening and each cut.
  `slowonly` makes the chain count only while the game is slowed, once the bout shows that
  it is. **To add the mod's own slow motion**, the bout must first find the writer: break on
  writes to `+0x149EE00` during a perfect parry (or a chain), and give its caller a signature.
- **What the bout must answer** [guess until then]:
  - does the game's chain want a **press** of Y (a tap, the default) or a **hold and a
    release** (`hold`)? If the taps do nothing, try `hold` in `standoffs.txt`;
  - does the helper's phase stay 0 to 5 through the chain, or go -1 between kills (then the
    chain closes after the first)? `END` and `chain: over ... the standoff ended` in the log
    tell;
  - does the game slow its time in the chain (`the game's time is SLOWED (scale 0.10)`)?
  - is 500 cm/s of the hand right for a swing, and 600 ms long enough after the draw-cut?
  - **a known risk**: if the phase stays 0 to 5 after the standoff (an outro), a swing then
    taps Y, which out of a standoff is the heavy attack. `phases ...` or `chain 0` limits it.

### Tests

`standoff_input_selftest` (204 checks): **the kick** (`kick window`, `slow`, `cut wait` and
their ranges; early, perfect, late, a feint, a tunable window, the stick's firm push and a
stick already pushed, a soft push, no scabbard, out of the wait or the standoff, once a
standoff), **the slow motion's life** (the draw-cut in it, back when the strike is over, 1.5 s
after the cut, no cut in the cut wait, a tunable scale and wait, the standoff ending, the 8 s
cap), **the hold from the start** (Y held at once with the right hand anywhere, no release and
no push in 7 s, `LetGo`, the draw-cut still releasing), the words (with `stick`, `hold`, `chain N`,
`slowonly`), the phase watch, the hold, the release, the strike, enemies in front, the start
(by a beat now), **the thumb's beat** (the beat, once and its repeats, spent, a new hold, the
stick's touch not counting with a thumb rest, no scabbard, the sword out, L3 blocking, the
fallback on the stick, a pushed stick, a click, `stick`, no sensor at all), **the swing**
(armed only after slowing, a cut to the right, overhead, a thrust that is no cut, a slow move,
a tracking jump, an untracked hand, Jin's facing not known, disarmed by the draw-cut) and
**the chain** (off before the first strike, the gap, a cut, a quick next cut, the body back
between kills, a thrust, `slowonly`, all cut, idle, the standoff ending while armed and in a
cut, `chain 0`), the cues and the view. `native_draw_selftest` has the standoff cases.
Since the dash chain (255 checks): **the dash chain's words** (`chain`, `gamechain`,
`dismember` and its range), **the pick** (the nearest in front, 90 degrees to the side counts,
no repeats, never behind or out of reach, no heading, turned around, a longer reach), **the
pull** (8 m to arrival in 0.3 to 0.5 s, never closer than contact, nothing on a hitch), **the
life** (off before the perfect kill, armed and slowed, not open while the game has his body, no
target, a thrust, strikes, the quick next strike, the struck remembered, the idle from the last
strike, all struck, the idle from the opening, a swing at nobody not keeping it open, abort,
`chain 0`, the cap) and **the dismember roll** (one seed one sequence, another seed another,
about 35% under 0.35, draws in [0, 1), seed 0, chance 0 and 1, reseeding).
All 80 self-tests pass, and the log formats check passes.

## What is not done, and why

- **The kick's grade is the mod's**, from Jin's attack ring, not the game's windup flag. If
  perfect kicks come too soon or too late, tune `kick window`; if feints are graded perfect,
  the ring is not enough (the windup flag is the fix).
- **The roster may not see unaware enemies.** If every beat logs "no enemy in front" with
  enemies in front, use `any` until a better source is found.
- **Which phases are the wait**, whether -1 is "no standoff", and **whether Y is the strike**
  are [guess]es for the probe bout.
- **The game's windup flag** for the cue (`IS_TARGET_IN_STANDOFF_WINDUP`) is not found. The
  ring of incoming attacks stands in for it.
- **A chain direction per enemy** (cut toward the side he comes from): not built. Any cut
  counts; the log has each swing's way and angle to decide.
- **Signatures** for `+0x34983C0` and `+0x149EE00`: not added. The pin of the game build
  covers them for now.

## The test bout (headset)

`standoffs.txt` with `any` (as in bout 146). Put `standoff_probe.txt` (empty) in the game
folder too. Deploy, start the game from the launcher, start the recording.

1. **The log at start.** `standoff: standoffs.txt: ... ON` and the kick's line: `the kick (L3
   or the left stick pushed up, the scabbard held): perfect within 600 ms ... time x0.20 ...
   up to 3.0 s`.
2. **The start, no push.** Walk up to unaware enemies, hold the scabbard (left grip), thumb on
   the thumb rest: `D-pad up for the game's standoff`, `START`. **The hilt must stay seated**
   (no kick by itself). `Y HELD for the player from the start of the wait (... the right hand
   free)`, with the right hand anywhere.
3. **A perfect kick.** Keep the scabbard. Wait for the hard pulse (`cue: an enemy attacks`),
   then at once click L3 or push the left stick up firmly: the hilt pops up under the thumb.
   Log: `KICK (perfect) by L3, N ms after the attack began`, `slow time x0.20`, and
   `the game's clock slot 3 1.00 -> 0.20`. Is the world slowed?
4. **The cut.** Grip the hilt with the right hand and draw-cut fast: `DRAW-CUT, Y released`.
   Does Jin strike and kill, in slow motion? Then `time restored (the strike is over)` or
   `(the cut's slow motion is over)`, and the clock slot back to 1.00. Does the world come back
   to full speed smoothly?
5. **The chain** (Jin needs the chain skill), after that perfect kill only: `chain: armed`,
   `chain: OPEN`, then a hard swing per enemy: `chain: CUT 1 ...`.
6. **An early kick.** A new standoff: kick before any pulse. `KICK (early) ... Y released at
   once`, `Y up after N ms held`. Jin should lose, as in the flat game. No slow motion, no
   chain.
7. **A feint** if one comes: kick on it. `KICK (feint)` (or `perfect` if the feint entered
   Jin's ring: note which, with the time from the pulse).
8. **No kick.** A standoff where you only wait: no slow motion; the game resolves it (`the
   wait ended with Y held ...` as in bout 146, or the game's own outcome).
9. **A slow cut.** A perfect kick, then no draw-cut: after 3 s `time restored (no draw-cut in
   the cut wait ...)`.
10. **L3 marker.** With `miss_mark.txt` in the folder, a kick by L3 logs `input: L3 is the
    standoff's kick: no miss mark`; L3 elsewhere still marks.
11. **After it.** The draw by hand, L3's thumb push, blocks, real hits, and the cutscene skip
    (hold A in a cutscene: `skip: using the game's clock slot 5`, not 3) work as before; Y
    is not stuck; the game's time is normal.
12. Quit, keep the log, remove `standoff_probe.txt`.

**What to send back:** every `standoff:` line, the `input: Y`, `input: L3` and `input: D-pad
up` lines, and `skip:` lines if a cutscene was skipped. From them: the time from each `cue: an
enemy attacks` to the `KICK` and its outcome (to tune `kick window`), whether `slow 0.2` and
`cut wait 3` feel right, and whether the strike still lands after the slowed cut.

**If it goes wrong:** delete `standoffs.txt` (read again while playing): Y is let go and the
time put back at once. `slow 1` keeps the kick but without slow motion.
