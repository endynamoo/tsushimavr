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

## Phase B3, as built (branch `feat/ragdoll-b3`): the game's side

`ragdoll.txt` (off without it). Words: `probe` (the default with the file: simulate and log,
write nothing), `on` (write), `off`; `max 6` (live ragdolls, 1-6; 4 before 2026-12-11; bodies in pieces, slice.txt, are not counted), `range 30` (m), `blend 150`
(ms from the clip to the ragdoll), `gravity 9.81`, `substeps 8`, `stall 250` (ms without a job
that counts as a stall), `hit 1` (the blow's impulse, x), `quiet`, `live` and `live_hold 0.45` (a hard head punch
ragdolls a living enemy for a moment: [LIVE-RAGDOLL.md](LIVE-RAGDOLL.md), which also has the
probe of 2026-12-08 and its two fixes). Any change of the file gives
every live body back to the game.

### What it does

1. **Jin's role hashes.** Once per Jin, his rig's joint hashes at `kJinRig`'s 17 roles are read
   and logged (`ragdoll: Jin's role joint hashes ...`). That line fills `RagdollRig.h`
   `kRoleHash` later; until then they are learned at run time.
2. **The death.** The camera update watches the hostile people within `range` (as the death
   probe does). Life 0 to 3 or 2 to 3 (never 2: "Downed is not dead", below) is a
   death. Not taken (logged with the reason): a finisher's pair move on him
   (`realhit::Finishing`), the cap, too far, Jin's hashes not known, his rig not mapped.
3. **His rig** is mapped by hash (`MapByHash` with Jin's hashes) and logged once per rig:
   `ragdoll: the N-joint rig ... MAPPED by Jin's hashes: pelvis 3, ...` or `NOT mapped`.
4. **The ground**: a 3x3 grid of `CastSolid` rays, 120 cm apart, around his feet (the ground
   flags, as a dropped item's), then again under the pelvis once it moved 60 cm (not asleep).
5. **The pose hook** (`OnPoseJob`, after the death probe's): the slot's job (`[person+0x278]
   + 0x40`) is read whole (model joints, world matrix, count), `ReadPose` gives the clip's
   world pose. The first job is kept; the second inits the ragdoll with the velocities between
   them and puts the mod's killing blow in (`ApplyHit`: its point, the blade's motion, its
   power). Then each job: the drives follow the clip until 0.8 s, `Step` by the world's dt
   (`RagdollDrive.h Clock`: the gap between jobs times the game's time scale `+0x149EE00`;
   nothing across a stall or a pause, never a catch-up), `GetPose`, and the clip blended into
   the ragdoll over `blend` ms.
6. **The write** (`on` only), every job for the corpse's life:
   - the rig's tree, the first that fits: the job's parent table `[job+0xB0]` (int32, else
     int16) when `[job+0xF4]` is the rig's count (it is a rope's table on enemies: 4 entries);
     a table in the rig's header (never found); else **the roles' blocks by Jin's names**
     (`RagdollDrive.h BlocksByName`, 2026-12-11, below). It must be a tree in order and fit the
     roles (each body's joint under its parent body's, the skull, hands and feet under theirs),
     and at most one owned joint in 50 may lie over 150 cm from its role's joint on the first
     pose (`FarOwned`). Otherwise nothing is written and the line says why; the ragdoll is still
     simulated for the log;
   - each role's move `W x Old^-1 x New x W^-1` (model space, cm) is applied to every joint it
     owns (the nearest role at or above it: fingers go with the hand, the head's joints with
     the skull). Joints above the pelvis keep the clip;
   - the result must be finite and within 6 m of his root, or the body goes back.
7. **The write check** (the `write 20` question, built in): the camera update compares the
   palette's pelvis with the pelvis written. After 10 checks it logs `the write STICKS` or
   `does NOT stick`; a write that does not stick gives the body back.
8. **Fail safe.** A NaN in the solver, a joint count that changes, an unreadable job, a bad
   tree, a write that does not stick, the person gone or alive again: the slot is released with
   the reason (`ragdoll: X released (...)`) and the game's own pose comes back. An asleep corpse
   beyond `range` gives its slot to a new death.

The per-second line: `ragdoll: X at T s (world clock): jobs, steps, writes; the clip's weight;
his pelvis N cm from the clip's; ASLEEP or moving; us a step`.

`src/game/RagdollDrive.h` is its pure part (the words, the gates, the tree and owners, the
role moves, the clock, the ground grid, the write check, the blow's units);
`tests/ragdoll_drive_selftest.cpp` tests it with 84 checks, among them the whole round on a
synthetic 30-joint rig (read through a turned, moved world matrix, simulated, written, read
again: the blend within 0.1 mm, fingers riding their hand). `src/game/RagdollGame.cpp` is the
game's side.

### Headset steps (B3)

1. **The write test first** (question 5): `death_probe.txt` with `seconds 8 write 20`, no
   `ragdoll.txt`. Kill 2 or 3 (one real swing, one finisher). Watch the body float 20 cm for
   1 s, 1-3 s after it settles. The log: `the write test: ... the write STUCK`.
2. **Probe:** `ragdoll.txt` empty (or `probe`). Kill 4-6 of mixed classes (a 653-joint Mongol,
   a 637-joint bandit). The log must have Jin's role hashes, one `MAPPED` line per rig, `the
   tree read`, `TAKEN` per death and the per-second lines. Nothing changes on screen.
3. **On:** `ragdoll.txt` with `on`. Kill 4-6 with real swings, and one in Mushin. Watch: the
   body should fall with the blow, not slump; no pop at the start (the blend) or when it
   settles; nothing stretched (hands, head, feet). The log: `the write STICKS`, `ASLEEP`, no
   `released` before the body is gone.
4. Bring back `tsushimavr.log` (the `ragdoll:` and `death:` lines) and the recording.

### Enemy weapons E0 (`enemy_weapons.txt`), fed by the same deaths

Off without the file; read only. At a death within `range` (15 m) his things are listed
(`eweapon: X died with N thing(s), drawn W; weapon objects: ... joint J at x y z in its frame`,
the game's grip), and each weapon among them is followed: once it is let go or Dynamic, one
line with its type and class, box and length, handle (the origin), blade way, parent, joint,
local place, drop group (`def+0x340`, -1 despawns), collision parts and motion kind; then
`at rest`, `moved again`, `GONE`, a line every `every` s (1) for `watch` s (120), and `STILL
THERE ... after Jin was N m away`. With `pull`, every grip press near a loose one logs `pull: the
right grip SEES enemy weapon W ...: it WOULD be pulled` or why not; nothing is taken (E3 does
that). `src/game/EnemyWeaponProbe.h` (pure) and `tests/enemy_weapon_probe_selftest.cpp` (37
checks); `src/game/EnemyWeaponProbeGame.cpp` reads the game.

### Enemy weapons E3 (`enemy_weapons.txt` with `take`): a dead swordsman's sword in the hand

`take` (it implies `pull`): the loose enemy weapons are scored with the hand's own loose things
by the weapon system's one pull rule (`weapon::Choose`: at the hand within 20 cm whatever the
aim, else pointed at within 2 m). A sword that wins (katana 7, sabers 8 and 9, the elite sword
49) is that hand's claim, and its grip press takes it: `pull: the right grip TAKES enemy weapon
W (type 8, saber, 120 cm, 9 deg off): forward (...)`. Spears, halberds, axes, maces and shields
are seen but not taken yet (E4, E5). One enemy weapon at a time; a busy hand (the katana, the
tanto, a sheath, a gadget, the bow) takes none, and a hand that holds one takes nothing else.

**How the world object is driven (research H1):** the game's own weapon object is moved, not
hidden behind a copy, so it keeps the game's mesh, light and shadow and needs no game file. On
the game's thread it is made Keyframed (`SetMotionKind +0x9E4770`, found by its bytes, kind 1),
its velocity and spin zeroed (its vtable's +0x178/+0x180, the ammo throw's setters, checked);
then it glides into the hand (the snap within 45 cm, the force pull's law beyond) and is held at
the hand by its def's grip (`Weapon.h FrameFromHand`; the hand at its origin, forward or
reverse by the one grip rule, the last grip from afar). Its place is written every image at
+0x150 (at the game's own scale), +0x120 and +0x110 (when the game's quaternion matches its
rows). Let go, it is made Dynamic again with the hand's real launch (`ThrowRelease.h`, W4):
the game's own drop, so it falls and lies under the game's physics and can be taken again.

**Using it:** held, its blade (from about its guard to its tip) is the first blade for real hits
and blocks, or the second one beside the katana or the tanto (`dual_wield.txt`'s tracks). Its
hits use the katana's weapon object (as the tanto's) at its class's share (`foreign: a real hit
does ...`: a katana and the elite sword 1.0, a saber 0.9, or `damage`); it never starts one of
the game's moves. It lets go when the grip goes up, when the katana or the tanto comes into its
hand, on Jin's death, riding, a menu or cutscene (no place from the pose for 0.5 s), and when
the game changes its motion kind; a despawn ends the hold (`is GONE from the right hand`).

**Fail safe:** a vtable that is not a weapon's, a parent that is not 0, a matrix that is not a
frame, setters that are not the expected ones, `SetMotionKind` not found or not taking: `foreign:
could NOT take W (...): ...; it is left alone`, and nothing is written.

**Words:** `take`, `turn 0` (degrees round its blade in the hand, for its edge), `slide 0` (cm:
the hand up its handle), `damage 0` (of the katana's hit; 0 its class's). **Not yet:** the
held weapon does not stop at walls or Jin's body (the `WeaponCollide.h` slots are the katana's
and the tanto's), no two hands on it, no weight trail; spears and the rest (E4, E5).
`src/game/ForeignWeapon.h` (pure), `tests/foreign_weapon_selftest.cpp` (74 checks),
`src/game/ForeignWeaponGame.cpp` (the game's side), `CameraProbe.cpp` `ForeignPull` and
`PoseForeign`.

**In the headset:** `enemy_weapons.txt` with `take`. Kill a swordsman (a bandit skirmisher has a
saber); wait for his sword to drop. (1) Grip at it within 20 cm: it snaps into the hand. (2) Drop
it, point at it from 1-2 m and grip: it flies to the hand. (3) Hit an enemy with it, block an
attack, parry one. (4) Throw it: it flies and lands under the game's physics. (5) Draw the katana
with the other hand and fight two-handed; draw it with the holding hand: the sword drops. Read
the `foreign:` and `pull: ... TAKES` lines; `held in the right hand: the game's +0x150 was at
most N cm from the place written` says whether the game keeps the writes (0 cm: it does).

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

## 2026-12-11: the writes' blocker found, and the throw

**Why nothing was written.** The live test of 2026-12-11 (13:34-13:36, `on live hit 2.5`): seven
corpses taken on 653- and 650-joint rigs, each with `the job's parent table has 4 entries, not
653` (or `not 650`) `; none in the rig's header: NOTHING will be written`, `0 writes` in all 405
per-second lines, and two deaths `NOT taken, the live ragdolls are at the cap` while the four
slots held corpses that wrote nothing. `[job+0xF4]` = 4 is the rein rope's table (LIVE-RAGDOLL.md),
the header held no pointer to a tree, and the game's real hierarchy was never located.

**The fix: the tree is not needed, only each joint's owner, and that follows from the order.**
Jin's rig is depth-first (GLB skin 13 = the live palette's order, BONE-MAP.md): no parent after its
child, and every role's descendants one block `[role .. last]`: `kJinRoleLast` = pelvis 636,
abdomen 594, chest 590, neck and head 493, the arms 537 and 585, the left thigh 615 / shin 611 /
foot 600, the right 636 / 632 / 621. An enemy's block for a role starts at his role joint and
ends before the first joint after it named as one of Jin's outside Jin's block; his own joints
(a helmet, a beard) go with the block they sit in. Refused: a joint of the block's names outside
his block, blocks that cross, a tree that does not fit the roles, or more than 1 in 50 owned joints
over 150 cm from their role's joint. The selftest rebuilds the log's 653 and 650 rigs (roles at
2, 4, 8, 9, 14, 533, 538, 544, 568, 573, 579, 602, 603, 604, 617, 618, 619, with 37 joints of
their own under the head): every joint of Jin's names owned as on Jin. The log says once per rig
`the N-joint rig's blocks by Jin's names: ...` and per corpse `the tree read from the blocks by
Jin's names (the job's table has 4 entries, not 653), M of 653 joints owned by a role, the farthest
X cm from its role's joint`, then `the write STICKS` (or not: the body goes back).

**The throw** (the owner: "enemies get pushed around with a decent amount of force when they
die"). The blow alone moved the body's pelvis 0.21 m/s for a 25 m/s cut. Now the whole body also
gets `ThrowOf`: 0.8 m/s x (the blow's speed / 8 m/s, held 0.6-1.5) x its power x `hit`, at most
6 m/s, half along the blow and half away from Jin, a quarter of it up. A kill of the game's gets
0.6 x `hit` m/s from Jin. At `hit 2.5` a 10 m/s cut throws him at 2.5 m/s: the synthetic man's
pelvis ends 1.9 m away at gravity 13 (1.2 m with the blow alone). The TAKEN line ends `thrown at X m/s (Y up)`.

**Slots.** The cap is 6 (`max 6`). When it is full, a corpse that writes nothing gives its slot
first, else the farthest asleep one beyond 8 m (`SlotToFree`); an asleep corpse beyond 20 m gives
its slot back on its own (`ReleaseFar`).

### 2026-12-11 14:10: the blow-ups

The first live run with writes (gravity 9.81, `hit 2`): every write stuck, and the owner: "Really
good ragdoll physics", but "one enemy flew off into space when I hit him".
- `49C82882000` (thrown at 2.5 m/s) slid along the ground at about 7 m/s for a whole world second.
  Its pelvis was 61 cm from the clip's at 0.12 s and 490 cm at 1.24 s. It was then given back,
  because a joint was over 6 m from his root. `49C8285F000` was given back the same way at 0.6 s.
  `49C82896000` rose 1 m (z 2158 → 2262 cm) in 0.3 s while hardly moving sideways.
- The two "asleep and over 20 m from Jin" releases (4.6 s and 8.5 s) were not blow-ups. Those
  pelvises lay still, 88 and 182 cm from their clips. Jin had run off (the census at 14:10:20 has
  them 9.5 and 16 m away, and the corpses were the farthest). That release is by design.

**Cause.** The ground's push-out had no limit. The solver moves a body out of the ground in one
substep, and XPBD turns that move into velocity: depth / substep. A 3x3 grid that jumps under him
(a re-cast ray on another man's shoulder or a crate, or a spike that makes a ramp between the
rays) puts a body 0.5-1 m "under" the ground. That came out as tens to hundreds of m/s. The speed
cap (25 m/s) was applied only to impulses, never after a substep. The selftest (the ground raised
1 m under a lying man): the pelvis rose at 95 m/s before the fix and 3.4 m/s after.

**Fix (at the root, then the belts).**
- The push-out undoes this substep's own sink whole (a landing). Anything deeper than 2 cm that
  was already there before the substep comes out at most `maxPushOut` 2 m/s.
- The grid drops a ray hit over 40 cm above the grid's middle hit. It counts as a hole
  (`kGroundSpikeM`).
- Every body is capped at 9 m/s and 30 rad/s after every substep. The first two poses give at
  most 4 m/s (`initMostSpeed`: a snap of the game's is not a velocity).
- The leash: a pelvis over 3 m from the clip's loses its speed away from it, and the rest is halved
  each job (`Ragdoll::Leash`). So a body is calmed, not given back. The release line counts the
  `leash pulls`.
- Gravity is 13 by default (heavier falls; the owner tried 16 live). The throw stays at about
  1.9 m.

### 2026-12-11 14:24: plausible owners ("meshes getting mangled")

Every 653-joint corpse logged `the farthest 165 cm from its role's joint`. That joint (a weapon,
cloth or quiver socket) was moved by a body part it does not sit on, and that stretched the skin.
- On the first pose, a joint more than 60 cm (x the rig's size: pelvis to head against 65 cm)
  from its owner's joint is re-owned to the nearest role within that distance, or left on the
  clip (`ReownImplausible`). The enemy's own joints are judged the same way.
- His joints named as one of Jin's root sockets (outside Jin's pelvis block) stay on the clip. They
  also no longer end a block. The 637-joint bandit rig was refused at 14:26 for that reason (`pelvis,
  joint 633`).
- The tree line now says `(over N cm from it: R re-owned to the nearest role, L left on the clip;
  S root sockets on the clip), the farthest now X cm (joint J)`.
- The 14:26:03 release ("would not be sane" at 0.5 s; no `leash pulls` in its line) ran on the
  build before 0e607cfe. With the leash at 3 m and no owned joint now over about 80 cm from its
  role, nothing reaches the 6 m check.

## 2026-12-17: downed is not dead (`Suffering.h`, `SufferingGame.cpp`)

The owner, bout 368: "End suffering needs to be looked at it seems the rag doll can break end
suffering resulting in an enemy making noise but not being visible to end their suffering."

**What happened [log].** A 150 blow in Mushin into 105 health left 58E4A419000 at life state 2. The
ragdoll took a 2 for a death when the mod's killing hit was behind it. The game kept him alive,
moaning and crawling, while his body was drawn where the ragdoll lay: 73 cm off after 2 s, 1.8 m after
5 s, 5 m at the end (08:10:46), when the 6 m check gave him back. In the logs of 2026-12-16 and 17,
8 men were taken at 2 (79 at 3). All 8 fell to a blow in Mushin or a challenge's chain; 6 were
drawn 1.5 to 5.4 m from the game's place at the most (the other 2 had no lasting writes), and none was
seen to die. Their heads were refused too (`DISMEMBER.md`: downed, not dead).

**Life states** (person `+0x3DFC`, set by `+0x69EE10(person, state, when, hit)`, the time at `+0x3E00`):

| Value | Meaning |
| --- | --- |
| 0 | alive |
| 1 | set by `+0x69EC70` when his `+0x3EE0` reaches 3 while he is alive [static]; never seen |
| 2 | downed: no health, not dead; he moans and crawls, and the game offers End Suffering |
| 3 | dead |

**How the game chooses 2 or 3 [static].** In the damage function (`+0x694180`, at `+0x694B0D`), once his
health is 0, he is dead when the hit's flag `0x00400000` (`+0x90`) is set, or when he may not be wounded
(bit 4 of person `+0x1084` clear, or his roster member says so); else he is downed. The damage step
sets that flag last (`+0x84E860` asks, `+0x857DC0` sets) for a hit tagged Assassination,
FearAssassination, Execute, Ultimate, ExMove, Brutal, Counter, VulnerableStrike, LethalPoison,
InstantPoison or HeadShot, and for any damaging hit on a man already at 2. Jin's plain hits do
not get it, and the mod's hits are plain hits.

**Now:**

1. **The mod's kills are true deaths.** Its specials (through his guard: Mushin's strike, the
   dash-kills, the chain-slash, the Iai Flash, Kage-Kubi), any blow in Mushin or another slow beat, and
   a strike on a man bound by Kanashibari get that same flag, in the hook at the damage function where
   the mod's amounts are made good already. Nothing is written when the game's test at `+0x694B0D` is not
   as expected. A plain swing in real time may still down him: the game's End Suffering is for him.
2. **The ragdoll takes only a 3.** A downed man is followed until he dies, and taken then (2 to 3),
   thrown with 0.35 of the blow's push, or none without a blow: he lies already.
3. **A held body goes back.** If a man with a ragdoll (a live one, say) is found at 2, his pose goes
   back to the game over 0.3 s of real time. If he is still drawn over 50 cm from the game's
   pose for over 1 s, he is put back at once (the safety net). Only a ragdoll moves a whole body, so
   a man without one is where the game draws him.
4. **He can always be ended.** A swing into a downed man asks the game's End Suffering as before. Where
   it cannot play (Mushin, a slow beat, the tanto or an enemy's weapon, the second hand, `finishers.txt`
   off), or the game did not offer it in the last 4 s, the player's own blow ends him.

**The log**, one line for each change:
`suffering: X: a TRUE death asked for ...`, `X is truly dead (life 0 to 3), never downed`, `X is DOWNED, not
dead ... the ragdoll is REFUSED`, `X is downed, not dead, with his body held ...: GIVEN BACK`, `... PUT BACK at
once (the safety net)`, `swing N into the downed X: the player's own blow ends it`, `X's suffering ENDED after
N s by ...: truly dead (life 2 to 3)`. `DOWNED ... ALTHOUGH a true death was asked` would mean the flag is not enough.

Selftest: `suffering_selftest` (51 checks), and the gates in `ragdoll_drive_selftest`.

## 2026-12-18: alive after death (`RagdollAlive.h`, branch `feat/ragdoll-alive`)

The owner: "Make the ragdolls a bit more action dramatic and make it so the ragdoll stays active after
death so you can still dismember them more or move them with collisions."

**What was there [code, logs of bouts 370-381].** A corpse kept its slot for as long as the game kept
him (53 `released (asleep and over 20 m from Jin)`, 13 `his palette is gone or moved`), and slept once
still. Nothing ever touched him again: the mod's real hits skip a man with no health (`Meet`: "no
health"), the dismemberment needs a killing hit, and no impulse reached a slot after its Init. 51 deaths
were `NOT taken, a finisher's pair move has him`, so those corpses stayed the game's for good.

**Now** (all on with `ragdoll.txt` `on`, no new file):

1. **The dramatic death** (`DeathKick`). The throw (ThrowOf) times `impulse` (1.35) along the ground,
   `lift` (0.45) of that up instead of a quarter, at most 6 m/s along and 2.5 m/s up. The blow's own push
   at the point times `impulse`. And a turn of the whole body (`Ragdoll::ApplySpin`): the blow's lever
   about his middle (a metre above his feet) times its way, 1.5 rad/s for a firm cut through a 0.5 m
   lever, times `spin` (1), the blade's speed (held 0.6-1.5 of 8 m/s) and the blow's power (heavy swings
   and two hands are in the power), at most 6 rad/s. A cut across the shoulder topples him along the cut,
   one across the hip twists him. The selftest's man (gravity 16, `hit 2`, a 10 m/s cut at the chest's side):
   see `ragdoll_alive_selftest`'s `drama:` line; bounded under the 3 m leash, no flight.
2. **The corpse stays a ragdoll and can be touched** (`Touch`, every image, the camera update). The
   sources: the katana's and the tanto's blades (`realhit::HeldBladeEnds`), the player's hands (the
   forearm's lower half to 8 cm past the hand) and feet (the shin's lower half to the ankle), read from
   Jin's palette at his 655-joint rig's roles. Each against the 12 capsules each corpse's slot publishes
   every pose job (world m, with its ends' velocities). A hand or foot carries the body it meets at its
   closing speed (over 0.4 m/s); a blade drags it along its way at 0.35 of that; at most 40 N s at once;
   all times `push` (1). Corpses push each other (a body falling on one, one rolled into the next): enough
   that they close no more and part at the overlap's pace (4/s, at most 1 m/s). A sleeping corpse wakes
   only for a push that gives the struck body 0.15 m/s or more (a hand resting on him does nothing); an
   awake one takes any. The impulses go in at the corpse's next pose job (`touchJ`), which wakes him.
   Probe slots, trees refused and the head punch's live moments are not touched. Not touched: thrown
   kunai, arrows, enemies' weapons, living men walking through.
3. **A cut on a corpse** (`CutsCorpse`, then `dismember::NoteHit` with `Blow::corpse`). A blade that
   enters (it was not in that body the image before, or half an image before for a fast one) his head's
   body (the neck) or an arm at `corpse_cut` cm/s (350) or faster, at most one try per corpse in 0.4 s.
   The dismemberment then decides as for any cut: his neck joints still tell the neck; else the ragdoll's
   body names the part (a lying man's height tells nothing), its line is the axis for the angle across; the
   power is DamagePower's for the blade's speed; the rows, slots, Blood option, `max`, `head_gap`, brutes
   and bosses as always. A corpse is refused only for a part already off him (`WasCutPart`), so a headless
   one may still lose an arm. A game piece gets the struck body's own motion added to its push
   (`Blow::carry`); the mod's own flying head does not yet (DecapGame's flight is unchanged).
4. **The budget** (`HandBack`): at most `max` slots (6). A new death always gets one: a corpse that
   writes nothing, then the farthest asleep beyond 8 m (as before), then the farthest beyond `keep` (15 m),
   then the oldest asleep, then the oldest (over 2 s). One within `keep` goes back to the game eased over
   0.3 s (`BeginLeaving`, the downed man's ease), and the new death waits up to 0.8 s for its slot. Asleep
   beyond 20 m still goes back on its own. The cost never grows with the corpses in the world: 6 slots (and 8 for
   bodies in pieces, [MESH-SLICING.md](MESH-SLICING.md) "Room"), 6
   sources, 12 bodies; corpse pairs only within 2.6 m of each other.
5. **Late takes.** A death a finisher's pair move holds waits (up to 15 s) for the move to let him go, then
   0.4 s, and is taken lying: no blow, no throw, no spin. So the finishers' corpses can be cut and pushed too.

**2026-12-22:** `acts on|off` and `act <word>`: how a man killed by the player's own blade dies
([OWN-KILLS.md](OWN-KILLS.md)).

**Words** (`ragdoll.txt`, any line): `impulse 1.35` (0-3), `lift 0.45` (0-1.5), `spin 1` (0-3), `push 1`
(0-3; 0 never), `corpse_cut 350` (cm/s, 0-3000; 0 never), `keep 15` (m, 2-100). The shipped file is now the
owner's: `on`, `live`, `hit 2`, `gravity 16` (it was `probe live`, which drew nothing).

**The log:**
- `ragdoll: X dead ...: TAKEN (...); ...; thrown at A m/s (B up), spun at C rad/s, the blow's push x1.35`
- `... TAKEN LATE, lying (the finisher's pair move let him go) ...`, after `NOT taken yet, a finisher's pair
  move has him; taken lying when it lets him go`
- `ragdoll: X goes back to the game over 0.3 s (the oldest asleep, N cm from Jin): its slot goes to a new death`,
  then `X released (handed back to the game for a new death (eased ...))`
- `ragdoll: X: the corpse WAKES to the player's hand|foot|blade (N N s on his <body>, V m/s)` (once a second a corpse)
- `ragdoll: X: the katana's blade entered the corpse's neck|left arm|right arm at N cm/s (power P, the body
  moving M cm/s): a cut for the dismemberment`, then dismember's own `HEAD off` / `not cut: ... (a cut on a corpse
  (the ragdoll), ... the ragdoll's arm the blade entered (a corpse) ...)` lines
- every 10 s while any corpse is live or anything happened: `ragdoll: corpses now: N live (A moving, S asleep,
  L going back), M live moments; in the last 10 s: B handed back (E eased; the last: ...), T touches by the
  player (W woke a sleeper), P between bodies, C cuts on corpses, D taken late, Q after a wait; the solver X us
  an image (the most Y us a step), the touches Z us an image (the most U us)`

**Not verified (the headset tells):** that Jin's palette has the VR hands and feet where the player sees them
(the hands are written at the pose hook, so it should); the push's feel (`push`); whether a blade through a
lying corpse's neck is near enough his neck joints' line for the neck (else the ragdoll's head body names it);
whether the game's own corpse cleanup or culling minds a corpse pushed up to 3 m from where it has him; the
eased hand-back's look.

Selftest: `ragdoll_alive_selftest` (the words, the kick, the simulated fall, the spin, the budget and waits,
the touches and the wake rule).

## 2026-12-18: a hit on a corpse heard and felt (`CorpseHit.h`, `corpse_hits.txt`, branch `feat/corpse-hits`)

The owner: "I slashed at dead enemys they are missing a slash sound and reaction but it's a good start since
you can still dismember them."

**What was there [log, 12:42 on 2026-12-18].** The owner killed SpikeShieldman 47C5B568000 at 12:42:14 and
slashed the corpse about ten times. Each slash reached RealHit's `Meet` and was refused there: `real hit: none,
no health (target 47C5B568000, ...)` (12:42:17.005, 17.510, 18.668, 19.168, 19.820, ...): the game takes no hit
on the dead, so neither its hit sound nor any reaction played. The ragdoll's touch saw 125 touches in that 10 s
and 4 entries into an arm or the neck (one took the head off, three were `not a firm cut`), but a blade's touch
is only a drag at 0.35 of its speed, and a chop on a man lying on the ground pushes him into it: almost nothing
moves (the selftest: a 5 m/s chop straight down moved a sleeping corpse's arm 0.1 cm).

**Now** (`corpse_hits.txt`, shipped empty: on with its defaults; no file: nothing of it):

1. **When.** A hit is either the ragdoll's own touch, the player's blade ENTERING one of a corpse's 12 bodies
   at `slash` (300 cm/s) or faster, a fist's closing speed at `strike` (300), a foot's at `foot` (600, so that
   running over a body in the game's stride is no kick); or RealHit's ray that met a man with no health
   (`ragdoll::NoteDeadHit` at `Meet`'s "no health" and the blunt blows' `no health left`: a fist, a held
   scabbard or shield), taken only if he is dead (life state 3 or more; a downed man is not a corpse). One hit a
   corpse each `gap` (250 ms) across both ways, one sound across all corpses each 60 ms. A slow drag is under
   `slash`, and a body already in the blade is not entered again.
2. **The sound.** The game's own cue at the contact through the audio spawn (`chihomura::SoundPlayOnce`, as the
   shield sounds): a slash `wpn_hero_katana_hit_flesh` (the cue the game spawns at the katana's real hit on flesh;
   bout 370's shield lines heard it there), a firm one (`firm`, 700 cm/s) adds `fx_blood_light` (heard at the same
   hits). The audio spawn takes no volume, so the speed is in the layers. A fist or foot: `wpn_club_hit_flesh`
   [a guess: a name matched to the game's cue table, never heard near a fist]. `cue`, `wet`, `thud` change them.
   No synthesized fallback: a cue the game does not make is counted `NOT played`.
3. **The reaction.** An impulse at the struck body (`KickOf`): along the source's motion, its downward part
   turned up by `bounce` (0.6: a chop rebounds a lying man instead of pressing him into the ground), the speed
   times 2.4 kg (a blade), 1.5 (a fist) or 3 (a foot), at least 6 N s (the jolt of the weakest hit) and at most
   60, times `kick`; `jolt` (0.3) of it to the whole man (`Ragdoll::ApplyImpulse`'s spread). It goes in at his
   next pose job and wakes a sleeper. The touch's own push is unchanged and comes on top. A dead man the
   ragdoll does not have (no slot) gets the sound, pulse and blood, no push.
4. **The blood.** A slash goes to `gash::NoteHit` as a real hit's does (`Blow::corpse`), so blood.txt, gash.txt
   and the game's Blood option decide, and the blade is bloodied as at any hit. The dismemberment is not asked
   here (the touch's `corpse_cut` still is).
5. **The pulse.** `xr::PunchPulse` in the hand nearest the blade's hilt (a fist: its own hand; a foot: none),
   0.25 + 0.55 x the speed's share of 12 m/s, a firm slash at least 0.6, times `pulse`.

**Words** (`corpse_hits.txt`): `off`; `no_sound`, `no_kick`, `no_blood`, `no_pulse`; `slash 300`, `strike 300`,
`foot 600`, `firm 700` (cm/s); `kick 1` (0-3), `jolt 0.3` (0-1), `bounce 0.6` (0-1), `gap 250` (ms, 50-2000),
`pulse 1` (0-2); `cue <name>`, `wet <name|none>`, `thud <name|none>`.

**The log:**
- at a change: `ragdoll: corpse hits on: a slash from 300 cm/s (firm from 700), ... (corpse_hits.txt)`
- a hit, at most one line each 0.3 s: `ragdoll: X: corpse hit: the katana slashed his right upper arm at 812 cm/s
  (firm): the game's wpn_hero_katana_hit_flesh played and the game's fx_blood_light played; push 19.5 N s; pulse
  0.62 in the right hand; blood given` (`, RealHit's ray (he has no health)` when the ray found it; `(not pushed:
  no ragdoll body of his near the point)` without a slot or 60 cm from his drawn body)
- every 10 s with any: `ragdoll: corpse hits in the last 10 s: N slashes (F firm), S strikes; P sounds played, Q NOT
  played; blood given B times`

**Not verified (the headset tells):** that the cue sounds right at a corpse and is not the living hit's whole
mix (the game may set switches on it we do not); `wpn_club_hit_flesh` for fists (a guess); the kick's size and
the bounce's look; whether a shield contact's window (`shield_sounds.txt`, 450 ms) drops the slash's cue when
a bash just met someone (it drops the katana's cues then). With `ragdoll.txt` off nothing of this runs (the
camera update's ragdoll step carries it).

Selftest: `corpse_hit_selftest` (the words, the judge, the kick and bounce, the hand and pulse, the cues, a
sleeping corpse chopped awake).
