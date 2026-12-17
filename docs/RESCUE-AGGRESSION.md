# Rescue: enemies keep attacking during Jin's kills (2026-12-10)

> **Status (2026-12-10):** 🧪 experimental (README: enemies rush in during finishers and assassinations). Not confirmed in the headset.

The owner: "Make it so enemies don't stop attacking you just because you're doing an assassination
or a finisher. They should become even more aggressive and be trying to help their friend not get
killed."

Settings: words in `more_attackers.txt` (the file that turns the attackers on), each on its own line:
`rescue on|off` (on), `rescue_count <n>` (3, 0 to 8), `rescue_range <m>` (12, 2 to 40),
`rescue_alarm on|off` (on). Pure logic: `src/game/Rescue.h` (`rescue_selftest`); the game's side:
`src/game/RescueGame.cpp`, installed and fed by the attackers row (`MoreAttackers.cpp`).

## What holds the attacks during Jin's pair moves (research, static, build v1053.9.1110.1020)

Tags: [static] read in the exe; [log] seen in a log; [guess] not checked.

- **The melee wave never looks at Jin's pair** [static]. The scheduler (`+0xCCCF70`, reached from
  the melee wave's update `+0xCD09A0`) reads only one thing of the target: `+0x691BB0` (`[target+0x1668]`
  the riding controller, `+0xA8 == 1` riding), which switches the attack kind to 10. The attack
  kinds are the enum at `.rdata +0x17C8A48`: 0 Melee, 1 MeleeTagTeam, 2 Execute, 3 StandOff, ...,
  10 MeleeVsMounted, 11 PunishWoundedTarget, 12 FinishWoundedTarget, ... So a rider gets
  MeleeVsMounted attacks; nothing for a pair.
- **The wave's done check** (`+0xCC73C0`) does not end a wave for Jin's pair either [static]: it
  is not done while a member is in an attack (`holder+0x50 == 4`), while a member is in state 5
  and his move state is under 4, while the director's list `+0xA78` has an entry of kind 0 or 2,
  and otherwise ends by the times, the most attacks and the mercy share (RE-NOTES "The melee wave").
- **Each enemy's own checks** (`+0xA79A30`, may he start his attack; `+0xA85BC0`, when he is
  ready) walk the attack's conditions (`brain+0x230` / `+0x228`, list `+0x10`/`+0x18`). They are the
  same enum, from index 24: 0-3 AttackGapVeryShort..Long (his wait, `+0x122D2A0`), 4-6
  EstablishStanceShort..Long, 7 TargetWoundedFront (the target's animation must have the tag
  `0x1EFFA7A079304C02`, `+0x5892D0(target, 0x10, tag)`), 8 AttackFromTargetLeftOrRight,
  9 SuppressAttacksOnTarget [static: the jump tables at `+0xA79C90` (10 cases) and `+0xA86084`
  (8)]. The enemy's own statuses (`+0x6918F0`, the status list Staggered ... Vanish 18,
  Protected 19, RangedBlessing, Rooted) and the attack-wait checks are about him, not Jin.
- **SuppressAttacksOnTarget** [static]: while an enemy's attack with condition 9 runs (his brain
  state 4), `+0xA7F653` puts a keyless type-8 tag on his target (`+0x58E950(target, 8, -1,
  -14400)`, handle at `brain+0x350`). The only type-8 test found is in the damage step
  (`+0x85479C`), not in the AI. So it marks a target held by an enemy's own move (a grab) for
  the damage; it is not set by Jin's moves, and no AI code was found that reads it [guess: not
  the hold].
- **The only wave code that waits on Jin's pair** [static]: the updates of two other wave kinds
  (vtable `+0x30` gives 8 and 12; vtables `+0x12A7EC8` and `+0x12A8128`, updates `+0xCD0710` ->
  `+0xCD2560` and `+0xCD0770` -> `+0xCD21B0`) act on Jin only while his pair state (`comp+0x10B0`)
  is -1 and `+0xB17CD0` (his partner, or the soonest incoming attacker) is null (`+0xCD2382`,
  `+0xCD261C`). Which kinds they are is not known; they are not melee attack waves.
- **The director update** (`+0xAEEE80` loop): it asks the wave whether it is done (slot `+0x50`),
  posts event 0xA5 to the script (`+0x7E0A60`), which may set the next wave, ends it (`+0x40`) and
  updates the wave (`+0x48`). Just before the loop it calls `+0xAF5700`, which sets melee waves
  itself (`call SetMeleeWave` at `+0xAF652B`) [static].

**So what holds them** [guess, to be confirmed by the logs this build writes]:

1. The script picks the waves (`SET_MELEE_ATTACK_WAVE`, ...). Its source is not in the exe; it
   may simply not send a new melee wave while Jin is in a kill (the census showed no new
   attackers in the four finishers of `tsushimavr.2.log`, 13:22:03 to 13:22:24, but with only
   one or two enemies near) [log, weak].
2. The waves' own pace: a finisher lasts 0.7 to 2 s; with the cap (`wave+0x708`), the wave's gap
   (`+0x710`) and each enemy's wait, often nobody new is told in that window.
3. An assassination is usually on an unaware enemy: his friends have no wave against Jin at all
   (no director targets Jin until their encounter is alarmed).

None of these is a flag the mod can simply clear, so the change makes the attack itself.

## The change

While Jin is in one of the game's kills that the mod tracks (`realhit::CurrentMove`: the finisher,
the execution, ending the suffering, the assassination, the backstab, the Kage-Kubi cut), and
for 1.5 s after it (`kTailMs`):

1. **Rescuers** (game thread, `OnImage`): the nearest `rescue_count` living hostile people
   within `rescue_range` of Jin (`debugtools::AllFoesNear`, aware or not), never the victim.
2. **The alarm**: if `rescue_alarm` is on and Jin is in a fight (some enemy near is aware of him,
   or the kill is a finisher, an execution or the end of suffering), the rescuers' encounters are
   alarmed if they are not (`fortress::RaiseAlarmFor`, as the challenge does). A quiet
   assassination with nobody aware alarms no one: stealth stays stealth.
3. **Their wave** (AI thread, a mid hook at `+0xAEEE78`, the 8-byte nop just after `+0xAF5700`
   in the director update, where the game sets melee waves itself): for a director that fights
   Jin (no request, no trainer) and has rescuers among its members, if its wave is a melee wave
   that lacks them, a ranged wave, or none, the mod calls `SetMeleeWave(director, list)` with the
   wave's attackers plus the rescuers (role 0 for them). Other wave kinds (standoffs, duels,
   retreats, ...) are left alone. Once per director per kill.
4. **No cap for them** (AI thread, a mid hook at `+0xCCD40D`, the scheduler's `cmp r12d,
   [r15+0x708]`): a rescuer who is a role-0 attacker with an attack picked (`ready` not
   0x7FFFFFFF) and not in instruction 5 jumps to `+0xCCD481`: the game's own "attack now"
   (SetInstruction 3, the wave's note `[vtable+0xC0]`, the count). The wave's cap and its gap are
   skipped for him; his brain's own cooldown and conditions (`+0xA79A30`) still apply.

**Jin stays hittable**; nothing in the damage is changed. A hit that lands during the kill does
its damage, and the game decides whether it breaks the kill. The log says which: `rescue: Jin was
hit during his <kind> (health a -> b): the game's move went on` or `... ended N ms later`.

## Logs

- At install: `rescue: the scheduler hook ... the director hook ...` (ready or not, why).
- `rescue: Jin's assassination of <addr>: 3 enemies sent in (<addrs>), the hold lifted` (with
  their distances, how many were unaware and alarms raised).
- `rescue: director <addr>: melee wave set with N attackers (M rescuers added; its wave was ...)`.
- `rescue: <addr> told to attack (not capped)` once per rescuer per kill.
- At the end: `rescue: the <kind> of <addr> is over: N of M rescuers told to attack, K began an
  attack, Jin hit H times (health a -> b)`.

## Untested

Everything above is untested in the headset. To check: a finisher with 3+ enemies near (do they
rush in and swing during it?), an assassination in a fight (aware enemies), a quiet assassination
with an unaware guard near (no alarm), and whether a hit during the kill breaks it.

## Live test 1 (2026-12-10 16:51, build test/combined-2026-12-10c) and round 2

The owner: "left-hand assassination works, it's great. But they just stared at me kill him, and I
would have died if any of them hit me. We need to research how we can stop Jin from assassinating
an enemy if ... one of the other enemies hits him off."

The log of the backstab of 2BA7C9EF000 [log]:

- `rescue: Jin's backstab of 2BA7C9EF000: 3 enemies sent in (2BA7D36E000, 2BA7D364000,
  2BA7C9D6000), the hold lifted (2.5 2.7 2.8 m away; of 11 within 12 m)` at 49.884; the director's
  wave already had all three as attackers; the cap hook told all three to attack at 49.898.
- The census at 50.048 has all three role 0, told to attack (`ATTACKING`), 2.5 to 3 m from Jin;
  none started a move until 53.914 (2BA7D364000), 4 s later.
- 2BA7D364000 HAD started an attack at Jin at 49.583 (`move: enemy 2BA7D364000 starts move ...
  at JIN`); it went `state 0 -> -1` at 49.881, 12 ms after Jin's backstab started (49.869). So
  the game cancels an attack at Jin that has not landed when Jin's kill starts, and then holds new
  ones [log].
- The one hit (`health 45.2 -> 1.0` at 49.909) was the victim's own swing (2BA7C9EF000, `state 1 ->
  4` at 49.907), already past its start when the backstab began. Jin was hittable in the kill.

### Why the rescuers did not swing: what is known [static]

A told enemy's brain (state 3) runs `+0xA86FA0`: it falls back to "close in" (2) when his own
state keys (`person+0x1678`, `+0xACC4D0`, key `0x10B2701301C1C304`) say so, waits on a timing gate
for kind-0 plans (`brain+0x484/+0x488` against `[brain+0x28]+0x19C`) and needs a start candidate
(`brain+0x278`); then (`+0xA87320`) `+0xA79A30` (his cooldown through `+0xAF4050`: his brain's
own wait, the wave's delay slot `+0x60` = `+0xCCFE30` for a melee wave, and `+0x6913C0` keys of
his own; plus the attack's conditions), `+0xB0B600` (an attack coming at HIM, from his ring),
and `+0xA7B830`, which plays the attack as an ability ask at the target (`+0x873320(gadget,
key, 1, 0x75, spec, -1)` -> the evaluator `+0xB0EDD0` -> the planner and the describe, which
needs the target's half for the outcome, `target+0x1720`, `+0xB4ED70`). None of the brain's
own checks reads Jin's pair state; the only reads of a pair state on this path are of the
enemy himself (`+0xB0B6F1`, `+0xB0B74E`). So the hold is most likely in the ability ask at Jin
while his kill runs (the describe finds no half for a target in a paired move), or the cancel's
counterpart [guess, not proven: the round-2 probes below say which].

### Round 2

1. **The probes** (the brain's start step, AI thread, mid hooks; rbx the brain, `[brain+0x38]`
   the person): `+0xA8736E` reached, `+0xA8738B` passed his own cooldown, `+0xA873C8` the attack
   began. At the end of each kill, a line per rescuer: `rescue:   <addr>: start step reached N,
   checks lifted N, passed by himself N, began N: <where it stopped>`, and 0.5 s in, each
   rescuer's told instruction, brain state, attack picked and start candidate.
2. **The lift** (`rescue_lift on|off`, on): at `+0xA8736E`, a rescuer whose brain is not in
   state 5 skips `+0xA79A30` and `+0xB0B600` and goes straight to the attack (`+0xA873AF`). If
   they still do not begin, the line says "the attack itself was refused (+0xA7B830)": the
   describe/evaluator at a paired Jin is then the blocker, and the next step is to let it through.
3. **The interrupt** (`rescue_interrupt on|off`, on): replaced by the lock break below (2026-12-16).

Untested in the headset.

## The lock break (2026-12-16)

The owner, ~14:50, in the headset: "Investigate how I ended up in that animation lock - it killed
me." Bout 364, tsushimavr.log 14:48:25:

- 25.007 a swing would kill the DualSword 3D277F39000 (25.14 health): X for the game's finisher.
  He was in his own two-hit attack.
- 25.042 Jin starts move C4A74995D2F9CD89 (kind 0x404, his hit reaction); 25.043 `block: an
  attack by 3D277F39000: none`, health 53.9 -> 20.1. 25.044 `finisher: START`: the mod took the
  reaction (Jin's action changed 47 ms after X) for the finisher. Its blade, sword touch and
  forearm guard went off, the view backed up, three rescuers were sent in.
- 25.672 another reaction (5F3EF9C4512A3775); 25.673 the same enemy's second blow (combo key
  5AAFF71D1CECAC24, the first ...23) met "no blade": 20.1 -> 0.0, the down was final. He was never
  in a pair, and no rescuer had begun an attack. 26.619 `finisher: ... it did not land`.

The owner, ~15:25: "Fix detection + break lock" (LockBreak.h, RealHit.cpp, RescueGame.cpp):

1. **Started only for real.** A kill move (the MoveFollow.h set) is real once its blow landed or
   its enemy is in a pair with Jin (`finisher: the game's <kind> on <id> STARTED for real`). A hit
   on Jin before that means it never started: the mod hands back at once (`finisher: the game's
   <kind> on <id> did NOT start: Jin was hit N ms after X ...`), his blade, guard and view stay
   his, the player's own hit is made (never into a pair), and the rescue sends nobody (the rescue
   window waits for the real start).
2. **The lock break.** Any enemy's strike (a rescuer's, the victim's own, anyone's) on Jin in a
   real kill move breaks it: in the game's damage step (JinBuffsGame.h SetLethalGuard) its damage
   is a tenth, never below 1 health; at the next image the mod hands the body back (RealHit
   BreakMove: the move's view fades back), the game's move is ended where it must be (the victim
   in a pair, or a move of Jin's that is not the game's own reaction to the strike: SetMoveState -1
   and SetPairState -1, as before), Jin is staggered by the game's own stumble (KnockDownGame.h
   RequestHeroStumble) unless the game's reaction already plays, and the victim is killed if the
   move had landed (the late killing hit), else freed and staggered. Every strike after it stays a
   tenth until Jin can act again (his move state -1, at least 200 ms) and 300 ms more, 2.5 s at
   most. Lines: `lock break: INTERRUPT: ...`, `lock break: shielded strike by ...`, `lock break:
   the samurai can act again ...`, `lock break: full damage again ...`.

Side effect the owner accepted: a victim's swing already coming breaks a backstab or an
assassination as it starts. Untested in the headset; the stumble on Jin is new (a fault turns only
it off).
