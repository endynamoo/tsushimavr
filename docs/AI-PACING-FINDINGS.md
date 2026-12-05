# AI pacing: why enemies wait (2026-12-03)

The owner, after a fresh new-player install of Alpha v0.1 RC1: "AI seemed off in my bout,
there was a lot of waiting". The enemy settings were the same as the dev setup:
`more_attackers.txt` "8 8 0 1 8 3 6 4", `enemy_dodge.txt` "1 1200 0", fake_attack, fake_guard
and fake_events on, and no diagnostic switches. The logs are in
`build/housekeeping/build/launcher/build/clips`: `rc_final_log.txt` (the RC bout, 22:13
onward), `bout106/108_log.txt` and `demo2_log.txt` (dev, with census and wave traces), and
`run1..4_log.txt` and `newuser_log.txt` (dev builds with no traces).

## Short answer

The biggest cause, found afterwards with bout 124's traces: **every ranged wave (archers,
or the game's grenadier wave) gives the melee attackers instruction 0**. They stand for the
whole wave (6-8 s lulls). This branch fixes it (rank 0 below).

Nothing makes enemies wait more in a player's install than in the dev setup. The build,
the settings and the code paths are the same, and every diagnostic switch only reads and
logs. The waiting is general. The dev census shows it too: about half of the enemy-seconds
near Jin are spent in role 2, which means waiting and not on the wave's list. The RC bout
showed it clearly because it started with a one-member wave. The most likely cause is that a
melee wave fixes its attackers when it starts and keeps them for up to about 10 s (rank 1).
The x3 "attacks" setting keeps waves running to their time limits (rank 2). On the easier
difficulties a mercy rule also ends waves early (rank 3). The rest are below.

## What was ruled out

- **Diagnostic switches.** Each one was checked in the code. None of them installs a hook,
  writes game memory or changes a decision.
  - `wave_trace.txt`: `WaveTrace.cpp` `Loop` only reads directors while the file is there.
    `OnWave`/`Remember` run every time. The SetMeleeWave and SetArrowWave hooks that call them
    are installed in `attackers::Install` whatever the switches are (`MoreAttackers.cpp`,
    end of `Install`).
  - `enemy_census.txt`, `jin_states.txt`, `miss_mark.txt`: `DebugTools.cpp` only reads.
    `NoteDirector` (`MoreAttackers.cpp` `OnSetMeleeWave`/`OnSetArrowWave`) runs every time and
    only fills a list.
  - `hit_log.txt`, `pair_trace.txt`, `melee_tags.txt`, `record_states.txt`: `HitLog.cpp`
    installs all of its mid hooks in `Install` (lines ~1168-1224). The switches only decide
    whether it logs (`g_on` check at ~273, `Sample` ~1301, `AimScan` ~608, `WatchTags` ~644).
  - `plan_probe.txt`: also a reason to install the fake-attack hooks
    (`CameraProbe.cpp` ~11433), but `fake_attack.txt` is on in both setups, so the same hooks
    are there. In `FakeAttack.cpp` `OnEvaluate` (~1231) the probe calls the same game function
    and logs. The globals it touches (`g_described`, `g_partnerFound`) are reset when the
    mod's own evaluation starts (~810).
  - `combat_trace.txt`: only the arbiter's trace budget.
- **Other files only in the dev folder:** `training_mode.txt` (HUD), `infinite_arrows.txt`,
  `eye_tag.txt`, `gadget_probe.txt`. None of them touches enemies. `combat_records.txt`,
  `block_records.txt` and `pad_cmd.txt` have no reader in `src/`.
- **Settings.** The RC startup lines match the dev ones line by line: attackers at once 6,
  close-in 8, waits /4, crowd 8, attacks x3, budget +8, dodge 1.00/1200/0, the three fake_*
  switches ON, more_enemies 16/8/4.
- **Build.** The RC's asi is 16 KB smaller (0x63E000 against 0x642000). That is PR #29
  (the stale jin_body.obj renderer removed). No combat code changed between the dev bouts
  (PRs #24 and #27) and the RC.
- **more_enemies.** The pools spawn the same way in dev and in the RC (`pool ... spawned`,
  "2 of 8 live").
- **The enemy spec-skip guard** (`RealHit.cpp` `OnSpecUpdate`): 20 skips after a kill in
  every log, dev and RC alike.

## The RC bout (`rc_final_log.txt`)

| time | what happened |
|---|---|
| 22:14:04 | the pools are made |
| 22:14:26.0 | melee wave 1: **1 member**, 1 attacker (`50B49A10000`) |
| 22:14:26-38 | only `A10000` fights Jin (`parry`/`block` lines name no one else) |
| 22:14:38.6 | `A10000` dies. Melee wave 2: 5 members, 5 attackers (3 given, 2 added) |
| 22:14:38-49 | only `A47000` and `A1A000` attack Jin. Jin goes 200 -> 145 -> 90 health |
| 22:14:49.2 | melee wave 3: 4 of 5 attackers (1 given, 3 added) |
| 22:14:54.7 | Jin dies (90 -> 47.5 -> 5 -> 0) |

The other members joined the director while wave 1 was running. A member that is not on
the wave's list waits (role 2) until the next wave, and wave 2 came 12.6 s later. Without
the census, the RC log cannot show how each member stood. The new log line below fills that
gap.

## The same waiting in the dev bouts (census, one row per enemy per second)

| log | role 2 (waiting) | role 0, order 2 (closing in) | role 0, order 3/4 (attack now / attacking) |
|---|---|---|---|
| bout106 | 35 | 12 | 32 |
| bout108 | 121 | 39 | 79 |
| demo2 | 31 | 23 | 40 |

`demo2`'s census line "most attacking at once in the last second" reads 0 in 98 seconds, 1
in 46 and 2 in 6. The setting allows 6.

## Root-cause candidates, ranked

### 0. Ranged waves hold every melee attacker back (bout 124, FIXED on this branch)

`bout124_log.txt` has census and wave traces on. The fight is 22:33:20-22:34:30, with
director `3DF1DC9A800` and 5-6 members. The lulls are exactly the ranged waves:

| time | the director's newest wave | melee members | attacking |
|---|---|---|---|
| 22:33:21-32 | melee (vt `+12A75C0`) | r0, i2/i3/i4 | 1-3 |
| 22:33:33-36 | **special ranged (vt `+12A7990`)**, made by the game (no SetMelee/ArrowWave call) | all r0 **i0** | only the FlashGrenadier `9C7000` (role 4, i3-i5) |
| 22:33:37-40 | arrow (vt `+12A78D0`), the script's "4 melee, 1 archers" | all r0 **i0** | only the archer `995000` (role 3, i4) |
| 22:33:41-53 | melee | r0, i2-i5 | 1-2 |
| 22:33:59-34:03 | arrow, the script's "4 melee, 1 archers" | all r0 **i0** | only the archer |

[static, build 1110.1020] Both ranged vtables share one update (+0x48 = +0xCD0BF0 ->
+0xCCE540). They also share the end (+0xCC78C0), the slot +0x60 and the shot report
(+0xCC96C0). The second kind's shooting role (`[wave+0x6D4]`) is 4. In the update's loop over
the wave's list (entries of 0x20: actor, holder, role):

- `mov eax,[r15+0x6D4]` (+0xCCE87B), `cmp [rsi],eax; jne` (+0xCCE882) sends every member
  that is not of the shooting role to `xor edx,edx; mov rcx,r14; call SetInstruction`
  (+0xCCE8F9).
- So every melee attacker (role 0) gets instruction 0 for the whole ranged wave.

This is the same thing RE-NOTES found for the mod's old `together` mixed waves. It also
applies to the script's own mixed waves, to the game's grenadier wave, and to the arrow waves
that `Fill` gave melee attackers. The "archers not counted" fill never made its melee attack.

**Fix (`MoreAttackers.cpp` `OnRangedMember`, a mid hook at +0xCCE87B):**

- For a role-0 member of a ranged wave whose shooting role is not 0, the mod tells him what a
  melee wave would: 3 (attack now) while fewer than `<at once>` role-0 members are told or
  in an attack and +0xAF4050 lets him (the same call the loop makes for a shooter), else 2
  (close in). Then it skips the game's 0 (rip to the next member, +0xCCE903).
- Shooters and every other role are untouched, so the grenadier's or the archer's attack is
  kept. Members in an attack (4, 6) never reach the hook (+0xCCE871).
- The hook is installed only if the loop, its end (+0xCCE8F9..+0xCCE914), the shooter's
  order, SetInstruction and both vtables' update are byte for byte as expected.
- It is on with `more_attackers.txt`. A 10th number of 0 turns it off. The decision is the
  pure `RangedOrder` in `MoreAttackers.h`.
- Not tested in the game. The risk is whether a melee brain told 3 in a ranged wave picks an
  attack by itself (the melee wave calls +0xA7B1F0 first). If it does not, they will close
  in but not swing. Look for `attackers: melee ... told to attack during a ... wave` lines
  and census `ATTACKING` rows during the ranged waves.

"A bit faster": `often` is already at its most (4). The lulls in bout 124 were the ranged
waves, not each enemy's own wait.

### 1. A wave's attackers are fixed when it starts (role 2 = waiting)

`SetMeleeWave` (+0xAF2FF0) gives role 0 to its list and role 2 (wait) to every other member
(RE-NOTES "The melee wave, and why surrounded enemies wait"). The mod's crowd top-up
(`MoreAttackers.cpp` `Crowd`, called from `OnSetMeleeWave`) runs only at that moment. It can
only add the game's candidates (`Gather`, +0xAEA2A0), which cuts the list by distance from
the nearest member (curves `.data +0x181E148` = {500, 3000, 1000, 5000} and `+0x181E158` =
{500, 3000, 1000, 4000}, cm).

- `bout108` 19:04:55.1: "1 attack at once, 1 given and 0 added of 1 near enough (3
  members)". The two Halberdmen (`1E0000`, `1DB000`) then stay in role 2, order 0, for 12 s
  (until 19:05:07.5), sometimes only 2.5-5 m from Jin.
- Members in role 2 keep their distance, so at the next wave they are often past the
  `Gather` cut again. The waiting feeds itself: in `bout108`, 97 of 121 role-2 rows are more
  than 6 m away.
- The game does re-role some members during a wave (`bout108` 19:05:43 `405000` and
  19:05:47 `414000` went from 2 to 0 with no SetMeleeWave). How it decides that is not known.

**Proposed fix (needs RE first, not done):** a mid-wave top-up. In the melee wave's update
(vtable `+0x12A75C0`, slot +0x48 = +0xCD09A0), or every 0.5 s from the game thread, give
role 0 to role-2 members of melee kinds within about 6 m while fewer than `crowd` are role 0.
Before that, two things need RE:

- whether the update reads `[m+0x10]` every frame (the re-roling above suggests it does) or
  only keeps its own copy (`wave+0x718`);
- the melee-kind test (+0xAEC300, flags `.data +0x1821E80`), so that archers are never
  added.

Calling SetMeleeWave again instead is worse: a wave's end sets instructions 3-5 back to 0
(+0xAE9FF0), which cancels every approach in progress.

### 2. Waves run to their time limits (the sixth number, attacks x3)

The done check (+0xCC73C0, checked by hand on build 1110.1020) ends a melee wave 4 s after
its start (+0x30) with no attack, 10 s after its first attack, 5 s after its last, at its
most attacks, or under the mercy rule. At x3 the most is 9/18/27 on Normal. The wave traces
show "attacks 3 of 27" after 7 s, so the count never ends a wave. Waves run about 10 s, and
a stale roster (rank 1) lasts that long. The RC waves were 12.6 s and 10.6 s apart.

**Proposed test (no code):** A/B `8 8 0 1 8 1 6 4` (the game's most attacks) against
`... 3 ...`. With 6 at once, the game's 3-9 attacks come quickly, so waves turn over (and
re-crowd) in a few seconds. x3 was set for one attacker at a time, before "at once" existed.

### 3. The mercy rule, by difficulty (matters for players more than for the owner)

From the exe (records `+0x181D1B0`, fields +8..+0x10): the mercy shares are **0.6 and 1.0
on difficulty 0 (and 4)**, 0.3 on 1 (and 5), and 0 on 2, 3, 6 and 7. The check
(+0xCC75D3) ends the wave while `wave+0x734` is above 0 and Jin's health share is under
`+0x6FC[min(+0x734, 2)]`.

- On Easy, a wave ends as soon as the counter reaches 2, whenever Jin is hurt at all.
  Everyone then waits for the script's next wave.
- On Normal, this happens under 30% health.
- With 6 enemies swinging, Jin's health drops fast (RC: 200 -> 5 in 12 s), so a player on
  an easier difficulty than the owner will see much more waiting.

**Proposed fix (owner's call, not done):** an optional 10th number in `more_attackers.txt`
to zero the mercy shares. It would use the same records and checks that `WriteAtOnce`
already validates. Not implemented because it changes the game's difficulty design.

### 4. Attackers stuck closing in (order 2) or walking in (order 3 while far)

In `bout108`, 39 rows were role 0 with order 2 and 32 were order 3 more than 6 m away. A
role-0 member gets 3 only when all of these have passed:

- his brain's cooldown (`holder+0x88`);
- the melee wave's "not before" slot +0x60 (= +0xCCFE30, **not RE'd**; the arrow wave's
  equivalent is what "archers one after another" replaces);
- the wave's gap `[+0x710]` after the wave's last attack.

The brain's cooldown after an attack, `.rdata +0x122D290` = {1, -1, -1, -1} s, is not divided
by `often`, so on Easy every enemy waits 1 s after each attack. **Next step:** RE +0xCCFE30.

### 5. The player's own swings (speculative)

With `fake_attack.txt`, every VR swing toward a foe puts an incoming attack in his ring
(`FakeAttack.cpp`). The RC had 23 "Jin attacks 1 foe(s)" in 28 s, all at the enemy in front.
That enemy reacts instead of starting his own attack.

`enemy_dodge.txt` 1.0 also queues an evade request for 300 ms on every swing. None has ever
played (the node's list is empty: `dodge: ... his node had no reactions at all`), so it does
nothing today. If evades start working at chance 1.0, the enemy being swung at will spend
most of the fight evading.

**Test:** A/B fake_attack off in a crowd.

## What this branch adds: a log line for each wave (logging only)

To make a player's log (no switches) show waiting, each new wave against Jin now logs how the
melee wave it replaces stood. The code is in `MoreAttackers.cpp` (`NoteWaveBefore`, called at
the top of `OnSetMeleeWave` and `OnSetArrowWave`), with the pure logic `WhyEnded`/`EndText`
in `MoreAttackers.h`. At most 400 lines a run. It reads only, under `__try`, on the game
thread:

```
attackers: before this melee wave (director ...), the melee wave ran 10.6 s: 3 of 27 attacks,
the last 4.1 s ago (-1: none); Jin's health 45% (mercy under 0%); it was long past its first
attack. Of 5 members 4 were its attackers (1 told to attack, 0 in an attack) and 1 waited
(role 2)
```

The line says why the wave ended (most attacks, no attack, after the first or last attack,
mercy, or "still running": the script replaced it) and how many members waited. One more RC
bout with this build answers ranks 1 to 3 without any switch. Tests (with rank 0's): `more_attackers_selftest`
184 checks (29 new).

## Next steps

1. One bout on this build, the owner's settings, with census and wave trace. During arrow and
   grenadier waves, the melee should now attack (rank 0). Also read the "before this ... wave"
   lines.
2. A/B the sixth number (3 against 1) with `enemy_census.txt` on.
3. RE: the melee wave's slot +0x60 (+0xCCFE30), whether the update reads the member role
   every frame, and the melee-kind flags. Then the mid-wave top-up (rank 1).
4. Owner: decide on the mercy rule (rank 3) for players on Easy and Normal.
