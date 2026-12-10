# Rescue: enemies keep attacking during Jin's kills (2026-12-10)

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
