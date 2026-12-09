# A living enemy's ragdoll, and what the death probe showed (2026-12-08)

The owner wants a hard punch to the **head** to ragdoll a **living** enemy. `fix/fist-gate` falls
back to his Stun reaction and a 1.5 m knock-back (`HeadKnock.h`), because the game has no
ragdoll call for the living. Physical death ragdolls are also a beta goal ("a more physical
world"). This page has three parts:

1. what the `ragdoll.txt probe` run of 2026-12-08 showed;
2. what the game itself has for knock-downs (static research of the exe);
3. what was built on `research/live-ragdoll`, and what comes next.

## 1. The probe (`ragdoll.txt` = `probe`, `tsushimavr.log` 17:29 to 17:46)

The `ragdoll:` lines are the **mod's own** XPBD ragdoll (`Ragdoll.h`, phase B3 in
[RAGDOLL.md](RAGDOLL.md)). The game has no ragdoll object: nothing exists before a death to
"turn on". There were 817 lines from 5 deaths:

- 4 were taken: `2759BB10000`, `2759B833000`, `2759BB1A000` and `2759BB2E000`, all with the mod's
  killing hit, 62 to 145 cm from Jin.
- 1 was not taken: `2759BB24000` was in a finisher's pair move.

### The job and the steps

- **A job** is one run of the enemy's skeleton job through the pose hook `+0xB2E6AC` (one a frame).
  The corpse got a job every frame for as long as it existed, at `[person+0x278]+0x40`, as bout 227
  found.
- **A step** is one solver step (8 substeps) on the world's clock.
  - Steps = jobs - 2: the first job is kept, and the second one starts the ragdoll with the
    velocity between the two.
  - About 75 to 95 steps a second, 77 to 86 µs a step.
  - The three deaths at 17:37:22-25 ran on a clock at x0.1 for the first 0.7 s (`at 0.10 s` after
    one wall second). That was the game's slow motion, and the clock followed it as designed.
- **The clip's weight** is how much of the death animation is shown, `1 - BlendWeight`. It falls
  from 1 to 0 over `blend 150` ms from the second job (0.28 at 0.10 s, 0.00 from 0.20 s). So the
  ragdoll takes over at the kill, not at the clip's end.
- **What drives it:** the drives follow the clip's pose (`SetTargets`) until 0.8 s, with fading
  stiffness. The killing hit's push goes in at Init (`ApplyHit`). The root is not driven.

### Writes: none were made, and none could have been

- `probe` writes nothing (`0 writes` in every line). The more important line is:

  `ragdoll: 2759BB10000: the job's parent table has 4 entries, not 653`

  It came on every one of the four.
- `[job+0xB0]` / `[job+0xF4]` is a **rope's** parent table (the rein rope's code found it). A
  653-joint enemy's job has none there.
- With `on`, `ReadTree` would have refused, and nothing would have been written ("the ragdoll is
  simulated for the log").
- The disassembly agrees. The builder before the hook, `+0xEF1D90`, turns TRS into matrices four
  at a time and reads no parents. So the job's TRS at `[job+0x168]` is already model space, and the
  hierarchy lives in the rig, not the job.
- The `write 20` test (RAGDOLL.md question 5) has still not been run.

### The simulated bodies were broken: they never slept and wandered off

- No line ever said `ASLEEP`.
- Each pelvis wandered, and the distance from the clip kept growing:

  | Body | How far from the clip | When |
  |---|---|---|
  | `2759BB10000` | 1.0 m → 3.4 m → 33 m → 266 m | 0.2 s, 0.4 s, 5.5 s, 215 s |
  | `2759BB1A000` | 269 m | 265 s |
  | `2759BB2E000` | 80 m | 197 s |

- `2759BB2E000` also **rose 7.6 m** between 3 s and 6 s.
- **The cause is float precision, not the solver's maths.**
  - The bodies were at about (-586, -5971, 28) m. A float's step there is 0.49 mm.
  - In one substep (8 substeps at 80 Hz, h = 1.6 ms) gravity moves a body 0.02 mm, 25 times
    smaller than a float can show.
  - So `v = (x - xPrev) / h` comes out in steps of about 0.3 m/s. That is noise that never
    settles: no sleep, a random walk, and contacts that pump energy.
- `live_ragdoll_selftest` reproduces it. The same limp drop:
  - at the origin: asleep at 4.80 s, 0.00 cm drift;
  - at the probe's place in world floats: **never asleep, 25.6 m drift in 2 s**;
  - anchored at the pelvis: asleep at 4.85 s, 0.00 cm drift.

  The B2 selftests all ran near the origin, so they could not see it.
- **Fixed:** RagdollGame now simulates around an anchor, the clip's pelvis at the start in whole
  metres (`RagdollDrive.h AnchorOf`, `ShiftPose`, `ShiftGround`). Only the input and the output
  move.

### Was a living body simulated with weight 0?

No. A slot is taken only at a death (life 0 to 3, or to 2 with the mod's killing hit). Living
people's jobs go through the same hook (`OnPoseJob` is called for every job but Jin's and
horses'), so a living man's pose **can** be written there, the same way as a corpse's. That is
what the live ragdoll below uses.

## 2. The game's own knock-downs (static, `GhostOfTsushima.exe` v1053.9.1110.1020)

- **There is no ragdoll in the game.**
  - "ragdoll" appears nowhere in the exe, as ASCII or as UTF-16.
  - There are no physics middleware names (no Havok `hkp`/`hka`, no PhysX).
  - The only "Jolt" is the animation node `CAnimJolt`.
- **Knock-downs are animations, played by the stun skill:**
  - Asset kinds, from the resource-kind name table at `+0x17B8A18`: `ANIMATION_TUMBLE`,
    `ANIMATION_STUMBLE`, `ANIMATION_FALL_DOWN` (data `SAnimFallDownData`) and
    `STUN_ANIMATION_MAP` (`CStunAnimationMap`), with `NEW_STUN_SKILL` (`CNewStunSkill`, controller
    mode 17 "NewStun").
  - **Stun kinds** (table at `+0x17BCAD0`): 0 Flinch, 1 Stumble, 2 **Throw**, 3 Drown,
    4 Immobilize, 5 Wounded, 6 Recover, 7 Dismount. "Throw" is the knocked-off-his-feet kind.
  - The get-up is part of the clip (CAnimFallDown's data). There is no separate "get up" call.
- **What sets them off:**
  - Perks and gadgets: `KnockDownGrenade`, `KnockDownStickyBomb` (with
    `StickyBombKnockdownRadius`), `ThrowKnockdown`, `WindKickKnockdown`, `WaterFinisherKnockdown`,
    `GuardedKnockdown` and `HeavyBoltKnockdown`.
  - An affect bit `KnockedDown` (2, after `Staggered` 1; names at `+0x830270`).
  - A hit-reaction flag `DebuffKnockDown` 0x1000000 (names at `+0x82B3A0`).
- **A correction for RAGDOLL.md and RE-NOTES.** The hit record's flag `0x1000000` at `+0x90`
  (set in `+0x84B610`) is **not** DebuffKnockDown. It is copied from the request's bit `0x10`,
  which the place call `+0x859BA0` sets with the point, speed and out (request `+0x60..+0x8F` to
  hit `+0x170..+0x19F`). Every mod hit already carries it. The reaction flags live in another
  object, as RE-NOTES suspected.
- **The outcome codes** that `EnemyReaction` can play (`+0x17BB4B0`) are 0 Damage, 1 Break, 2 Kill,
  3 Stun, ... 9 Blocked, 10 Reversed, 11 PerfectReversed, 12 Punished. None of them is a
  knock-down. A knock-down is a **Stun** whose stun-map row picks the Throw/FallDown clip, and
  that row is chosen from the hit (its tags and kind), not by a code the mod can pass today.
- **Leads, not done:**
  - Log the action resource ids (`[resource+0x18]`, `EnemyReaction.h`) while the game knocks men
    down: a sticky bomb, the Wind kick, a heavy bolt.
  - With the Throw/FallDown resource's id in hand, `EnemyReaction`'s path (`+0x9EBC40`, the
    sequence, `+0x9EF590`) could start the game's own fall-and-get-up on the punched man. That
    gives the full knock-down with a real get-up. The live ragdoll would then ride on top of it
    instead of on top of the Stun.

## 3. What was built (`research/live-ragdoll`, from `test/rolling-18`)

### a. The local frame (the probe's drift), for every ragdoll

`RunJob` sets the anchor at the first job. The clip pose, the pose before, the ground and the blow
go into the solver shifted by minus the anchor, and its pose comes out shifted back.

### b. The rig's own parent table (the writes' blocker)

When the job's table is not the rig's, `ReadTree` looks through the rig header
`[[def+0x190]+0x18]`, the first 0x100 bytes, for a pointer to a parent table of the rig's count.
It can be int32 or int16 (`RagdollDrive.h ParentsFrom`), and it must be a tree in order **and** fit
the roles (`Owners`). It only reads. The log says where it was found:

`the tree read from the rig's header +0xNN (int16 at ...)`

Or it says that none was found, and then nothing is written, as before. This is a guess at where
the game keeps it. The next probe run tells.

### c. The live ragdoll (`ragdoll.txt` word `live`)

- **When it starts:** a head punch that knocks him down (`HeadKnock.h Result::Knock`, after his
  reaction or knock-back started) calls `ragdoll::StartLive`.
- **The waiting list:** it queues him (up to 4). The next camera update takes him into a slot,
  with the same gates as a death: Jin's hashes, his rig mapped, his palette, the cap. It casts the
  3x3 ground grid with the game's ground filter.
- **What runs** (`LiveRagdoll.h`):
  - The living tuning: the drives never fade and keep following **his own clip** at 0.5 of k0. A
    soft root drive (2e4 N/m, 2e4 N m/rad) keeps the pelvis on the clip's. Joint damping is x6, so
    the sway dies.
  - The punch's impulse at the point where the fist met his head (20% spread over the body): the
    fist's velocity held between 3 and 10 m/s × 3 kg × `hit`, at most 60 N s. If the fist's way is
    not known, the push goes from Jin to him.
- **What is seen:** the clip blended into the ragdoll by an envelope: 60 ms in, `live_hold` 0.45 s
  at full, 450 ms out. At the end the weight is 0 and the slot is given back: "the live ragdoll is
  over".
- **The get-up:** the game's own clip, which never stopped. The punched man is never left lying
  where the game thinks he stands.
- **The fallback stays:** his Stun reaction and the 1.5 m knock-back are unchanged. Without
  `live`, or with any gate refusing, they play alone.
- **If he dies during it,** the slot is let go, and the death watch judges him as any corpse.
- **What it writes:** with `probe` it is only simulated and logged. With `on` it writes through the
  same checks as a corpse: the tree, a sane pose, and the write-stick check.
- **In the log:**
  - `ragdoll: X LIVE (a head punch): TAKEN ...` or `NOT taken, why`;
  - `ragdoll: X (LIVE) at ...`;
  - the `head punch:` line ends with what the live ragdoll did.

The selftest (`live_ragdoll_selftest`, 56 checks) runs a living man punched sideways at 7 m/s:

| Measured | Result |
|---|---|
| Head, at most | 12.1 cm (0.6 cm unpunched), the punch's way first |
| Chest | 4.0 cm |
| Pelvis | 1.4 cm |
| Seen, in the last 150 ms | 1.4 cm off the clip |
| Seen, at the end | 0.00 cm |

### What it is not

**It is not a fall to the ground.** That needs the game's own Throw/FallDown clip under it (section
2's lead). A ragdoll that falls while the game's clip stands would have to blend from lying to
standing: a levitation. So the live ragdoll is the head and trunk thrown by the punch over his
Stun, and the full knock-down is the next step.

## Headset steps

1. **Probe again first:**
   - `ragdoll.txt` = `probe live`. Kill 2-3 enemies and punch 2-3 hard in the head.
   - The log must have:
     - `ASLEEP` within a few seconds of each death, and the pelvis within about 1 m of the clip,
       not hundreds of metres;
     - the tree line (`the tree read from the rig's header` or `none in the rig's header`);
     - one `LIVE ... TAKEN` per knock-down head punch, released after about 1 s with "the live
       ragdoll is over".
2. **If the tree was read:** the write test, `ragdoll.txt` = `on`. Kill 2: the death ragdoll and
   `the write STICKS`.
3. **Then `on live`:** punch heads. Watch for:
   - the head and trunk thrown the punch's way, and back over about half a second;
   - no pop in or out;
   - his Stun and knock-back still playing.
4. Bring back `tsushimavr.log` (`ragdoll:`, `head punch:`).

## Files

| File | What it is |
|---|---|
| `src/game/LiveRagdoll.h` | The pure part: envelope, tuning, punch impulse, start |
| `tests/live_ragdoll_selftest.cpp` | Its selftest, with the local frame, `ParentsFrom` and the `live` words |
| `src/game/RagdollDrive.h` | `live` and `live_hold`; `ParentsFrom`; `AnchorOf`, `ShiftPose`, `ShiftGround` |
| `src/game/RagdollGame.cpp` | The anchor in `RunJob`; `RigParents` and `ReadTree`'s fallback; `Take` (one slot setup for a death or a live man); `StartLive`, `TakeLive`; live slots in `Follow` and `Arm` |
| `src/game/RealHit.cpp` | `HeadPunch` calls `StartLive` after a knock-down |
