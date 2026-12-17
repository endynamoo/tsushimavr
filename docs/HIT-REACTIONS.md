# Hit reactions: a hit enemy's body gives with the blow (research, 2026-12-11)

> **Status (2026-12-11):** stages 1 (the head kick on a punch) and 2 (the body's give and the
> slice's shoulder pull) are BUILT, untested in the headset: see "Stage 1 as built" and "Stage 2 as
> built" at the end. Stage 3 is research only. Every address below is
> [static] unless marked [live] or [screen], from `GhostOfTsushima.exe` v1053.9.1110.1020.

The owner: "Research how we can implement hit reactions to manipulate the meshes of hit enemies and
animals so that a slight physics actions in conducted on the mesh in accordance with the angle and
swing. These hit reactions would scale in strength with the strength of you swing. If I punch a enemy
in the face, their head should kick back from the force, if I slice an enemy, the mesh should pull with
the blade in accordance to the physic. This is meant to be subtle and help connect the player and the
enemy more intimately."

## Summary

- **Recommended:** (a) a procedural, additive spring-damper on the struck bone chain. It is written into
  the enemy's model-space pose at the pose hook `+0xB2E6AC` (`OnModelPoseDone`), after the game's
  animation and before skinning. It is a few degrees of rotation about the chain's pivots that decay in
  about 250 to 400 ms, on top of whatever the game plays (his Flinch/Stumble, which every real hit already
  asks for).
- **The hook point:**
  - **Verified for Jin [screen]:** RE-NOTES "Jin's skeleton".
  - **Proven to fire for every living enemy's job [live]:** LIVE-RAGDOLL.md, 2026-12-08.
  - **Not verified on screen for an enemy:** the ragdoll's "write sticks" check has never run.
  Stage 1 makes that check its first gate.
- **Nothing new to reverse:** the hit data (`dismember::Blow`), the person-to-job match (`[person+0x278]+0x40`),
  the enemy's joints by Jin's joint names (`dismember::NeckPoint`), the subtree rotation
  (`headfollow::TurnJoints`), the world clock with slow motion (`RagdollDrive.h Clock`) and the write check
  (`StickCheck`) all exist.
- **The game's own system (b) exists but is authored, not continuous.** It has animation layers named
  `FlinchAdditive` and `DampedAdditive`, an action kind `ANIMATION_JOLT` (`CAnimJolt`), and the script
  natives `TRIGGER_JOLT`, `IGNORE_JOLTS`, `BEGIN_FLINCH_REACTION_CATEGORY` and `ADD_FLINCH_REACTION_PARAMS`.
  The `FLINCH` native is the mod's own Stumble setter `+0x85A6D0`. These pick clips by category. They
  cannot give "this much, this way, at this bone", so they are a complement, not the answer.

## 1. Technique options, ranked

### (a) Additive spring-damper on the pose (recommended)

An impulse at the struck bone becomes a small rotation of its chain about each pivot. It spreads up the
chain with a falloff, then springs back. It is applied to the game's freshly animated pose every job.

**Where to hook:**

- **The point:** `+0xB2E6AC`, the end of `+0xEF1D90`, which turns the job's TRS (`[job+0x168]`) into
  model-space matrices in a temporary buffer (`rsi`). Then the loop at `+0xB2E240` multiplies them by the
  job's world matrix into the output (`[job+0x98]`, count `[job+0xF8]`).
- **The evidence:** an edit here moves the drawn Jin. The same edit at `+0xB2E7F9` does not [screen].
  `CameraProbe.cpp OnModelPoseDone` already sends every non-Jin, non-horse job to
  `deathprobe::OnPoseJob` and `ragdoll::OnPoseJob`. A hit-react `OnPoseJob` goes next to them.
- **Which job is his:** the slot's output pointer `[person+0x278] + 0x40`, matched against `[job+0x98]`,
  as the ragdoll does [live, 2026-12-08: "living people's jobs go through the same hook"].
- **The format:** row-major 4x4 floats, 0x40 apart, in game cm and his root frame (`RagdollRig.h` header).
  The matrices are **absolute model space, not local**. So a bone's turn must be applied to it **and every
  joint below it**: `headfollow::TurnJoints(joints, count, first, last, pivot, delta)`, which Jin's head
  follow uses for joints 17 to 493.
- **Stereo:** with AER the job runs once per image (RE-NOTES: a right-eye-only edit showed in the right
  image only [screen]). The game rewrites the buffer every job, so the offset is applied fresh each job,
  from the world clock. Both eyes get the same pose for the same moment, and nothing accumulates.

**Can Jin's palette path be pointed at an enemy?** The hook is the same one, and the write is a plain
memory write into the hook's `rsi` buffer. The differences:

| | Jin | Enemy |
|---|---|---|
| Rig | 655 joints, mapped (BONE-MAP.md) | 653 (Mongols), 637 / 641 (bandits): not mapped by index (`RagdollRig.h`) |
| Joints by name | | The rig's joint hashes are at `[[def+0x190]+0x18]+0x20`. `NeckPoint` already finds his joint named as Jin's 13/12/14 (backstab, punch head) |
| Subtrees | Contiguous: head 17-493, neck 12-493, chest 10-590, arms 499-537 / 546-585 | **Hypothesis:** the same blocks, found by mapping Jin's first and last joint names. Guard it with a size and distance check (stage 1) |
| Parent table | Not needed (blocks known) | `[job+0xB0]` is not his (4 entries, LIVE-RAGDOLL). The rig-header search `ParentsFrom` is unverified. The by-name blocks avoid needing it |
| Write seen | [screen] | **Never confirmed.** `StickCheck` exists in RagdollGame and has not run |

**Cost:** each live reaction turns at most about 480 joints a job (the head block), and each turn is one
3x3 times 4x4. That is a few µs. Four slots stay well under 0.1 ms a frame, and the work is in the job
itself, so it adds nothing on the XR thread.

**Risks:**

- **Desync with the game's collision.** The hit is already registered when the reaction starts, so
  nothing is lost. Later rays meet the game's colliders (person `+0x300`), which may or may not follow the
  written pose. At a few cm and degrees either way is harmless, and the clamps keep it there.
- **The write does not stick.** Something after the hook could rebuild the output from another source.
  Stage 1's first gate checks this, and the slot is given back if it fails.
- **Culling and LOD.** Distant or off-screen people may skip jobs or run fewer of them. A reaction is
  time-based, so a skipped job only skips a sample. Reactions are for melee range anyway. With no job for
  100 ms, the slot is released.
- **Animals:** see stage 3. Their rigs share no names with Jin's.
- **Fights with other writers:** the ragdoll owns a corpse, and the live ragdoll owns a knocked-down man.
  Hit-react steps aside while either holds him (one owner per output).
- **Single player, no network:** nothing to sync.
- **Motion vectors and upscaler ghosting:** the edit is continuous and smooth, so last frame's palette is
  only a few degrees off. Expect no artefact, but watch for one.

### (b) The game's own reactions

- **What it already does.** Every mod hit already carries the hit-record flag `0x1000`, the **Stumble**
  with a way at `+0xD0`, set by `+0x85A6D0(hit, way)` (LIVE-RAGDOLL section 4). The script native
  **`FLINCH`** is a bare `jmp +0x85A6D0` (native function `+0xCF6BD0`, descriptor `+0x1893440`). So the
  game's directional flinch already plays on real hits, and what is missing is the strength and the bone.
- **Animation layers.** A name table at `+0x17CAF60..+0x17CB0B8` lists the pose layers: `BindFace`,
  `HoldProp1/2`, `FullBody`, `Partial`, `Injury`, `LandAdditive`, `Additive`, `BalanceAdditive`,
  `BobbleAdditive`, `TurnInPlaceAdditive`, `AimAdditive`, `AimPartial`, **`DampedAdditive`**,
  **`FlinchAdditive`**, `TorsoPartial`, `HeadPartial`, `Expression`, `Dialogue`, `LipFlap`, `EyeAdditive`,
  `TiltAdditive`, `Blink`, `Cutscene` and `UiAnim0..12`. `DampedAdditive` is also loaded by code at
  `+0x82A065`. So the engine blends an additive flinch layer, and probably a damped (spring-like) additive
  layer.
- **Jolts.** The action kind `ANIMATION_JOLT` (`CAnimJolt`, data `SAnimJoltData`) sits beside
  `CAnimTumble`, `CAnimStumble` and `CAnimFallDown`. There is also `JOLT_OBJECT` (`CJoltObject`). The
  natives:
  - `TRIGGER_JOLT` (`+0xCF96F0` → `+0xA1A4E0(obj, id)`) finds an entry by id in a list at `obj+0x610`
    (count `+0x618`).
  - `IGNORE_JOLTS`.
  - `JOLT`, `START_CONTINUOUS_JOLT` and `STOP_JOLT` have no function. They are properties or events, kept
    beside `StartRumble`, so possibly the controller's rumble and not the body.
- **Flinch tuning.** `BEGIN_FLINCH_REACTION_CATEGORY` (`+0xCFDF70`) and `ADD_FLINCH_REACTION_PARAMS` are
  script-authored flinch categories with parameters. The hit flag name `PreferFlinch` (`+0x830468`)
  belongs with them.
- **Verdict.** All of these pick **authored clips and categories**, and they are what makes his Flinch
  and Stumble look right. Driving `DampedAdditive` with our own target would mean finding its node's
  input fields, which is a multi-session reverse. A later complement could ask for a heavier flinch
  category on a hard hit. The live ragdoll's path (`+0x9EBC40`, `EnemyReaction.h`) can already start an
  action resource by hash. **Ranked second:** the right look, but no per-bone, per-strength control.
- **The live ragdoll** (`LiveRagdoll.h`, XPBD over his clip) is the powered-ragdoll form of this. It is
  far heavier: a rig map, a tree, ground rays, 8 substeps, and it is blocked on the same unconfirmed
  write. Keep it for knock-downs. For subtle reactions, (a) gives the same look at a fraction of the risk.

### (c) Cloth and jiggle bones

No sign of a general jiggle-bone system. The exe has no physics middleware names (LIVE-RAGDOLL section 2).
`BobbleAdditive` and `BalanceAdditive` are authored layers. Hair, cloth and armour tassels follow the
palette, so (a) moves them for free, and they keep their own motion if they have any. **Ranked third:**
nothing to drive.

## 2. The physics model

The inputs come from one real hit, `dismember::Blow` (RealHit gives every real hit to
`dismember::NoteHit`, `RealHit.cpp ToDismember`):

- `at`: the contact point;
- `move`: the blade's or fist's velocity there, cm/s;
- `blade` and `hilt`;
- `power`: DamagePower;
- `height`, `thrust`, `killed`, `animal` and `archetype`;
- the struck collider.

Punches come through `RealHit HeadPunch`, with the fist's velocity.

**Strength, with a soft knee.** With `s` = |move| in cm/s:

```
S(s) = 0                                   s < s0      (s0 = 150: a tap does nothing)
S(s) = (s - s0) / (k - s0)                 s0..k       (k = 500: the knee)
S(s) = 1 + 0.5 * (1 - exp(-(s - k) / 600)) s > k       (approaches 1.5, never more)
```

Multiply by `power` clamped to 0.5..1.5. A two-hand heavy blow then reads stronger than a flick at the
same speed.

**The way:**

- **Punch or thrust:** the push is `d = move / |move|`, mostly along the fist's line.
- **Slice:** the drag is the blade's motion with its component along the blade removed:
  `t = move - (move · b̂) b̂`, with `b̂` = hilt to tip. The body is pulled with the edge, not along the
  steel. Mix in 30% of `d` for the push.

**From a push to a turn, per chain link.** For each pivot `P` up the chain, the turn axis is
`axis = normalize((at - P) × dir)`. The angle has a peak

```
θpeak = clamp(S × gain[group] × falloff^link / size[kind], 0, max[group])
```

and runs over time as an underdamped spring started by an impulse (zero angle, so it never pops):

```
g(t) = e^(-ζ ωn t) × sin(ωd t),   ωd = ωn √(1-ζ²),   ωn = 2π f
θ(t) = θpeak × g(t) / max(g)          (max(g) at t* = atan(√(1-ζ²)/ζ) / ωd)
```

The peak comes about a quarter period in, with one small overshoot back. ζ = 0.55 to 0.7. The time is the
world clock (`RagdollDrive.h Clock`: the gap between jobs times the time scale `+0x149EE00`). In Mushin
or slow motion the reaction slows too, and nothing moves while paused.

**Per bone group** (first values; all in `hit_react.txt`):

| Group | Pivot chain (Jin's names → his joints) | gain (deg at S=1) | max | f (Hz) | ζ | falloff |
|---|---|---|---|---|---|---|
| Head (punch, head cut) | skull 17, then neck 12, then chest 10 | 12 | 18 | 3.0 | 0.55 | 0.35 |
| Torso | chest 10, then 7, then 5 | 5 | 8 | 2.0 | 0.65 | 0.5 |
| Arm | upper arm 499/546, then clavicle 498/545 | 10 | 15 | 3.5 | 0.6 | 0.3 |
| Leg | none (feet are planted; turning hips slides feet). A thigh hit goes to the torso at 0.3 | | | | | |
| Guard arm (blocked) | forearm 505/553 | 3 | 5 | 4.0 | 0.7 | 0 |

**Per enemy size** (`size`: higher means stiffer). The archetype is at person `+0x3E84` (`AnimalKind.h`):

| Kind | size |
|---|---|
| Normal (Skirmisher, Spearman, Archer, PedMale...) | 1.0 |
| Shieldman, Samurai, DualSword | 1.2 |
| Elite (`EliteBoss.h`) | 1.5 |
| Brute | 2.2 |
| Boss / duel | 2.5 |
| Dog, Wolf, Fox and the small wild ones | 0.8 |
| Deer, Serow | 1.0 |
| Boar | 1.6 |
| Bear, Ox, Horse | 3.0 |

**The rules that keep it subtle:**

- **Clamps:**
  - `max` per group;
  - reactions stack, up to 3 a chain, and their sum is clamped to 1.3 × max;
  - the moved joints must stay finite and within 40 cm of where the game put them, or nothing is written
    that job.
- **Blocked hits:** nothing on the body. The guard arm gets the small kick, but only when
  `BlockHit`/`BladeBlock` names the arm or weapon that stopped it. Parries also get nothing.
- **Killing hits:** no reaction when the ragdoll or the death animation takes him. If he is not ragdolled,
  a reaction already running may finish; it is under 400 ms.
- **Not while** he is in a paired move (finisher, Kage-Kubi, assassination), is Jin's ally, or is a horse
  Jin rides.
- **A punch to the face:** dir = the fist's way, so the skull turns back and away about the neck, and the
  chest follows at 35%. 600 cm/s gives S ≈ 1.06, so about 12.7° at the skull and 4.5° at the chest; the
  face moves about 4 cm. That is visible but subtle.
- **A slice across the belly:** the chest turns with the blade, about 3-5° at the knee speed, and is back
  in about 350 ms.

## 3. Prior art (public sources, ideas only)

- **NaturalMotion Euphoria** (GTA IV, Red Dead): behaviour-driven, powered characters whose reactions
  differ for each hit. It is the full end of the scale: a simulated body with motor goals.
  [Wikipedia: Euphoria (software)](https://en.wikipedia.org/wiki/Euphoria_(software)).
- **Unreal's physical animation:** a physics blend weight ramped up and down after a hit, with motors
  holding the body to the animation (strength multipliers per body).
  [Physics-driven animation](https://dev.epicgames.com/documentation/unreal-engine/physics-driven-animation-in-unreal-engine),
  [Physics components](https://dev.epicgames.com/documentation/en-us/unreal-engine/physics-components-in-unreal-engine).
  Our (a) is the same envelope idea without the simulation.
- **Just Cause 2, "Physics Meets Animation" (CEDEC 2010):** a ragdoll driven toward the animation pose
  with impulses or motors, with extra impulses for explosions. It notes that ragdolls need constant
  maintenance for stability, which is why (a) avoids a solver.
  [Slides (PDF)](https://2018.cedec.cesa.or.jp/2010/archive/files/C10_I0052/C10_I0052.pdf).
- **David Rosen, "Animation Bootcamp: An Indie Approach to Procedural Animation" (GDC 2014, Overgrowth):**
  few key poses plus springs and procedural layering.
  [GDC Vault](https://gdcvault.com/play/1020583).
- **Daniel Holden, "Spring-It-On: The Game Developer's Spring-Roll-Call" (2021):** damped springs for
  animation, including closed-form springs that are stable at any frame rate. That is the model in
  section 2. [theorangeduck.com](https://theorangeduck.com/page/spring-roll-call).
- **Respawn, physical animation for Force powers (Jedi: Fallen Order, GDC talk):** ragdoll physics mixed
  into animation cycles for variety.
  [Game Developer write-up](https://gamedeveloper.com/programming/leveraging-physical-animation-to-sell-force-powers-in-i-jedi-fallen-order-i-).
- **Erin Catto, ragdolls in Diablo III (GDC 2012):** most of the work is outside the solver.
  [Slides (PDF)](https://box2d.org/files/ErinCatto_Ragdolls_GDC2012.pdf).
- **VR melee:**
  - *The Walking Dead: Saints & Sinners*: an active ragdoll on the upper body during unconstrained
    movement. [Unreal tech blog](https://www.unrealengine.com/tech-blog/skydance-interactive-shows-how-it-injected-vr-physicality-and-melee-combat-in-the-walking-dead-saints-sinners).
  - Blade & Sorcery and Boneworks: fully physical, active-ragdoll enemies, the far end of the scale
    (player-facing descriptions only; general background: [Ragdoll physics](https://en.wikipedia.org/wiki/Ragdoll_physics)).
  - Half-Life: Alyx: keeps enemies animated, with physics mainly at death.
  - The lesson for a game that was not built for it: an upper-body, additive, decaying reaction gives
    most of the "I hit him" feeling without fighting the game's own animation and AI.

## 4. Staged plan

All of it goes behind `hit_react.txt`. Register it in `src/launcher/LauncherCore.h` and
`tools/uninstall.ps1`, and add a `ShippedDefaults.h` entry once stage 1 is confirmed. The logic goes in a
pure header with a selftest.

### Stage 1: the head kick on a punch (about one day, test included)

**Files:**

- `src/game/HitReact.h` (pure):
  - `Parse`, `Strength`, `SpringAt`, the group and size tables;
  - `ChainTurns`: the pivots, axes and angles for a push;
  - `ApplyTurns`: on top of `headfollow::TurnJoints`, with the 40 cm and finite guard;
  - `HeadBlock`: the by-name range check.
- `src/game/HitReactGame.cpp/.h`:
  - `Note(const dismember::Blow&)` and a punch entry from `RealHit HeadPunch`;
  - 4 slots keyed by output `[person+0x278]+0x40`;
  - `OnPoseJob(job, joints, output)`, called from `CameraProbe.cpp OnModelPoseDone` after
    `ragdoll::OnPoseJob`;
  - a stick check on the camera update.
- `tests/hit_react_selftest.cpp`.

**The enemy's head block:**

1. Map Jin's joints 12, 17 and 493 (first and last of the head block) by hash to his rig, as `NeckPoint`
   does.
2. Accept the range only if:
   - its size is 90% to 125% of Jin's 482;
   - it holds at least 85% of Jin's 12..493 hashes;
   - it holds none of Jin's body hashes (0..11, 494..654): a shifted or wrong range takes one in;
   - every joint in it lies within 40 cm of his skull in model space.

   Joints whose names Jin has nowhere (an enemy's own helmet, mask, beard) are allowed. The first
   rule, "at least 90% of HIS block's names are Jin's", refused every real enemy: the live 656-joint
   rig (2026-12-11) has head block 9-531 (skull 14), 523 joints, 87% of its names Jin's, so no punch
   was ever taken.
3. Otherwise log why and do nothing. This is the hypothesis test for contiguous blocks on 653/637/641
   rigs.

**Switch:**

- `hit_react.txt` = `off | probe | on`. `probe` computes and logs everything and writes nothing. `on`
  writes.
- Tuning: `head <deg>`, `max <deg>`, `knee <cm/s>`, `hz <f>`.

**Log lines** (each must pass `tools/check_formats.ps1`):

- `hit react: X punched at 152 cm (head; neck joint 13 by name, head block 12-493, 482 joints): fist 640 cm/s along (0.8,-0.5,0.1): strength 1.08 x size 1.0: peak 12.9 deg at the skull, 4.5 at the chest, 3.0 Hz: TAKEN slot 1`
- `hit react: X NOT taken: <his rig has no neck by name | head block 12-497 fails the check (71% names) | no job of his in 100 ms | the ragdoll owns him | 4 slots busy | blocked>`
- `hit react: X the write STICKS (skull 4.1 cm off the game's, 4.0 written; 10 checks)` or `does NOT stick`.
  A failure releases all slots and turns `on` into `probe` until the game restarts.
- `hit react: X over after 0.38 s: 27 jobs, most 12.6 deg, 0 refused writes`

**Selftest checks:**

- `S` is 0 below s0, rises steadily and is capped at 1.5;
- blocked hits give 0;
- the spring starts at 0, peaks at about a quarter period, and is under 0.1° by 450 ms;
- slow motion stretches it, and a pause holds it;
- a punch along +X moves the skull toward +X;
- joints outside the block are unchanged to the bit;
- NaN in, nothing written;
- two jobs at the same clock (both eyes) give the same pose;
- the block check rejects a shifted range;
- stacking stays at or under 1.3 × max.

**Headset** (record each bout; features on):

1. Run `probe` first: punch 5 heads, soft and hard. The lines must show the block check passing on each
   rig seen.
2. Then `on`: the head snaps back along the punch and settles in under half a second. A hard punch
   visibly more than a soft one. No pop, no neck stretch, the helmet and mask following. Look for
   `the write STICKS` in the log.

### Stage 2: slices and the torso and arms (about 1 to 1.5 days)

- The torso (chest 10, 7, 5) and arm blocks (499-537, 546-585, plus clavicles) get the same by-name block
  check.
- The bone is chosen from `Blow.height` and the nearest mapped joint to `at` (as Dismember chooses a
  limb).
- The slice's tangential drag `t`, and the guard-arm kick on a blocked hit, come from
  `BlockHit`/`BladeBlock` naming the weapon arm.
- Thrusts push along `d` at the chest.
- The selftest adds: the drag direction for a slice across the body against one along the blade, the arm
  block's independence, the guard kick only on the guard side, and the stacking of three hits in a combo.
- Headset: belly cuts, shoulder cuts, thrusts, blocked swings; the chest is pulled with the edge, then
  returns.

### Stage 3: animals (about 1 to 2 days, mostly mapping)

- Animals' rigs share no names with Jin's, and only the horse is mapped (`NativeHorse.h`: 122 joints,
  neck 21-24, head 26, the neck block to 61).
- **Horses and other mapped rigs:** a named head and neck chain table per rig, as NativeHorse does.
- **The fallback for any rig, with no tree:** a radial displacement field. Every joint within `r` (25 cm)
  of the contact point moves along the push by
  `A × S / size × (1 - (dist/r)²)²` (at most 3 cm), with the same spring in time.
  - It only moves joints (no turn), so the skin between them stretches by fractions of a cm.
  - It is the rig-agnostic "dent" for deer, boars, wolves and bears, and a safe fallback for an
    unmapped human rig.
  - It needs only `[job+0xF8]` and the joints, and these are already read.
- First, log each animal kind's joint count and the joint nearest a hit (`animal_hits.txt` already sends
  them through RealHit), then map heads by kind for the chain version.

## What we know and what we must find

| Known | Must find (stage 1 tells) |
|---|---|
| The hook `+0xB2E6AC` edits the drawn pose (Jin [screen]) | An edit to an **enemy's** job sticks on screen (`StickCheck`) |
| Living enemies' jobs pass the hook; the job ↔ person match [live] | Whether enemy rigs keep Jin's contiguous blocks (by-name block check) |
| His joints by Jin's names (`NeckPoint`, in use) | Whether attachments (helmets, masks, hats) on enemies follow his palette as Jin's do [screen for Jin] |
| `Blow` gives the point, the velocity, the blade, the power and the kind | Whether the game's colliders follow the written pose (harmless at these sizes; log a ray's hit against the joint for one bout) |
| Every real hit already asks the game's directional Stumble (`+0x85A6D0`, = the script's `FLINCH`) | (b), later: the `DampedAdditive` / `FlinchAdditive` node inputs, and the jolt ids at `obj+0x610` |

## Stage 1 as built (2026-12-11, untested in the headset)

Files: `src/game/HitReact.h` (pure), `src/game/HitReactGame.cpp/.h`, `tests/hit_react_selftest.cpp`; one
call in `CameraProbe.cpp OnModelPoseDone` after `ragdoll::OnPoseJob`; `RealHit.cpp HeadKick` from
`PunchMeet` (every landed punch whose part is the head, the plain and the charged punch, people only;
it runs before the head knock, launch or stagger is chosen, so all of them get it); `ragdoll::Owns`
(one writer per pose). `hit_react.txt`: `off | probe | on`, `head`, `max`, `knee`, `hz`. **No file is
`probe`** (logs only); nothing ships `on` until the headset says so.

Where it differs from the plan above, and why:

- **The chain is the skull and the neck's base only** (Jin's 17 turning 17..493, Jin's 12 turning
  12..493). The chest (10) turns 10..590, which takes the arms: it needs its own block check, so it
  waits for stage 2. The second link's 35% therefore lands on the neck, not the chest.
- **The spring ends exactly.** With ζ = 0.55 at 3 Hz the plain spring is still about 0.2° at 450 ms
  (not under 0.1°). A cosine fade from 0.9 to 1.35 periods (0.30 to 0.45 s at 3 Hz) brings it to 0;
  the peak and the one overshoot are untouched.
- **The write check is relative, on the head's tip.** `StickCheck`'s fixed 3 cm would pass a write that
  does not show when the head moves under 3 cm. `WriteCheck` counts a check only while the written
  joint is at least 1 cm off the game's, and matches when the drawn palette is nearer the written
  place than half that. It watches the head block's joint farthest from the skull (it moves the most),
  against the last two writes (the palette is filled after the hook, outside the slot's lock). It runs
  once a session on `on`; a failure gives every head back and makes `on` act as `probe` until restart.
- **Slots:** 4, keyed by `[person+0x278]+0x40`. A second punch on a head already reacting stacks on its
  slot (up to 3 impulses, the oldest replaced). No first job within 100 ms: not taken. No job for 1 s
  later: given up. The ragdoll taking him, or his palette moving: given up.

Log lines (`tsushimavr.log`, prefix `hit react:`):

- `hit react: probe: a punched head turns 12 deg at strength 1 (at most 18), nothing under 150 cm/s, ...`
  (the switch, at start and on a change)
- `hit react: Jin's head block by name: neck ..., skull ..., last ... (482 joints)` (once per Jin)
- `hit react: the 656-joint rig (hashes ...): head block 9-531 (skull 14), 523 joints: 94% of Jin's head joints in it, 68 of his own, 0 of Jin's body (87% of its names Jin's head's): the head block passes`
  (once per enemy rig: the contiguous-block hypothesis, answered)
- `hit react: <who> punched at 152 cm (head; skull joint 17 by name, head block 12-493, 482 joints): fist 640 cm/s along (0.8,-0.5,0.1): strength 1.10 x size 1.0: peak 13.2 deg at the skull, 4.6 at the neck, 3.0 Hz: TAKEN slot 1 (probe: nothing written)`
- `hit react: <who> NOT taken: <the punch killed him | a tap (under the floor) | the ragdoll owns him | a finisher holds him | his rig has no neck by name | head block a-b fails the check (the head block holds a body joint of Jin's (not a head's): 95% of Jin's head joints, 2 body joints, 530 joints) | head block a-b fails the check (joint n is 52 cm from his skull) | no job of his in 100 ms | 4 slots busy>`
- `hit react: <who> the write STICKS (the head's tip, joint n: 4.1 cm off the game's, 4.0 written; 10 of 10 checks)`
  or `does NOT stick ... until the game restarts` (`on` only)
- `hit react: <who> over after 0.45 s: 40 jobs, 38 writes, most 12.9 deg (the head 4.8 cm), 0 refused writes; the head block's farthest joint 24 cm from his skull`

## The give (2026-12-17, feat/bone-give): every blow, every rig

The owner, headset, bout 370: "The same hand displacement we apply to our hands needs to be their hit
reaction as well to the appropiate bone." Built, **untested in the headset**. [log] = from that bout's
log, [test] = `bone_give_selftest`, [guess] = not confirmed.

**What was wrong.** Stage 2 (below; its code is gone) never moved anybody. All 83 of its lines in bout 370
are a refusal, on five different rigs, not only the brutes' [log]. It looked for the last joint of Jin's chest
block by name (his 590), and the enemies' rigs have no joint of that name: `region 4-0` is where its search
stopped. The spine, both collar bones and the arms it had found. And `hit_react.txt` was not in the shipped
defaults, so a player had `probe`, which writes nothing.

**What it uses now.** The 17 bones the ragdoll finds by name. They were found on every rig in every log kept
(637, 650 to 654 and 656 joints), and its writes on them stick [log: `the write STICKS`]. Each joint goes
with the bone that owns it: by the blocks of Jin's names, and on the 637-joint rig, where those do not fit,
by the order of the joints and the nearest bone. A sword's or a shield's joint goes with the hand nearest it.

**What each blow does** (`src/game/BoneGive.h`): the head snaps and the neck after it; the chest turns away,
twisting for a hit off its middle, and the head lags; the belly goes back and the chest folds over it; a
shoulder twists the chest and throws the arm; a struck forearm, hand, weapon or shield pushes that hand along
the blow, elbow and shoulder bending to it; a struck leg drops the hips up to 6 cm and bends both knees. The
feet are written exactly as the game has them, and the bones keep their length [test].

**How far**: `push` cm x the speed's strength (0 under 150 cm/s, 1 at 500, at most 1.5) x the power (0.5 to
1.5) / his weight (a brute or a heavy shield bearer 1.7, an elite 1.5, a boss 2.5, a shield bearer 1.2). A
fast cut of bout 370 (1287 cm/s, x0.60) pushes a normal enemy 8 cm and a brute 5.

**From**: every landed blade hit, punch, parry kick and shield bash, and every swing his guard stopped.
**Not**: a killing blow, a finisher or any pair (it stops if one starts), the ragdoll, a horse, an animal, an
ally, the samurai.

| Word in `hit_react.txt` | Default | What it does |
|---|---|---|
| `push` | 10 | cm at strength 1 and power x1; 0: no give |
| `push_max` | 16 | cm: the most one blow pushes |
| `back` | 0.35 | s to come back (arms 0.30, head 0.33, body 0.39, legs 0.40) |
| `brute` | 1.7 | a brute's weight |
| `guard` | 0.9 | of the push, for a blow his guard stopped |

**The log** (`hit react body:`): `the 656-joint rig: 17 bones by name ...` once a rig; `... pushed N cm ...
TAKEN slot 1` for each blow, or `NOT taken: <why>`; `the write STICKS` once; `his shield hangs on joint N ...
goes with the arm` once; `over after 0.40 s: struck on the arm (his left forearm): turned (deg) ...; hand
pushed N cm, hips down N; most N cm, his shield N; jobs, writes, us a job`.

**Not known until the headset**: how it looks under his own reactions [guess: additive, so both show]; whether
his shield is drawn from the pushed joint (the line above says); whether his jobs, 27 a second in that bout
[log], show the peak of a push every time.

## Stage 2 as built (2026-12-11; replaced on 2026-12-17 by the give, above)

Files: `src/game/HitReactBody.h` (pure), `src/game/HitReactBodyGame.cpp/.h`, more checks in
`tests/hit_react_selftest.cpp` (125 in all). Entries: `RealHit ToDismember` (every landed blade hit on a
person, `hitreact::body::NoteBlow`) and `RealHit PunchMeet` (`BodyKick`: every landed punch that is not
to the head, plain and charged). The pose hook calls the body first, then the head (`hitreact::OnPoseJob`),
so the head's kick rides on the body's turn.

- **The chain, on Jin's names:** the chest 10 (turning 10..590), the mid spine 7 (7..590), the low
  spine 5 (5..594), and the clavicles 498 (498..537) and 545 (545..585). The written region is his
  5..594; the head block inside it is left to stage 1.
- **The bone:** the spine joint nearest the contact takes the full turn, those below it half per link.
  A slice or punch within 30 cm of an upper arm (499 / 546), and nearer it than the chest, also pulls
  that clavicle (the spine then takes half). A thrust never pulls a shoulder. A contact over 25 cm from
  every spine joint (a thigh, a far limb) gives the low spine 30%.
- **The way:** a punch or thrust along its motion; a slice along the edge's drag (the motion less its
  part along the steel), mixed 70/30 with the motion.
- **The size:** the soft-knee strength (stage 1's), times `power` (clamped 0.5..1.5; punches 1), over
  his stiffness (`SizeFor`). Defaults are small: **4 deg** at the struck spine joint at strength 1 (at
  most 7), **6 deg** at a pulled shoulder (at most 10); spine 2.0 Hz, zeta 0.65 (ends at 0.68 s);
  shoulder 3.5 Hz, zeta 0.6. Up to 3 stacked, each link capped at 1.3 x its max.
- **Safety:** stage 1's fixed rule (a0a8ebef) on each block (`MapRig`: every joint found in Jin's order;
  the region and each arm block 90% to 125% of Jin's size, holding at least 85% of Jin's joints of that
  block by name and none of Jin's from outside it; his own joints allowed: the live 656-joint rig's
  region is 631 joints, 89% of its names Jin's, and passes), then a pose check at
  the first job (spine steps and chest-to-clavicle under 30 cm, clavicle-to-upper-arm under 25 cm, every
  region joint within 150 cm of the chest). Every write keeps finite values within 40 cm of the game's.
  Its own write check (the arm joint farthest from the low spine) demotes `on` to `probe` for both stages.
  Not for animals, horses, allies, Kage-Kubi's target, a killing blow, a ragdolled man or a finisher's.
- **The lookup:** `BodyRigOf` (HitReactBodyGame.cpp) uses the rule above, the same kind as the head
  block's after fix/hit-react-rig; the old "90% of his names Jin's" rule refused every live enemy.
- **Not built:** the guard-arm kick on a blocked hit (needs `BlockHit`/`BladeBlock` to name the arm).

`hit_react.txt` words added: `body <deg>` (4; `body 0 shoulder 0` turns stage 2 off), `shoulder <deg>`
(6), `body_hz <f>` (2.0). The switch `off | probe | on` is shared; no file is still `probe`.

Log lines (prefix `hit react body:`):

- `the 656-joint rig (hashes ...): spine 2/4/7, clavicles 536-575 and 583-623, region 2-632: at least 95% of Jin's joints in each block, 68 of his own in the region (89% of its names Jin's): the body passes` (indices from the selftest's model of that rig; the live body indices are not yet seen)
- `<who> slice by a real hit at 120 cm (region 5-592): 640 cm/s, power 1.00, along (...): amount 1.10 (size 1.0): up to 4.4 deg at the spine, 6.6 at a shoulder: TAKEN slot 1 (probe: nothing written)`
- `<who> NOT taken: <the blow killed him | a tap | the ragdoll owns him | a finisher holds him | his rig lacks a spine or shoulder joint by name (...) | his body 5-592 fails the pose check (joint n is 52 cm off) | 4 body slots busy>`
- `<who> the write STICKS (the arm's tip, joint n: ...)` or `does NOT stick` (`on` only)
- `<who> over after 0.68 s: struck at the chest, pulled the left shoulder: 50 jobs, 48 writes, most 4.2 deg at the spine, 6.1 at a shoulder (the body 3.9 cm), 0 refused writes`

**Headset** (after the lookup fix; features on, record each bout): `probe` first, belly cuts, chest
cuts, shoulder cuts, thrusts and body punches, soft and hard; the lines must show the body passing on
every rig. Then `on`: the chest gives along the edge and comes back in about two thirds of a second, a
shoulder cut drags that shoulder with the blade, a hard swing more than a soft one; no pop, no stretch
at the hips or neck; look for `the write STICKS`.

## A blade that rests in him (2026-12-17, BLADE-IN-BODY.md)

While the player's drawn blade is held in or on an enemy (`blade_body.txt`), the bone it is at is pushed by the
same writer, at the blade, for as long as it presses (`HitReactBodyGame.h Press`, `BoneGive.h HeldStep`): up in
about 0.1 s, back in about 0.3 s once the blade has left. It is one more push beside a blow's three, at most
`blade_body.txt give` cm (5) over his weight. The blow's own spring stays (`push 10`, `push_max 16`, `back 0.35`, the
shipped numbers; the test file's `push 28 push_max 45 back 0.7` were only to see whether it showed).
