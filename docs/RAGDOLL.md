# Deaths and the ragdoll (2026-12-06)

The owner wants deaths that feel physical instead of "the potato bag drop". The research is
`build/housekeeping/captures/PHYSICS-RAGDOLL-RESEARCH-2026-12-06.md`, part B. Its findings:

- **Ghost of Tsushima has no ragdoll.** A death is a canned animation (`CDeadSkill`,
  `CAnimFallDown`, the reaction flag `FallDownDead`). Then the last pose is bent onto the
  ground (`DeathPoseJointWarp`, ground matching, "drape over phys"). That bend is the potato
  bag.
- So there is nothing to tune. The plan has two steps:
  1. **cheap:** make the mod's killing hits pick the game's stronger death animations
     (`death_anims.txt`, below);
  2. **the ragdoll:** our own active ragdoll of about 14 bodies, written into the enemy's
     model-space pose at the pose hook `+0xB2E6AC`. The mod already edits Jin's pose there.

Step 2 depends on things nobody has measured. `death_probe.txt` measures them in one bout.

## Phase 1, as built (branch `feat/death-probe`)

### `death_anims.txt`: the cheap fix (on without the file)

This applies only to the mod's own killing hits (`RealHit.cpp` `Meet`, when its damage kills).
Kills that go to the game's X or finishers are not touched. Such a hit now carries:

- **The blade's real speed**, up to `cap` (3000 cm/s by default) instead of RealHit's 1287 cm/s
  (`kFastest`). The game's own place call `+0x859BA0` keeps it at request `+0x70`.
- **`out` against the swing** (`-motion / |motion|`, always 1 long), instead of the ray's
  normal. In 4 of the 5 game hits checked, the game's own `out` was against the motion
  (RE-NOTES "A sword's request"). The ray's normal is only roughly that.
- **Jin's heavy attack's reaction tag**: the hash in his katana's ability row `522BABA1B8C7943C`
  (`HeavySwing.h`), read through `enemydefend::HitTag`. It goes on as the defend tag, so the
  mod's damage and block amounts are put back after it (bout 29: other tags dropped the
  damage). `tag light`, `tag none` or `tag <16 hex digits>` choose another.

The words are `off`, `cap 4000`, `out normal|swing` and `tag heavy|light|none|<hash>`.
Each shaped hit logs `death anims: the mod's killing hit on X: N cm/s (was M), out ...,
tag ...`. The probe prints the same with the death it led to.

**Not done: `FallDownDead` (reaction flag 0x10).** The hit request's setup `+0x84BA70` zeroes
request `+0x90..+0x9F`, and no request setter writes there. The `or [rcx+0x90], flag` setters
(`+0x84CD5E`, `+0x84DCCE`, `+0x85A8DA` and others) check `[rcx+0x28]`, not the request's
`[rcx+8]`. So they write another object, the hit record or a reaction. The flag cannot be put
on the mod's request. That is a lead, from disassembly.

### `death_probe.txt`: the probe (off without the file)

It only reads, except for `write`. For each enemy within `range` (15 m) whose life state
`+0x3DFC` goes from 0 to 2 or 3, it logs:

- **The killing hit:** the mod's (its blade speed, the speed and direction the hit carried, the
  part by height, damage, power and what `death_anims` did), or "the game's" when the mod had
  no real hit on him in the last 2 s.
- **His life state** over time (0→2, 2→3, with times), `CORPSE_KIND` `+0x3EB8`, his place and
  velocity, and how far his root moved along the hit.
- **His pose job.** It is looked for as `[person+0x278] + 0x40`, Jin's way. If no job writes
  there within 0.3 s, it is looked for by place (a job whose world matrix is within 60 cm of
  him), and the log names the candidates.
- **The joint count**: the job's `[rbx+0xF8]` and the rig's `[def+0x190]→[+0x18]+0x18`.
- **Key joints at 30 Hz for 4 s**, from the hook's model pose times the job's world matrix:
  pelvis 3, abdomen 5, chest 10, head 17, hands 513 and 561, feet 597 and 618 on Jin's 655-joint
  rig. On another rig they are spread over it. The samples go to `death_trace.csv` in the game
  folder, with his root, the palette's pelvis and his weapon.
- **When the pose stopped moving**: the last sample where a key joint moved more than 0.5 cm.
  That is the animation's end, a lead. Then the pose jobs per second until the end of `watch`
  (30 s more), or until he is gone.
- **Whether the palette is the hook's pose times the world matrix** (pelvis within 1 cm). If
  not, something after the hook (the Ap warp or the drape) changes the pose.
- **Action ids** (leads), whenever they change: his action counter `+0x16D0` (Jin's field) and
  the action at `[+0x2F8]+0x660`. It counts only when that action's owner `+0x38` is him; its
  resource is `+0x28` and the id is `[resource+0x18]`.
- **His drawn weapon** (`[+0x9C8]+0x2B8`), at 30 Hz: parent `+0x38`, motion kind `+0x33C`
  (`+0x300+0x3C`, checked in `+0x9E4770`), place `+0x150` row 3, velocity `+0x1E0` and spin
  `+0x1F0`, and `+0x370` once. The log gives when it was let go and when it became Dynamic, the
  gravity from the slope of its vertical speed, bounces, the fastest speed, the spin, the drop
  and when it came to rest.
- **`DROP_GADGET`** (`+0xB0C490`, a log-only hook at its start, byte-checked and in
  `tools/signature_targets.txt` as `DropGadget`): every drop while a death is traced, with the
  holder, owner, kind and caller.

The optional write test, `write 20`: once a traced corpse has been still for 0.5 s (and more
than 1 s after the death), the hook raises his whole model pose by 20 cm for 1 s. The log says
how many writes were made, and whether the palette's pelvis came out 20 cm above the hook's
pose (the write stuck) or not. Watch the screen: the body should float up for a second, with
no pop when it comes back down and no pop at the edges of the view.

Other words: `range 15` (m), `seconds 4`, `hz 30`, `watch 30`, `max 6` (traced at once, up to
8), and `no_csv`.

### What to run in the headset

1. Put `death_probe.txt` in the game folder, empty. Leave `death_anims.txt` out, so the cheap
   fix is on.
2. Kill 6-10 enemies:
   - some with hard real swings (the mod's kills);
   - some with the game's X finishers;
   - at least one archer or a kill with the bow, if possible;
   - one where the body falls on a slope or steps.
3. Then `death_anims.txt` with `off`, and kill 4-6 more with similar swings. That is the A/B:
   do the deaths look different?
4. Then `death_probe.txt` with `write 20`, and kill 2-3 more. Watch whether the corpse floats up
   20 cm for a second about 1-3 s after it lands.
5. Bring back `tsushimavr.log` (the `death:` and `death anims:` lines) and `death_trace.csv`.

## What the probe must answer before the ragdoll phase

The ragdoll (research B.4 (d), B.5 B2-B3) is only worth building if these come out right. Each
question names the log line that answers it.

1. **Do corpses keep getting pose jobs after the death animation ends, and for how long?**
   This is the one that decides it. If jobs stop, our pose cannot be written at the hook, and
   the ragdoll needs another place (the world palette at `+0xB2E7F9`, or keeping the job alive).
   - `death: X done ... N more pose jobs in T s (R/s); the last at S s, D s after the pose last
     moved`
   - `death: X at N s: M pose jobs since ...`
2. **Is his job at `[person+0x278]+0x40`, as Jin's is?** Otherwise, what job is his?
   - `his pose job is looked for at`, or `jobs near him: ...: following ...`
3. **Do enemies share Jin's 655-joint rig?** Armoured, Mongol, brute? The ragdoll's 14 bodies
   use Jin's joint numbers.
   - `rig N joints (as Jin's)`, and the job's count.
4. **Does anything change the pose after the hook?** The Ap warp, `DeathPoseJointWarp` and the
   ground match are the suspects. If they run after the hook, they fight our pose.
   - `palette = model x world in A of B samples (most C cm apart)`
5. **Do writes at the hook stick on a corpse, on screen and in the palette, without culling
   pops?**
   - `the write test: ... the write STUCK` and the owner's eyes (`write 20`).
6. **How long are the death animations, and does the root move?** That sets when the ragdoll
   takes over, and whether it starts from a moving or a still body.
   - `the pose moved until T s`, `root moved N cm (M along the hit)`, the CSV.
7. **Does the cheap fix change the deaths?** The A/B: the same swings with `death_anims.txt`
   off and on. Faster and directional hits should give spins, knockbacks or head snaps instead
   of the slump. If they do, the ragdoll's impulse may start from the game's own reaction.
   - `death anims:` lines, the action ids and the root's move along the hit, and the owner's
     eyes.
8. **Which death did the game choose?** Through the action-id leads. If they never change at
   a death, the chooser has to be found another way (research B.7: the damage step around
   `+0x84C3D3` and `+0x851236`).
   - `action changes: ...`
9. **How do the game's own loose weapons fall?** This one is also for part A, the weapons.
   - Is the weapon let go and made Dynamic at death, and through `DROP_GADGET`? Its gravity, its
     bounces, its rest.
   - `death: X's weapon ...: let go at ..., Dynamic at ...; gravity N cm/s2; K bounce(s)`
   - `DROP_GADGET(...) from +0x...`
10. **How many deaths come at once in a fight**, and how far away? The budget is 4-6 live
    ragdolls. The probe's `max` and the `NOT traced` lines show how often more die together.

If 1, 2 and 5 come out yes, the ragdoll goes ahead as research B.5 says: B2, the pure XPBD core
with selftests, then B3, the game's side, on this probe's code. If 1 comes out no, the next
probe is the job's scheduling: what stops a corpse's job, and whether the world palette at
`+0xB2E7F9` can be written instead.

## Phase B2, as built (branch `feat/ragdoll-b2`): the core

Bout 227 (`build/housekeeping/captures/DEATH-TRACES-2026-12-07.md`) answered questions 1 and 2:
yes. A corpse gets one pose job per frame for as long as it exists, at `[person+0x278]+0x40`.
Question 3 came out no: enemy rigs have 653, 637 or 641 joints, not Jin's 655. Question 5 (the
`write 20` test) was not run. So B2 went ahead; B3's write side waits.

`src/game/Ragdoll.h` (the solver) and `src/game/RagdollRig.h` (the rig maps and the reader) are
pure headers: no game memory, no threads, no clocks, no allocation, no globals.
`tests/ragdoll_selftest.cpp` tests them with 149 checks.

### What it provides

- **12 bodies**, as capsules:
  - pelvis (hip to hip), abdomen, chest, head (neck to skull, plus 8 cm);
  - upper arms and forearms (the hand carried, plus 8 cm);
  - thighs and shins (the foot carried, plus 3 cm).

  Masses use research B.4's shares of 85 kg. The skull, hands and feet ride on their bodies.
- **XPBD** (Mueller et al. 2020): 8 substeps with one solve each.
  - Joints are positional, solved twice per substep.
  - **Limits:**
    - cone and twist: spine joints 30° / ±20°; neck 50° / ±60°; hips a 70° cone tilted 45°
      forward (115° forward, 25° back) / ±35°; shoulders a 95° cone tilted out and forward /
      ±70°;
    - hinges: knees -3..150°, elbows -3..145°.

  Each body's frame is anatomical and built from the joints' places at the start. So no rig's
  bone axes matter, and the selftest gives every joint an odd rotation to prove it.
- **The ground:** a plane, a height field of up to 8×8 points (bilinear), or a callback.
  - Static friction 0.9 and dynamic 0.7.
  - Restitution 0.05, only for fast hits, so bodies rest.
- **Self-collision** between capsules that are not neighbours. A pair already touching in the
  first pose keeps that depth, never deeper, and the allowance shrinks as it comes apart: no
  pop.
- **Damping:** air, plus a damping per joint (the spine the most). **Sleep** after 0.5 s still,
  once the drives are off. A hit wakes it.
- **`Init(now, &before, dt)`:** the world pose, plus the pose `dt` earlier for every body's
  velocity and spin. The root's motion is in it because both are world poses. Speeds are capped
  at 25 m/s.
- **Drives toward the clip** (`SetTargets` every job): k0·exp(-t/τ).
  - τ is 0.15 s for the legs, 0.20 for the arms, 0.25 for the trunk and 0.35 for the neck, so
    the knees buckle first and the head lolls last.
  - All drives are off at 0.8 s.
  - An optional root drive pulls the pelvis to the clip's world place. It is off by default,
    so the body falls from the start.
- **The killing blow:**
  - `KillImpulse` = the blade's velocity × 4 kg × 0.6 × power, at most 200 N s.
  - `ApplyHit` puts 30% of it into the whole body by mass, and 70% at the point, into the
    nearest body.
- **Blending:** `BlendWeight(t, ms)` is a smoothstep from 0 to 1 over N ms. `BlendPose(anim,
  ragdoll, w)` blends role by role.
- **Safety:**
  - A dt of 0, below 0 or not finite does nothing (pause, cutscene).
  - A dt over 50 ms is cut, with no catch-up.
  - A step that makes a NaN is undone, and the ragdoll reports failed (B3 then gives the body
    back to the game).
- **Rig maps** (`RagdollRig.h`):
  - `kJinRig` (655) and the placeholders `kRig653`, `kRig637` and `kRig641` (all -1);
  - `FindRig(count)` returns only a complete map;
  - `MapByHash(hashes, count, kRoleHash, ...)` builds a map from joint hashes. `kRoleHash` is
    all 0 until B3 logs Jin's.
- **The reader's pure part:** `ReadPose(joints, count, world, rig, 0.01f, &pose)` takes the hook's
  model-space joints (16 floats each, rows X, Y, Z, place) times the job's world matrix, and turns
  cm into m. It accepts a scaled world matrix. It refuses a wrong count, an unmapped rig, a NaN
  or a mirror.

### What the selftest shows (2026-12-07, Release, this PC)

| Case | Result |
|---|---|
| Full drives and the root drive, 3 s | pelvis 0.5 cm, head 0.6 cm, hands 1.0 cm at most; the knees follow a 60° clip bend to 60-61° |
| Limp, dropped 1 m and tipped | energy never above the start, no quarter second gains; 1673 → 95 J; 0.5 cm deepest; joints 0.4 cm apart at most; limits +1.1°; asleep at 3.1 s |
| 30 random hits of up to 52 N s | hinges +0.5°, cones +1.9°, twists +0.9° over; the least bend -3.5° (knees never backwards) |
| A 25 m/s cut at the chest, power 1 | he topples backwards: head 2.1 m behind, lying. From behind: forwards 2.2 m. No blow: he folds 0.7 m back |
| Power 0.5 / 1 / 2 | pelvis kicked 0.11 / 0.21 / 0.42 m/s; a 1000 m/s blade at power 5 is capped (0.71 m/s) |
| 45, 60, 72, 90, 120, 144 Hz | no energy gain; 0.3-0.9 cm deepest; joints ≤ 0.5 cm apart; asleep at 1.8-2.6 s; the pelvis rests at the same height (2 cm) |
| A 0.25 s hitch, and 4 fps for 6 s | cut to 50 ms, sane |
| 20° slope | settles; slides 0.4 cm in 2 s more |
| A 30 cm step in a height field; a callback | settles on it; the callback matches the plane |
| Mushin's x0.10 (ten jobs of 1/900 s) | the head goes where one job of 1/90 s puts it, within 6% of its 79 cm travel |
| Self-collision | a shin across the other leg: 11 cm deep without, 0.2 cm with; a forearm across the belly: 16 cm without, 0 with |
| Determinism | the same inputs give the same bits, with another ragdoll stepping in between |

### The budget

- **5.3 µs per body** at 8 substeps with self-collision: 63 µs per awake step of one ragdoll.
- Without self-collision it is 4.7 µs per body. With 4 substeps it is 2.8.
- Six live ragdolls at 90 Hz cost about 380 µs a frame on the game's thread, about 3.4% of
  11.1 ms. Asleep, a ragdoll costs nothing but its pose copy.
- For B3: 4 substeps beyond about 10 m, and sleep, keep a Mushin chain of 5 corpses cheap.

### What B3 needs from the game

1. **The rig maps for 653, 637 and 641** (the table below): the joint of each role.
   - The best way is by hash. Log Jin's 17 role joints' hashes once (the dismember probe reads
     hashes at `kRigCheck` the same way) into `kRoleHash`. Then `MapByHash` maps each enemy rig
     at its first death and logs the result.
   - Or fill the table from a palette dump of each rig, as `docs/BONE-MAP.md` was for Jin.
2. **The pose:** at `OnModelPoseDone`, read the job's model joints (rsi, 0x40 apart), its world
   matrix (`[rbx]..[rbx+0x30]`) and its count (`[rbx+0xF8]`), then `ReadPose`. Keep the
   frame before: Init takes velocities from two frames and the world clock's dt between them.
3. **When to start:** at the kill (life 0→3, or 2/3 within 300 ms of a real hit), not at the
   clip's end. The clips run 2.5-4.5 s and carry the root up to 1.3 m. The drives show the
   clip's start, then give way.
4. **The killing hit:** its point (world, m), the blade's uncapped velocity (m/s, before
   `kFastest`) and DamagePower's power. Mushin's dash strikes must reach `NoteHit` first
   (DEATH-TRACES section 0).
5. **The ground:** at the start, a 3×3 grid of rays 1.2 m apart around the pelvis into a
   `Ground::Field`, then a few rays a frame under the lowest bodies (`SetGround`), or a callback
   over `GroundRay`.
6. **The world's clock:** dt from it (Mushin's x0.10 included). Call `Step` only when a pose
   job came; nothing integrates across a pause.
7. **The write (after `write 20` sticks):**
   - for each body's joint: model = GetPose's joint × inverse(job world), × 100 for cm;
   - every other joint goes with its nearest body ancestor's new × old⁻¹ (the subtrees are
     contiguous index ranges);
   - write every job for the corpse's life (asleep, it is a copy), or the game's last pose
     comes back.
8. **Caps and gates:** 4-6 live (bout 227 saw 5 at once); none beyond 30 m. Off for cutscenes,
   finishers' pair moves, allies, animals and horses.
9. **The hands start empty.** The game drops the weapon itself about 0.14 s after the death, so
   the ragdoll holds nothing.
10. **Gravity:** the game's loose weapons fall at 12 m/s², not 9.81. `Config::gravity` is
    9.81; B4 tunes it by eye.

### Rig maps to fill (B3)

| Role | Jin 655 | 653 (Mongols, Halberdman, FlashGrenadier) | 637 (bandits) | 641 (bandit skirmisher) |
|---|---|---|---|---|
| pelvis | 3 | ? | ? | ? |
| abdomen | 5 | ? | ? | ? |
| chest | 10 | ? | ? | ? |
| neck | 12 | ? | ? | ? |
| head (skull) | 17 | ? | ? | ? |
| left upper arm | 499 | ? | ? | ? |
| left forearm | 505 | ? | ? | ? |
| left hand | 513 | ? | ? | ? |
| right upper arm | 546 | ? | ? | ? |
| right forearm | 553 | ? | ? | ? |
| right hand | 561 | ? | ? | ? |
| left thigh | 595 | ? | ? | ? |
| left shin | 596 | ? | ? | ? |
| left foot | 597 | ? | ? | ? |
| right thigh | 616 | ? | ? | ? |
| right shin | 617 | ? | ? | ? |
| right foot | 618 | ? | ? | ? |

Jin's column is from `docs/BONE-MAP.md` and `Dismember.h` `kBones`. The other columns go into
`RagdollRig.h` `kRig653`, `kRig637` and `kRig641`. A rig is used only once every role is filled.

### Known limits (for B4 and B6)

- The frames come from the joints' places in the first pose. A body that starts deeply bent gets
  its limit centres a little off. The limits are wide enough for that.
- The clavicles, the neck links 13-16 and the spine joints 4 and 7 are carried rigidly.
- There are no walls or rocks yet, and the feet are not bodies.
- The values (τ, impulse share, friction, limits) are first guesses for B4's tuning with the
  owner.

## Files

- `src/game/DeathProbe.h`: the words, the hit's shaping, the key joints, the pose's motion,
  the weapon's fall, finding `DROP_GADGET`. It is pure, and `tests/death_probe_selftest.cpp`
  tests it, with the pinned exe's bytes when the exe is there.
- `src/game/DeathProbeGame.cpp`: the watch, the traces, the pose hook's side (it is called from
  `CameraProbe.cpp` `OnModelPoseDone` for every job that is not Jin's or a horse's, and costs
  one atomic load while nothing is traced), and the `DROP_GADGET` hook.
- `RealHit.cpp`: the raw blade motion is kept before the 1287 cap, `ShapeKill` runs before the
  mod's killing `MakeHit`, and `NoteHit` is called next to dismember's.
- `src/game/Ragdoll.h`: the ragdoll's core (B2): the bodies, the XPBD solver, the drives, the
  ground, the killing blow, the blend.
- `src/game/RagdollRig.h`: the rig maps (Jin's, and the enemy rigs to fill), mapping by hash, and
  the reader from the pose hook's buffers.
- `tests/ragdoll_selftest.cpp`: their selftest, with the numbers above and the time per body.
