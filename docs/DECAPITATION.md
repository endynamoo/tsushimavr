# Decapitation: a killing cut across the neck takes the head off (research, 2026-12-11)

> **Status (2026-12-11, feat/decap-1):** stages 0 and 1 BUILT, untested live. Stage 0: fb4613ce's
> own head rebased onto main (the shipped `dismember.txt` is `power 0.8`, no `row ... head`); the
> Halberdman keeps the game's head row (a flying head with its helmet). Stage 1: `head_across 30`,
> `head_power` (default: `power`), `head_gap 750` in `dismember.txt`; Mushin's strike (any hit in its
> focus) needs no power or angle; bosses and duelists (EliteBoss.h Rank::Boss) and animals keep
> their heads, as brutes do; Kage-Kubi's kill goes through `dismember::KageKubiCut` unless
> `kage_kubi.txt` names `head key|row`. Each neck kill logs `HEAD off ... a neck kill TAKEN by the
> mod's own head|the game's head row` or `HEAD not cut (a neck kill REFUSED) ...: <why>`.
> Stages 2 to 5 are not built. The research as written follows.
>
> **Status (2026-12-11, feat/decap-2):** stages 2 and 3 BUILT, untested live. See "Stages 2 and 3,
> as built" at the end: a flying head for every enemy kind that has no game head row (the puppet
> head, b1), and blood from the neck.
>
> Research status: nothing built at the time of writing. Addresses are [static]
> in `GhostOfTsushima.exe` v1053.9.1110.1020 unless marked [live]. The SETUP/DISMEMBER entry bytes
> and DISMEMBER's call sequence were read again today (below, "Re-checked today").

The owner: "Research how we can add decapitations to our dismemberment system."

Builds on: [DISMEMBER.md](DISMEMBER.md) (the system), [KAGE-KUBI.md](KAGE-KUBI.md) "The animation",
[HIT-REACTIONS.md](HIT-REACTIONS.md) (the pose hook and the enemy's head block),
[RAGDOLL.md](RAGDOLL.md) (deaths), [SPAWN-NEVER-APPEARS.md](SPAWN-NEVER-APPEARS.md) (spawn lessons),
`build/housekeeping/captures/DISMEMBERMENT-RESEARCH-2026-12-06.md`, and the unmerged branch
`research/head-fragment` (fb4613ce: "the head's groups by name, and the mod's own head").

## Summary

- **The game decapitates through the same fragment system as its arm cuts**, but it authored a head
  fragment row only for some classes. In the packages, the only head row is the Halberdman's
  (`0F7FD04893972489`, hiding `mongols_06_head_grp` + `mongols_warlord_leader_helmet_grp`, stump
  `mongols_neck_stump_grp`) [static, data, fb4613ce]. That fits the public description: in the flat
  game a decapitation comes from Ghost Stance's Slaughter on Mongol leaders/captains
  ([GameRevolution](https://www.gamerevolution.com/guides/653275-ghost-of-tsushima-dismemberment-can-you-cut-off-limbs-ps4),
  [Sportskeeda](https://www.sportskeeda.com/esports/does-ghost-tsushima-dismemberment)). Before release,
  the developers said that body-part targeting and player-chosen decapitation were not in the game
  ([Wccftech](https://wccftech.com/ghost-of-tsushima-endings-decapitation-difficulty/)). Player reports
  conflict ([Steam thread](https://steamcommunity.com/app/2215430/discussions/0/7093810350793761902)).
- **Swordsmen, spearmen, archers, shieldmen and bandits have no head row**, so the game has no
  flying-head piece to spawn for them. They do have the head, hair and gear groups and a neck stump
  group, named by hash (`HeadGroups.h` on fb4613ce: 39 head, 90 hair, 67 gear, 3 stump groups).
- **Today, live:** no head has ever come off [live, logs of 2026-12-10]. Across all ten logs, the
  only head lines are three refusals: power 0.44 (Skirmisher), a Mushin strike under `power`
  (Shieldman), and across 38 deg (Halberdman). The basic classes refuse with "he has no head row"
  on main.
- **Recommended route:**
  1. Merge fb4613ce's **own head** after one live run: hide the head, hair and gear groups and show
     the stump, with the game's own group workers. No spawn.
  2. Use **the game's own head row** where a class has one: the Halberdman, with a flying head, its
     helmet and the game's physics.
  3. Then a **flying head for everyone else**, as an A/B:
     - **(b1)** a "puppet head" moved by the mod at the pose hook. It spawns nothing.
     - **(b2)** a borrowed leader head row, re-pointed for the victim. It spawns through the game's
       DISMEMBER.
  4. Blood: `SET_BLOOD_LEVEL` now, a calibrated `ADD_BLOOD_AT_POS_JOINT` at the stump next, and a
     blood psys at the neck when one is named.

## 1. What works today and what is missing

| Piece of a decapitation | main (v0.2.x) | research/head-fragment fb4613ce (unmerged, untested) | Missing |
|---|---|---|---|
| Detecting a neck cut | ✅ built: `c_head` + neck joints by name, within 14 cm of the neck line, `power`, `across`, killing; rides the game's finisher (`finisher keep`) | same | Live confirmation. In the logs, cuts fall short on `power` and `across` |
| Head hidden (basic classes) | ❌ "he has no head row" | ✅ built: the group workers hide his shown head, hair and gear groups (`+0x58EFF0`) | Live look (no floating helmet, no hole) |
| Neck stump | ❌ | ✅ built: the stump group shown (`+0x5875A0`) | Live look. Brutes have no stump group |
| A severed head that flies | ❌ | Only where the class has a head row (the Halberdman): the game's piece, pushed by the mod along the blade (`push`, `lift`, through the `+0x68F6EE` hook) | Every other class (sections 2b1 and 2b2) |
| Helmet comes off with the head | ❌ | Own head: the helmet is **hidden** with the head. Game head row: DISMEMBER moves up to 8 attached things onto the piece (`+0x9DAD80` at `+0x68F75D`, when `[[person+0x2E8]+0x38] & 0x40`) and the piece shows the leader's helmet group | The puppet head (b1) keeps skinned gear on the flying head. Loose attached props (straw hats) are untested |
| Blood | `SET_BLOOD_LEVEL(person,1,1.0)`, body-wide; `spot` (ADD_BLOOD_AT_POS_JOINT) off, amounts unknown | same | A spray from the stump (a psys) and blood at the neck |
| The body's death | Game's finisher (`finisher keep`): the head goes when he dies in it (up to 4 s). `finisher replace`: the swing kills and `death_anims.txt` picks a strong death | same | Nothing for stage 1. There is no game ragdoll (RAGDOLL.md); the mod's live ragdoll is corpse-only and probe-only |
| Shipped defaults | ⚠️ main's `ShippedDefaults.h` still ships `row 218BEF2E38174589 head` (the left arm). It is harmless because `kKnownRows` refuses it (logged IGNORED), but the text is wrong | fixed (`power 0.8` only) | Merge fb4613ce. The game folder's file already has the "removed 15:20" note |

**Re-checked today** (read-only byte read and disassembly of the installed exe):

- SETUP `+0x6A1010` starts `83 FA 02 77 49 48 63 C2 ...`.
- DISMEMBER `+0x68F3D0` starts `4C 8B DC 41 57 48 81 EC 00 02 ...`.
- The piece hook site `+0x68F6EE` is `4C 8B F0 ...`, right after `call +0x9D4D00` at `+0x68F6E9`.
- DISMEMBER's sequence is unchanged:
  1. hide list `[def+0x330]`/`+0x338` → `+0x589160` → `+0x58EFF0` (`+0x68F4F0..+0x68F542`);
  2. stumps `[def+0x340]`/`+0x348` → `+0x5875A0` (`+0x68F617..+0x68F63D`);
  3. the piece kind `[def+0x50]` → `+0x5A3B10` → `+0x9D4D00`;
  4. attachments → `+0x9DAD80`;
  5. joint attach `+0x58AD60`/`+0x93E340`, or the fling `+0x849830`, `+0x9E4770`, vtable `+0x178`/`+0x180`;
  6. despawn time `[piece+0x5C8]` (`+0x68FAB1`);
  7. the piece's show list `[def+0x350]` → `+0x5875A0` (`+0x68FAE8..+0x68FB07`).
- After step 7 it calls `+0xD19F90`, `+0x9CA320`, `+0x9C56A0`, `+0x84B800`, `+0x84C340` and
  `+0x85A960`. Lead: these may be the game's reaction to a dismemberment, such as fear
  (`DismemberFearChance`, stat 0x27) or an event. Not followed yet.

## 2. Routes, ranked

### (a) The game's own DISMEMBER for the head row (best look; only where a head row exists)

How it works:

1. `SETUP_DISMEMBERMENT(person, slot, key)` `+0x6A1010` and `DISMEMBER(person, slot, -1)` `+0x68F3D0`.
   This is already the code path used for the arms.
2. The game hides the head groups, shows the stump, spawns a `CDismemberFragment` (PropKind 36) with
   its own head model and helmet, and makes it dynamic (motion type 2).
3. The mod's hook pushes the piece along the blade. The game despawns it after 10 to 20 s.

What exists: fb4613ce picks "the game's head row where one hides a head group by name". For the
Halberdman, all three slots are armed at spawn, so it uses the slot that already holds his head row.

- **Verified:** the natives, the hook, the push, and the row's contents [static and data].
- **Hypothesis:**
  - That the call from the camera update after his death in a finisher looks right.
  - That the leader class seen in the public "Slaughter on captains" descriptions is this
    Halberdman definition. Other leader definitions loaded only in story missions may carry head
    rows too; the `groups` probe lists every row it meets.

**Not available for basic classes.** Why an arm row cannot be re-pointed is in DISMEMBER.md,
"The head's groups": the piece is a model of its own, and the arm row's model holds only the arm's
20 mesh parts.

### (b) Our own: hide the head, cap the neck, and make a head fly

**(b0) Hide and cap: built on fb4613ce.**

- It hides every shown head, hair and gear group with `+0x58EFF0` and shows the stump with `+0x5875A0`.
- It uses the game's workers, the same calls DISMEMBER makes, so the game's own "removed" bits
  (`[person+0x4F0]`) stay consistent.
- No slot and no spawn, so the lowest crash risk of all the options.
- The look is a headless body with a capped neck. No head flies.

**(b1) Puppet head at the pose hook (recommended next; zero spawns).** Do not hide the head
groups. Show the stump, and from the cut on, move the head block's joints in his model-space pose
at `+0xB2E6AC` (`OnModelPoseDone`).

- **The head block:** Jin's 12..493, mapped by hash, with the size, name and distance checks from
  HIT-REACTIONS.md stage 1 (already built on feat/hit-react-1, 2728a6ed).
- **The flight:** a rigid transform of the whole block, written fresh every job:
  - It starts at the neck with the blade's velocity: `push` × speed, at most `push_most`, plus `lift`.
  - Gravity, a tumble from the cut's angle, a ground ray at the head's place (a hypothesis: reuse
    whichever ground query the mod already has), a bounce and roll, then rest.
  - The math is pure, so the selftests can cover it.
- **What follows the head:**
  - The face, hair, beard, and any skinned helmet or mask go with it, because their vertices are
    skinned to those joints.
  - Attached children (a hat on a prop joint) follow if they hang from a head joint. Not verified
    for enemies; HIT-REACTIONS lists it as a stage-1 screen check.
- **Hypotheses (the first live run settles them):**
  - Pose writes stick on an enemy's job (StickCheck, the hit-react stage-1 gate).
  - Vertices weighted across the neck seam stretch towards the body. Fix if seen: take the neck
    joints into the block too, or collapse the seam joints, as `CollapseHead` does on Jin.
  - The body's culling bounds and LOD keep drawing a head up to about 2 m away. Cap the flight
    distance at `fly_most` (150 cm) and land it near the body.
  - The pose job keeps running for a corpse until the game despawns him. HIT-REACTIONS saw jobs
    for living enemies; corpses are unmeasured.
- **Ends with the body:** when the game despawns the corpse, the head goes with it. Nothing outlives
  him, so there is nothing to clean up and nothing to save.

**(b2) Borrowed leader head row (A/B against b1; spawns through the game's own DISMEMBER).**

- The steps:
  1. Copy a loaded leader's head row: its key and data, and a mod-owned copy of its 0x2EA fragment def.
  2. Rewrite the copy's hide list `+0x330` and stump list `+0x340` to the victim's group indices,
     matched by hash through `HeadGroups.h` (his shown head N, hair, gear; his stump).
  3. Keep the show list `+0x350`. It indexes the piece's own groups.
  4. Arm a free slot (`person+0x4028+slot*8`) with a mod-owned row, because SETUP only searches his
     own rows.
  5. Call DISMEMBER. It does the spawn and the bookkeeping. The mod does not.
- The look: the leader's head model (`head_06`) flies, whatever face the victim had. The helmet group
  can be left out of the show list.
- **Risks:**
  - The template is resident only while a leader definition is loaded, so its pointers must be
    re-read from a living leader at each cut, never cached.
  - The mod-owned def must outlive the piece. Never free it; keep one per template.
  - The slot holds a pointer the game never made. Clear it after the call, as the game's own
    calls leave it set.
- Higher risk than b1. Only worth it if b1's seam or culling looks bad.

**(b3) Prop or own geometry: rejected.** No head prop exists without a template. Shipping a mesh
breaks "no game assets"; a generated mesh would not match the victim.

### (c) Brutes, bosses, animals, allies

| Who | Rule | Why |
|---|---|---|
| Brutes (`Brute`, `OniBrute`, `OniBruteElite`, `BloodBrute`) | never (`skip_brutes on`, the default) | The owner excluded them (2026-12-10). Their heads (`mongols_heavy_*`) have **no stump group**, so b0 would leave an open neck. If the owner wants them later, use b1 plus the `CollapseHead` seam collapse, behind `skip_brutes off` |
| Bosses, duels, named story enemies | never | Scripted deaths and cutscenes follow. The same rule as HeadLaunch's "boss: no launch" (EliteBoss.h) |
| Halberdman, leaders | route (a), with the game's own head row | It is the game's own |
| Bandits and ronin (`jpm_*`) | b0/b1 | They have the stump `jpm_01_neck_decapitated_grp` (and `ped_male_01_...` on the 422-group def), so b0 works |
| Animals (wolves, bears, boars, dogs) | never in stage 1 | No head groups by name, other rigs. Later, per rig, from the joint-name table as in HIT-REACTIONS' animal section |
| Jin, allies, horses, Kage-Kubi's own target | never | DISMEMBER's existing gates |
| The game's Blood option off | no cut (as today; `ignore_blood_option` overrides, still no blood) | Matches the game |

## 3. The trigger

These already exist (Dismember.h `Qualifies` and the neck test); decapitation reuses them:

- **A killing blow** (the hit's damage reaches his health), or a queued neck cut that he dies from
  within the finisher (4 s).
- **Not a thrust.**
- **The neck**, by his joints: within 14 cm of the line from the neck's base up through `c_head`
  (`0xF49650839C`), and up to 0.6 of the neck's length past it. Without a neck joint, within 18 cm
  of `c_head`.
- **Power:** DamagePower `power` ≥ 0.8 (the shipped file). Blade speed is already inside it.
- **Across:** the angle between the neck's axis and the blade's sweep plane ≥ 45 deg.

**Proposed additions (words in `dismember.txt`, no new switch file).** A new file would need
registering in `LauncherCore.h` and `uninstall.ps1`, and the head is a part of this system.

| Word | Default | Why |
|---|---|---|
| `head_across <deg>` | 30 | A diagonal neck slice is the natural VR swing. The Halberdman's refusal was 38 deg |
| `head_power <x>` | `power` | Separate from the limbs. Logged near-misses were 0.44 |
| `head_fly puppet\|borrow\|off` | puppet (after its live run) | Picks b1 or b2 for classes with no head row |
| `fly_most <cm>` | 150 | Keeps the puppet head inside culling bounds |
| `head_gap <ms>` | 750 | At most one decapitation per this time (the "rate limit"); `max` pieces still caps the game's pieces |
| `head_spray on\|off` | on once a psys is named | The stump spray (stage 3) |

**Interactions:**

- **Mushin's strike** goes through the same `NoteHit` path (the logs show "Mushin's strike, head").
  It qualifies on the same rules. Mushin's slowed clock stretches the puppet's flight, because b1
  uses `RagdollDrive.h Clock`, the world clock, as hit-react does.
- **Chi-Homura:** a burning blade could use `head_power × 0.75`. Proposed, owner's call. Its
  blade fire does not change blood.
- **Kage-Kubi:** today it has its own `head key`/`head row` path (KageKubi.h `PickHeadRow`). Route its
  kill through `dismember::NoteHit` as a neck cut, so one system decides (the research's
  `dismember::Cut` event, section 5.3). Keep `kage_kubi.txt`'s words as overrides.
- **Finishers:**
  - `finisher keep` (default): the head goes when he dies in the game's finisher. The cut may look
    late if the finisher animation is long.
  - `finisher replace`: the swing is the kill, and `death_anims.txt` gives the strong death.
  - After the first live look, consider `head_finisher replace` alone, so a neck kill is immediate.

## 4. Risks

- **Spawning.** The lesson of SPAWN-NEVER-APPEARS.md: making an object by a partial path skips the
  game's bookkeeping and crashes later, for example the director's walk over a null roster. So:
  - The mod never constructs a game object itself. Routes (a) and (b2) spawn only inside the game's
    own DISMEMBER, which does its own linking, despawn time and attachment moves.
  - b0 and b1 spawn nothing.
  - Every call is SEH-wrapped, and the first fault turns the cut off until restart (as today).
  - `max` pieces (6) and `head_gap` bound the count.
- **A dying or freed person.** Calls run only on the camera update (the game's thread), for a person
  found again in the world's list that tick. b1's per-person state is dropped when his job stops
  matching (`[person+0x278]+0x40`) or he leaves the list.
- **Save/load.** Corpses, pieces and the removed-group bits are not saved (bodies are transient).
  b1's state is in memory only, keyed by person and cleared on a load or fast travel (which
  load signal to use is a stage-3 detail).
- **Culling and LOD.** b1's head stays within `fly_most`. If distant LODs drop the skin palette, the
  head may snap back at range (hypothesis; the live run looks for it).
- **Wrong parts.** The built-in arms (`kKnownRows`) cannot be renamed to head. b0 hides only groups
  named head, hair or gear in `HeadGroups.h`. b0 is refused unless at least one head group shows and
  at most 64 groups change.
- **Cutscenes and scripted deaths:** gated off (bosses, duels, menus), as the other features are.

## 5. Staged plan

| Stage | What | Effort | Selftests | Log lines to verify live |
|---|---|---|---|---|
| 0 | Rebase `research/head-fragment` (fb4613ce) onto main, fixing ShippedDefaults. One live run with `groups`: kill a swordsman, a spearman, a bandit and a Halberdman across the neck | 0.5 h + one bout | `dismember_selftest` (fb4613ce's added checks: names, head sets, workers on the pinned exe) | `dismember: the group workers found (...)`; `dismember: HEAD off X (...) ... the mod's own head (no game head row): hid H of G head group(s) ..., 0 head(s) still shown after (reads back), showed 1 neck stump(s) of 1`; the Halberdman: `HEAD off ... row R 0F7FD04893972489, piece kind 14 ...` and the piece's push read back; no `head not cut: ... none of his groups is a head by name` on mongols or bandits |
| 1 | Trigger tuning: `head_across`, `head_power`, `head_gap`, an optional `head_finisher replace`; Kage-Kubi routed through `NoteHit` | 0.5 day | `dismember_selftest`: parse, neck test with the new angles, the gap, Kage-Kubi's cut as a neck cut | `finisher: swing N would kill X: ... his HEAD comes off ...`; refusals now name `head_across`/`head_power`/`head_gap` |
| 2 | Blood at the stump: calibrate `spot` (ADD_BLOOD_AT_POS_JOINT `+0x587250` at `c_neck`, amount 0.5 to 1, radius 15 cm), off until seen. List the victim's prefab table for blood psys names (Chi-Homura's `list`, extended to the person) and instance one at the neck with `+0x747E30` | 1 day | `blood_selftest` / `dismember_selftest`: the request's argument packing | `dismember: blood at the stump of X (joint c_neck ..., amount A, radius R)`; `dismember: psys list of X: ...`; `dismember: spray <hash> on X` |
| 3 | b1 puppet head (after hit-react stage 1's `StickCheck` passes on an enemy): show the stump, move the head block at the pose hook along a ballistic path with ground contact, tumble and rest | 1.5 to 2 days | `decap_selftest` (new, pure `Decap.h`): the flight, ground contact, `fly_most`, the clock with slow motion and pause, the block check, state cleared on a lost job | `decap: X head flies (block 12-493, 482 joints, by name): v (x,y,z) cm/s, spin S deg/s, stump shown`; `decap: X head lands at D cm from the neck after T ms`; `decap: X NOT flown: <block fails the check \| no job in 100 ms \| write did not stick>` |
| 4 | Only if b1's seam or culling looks bad: b2, the borrowed leader row | 1.5 days | the remap of the hide and stump lists by hash (pure); the slot cleared after the call | `decap: X borrowed head row from leader L (template T): hid H, stump S, piece P pushed ...`; `decap: no leader loaded: puppet instead` |
| 5 | Rules for brutes (`skip_brutes off`: b1 plus seam collapse) and animals (per-rig tables), only if the owner asks | later | per-rig joint tables | `decap: brute X: collapsed seam ...` |

**First live run (stage 0), the steps:**

1. Put `groups` in `dismember.txt` beside `power 0.8`. Start from the launcher and record the bout.
2. Kill each kind with a flat, firm swing at the neck that the game turns into its finisher.
3. Look for: the head gone at his death, a capped neck, no helmet or mask left floating, and on the
   Halberdman a flying head and helmet. The arms still come off in the game's own finishers.
4. Read the lines from the stage-0 row above. Then take `groups` out again.

## Sources

- GameRevolution, "Ghost of Tsushima dismemberment: can you cut off limbs":
  https://www.gamerevolution.com/guides/653275-ghost-of-tsushima-dismemberment-can-you-cut-off-limbs-ps4
- Sportskeeda, "Does Ghost of Tsushima have dismemberment":
  https://www.sportskeeda.com/esports/does-ghost-tsushima-dismemberment
- Wccftech, "Ghost of Tsushima has only one ending, decapitation and body part targeting not possible":
  https://wccftech.com/ghost-of-tsushima-endings-decapitation-difficulty/
- Steam Community, Director's Cut discussion on dismemberment (player reports, conflicting):
  https://steamcommunity.com/app/2215430/discussions/0/7093810350793761902
- Everything else is this repository's own static analysis of the installed exe and the player's
  own unpacked data (hashes only; nothing of it is in the repository).

## Stages 2 and 3, as built (2026-12-11, feat/decap-2)

Code: `src/game/Decap.h` (pure: the words, the launch, the flight, the head block, the rigid move,
the write check, the pulses; `tests/decap_selftest.cpp`), `src/game/DecapGame.cpp` (the slots, the
pose hook, the camera's checks), `DismemberGame.cpp` `CutOwnHead` (the hand-over), and
`GashGame.cpp` `NeckSpots` (the blood).

**The flying head (b1).** A neck kill on a man with no game head row (every kind but the
Halberdman) no longer hides his head. His neck stump is shown, his head groups stay shown, and his
head block flies:

- The block: his joints from the seam (`head_seam upper`, the default: the joint above his neck's
  base, c_neck1 or c_neck by name; `base`, or `skull` for c_head) to his joint named as Jin's 493
  (the last head joint). Joints of it farther than 40 cm from his skull at the first job stay where
  the game puts them; at least 70% must be the head, or it does not fly.
- The flight: planned once at the cut, on the world clock (slow motion stretches it, a pause holds
  it, both eyes see the same pose). It leaves his skull along the blade at `head_push` 0.35 of its
  speed (at most `head_push_most` 600 cm/s) plus `head_lift` 220 cm/s up, falls at 9.8 m/s2,
  bounces (restitution 0.3, below 60 cm/s it slides), slides to rest, and tumbles across its path at
  up to `head_spin` 720 deg/s by the swing's speed. Its rest is within `fly_most` 150 cm across the
  ground (the speed across the ground is scaled down to fit).
- The ground: one ray down at the planned landing (the camera update, `groundray::CastSolid`
  with the ground flags), kept if within -150..+100 cm of his feet, else his feet.
- The write: each pose job, the head's joints at the cut (world rows and places from the skull)
  are turned and moved to the flight's place and put back into his model space with this job's
  world matrix, so the body may fall, turn or ragdoll as it will. Written after `hit_react`'s and
  the ragdoll's writes. It goes on after the rest, every job, until he is gone, so the head never
  snaps back.
- Fallbacks (each logged; the head is then hidden as stage 1 hides it): the block fails the name
  or distance check, no pose job of his within 150 ms, his job changes, the write cannot be made,
  or the first flight's write does not show in his palette (6 checks of the drawn skull against the
  written one; then no flight until the game restarts). Eight heads at once at most; a ninth hides
  the oldest's.
- `head_fly hide` turns the flight off (stage 1's look).

**Blood from the neck (stage 2).** With the game's Blood option on: two spots of the game's blood
(gash.txt's ADD_BLOOD_AT_FIXED_POS, the call the gashes use live) at the cut, between his neck's
base and skull (the stump's top and the head's underside, together at that moment) and at the base,
9 cm, amount 1.5; then a pulse at the stump every 250 ms for `bleed_ms` 1500, smaller each time.
Also on the Halberdman's game head row. `head_bleed off` turns it off. Not built: a spray (the
blood shot entity CBloodShot +0xC3A700 and the psys list are not researched yet).

**The trigger.** Unchanged from stage 1. A note from the live log of 2026-12-11: the one refusal
quoted ("across 35 deg of 45") was an Iai dash at the Archer's body (112 cm, by height), so the
limbs' `across` 45, not the neck's `head_across` 30. No neck kill was refused by its angle today.

**What a single neck kill logs (live check).** Kill a swordsman, spearman or bandit with a firm
swing across the neck (or in the game's finisher after one), then grep `dismember\|decap`:

1. `dismember: HEAD off X (...) ...: his HEAD FLIES (the mod's puppet head, no spawn: ...; slot 1,
   head block F-L (skull S, N joints, the neck's upper), launched V cm/s (...), tumble T deg/s; plans
   to land D cm out after M ms, B bounce(s), rest R cm from the neck after M2 ms (...); ground ...);
   showed 1 neck stump(s) of 1; ...; the neck bleeds: 2 spot(s) ..., then 5 pulse(s) ...`.
2. Once per game: `decap: X the flying head's write STICKS (... 6 of 6 checks)`. "does NOT stick"
   means the pose write does not reach his skin: every head is hidden from then on.
3. `decap: X head lands D cm from the neck after M ms (J jobs, W writes, H of N block joints moved,
   0 refused)` and `decap: X head rests R cm from the neck after M2 ms, B bounce(s); C cm drawn from
   where the game has his skull`.
4. `decap: X the stump bled 5 of 5 pulse(s)`.
5. If the head cannot fly: `decap: X head NOT flown: <why> ... his head is hidden on his body
   instead` and `dismember: HEAD of X hidden after all (...)`, or in the HEAD off line itself `his
   head HIDDEN, no flight (<why>)`.

On screen: the head leaves the neck along the swing, tumbles, lands and rests; the body has a capped
neck; blood at the stump and the head's cut. Look for: neck skin stretched between the head and the
body (then try `head_seam base` or `head_seam skull`), a head that snaps back at a distance (culling
or LOD), a helmet or hat left floating at the neck, and a head through the ground on slopes.

## After the first live look (bout 293, 2026-12-11, feat/decap-3)

The owner: "decapitation works, but it's a little janky. Let's see if we can figure out why the
meshes are stretching. ... It also needs to pop off and fly, and some blood effects coming out of
the neck would be good." The log: a Spearman, head block 11-531, launched 505 cm/s, landed 84 cm
out after 391 ms, rested at 132 cm; the write STICKS; the stump bled 5 of 5 pulses.

**The stretch, its root cause.** The skin is blended across several joints, and the neck's skin
(part of the head's mesh group, which the game hides whole in its own decapitation) is weighted
across the cut: to the neck's lowest joint (10 on the Spearman), which stayed with the body, and to
the joints above it (11-13), which flew. Each such vertex was drawn between the two places: a sheet
of skin from the stump to the flying head. No seam alone ends it: the neck's lowest joint also holds
the body's collar and the stump, so it cannot fly; and the skull's own subtree as the seam (Jin's
17..493) leaves the joints between the neck and the skull on the body, the same sheet from there.

**The fix: the seam's collapse (`neck_collapse on`, the default).** As `CollapseHead` hides Jin's
own head in first person (every head joint onto one point at the neck's base, rows x 1e-4, the skin
closing over a short distance), each side of the cut is collapsed onto one point every pose job:

- the body's side (the neck's lowest joint by name, `c_neck` before `c_neck1`) onto its own place P;
- the head's neck (the joints between it and the skull, moved with the head) onto the moved first
  joint's place Q.

A vertex weighted to both sides is then drawn on the line PQ, and its triangles have no area
(`decap_selftest` "collapse": a 3-vertex seam triangle has area before, none after). A vertex
weighted to the body's side and the chest pinches toward P over a few cm (the collar closes over the
stump); one weighted to the head's neck and the skull pinches toward Q (the flying head's neck closes
under the jaw). Picked over the other two options because it ends every vertex that spans the cut
whatever the weights, without knowing them: a seam choice cannot (above), and hiding the neck's
mesh groups would hide the face with them (the neck is in the head's group). Not reached: a vertex
weighted to a moved joint and an unmoved one outside the neck (the spine's top); the headset shows it.

**Pop off and fly.** The defaults are the owner's live file: `head_push 0.6`, `head_push_most
1000`, `head_lift 450`, `fly_most 350`. A pop comes first: `head_pop 10` cm straight up off the
neck in `pop_ms 60`, easing out, no tumble yet; the arc starts at its top.

**Blood out of the neck: the game's own blood particle system.** Read from the exe (static,
v1053.9.1110.1020): `SET_WEAPON_BLOOD_PSYS` (+0xCF30C0 -> +0x657660 -> +0x635FC0) stores a psys
in the blood manager's table (+0x14ACE68, +0x88 + i * 8, kinds 0..8). The blood manager's event
+0x636610 ends (+0x637490) by starting its kind's psys on the person: +0x5A3760(psys, 0x102, 0)
makes the instance, +0x849830(it, person, 0x20) puts it on him, +0x74D730(it, -1) starts it, and it
plays out on its own. DISMEMBER attaches its piece to one of his joints instead (+0x68F7A6):
+0x58AD60(person, joint name hash) is the joint's index and +0x93E340(it, person, index, 0x13)
attaches it. The spray is the event's three calls with that joint attach (each prologue byte-checked
at start; SEH; a fault turns sprays off until the game restarts): at the cut and at each 250 ms pulse
for `bleed_ms`, on his chest's highest spine joint by name (`c_spine5` .. `c_spine2`, `c_chest`;
the neck's own are collapsed, and a collapsed joint would shrink the effect to nothing), and for the
first 3 pulses on the flying head's skull (`head_trail`). Only with the game's Blood option on.
`spray_kind <0..8>` picks the table's entry (default: the first set); which kind looks like a spurt
is the headset's call. The spray's direction is the effect's own on that joint (the event never
aims it); aiming it along the neck would need the instance's transform, not researched.

**What one neck kill logs now** (grep `dismember\|decap`):

1. At the start: `decap: the spray's code found (... the blood manager +0x14ACE68)`.
2. At the first spray: `decap: the game's blood psys table (blood manager +0x88, by kind 0-8; name
   hash): 0:psys ... 1:none ...`.
3. `dismember: HEAD off X ...: his HEAD FLIES (... head block F-L (...; seam COLLAPSED: body side
   L-F-1 onto the stump's point, head's neck F-S-1 onto the head's), pops 10 cm in 60 ms, launched
   ...); ...; the neck bleeds: 2 spot(s) ..., then 5 pulse(s) ...; the spray STARTED on his chest
   (joint J) (blood psys K), and on the flying head`.
4. `decap: X the flying head's write STICKS`, `decap: X head lands ...`, `decap: X head rests ...`.
5. `decap: X the stump bled 5 of 5 pulse(s); sprays: 5 of 5 on his chest, 2 on the flying head`.

On screen: no sheet of skin between the stump and the head (the neck closes on both sides), the head
pops up then flies 2 to 3.5 m, the game's blood effect at the neck in pulses and briefly on the head.

## Bout 303: the collar armour, and the spray's table (2026-12-11, fix/decap-4)

The owner: "Can you see why the neck mesh is still getting exploded? It's getting all mangled."
The log (16:40:33.944): an EliteSwordman in the game's finisher, head block 10-531 (skull 14), seam
collapsed (body side 9, head's neck 10-13), flown 310 cm, the write STICKS.

**What the recording shows** (bout303_part1.mp4 at 705.3-709.5 s, frames read): a wide sheet of
his red lacquered armour with its gold trim, from his shoulders up to the flying head, metres long;
then a long gold and brown strip across the field from the body to the head for as long as the head
lies there. Not the neck's skin: the collapse closed that.

**Root cause.** The block was every joint between his neck and his joint named as Jin's last head
joint, by index. On his rig that range is 522 joints where Jin's is 482, and only 87% of the names
are Jin's (hit_react's census of the same 656-joint rig): about 70 of his own joints sit among the
head's in his rig's order, and 521 of the 523 were within 40 cm of his skull, so all of them flew.
His collar and shoulder armour's joints are among them, and that armour's skin is also weighted to
his chest and shoulders: every such vertex was drawn between his body and the head.

**The fix: the head by Jin's names, his own joints by place.** Jin's 17..493 is his skull's own
subtree (read from the skeleton's parents, CameraProbe.cpp), so only a joint named as one of them
flies as the head; one named as Jin's 12..16 is the neck (collapsed as before). A joint Jin does not
have is placed at the first job: it flies only above the neck's middle (along the neck from its base
to the skull, at least 0.5) and within 30 cm of the skull (a helmet's, a hat's, a topknot's); else it
stays with the body, written back as the game has it. Picked over the other two: finding the shared
ring by motion needs history of the joints' motion before the cut (the job gives one pose), and a
distance cap would still draw a sheet, only shorter. Hiding groups cannot help: the armour is a body
group. The finisher is not the cause: the game animates the body there, and the head's write comes
after it every job (the write STICKS).

Log: `... head block 10-531 (skull 14, 522 joints: by name H head, N neck, E his own (placed at the
first job ...)` and at the landing `... of his own joints F flew and S STAYED with his body ...`.
What it can still miss: a helmet's neck guard hanging below the neck's middle stays with the body,
so it would stretch from the body to the flying helmet. Look at helmeted kills.

**The spray's table was not empty.** The log's `0:NOT-psys ... 2:NOT-psys ...` showed entries 0,
2-4 and 6-8 set; the check was wrong. The table does not hold psys resources (kind 0x3C8 at +0x10)
but objects the game makes the instance from through their own vtable (+0x5A3760: `call [vtable +
0x1C0]`). An entry is now taken as the game takes it: an object whose vtable and its +0x1C0 lie in the
image. The table's line now reads `k:PLAYABLE(vtable +0x..., +0x10 ...)`. When no spray plays, each
pulse puts two of the gash's spots (9 cm, 1.5 x) at the stump and 10 cm below it instead of one.


## Bout 322: why the puppet head stretches, and the clean cut (2026-12-14, fix/dismember-meshes)

The owner: "I wanted to finish dismemberment. It works, but strangely, and there's still a mingling of
meshes when the heads pop off and the limbs pop off."

**What bout 322 shows** (bout322_part1.mp4, 690.5 to 697 s; tsushimavr.3.log 11:53:17, two Kage-Kubi kills
on SpikeShieldmen): the head rises straight up off the body, and a tube of neck skin, wide under the jaw
and narrowing to a point at the collar, joins it to the body for as long as it flies. Then it falls back
onto the corpse. The log: `launched 450 cm/s (0 0 450)`, `plans to land 0 cm out`, `rest 0 cm from the
neck`. Kage-Kubi's kill carries no blade motion, so the only velocity was the lift. Another kill (bout 9.log,
an Archer) launched at `(-336 -328 -163)`: down into the chest.

**Root cause: the game's skin weights.** The tube is not a seam choice. The mesh weights were read from the
player's own unpacked copy (`mongols_01_head.xmesh` submesh `AEB11B81D91337A7`, 14107 vertices, and
`mongols_neck_stump.xmesh` `8DBA54A0386D65B0`, the metadata in `core_common.sprig.xpps`; a research script,
the format as the MIT-licensed public Ghost of Tsushima Blender Toolkit (Dave349234) reads it; nothing
of it is in the repository). Their indices are the rig's joints: 0-8 the spine and chest, 9-13 the neck,
14-531 the head, 532 and 567 the clavicles.

| Head mesh vertices | Count | Height | Joint 9's share (median) |
|---|---|---|---|
| head only | 12760 | 156-181 cm | 0 |
| neck and head | 612 | 152-167 cm | 0.41 |
| chest or clavicle and neck | 527 | 146-157 cm | 0.53 |
| chest or clavicle, neck and head | 61 | 156-163 cm | 0.45 |
| chest or clavicle only | 119 | 141-154 cm | 0 |

Joint 9 (c_neck) carries about half the weight both of the ring that blends into the chest and of the ring
that blends into the skull. One palette poses every mesh of his, so joint 9 can only be in one place: with
the body (the head's ring is drawn from the body to the flying head, the bout 322 tube), with the head (the
chest's ring is drawn from the collar to the head), or collapsed to a point at either. The game's neck
stump is no better. It is weighted to the neck (9, 10, 11), the clavicles and **head joints** (15, 210-217:
251 of its 1004 vertices), so it stretches towards a flying head too. A simulation over the real triangles
(body still, head moved 2 m) measured the stretched area for each arrangement: about 3300 to 7000 cm² of
head mesh and 3300 to 7600 cm² of stump in every one (today's two-sided collapse: 3400 and 5100). No joint
arrangement parts this mesh cleanly. The game's own decapitation (the Halberdman's head row) works because
its flying head is **a model of its own**: the body keeps its skeleton, hides the head groups and shows the
stump, which then sits exactly as authored.

**The fix: the clean cut (`head_fly clean`, the default).** A neck kill on a kind with no game head row now
does what the game's own decapitation does to the body: his head, hair and gear groups are hidden with the
game's own group worker (their meshes, physics and attachments), his neck stump is shown, and **his skeleton
is not touched**. The stump is drawn as the game authored it, the neck ring is gone with the head group, and
nothing stretches or mingles. The blood is the same (spots at the cut, pulses at the stump), and the spray now
plays at the stump's own joint, his neck's base, since nothing is collapsed. The Halberdman's head still
flies, because it is the game's own separate piece. `head_fly puppet` keeps the old flight for A/B. It now
always leaves the body: at least 250 cm/s across the ground (away from the player when the blade gives no
way, as in Kage-Kubi's kill) and at least half of `head_lift` up. Its neck still stretches.

**What a flying head needs (research, not built).** A head that falls on its own needs his head meshes in
a model of its own. There are two leads:
1. **A piece from his own model.** DISMEMBER makes its piece with `+0x5A3B10(data, ...)`, where data is the
   row's entity template. Its resource array is `[data+0x10]` (0x20-byte entries, count `[data+0x18]`).
   A template whose model is his own, with only his head groups shown on the piece, would be a real head.
   The arm rows' pieces prove the rest: their own skeleton, physics and despawn.
2. **Per-skin palettes.** Each skin of a model has its own section of the GPU palette. The skin records are
   0xD0 bytes at `[[person+0x6A0]+8]`, and each one's offset `+0x9C` is set at `+0x5793B0` by its joint
   count `[[rec+0x10]]`. The skinned draw's binder `+0xAAD940` reads that offset through `+0x9D8770`. If
   the sections are filled on the CPU, the head's skins could take the flying head's matrices while the
   stump's and the body's keep the body's. Where they are filled is not found yet.

**Logs:** `dismember: the severed head: head_fly clean (the game's own decapitation look: ...)` at the
start. At a neck kill: `dismember: HEAD off X (...): ... his head HIDDEN, no flight (`head_fly clean`, the
default): hid H of G head group(s) ..., 0 head(s) still shown after (reads back); showed 1 neck stump(s) of
1; ...; the neck bleeds: ...; the spray STARTED on his neck stump (joint J)`.

## The flying head's own palette (2026-12-14, feat/flying-head)

> **Corrected by bout 368 (2026-12-17, at the end of this file).** The build below moved each draw's *start* to
> a copy inside his own palette. The game's shaders ignore the start for a vertex of his skeleton, so no head
> ever flew this way; the log only counted the redirected draws. The head now has a palette buffer of its own.

The owner: "Clean stump with truly flying head." The clean cut (above) keeps the stump as authored but
has no flying head. This section is the research and the build of the head that flies apart from it.

**The leads, weighed.**

| Lead | Verdict |
|---|---|
| A second copy of his model, or the game's own head prop | No head prop exists for the basic classes (DISMEMBER.md "The head's groups"). Spawning a second person or model by a partial path is the SPAWN-NEVER-APPEARS.md risk. Rejected |
| The game's fragment system with a head piece from his own model | A row's piece is spawned from an entity template whose model is a separate file. A template re-pointed at his model would need its model, physics and group-visibility layout, none of it read yet, and a crash cannot be seen without a live run. Kept as the next lead if this one fails |
| Our gadget renderer with the game's head mesh | Needs his head's vertex and index buffers and weights read from GPU memory at run time, and our own lighting. Less faithful (no game shadows or lighting). Rejected |
| **A separate palette for his head's meshes** (the dismember agent's lead 2) | **Built.** The game draws his head, lit, shadowed and depth-tested as always. Only the matrices that its draws read are different |

**How the game skins a person** [static, v1053.9.1110.1020, read 2026-12-14]:

1. Each frame, `+0x59F880(…, binding, part, …)` (the draw lists call it once per frame per binding) asks
   `+0x5793B0` for the palette's size. That is the sum of the skin records' joint counts, and each
   record's start is written at its `+0x9C`. It then allocates that many 0x30-byte matrices from the
   frame ring (`[[binding+8]]`; the palette objects at `+8`/`+0x10` swap each frame) and grows the GPU
   buffer (`[[binding+8]+8]`, `+0x7E2A20`) to fit. `[binding+0x18]` is the frame it was made for.
2. A worker, `+0x59EC90` (list `+0x1EF2340`) or `+0x59F050` (list `+0x1EF2360`), fills it. For each
   joint j < `[person+0x280]` - 1, it multiplies his pose ring's model matrix
   (`[person+0x508 + 0x18 * [person+0x2DA]] + j * 0x40`) by the inverse bind
   (`[[[person+0x2F8]+0x660]+0xA8] + j * 0x30`), turns it by his world rows (`+0x150..+0x170`) and
   places it relative to the camera (`[MainView+0x550]`, in xmm6 or xmm14). The result is three rows
   of four floats: world_i = row_i.xyz · v + row_i.w. Then `+0x5063C0(rows, bytes, buffer, 0)` uploads
   it.
3. The palette binder `+0xAAD940` (the main view's and the shadow passes' skinned draws, two callers)
   puts the part's record start (`+0x9D8770`: `[binding+0x78] + [part+0x16] * 0xD0`, `+0x9C`) into
   the draw's constant block at `+0x10`.
4. The draw record's binding is his render model `[person+0x2E8]` (owner `+0x68` = the person, as
   `head_view` found live). A part is entry i of `[binding+0x70]` (0x20 bytes; the count is
   `[[binding+0x48]+8]`). A group's mesh range indexes these entries (`+0x9D9F90`, the group
   workers' hide).

**The build (`head_fly fragment`, the default).** It uses four mid hooks, each found by its bytes at
its place or by a unique pattern (Decap.h `kSites`, checked on the pinned exe by `decap_selftest`). It
spawns nothing and does not touch his skeleton.

1. **The size** (`+0x59F93B`, after `+0x5793B0`): a flying head's palette is made B + L matrices big.
   B is the game's size and L his joints less the root. It is refused when B < L, a layout not
   understood.
2. **The fill** (`+0x59EFC8` in the first worker, `+0x59F352` in the second, before the upload):
   - The first time, his rows as the game posed them are kept and made absolute (plus the camera).
   - Every frame, the copy at [B, B + L) is written: each kept row moved by the flight (x → pos + R
     (x − skull)) and made relative to this frame's camera.
   - The upload is raised to B + L rows.
   - This only happens when the palette was made bigger for this frame (`[binding+0x18]`), so a head
     taken mid-frame waits a frame and never overruns the ring.
3. **The draw** (`+0xAADA10`, in the binder): a draw of one of his head's parts (a bit set at the cut)
   takes start + B, but only while this frame's rows are the ones the copy went into.

**What flies.** Every shown head, hair and gear group (HeadGroups.h, the same set `clean` hides) whose
parts are all skinned by records inside his L joints, or by no record at all. A part with no skin record
(`[part+0x16]` < 0) gets start 0 from the binder's lookup (`+0x9D8770`), his skeleton's own rows, which
the head's copy holds (2026-12-15: refusing those hid every mod-own head that day, 6 of 6, "no skin
record": only the stump was seen). A group with attached things (children: a hat
hung on a joint would stay on his body) or with a part that cannot be drawn from the copy is hidden
as `clean` hides it. The stump is shown. The body, the stump and the collar keep his own palette,
posed as the game and the ragdoll pose him, so nothing stretches. The head keeps its whole mesh as it
was at the cut (the neck's ring included, as the game's own head piece does), turned and moved as one.
The main view, both eyes and every shadow pass draw it the same.

**The flight.** It is the puppet's closed-form path (Decap.h `Plan`): a pop, an arc along the blade
and away from the player, bounces, a slide and a roll to rest within `fly_most`, with one ground ray at
the landing. It runs on the world clock, so slow motion stretches it and a pause holds it. The head
stays until his body is gone. The neck bleeds at the stump (the spray on his neck's base). There is no
trail on the head, because the head's skeleton is not his.

**Fail-safes** (each logged; the head is then hidden on his body, as `clean`):
- the hooks are not all found;
- his render model's owner is not him;
- no group can fly;
- no copy written in 500 ms;
- copies written but no head part drawn from them in 500 ms;
- a head draw with no palette of his (not moving or pre-skinned: it would show on the body);
- a fault writing the game's rows (then no more flying heads until restart).

At most 8 heads fly or lie about; a ninth hides the oldest's.

**Not known until the headset run:**
- whether a person's draws are ever "not moving" or pre-skinned (the stand-in check above);
- whether the second worker's place (`+0x560` + `+0x540`) is the same absolute place as the first's
  `+0x180` (if not, a head drawn by the second worker would be offset);
- culling: the head is drawn with his body's bounds, so with his body out of view the head may
  vanish (it lands within `fly_most`, 350 cm);
- how the motion vectors look on the head's first frame (the previous palette has no copy yet).

**Logs** (grep `decap\|dismember`):
- At the start: `decap: the flying head's own palette hooked (the palette's size (+0x59F880) +0x59F93B,
  ... the palette binder (+0xAAD940) +0xAADA10)`.
- At a neck kill: `dismember: HEAD off X (...): ... his HEAD FLIES apart from a clean stump (`head_fly
  fragment`, ...; slot 1; F of G head group(s) fly (P part(s) drawn from a palette of their own, L
  joints), H hidden (...), launched ..., plans to land ...); showed 1 neck stump(s) of 1; ...`.
- Then:
  - `decap: X the flying head is drawn from its own palette (N sized, N copies, N parts drawn, 0 refused): the
    stump stays on his body`;
  - `decap: X head lands D cm from the neck after T ms`;
  - `decap: X head rests R cm from the neck after T ms, B bounce(s) ...; it stays until his body is gone`.
- On a fallback: `decap: X the flying head NOT drawn from its own palette: <why> (...): his head is
  hidden on his body instead (`clean`)`, then `dismember: HEAD of X hidden after all`.
- `head_fly clean` turns it off (the head hidden, the stump shown), and `head_fly puppet` gives the old
  flight.

## Masked heads (2026-12-16, fix/decap-masked-heads)

The owner (headset, 2026-12-16 ~08:45): "When I dismember enemies I don't see their head pops, and it looks
like when they're wearing a mask it stops it from working. ... when they have a mask, we trace that model ID
and put it on the beheaded model so that it's consistent."

**The evidence** (tsushimavr.log, session from 08:28). There were four head cuts, all of masked Oni. Each one's
mask came from our AddGroup (`oni: masks: ... the Oni mask mongols_..._oni_mask_0N on`), none had attached things,
and each hid part of the head:

| Enemy | Mask (its groups) | The cut's line |
|---|---|---|
| 5C3F8AB7000 OniBerserker | mongols_melee_oni_mask_02 (mask, hair, rope) | `2 of 4 head group(s) fly ..., 2 hidden (0 with attached things, 2 with a part that cannot fly: its skin record lies past his joints)` |
| 5C3F9939000 OniArcher | mongols_ranged_oni_mask_01 (mask, hair) | `1 of 3 head group(s) fly ..., 2 hidden (... 2 with a part that cannot fly ...)` |
| 5C3F992F000 OniShieldman | mongols_melee_oni_mask_01 (mask, hair) | `2 of 3 head group(s) fly ..., 1 hidden (...)` |
| 5C3F9948000 OniBrute | mongols_heavy_oni_mask (mask, hair) | `2 of 3 head group(s) fly ..., 1 hidden (...)` |

The heads did fly (`the flying head is drawn from its own palette (... 52 parts drawn, 0 refused)`, then
`head lands`, `head rests`), but they flew without their masks. The masks were not lost by the trace: they are
model groups whose hashes are in HeadGroups.h, so each one was found as one of the head's groups. They were
refused because of how they are skinned.

**Why** [static, v1053.9.1110.1020, read 2026-12-16]:
- `+0x5793B0`, the palette's size, gives every skin record with `[rec+0x18]` set a section of its own *after*
  his skeleton's rows (the u16 at `[binding+0x90]`). The section starts at `[rec+0x9C]` and has `[[rec+0x10]]` rows.
- `[rec+0x18]` and `[rec+0x20]` are two GPU buffers of `[[rec+0x10]]` float3s, made by `+0x57A570` for every
  record that a *shown* part uses and dropped for the rest (`+0x9D7070`, which the group workers call). These are
  a particle simulation's positions, now and before.
- `+0x57D2A0` builds each record's simulation job every frame. It sets the time step, the damping and the gravity
  from the record's data (`[rec+0x10]+0x20..+0x28`), the camera it last ran for (`+0x50`/`+0x60`), and the palette
  section it writes: `[job+0x100]` = the start of its record (`[rec+8]+0xC`).
- Neither CPU worker (`+0x59EC90`, `+0x59F050`) writes past his joints. They fill and upload his skeleton's L
  rows, and the simulated rows are written on the GPU.

So the Oni masks, their hair and ropes, the heavy's hair and any hanging helmet cloth are gear that the game
**simulates**. The head's copy holds his skeleton's rows, moved by the flight, and it cannot carry rows that the
GPU writes. Each such part was therefore hidden with the cut, and the head flew bare.

**The fix (`head_gear rigid`, the default).** The simulated gear flies rigid on the skull:
- The gear's vertices are in his model's bind space. A vertex weighted to several particles needs one common space,
  and the mask sits on the head as authored. So the skull's own skinning row draws the gear where it sits on the
  skull in his bind pose. That row is his skeleton's, kept at the cut and moved by the flight.
- The palette gets G more rows after the head's copy, at [B + L, B + L + G). G is the most rows of any piece of gear
  that flies, and each of those rows is the skull's moved row. A gear part's draw takes start B + L. Its local
  particle indices are all in [0, G), and since every row is the same, the mesh moves as one with the skull.
- The gear keeps its authored shape on the flying head. It does not swing. It is drawn nowhere on his body, because
  each of its draws is the head's.
- A check at the first copy: the skull's kept row, applied to the skull's bind place (from its inverse bind,
  `[[[person+0x2F8]+0x660]+0xA8] + skull * 0x30`, local = M x + t as the worker reads it), must land within 15 cm
  of where the game has his skull. If it does not, or if a draw of the gear has no palette of his, those groups
  are hidden on his body after all by dismember's group hide. The rest of the head still flies.
- `head_gear hide` (dismember.txt) gives the old look: that gear is hidden with the cut.

**What is traced.** It is every shown head, hair and gear group by its id: the group's hash, the game's name hash
of `<mesh>_grp`. HeadGroups.h covers the head, hair, brows, beards, helmets, hats and masks of every enemy kind,
and it includes the Oni mask sets. The masks and helmets that the game's own flavors show are groups like these.
A group with attached things (children: a hat hung on a joint) is still hidden. Today none of the masks had any.
The game's DISMEMBER moves up to 8 such things onto its own head piece, but we spawn no piece.

**Logs** (one line per cut, then one when the gear is settled):
- `decap: X the head's groups at the cut (N shown, by name): #i the Oni mask mongols_melee_oni_mask_02_mask
  B664888F370610FE, 3 part(s): FLIES (0 on his skeleton's rows, 3 the game simulates: rigid on the skull, R
  row(s)); #j HEAD ...: FLIES (...)`;
- in the HEAD off line: `... fly (P part(s) ..., L joints; G of them with gear the game simulates (... part(s)
  rigid on the skull, R row(s); the skull's bind place read)) ...`;
- `decap: X the head's simulated gear (masks, their hair and ropes) drawn RIGID on the flying skull: G group(s), R
  row(s), N part draws so far; the skull's row checked D cm from his skull (at most 15)`;
- when it cannot: `decap: X the head's simulated gear NOT drawn rigid on the flying skull: ...`, then
  `dismember: the head gear of X hidden after all (...): hid H of G group(s); the rest of the head flies`;
- `head lands` / `head rests` count the gear's draws too (`N of its simulated gear`).

**Not known until the headset run:** whether the gear draws use his palette (otherwise it is hidden after all,
which the log says); how well the bind-pose mask fits a face that the animation had moved at the cut; and how the
motion vectors look on the first frame.


## Bout 355: the head never left the body in the main view (2026-12-16 10:19)

The owner: "Dismembering broken. Unmasked enemies' hair mangles the neck mesh up, and no head shown as
dismembered, nor stump." At 08:45 the same morning, before the gear fix, the owner had already said "I don't
see their head pops". The log showed every one of the 8 cuts as a success: `the flying head is drawn from its
own palette`, then thousands of parts drawn, `lands` and `rests`. The unmasked Mongols' hair group
`6E56E2EEF35DAC22` (28 parts: 10 on his skeleton's rows and 18 simulated, 39 rows) was `drawn RIGID`. The
recording (bout355_part1.mp4, about 141 to 143 s) showed the head still on the shoulders, with the hair as a
stiff, spiky sheet at the neck.

**Two causes** [static, v1053.9.1110.1020]:
1. **The draws came before the copy.** `+0x59F880` sizes and allocates his palette, adds him to the bone job's
   list and returns. The draw lists then record his draws through the binder `+0xAAD940` straight away, while
   the bone job (`+0x59EC90`/`+0x59F050`, the fill) runs on a worker. The binder only records a start index,
   and the GPU reads the rows later. The draw hook redirected a draw only when this frame's rows were already
   the ones the copy had gone into (`rows == written`). The main view's draws are recorded first, so they were
   never moved: the head stayed on the body and covered the stump, and only later passes (shadows) flew. The
   counters counted those later passes.
2. **The upload covered rows the GPU writes.** `+0x5063C0(rows, bytes, buffer, offset)` copies CPU rows into
   the palette's GPU buffer: it stages them now and queues the copy. The fill had raised the game's upload from
   his L rows to B + L + G. That also copied [L, B), the simulated records' sections, from CPU ring rows that
   nothing writes, so stale memory landed over the simulation's output. Every simulated piece still shown on a
   flying-head body was drawn from garbage. That is the unmasked Mongols' hair at the neck. Before the gear fix
   the hair group was hidden, so the same garbage went unseen.

**The fix:**
- A draw now takes the copy whenever his palette was made bigger for this frame. `Decap.h DrawTakesCopy`
  checks that `[binding+0x18]` is the frame the size hook saw. The fill writes those rows before the GPU reads
  them, in every such frame. When the head cannot be moved in a frame, the fill writes the game's own rows
  there instead. That puts the head where his body has it, so a redirected draw never reads rows that nobody
  wrote.
- The game's upload is left as it is ([0, L)). The head's rows, [B, B + L + G), go up on their own through the
  same `+0x5063C0` at offset B (`Decap.h CopyUpload`). They never touch [L, B), and they stay inside the
  buffer's rows (`[buffer+0x38]`) times its stride (`[buffer+0x3C]`).
- The upload function is found as the call that follows both fill hooks (`UploadTarget`: the first worker's
  hook + 9, the second's hook + 24). If either is missing or they disagree, nothing is hooked: `clean`.

**Logs:**
- The start line names the upload: `... the head's rows go up by the game's upload +0x5063C0 on their own, the
  simulated sections untouched`.
- The work line counts the draws that the old test refused: `N parts drawn, E of them recorded before their
  frame's copy (the main view's)`.
- `head rests` adds those, plus the copies that kept the game's own rows.

**Selftest:** `decap_selftest` "355" reproduces this session: the 650-joint rig, the hair's 39 simulated rows
and a draw recorded before the frame's copy.


## Bouts 356 and 357: the main view's skinning job, and a cut hidden at once (2026-12-16 11:18 and 11:31)

The owner (11:31): "Arm works. Heads NOT cutting off when they just were, and the hair bug is back." Then, at
11:55, about the README GIF (bout 356, 11:20:57): "That GIF shows we need to fix the flying head. I think it
either flew off or didn't fly at all?"

**What the logs say.**
- **The GIF's cut was never a flight.** At 11:20:57.103, the take's own millisecond, the log reads `decap:
  26B83458000 the flying head NOT drawn from its own palette: his palette was not made in 500 ms (0 sized, 0
  copies ...)`, then `HEAD of 26B83458000 hidden after all`. The camera update reads its clock before the cut
  is taken in the same update, so the unsigned `now - take` wrapped and was huge. The head was hidden on the
  spot (`clean`). The GIF shows exactly that: the cut and no head.
- **The other cuts.** Every one was "drawn from its own palette", yet the head stayed on his body in the view.
  Throughout the 11:31 session, `0 of them recorded before their frame's copy`. So the draw-ordering cause
  named for bout 355 did not happen. The draws the binder moved were real, but they were not the main view's.

**Why the main view kept the head.** [static, v1053.9.1110.1020]
- The main view's skinned meshes are skinned on the GPU by a job before they are drawn (`+0x778B70`, one item
  per part, `[item+0x10]` the binding, `[item+0x18]` the part).
- That job asks `+0x9D8770`, the binder's own lookup, for each part's start at `+0x778CD0`, then keeps it
  (`mov r14d, eax`).
- The flying head only hooked the binder (`+0xAADA10`), which serves the other passes. The main view therefore
  skinned his head from his body's rows. The head stayed on his shoulders and covered the stump, and only the
  shadows flew. The 08:33 masked Oni were the same: their masks and hair were hidden, but the faces stayed.

**The fixes:**
- A fifth hook (`kPreSkinSite`, `+0x778CD5`) gives the skinning job the same start as the binder: start + B
  for his head and B + L for rigid gear, in a frame whose palette was made bigger (`Redirect`, shared by both).
- The 500 ms checks use `Elapsed(now, since)`, which is 0 when the clock was read before the take.
- If the skinning job skins him but has moved none of his head's parts 500 ms after the first copy, the head is
  hidden with the stump shown (`MainViewMissed`). It is never left drawn on his body.
- **`head_gear hide` is the default again.** Drawn rigid, the simulated hair was mangled ("the hair bug is
  back"). That gear is now hidden with the cut, and the rest of the head flies. `head_gear rigid` remains as an
  A/B.

**Logs.** `decap: X the flying head is drawn from its own palette (N sized, N copies; THE MAIN VIEW M part
draw(s) from the copy (its skinning job, C call(s) for him), the other passes P ...)`. When M is 0 and C > 0
after 500 ms: `the main view's skinning job drew none of his head's parts from the copy in 500 ms`, then `HEAD of
X hidden after all`. `head lands` and `head rests` give the main view's draws as well.

**Selftest:** `decap_selftest` "357" covers the clock read before the take, the main-view judgement, the hair
hidden by default, and the job's bytes on the pinned exe.


## Bout 359: the skinning job never saw them; the main view told apart by the draw sites (2026-12-16 12:48)

The owner: "Still on body." Every one of the 6 cuts logged `THE MAIN VIEW 0 part draw(s) from the copy (its
skinning job, 0 call(s) for him), the other passes 50-82`.
- The job `+0x778B70` never handled these men (C = 0). So the bout 357 rule (`MainViewMissed` only when the job
  had seen him) never tripped, and the head stayed on the shoulders.
- The binder's draws were moved, yet the view kept the head on the body.
- What the log cannot say: which of the binder's draws are the main view's, and whether the main view's draws
  of his head reach the binder through his render model (`[person+0x2E8]`) at all.

**The pass of each binder call.** Headwear's two skinned draw sites (A `+0x647341`, B `+0xAAFC74`, the loops
that call the binder for each record) already tell the main view from the shadows, by the draw list's camera
against the main camera. While a head flies (`headwear::WatchDraws`), each site notes the record's binding, its
part and its pass on its own thread, and the binder (called right after for that record) reads them
(`headwear::SitePass`). Per cut, the log now gives:
- the main view's draws of his head that took the copy;
- the main view's draws of his head left on his rows (the frame not made bigger, or a part past his joints);
- the main view's draws of **another model of his** (a binding whose owner is him but is not `[person+0x2E8]`).
  Those are never moved, and would be the main view's real path if that count is above 0;
- the shadows, other cameras, and draws whose pass could not be told;
- the skinning job's moves and calls.

**Never on his shoulders.** If none of his head's main-view draws took the copy 300 ms after the first copy, the
head is hidden on his body and the stump shown (`clean`). This holds whoever skins him, and also when the passes
cannot be told apart (`MainViewMissed(mainMoved, ms, 300)`):
`decap: X the flying head NOT drawn from its own palette: the main view drew none of his head's parts from the
copy in 300 ms (THE MAIN VIEW 0 ..., N of another model of his; shadows S ...)`, then `HEAD of X hidden after all`.
When it works: `decap: X the flying head is drawn from its own palette IN THE MAIN VIEW (...)`.


**The census (2026-12-16 14:40).** The 13:27, 13:38 and 13:54 sessions ran eae62d411 but had no neck cut, so
the cause is still open. The next cut settles it with one line, 300 ms after the first copy:
`decap: X THE MAIN VIEW'S CENSUS (300 ms after the first copy): at the draw sites, H record(s) of his flying
model's head, B of its other parts, O of another model of his (n binding(s) ..., mesh keys ...); his head's binder
calls via site A a, site B b, other c; the main view moved M, kept K: <cause>`.

The cause (`Decap.h CauseOf`) is one of:
- **flies**: the main view drew the copy.
- **kept on his rows**: his head's main-view records reached the sites, but the binder left them on his rows.
  The fix is a frame or refusal gap in `Redirect`.
- **another model of his**: the main view draws him through a binding that is not `[person+0x2E8]`. The fix is
  to build the copy for that binding; its id and mesh keys are in the line.
- **head drawn elsewhere**: the main view draws his body at the sites but no part of his head. The head is drawn
  by another path.
- **not seen**: no main-view record of him, because he was out of view or the sites were not watched.

Headwear's sites A/B feed the census (`decap::fragment::NoteSiteRecord`) while a head flies. The binder's
caller is read from its frame (`[rbp+0x98]`: site A returns to `+0x6473E8`, site B to `+0xAAFD37`).


## Bout 366: the game's head row left his own head on (2026-12-16 16:04)

The owner: "Dismembering heads doesn't leave a stump and doesn't delete the original head, but does have an extra
flying head." The cut was `HEAD off 56A23BE3000 (EliteSwordman2) ... TAKEN by the game's head row`, row
`0F7FD04893972489`, slot set up by the mod, piece pushed 9.1 m/s.
- **Why both heads showed:** DISMEMBER hides the groups the row names: `mongols_06_head` and the leader's helmet.
  Its piece is that model, so the leader's head flies. A man who shows another head (here `C72640E0008F97BA`, with
  hair `8444EAAF36273C50`) kept his own head, hair and gear on his shoulders, over the stump.
- **The fix:** after the row's cut, `OwnHeadAfterRow` hides every head, hair and gear group he still shows (by
  name, as the mod's own head does) and shows his neck stump. The piece flies and his shoulders are clean; it is
  never both.
- **The Oni masks:** the Oni mask keeper (`OniMasksGame` Tick) puts a mask back once the game has taken it off.
  After a head cut, on either path, the mask is let go (`onimasks::Release`), so it is not put back on the stump.
  The log line is `dismember: X his Oni mask let go with his head`.

**Which path owns a head cut:** the game's head row where the man has one, because its piece is a real physical
head, seen flying in the headset. Elsewhere, the mod's own head: the flying copy, or the clean cut when the main
view does not take the copy (bouts 357 and 359). The HEAD off line names it: `[path: the game's head row]`,
`[path: the mod's flying copy]`, `[path: the mod's puppet head]` or `[path: the mod's clean cut (head hidden)]`.
`head_row game|own|off` in dismember.txt still picks the rule.


## Bout 368: the shader never read the copy, and the helmet that stayed behind (2026-12-17 08:06)

The owner: "I cut the mongol leader head off good at 8:05-8:07 but when it's an armored enemy with a helmet the head
comes off but without the helmet and when the head has no helmet it never comes off but tries to from the look of it."

**What the recording shows** (bout368_part3.mp4, brightened, frame by frame; Mushin ran the world at x0.10, so a
second of video is 100 ms of flight):

| Log | Man | Path | Seen |
|---|---|---|---|
| 08:07:04.633 | 58E48D9A000, the leader | the game's head row | **Class 1, good.** His gold helmet, neck guard and head fly as one |
| 08:06:11.207 | 58E48DB3000, a shieldman of the leader's class | the game's head row | **Class 2.** A fur-trimmed helmet until the cut, then gone; a bare shaven head flies off |
| 08:06:24.425, 08:06:42.615 | 58E48D90000, 58E4A423000, bare-headed | the mod's flying copy | **Class 3.** The head stays on the shoulders. In the first it goes down behind his chest as he falls back; in the second it is still upright on his shoulder after 1.7 s, when the plan had turned it 90 degrees |
| 08:06:35.875 | 58E4A400000 | the mod's flying copy | out of view at once; the same path |

None of the three men of the flying copy wore a helmet. The group it hid ("its skin record lies past his joints",
`89A217CAA12162DE`) is `mongols_head_hair_long`, his simulated long hair, not a helmet.

**Class 3, the cause: the shader ignores the start** [static: the 318 skinned vertex shaders of the game's
`core_common` package, disassembled; every one that binds a palette from the heap has the same test]. The binder's
block gives the shader the part's start (+0x10) and the palette buffer's index in the descriptor heap (+0x14; the
last frame's at +0x54). A vertex's joint `j` is signed, and its row is

    row = j < -1 ? start - 2 - j : j

A vertex of his skeleton reads row `j` of the buffer, never the start. Only a simulated vertex (a particle of its
part's own record) reads from the start. The head's copy sat in his own palette at [B, B + L) and the draws' start
was moved by B, which moves no skeleton vertex at all: the head was drawn where his body has it, in every pass, while
each log line counted the draw as flying. It also explains bouts 355 and 357: the simulated hair (`head_gear rigid`)
has vertices of both kinds, so its particles took the skull's row while the rest stayed on his scalp.

**The fix: a palette buffer of the head's own.** Two buffers a slot (this frame's and the last's, for the motion
vectors), made once with the game's own code (+0x7E2A20, indexed by +0x7E2460, both read from the game's calls
beside the hooks) and filled by its own upload. Rows [0, L) are his at the cut, moved by the flight; rows [L, L + G)
are the skull's row for simulated gear. A draw of his head takes that buffer's index at +0xAADA34 and the last one's
at +0xAADA6C (before the first copy: his own last palette); a simulated part takes start L. His own palette is not
enlarged or written any more. The skinning job gets the same buffer, though it had none of these men.

**Class 2, the cause: the row's head is the leader's.** The row's piece has two groups, `mongols_06_head` and
`mongols_warlord_leader_helmet`, and shows those he wore. `OwnHeadAfterRow` (bout 366) then hid his own helmet with
the rest. Now the row is used only for a man whose shown head and gear groups are all the row's
(`Dismember.h NotTheRows`; hair alone does not count): the leader. Any other man of that class gets the mod's own
flying copy, with all he wears. When the copy's hooks are not made, the row flies as before.

**`head_gear rigid` is the default again.** What mangled it is gone, and `hide` would take a helmet's fur, and with
it the whole helmet group, off the flying head.

**Shipped defaults.** dismember.txt ships the owner's live words: `power 0.8`, `head_push 0.6`, `head_push_most
1000`, `head_lift 450`, `fly_most 350`, `head_across 15`, `head_power 0.4`.

**Logs:**
- At the start: `decap: the flying head's own palette hooked (... the palette's index (+0xAAD940) +0xAADA34, the last
  palette's index (+0xAAD940) +0xAADA6C; its buffers made by the game's +0x7E2A20, indexed by +0x7E2460, filled by
  +0x5063C0; his own palette untouched)`.
- `dismember: X (...) wears a head that is not the game's head row's: F head and gear group(s) of N shown are not in
  row ... (the first gear ...): the mod's own flying copy takes it, with all he wears`.
- `decap: X the flying skull is D cm from his body's (U cm above it) T ms of the world's time after the cut, the world
  at xS`, with the census. It is what the picture must show at that moment: the log alone cannot see the shader.

**Selftests:** `decap_selftest` "368" runs the shader's rule on the old layout (the head stays, the hair tears) and
on the new one (both fly), and checks the new sites and calls on the pinned exe. `dismember_selftest` "368" checks
the leader, the shieldman and hair alone.

**Not seen yet:** the fix in the headset. Still open: the head is culled with his body's bounds, so it can vanish
when his body is out of view; and whether the shieldman's helmet group has attached things (then it is hidden, and
the cut's `the head's groups at the cut` line says so).


## Bout 369: the archers (2026-12-17 08:42)

The owner: "Archers dont dismember". Two kinds of archer, two causes:

- **The Mongol archers** (Archer, the 650-joint rig) were cut all along: 08:17:34 and three more on 2026-12-16, each
  by the mod's flying copy, so the head stayed on (class 3 above). The palette of the head's own is their fix.
- **The bandits** (BanditArcher, BanditSpearman, BanditSkirmisher, the 637-joint rig) have **no fragment row at
  all**. `JudgeVictim` refused every cut of theirs: `HEAD not cut (a neck kill REFUSED): ... (BanditArcher) ...: he has
  no fragment rows`, in Mushin too (2026-12-16 15:30:06, 15:38:29 to 15:38:34). The mod's own head needs no row: their
  250 groups have 51 head groups by name (`jpm_*`) and the stump `jpm_01_neck_decapitated` [static, bandit.xpps]. It
  is no longer refused for a person whose cut is the mod's own head. An animal still is.

Their **arms stay on**: an arm is cut by the game's own row, which flings an arm model that their class does not
have. Near an arm with no row Mushin takes the head. An arm of the mod's own, drawn with a palette of its own as the head
is, is the way, and is not built.

The two bandit archers of 08:42:29 and 08:42:45 died in the game's finisher after cuts to the body (`body ... not the
neck`), which take no head off anyone outside Mushin.

`HeadGroups.h` was made again with the bandits' and the ronin's packages: six names more, the ronin's straw hats,
which would have stayed on the shoulders. Nothing else changed in it.


## The head's neck closed (2026-12-17, feat/head-gore-cap)

The owner: "head dismemberments need they bottom of the flying head to be closed with gore it's currently open".

> **Not seen in the headset yet.** The geometry is measured and was drawn offline; the game's side is built and
> its rules are tested.

**What is open.** A head mesh ends in a collar, not a cut: one open rim of 64 vertices at the shoulders, 19 by 27 cm,
low at the chest and nape and 12 cm higher at the sides. It is the same rim, to the millimetre, on all six Mongol
heads and on every Japanese man's. The brutes' six share a larger one (29 by 34 cm). The skin has one side, so from
below one looks straight through it. The neck stump fits the same rim, but it is drawn once, on the body.

**The gore.** His model carries the caps the game shows on an arm it has cut off: the stump list of the game's own
two arm rows. `tools/neck_caps.py` measures them from the player's own unpacked copy into `src/game/NeckCaps.h`
(numbers only: the rim's middle, the way the gore faces, the rim's half sizes, the joints it is weighted to).

| Who | Caps in his model | Under the head | On the body |
|---|---|---|---|
| Mongols (swordsmen, spearmen, shieldmen, archers, Halberdman's class: 11 definitions) | both elbows, about 9 x 10 cm; two bone ends | the left arm's (the right one's when the left is off) | his neck stump, as before |
| Brutes (`mongols_heavy_*`, 6 definitions) | both elbows, 14 x 14 cm (one class 10 x 11) | the left arm's | no stump in the model: the right arm's |
| Bandits, ronin, the other Japanese men with `jpm_01_neck_decapitated` (5 definitions) | the right wrist's alone (`jpm_body_arms_r_cap`), 6 x 6 cm | that one | his neck stump, as before |
| Two town definitions of Japanese men (309 and 148 groups) | none | open, as before | as before |
| The leader with the game's own head row | not used: his head is the game's own piece | as before | as before |

**How it is drawn.** No new hook and no second draw. The cap's group is shown with the game's group worker, as the
stump is, and its parts read the head's own palette, as the head's do. In that palette only, rows no head needs are
overwritten each frame (Decap.h "The head's neck closed"):
1. **The collar.** Every row below the neck and from the left shoulder on becomes `c_neck x NeckPull`: the rim drawn in
   to 0.36 of its width (a brute's 0.42) and flat. The skin above it blends from the neck's rows, so the collar becomes
   a short neck with a straight end.
2. **The cap's joints** become `c_neck x CapPlace`: from his elbow to that end, gore out, sized to it.

Both hang on one row, `c_neck`'s as kept at the cut. So they meet whatever the neck's bend, and they fly together. A
cap on a collar left wide was tried first (offline): a disc that covers it stands off it by up to 5 cm at the sides.

**Which joints a head reads** [the meshes of `core_common`, every level, all 163 head, hair and gear groups]. The
Mongols' hair, helmets and masks: the skull's only, or their own simulated particles. The head meshes: the neck, and
for the collar `c_spine3` and the shoulders (0 to 46 vertices a whisker of the joint after the upper arm's, which no cap
uses). The exceptions are two straw hats that hang on the *back* (`ped_male_strawhat_*_back`), all `c_spine3`'s: they flew
with the head until now, and stay on his body now. A cloth half mask, a long beard and some women's long hair reach
below the neck's base: their ends are drawn in with the collar.

**Where a brute's body cap goes.** Its rows are the hole's own place this frame: the body's rows of `c_spine3` and the two
shoulders (read before the upload), blended by the rim's own weights 0.42, 0.29, 0.29. It moves with his chest and the
ragdoll.

**When it is not shown** (the neck is then open as before, with one line saying why):
- his `c_neck`'s bind place is neither shape's, his joints are in another order, or a cap is farther than 25 cm from
  that elbow's bind place;
- that arm is off and the other has no cap;
- a draw of the cap used no palette of the head's: it is hidden again at once.

If the game's finisher cuts an arm off after the head, the cap on the neck goes back to that arm and the other arm's
takes over. If the head does not fly after all (hidden, `clean`), the cap is hidden with it. With `neck_cap off` too.

**Offline picture** (the meshes posed by these formulas in a small software renderer, back faces culled; not in the
repository). Counted over eight views from below and from the sides: how much of what shows at the neck's end is still
the inside of the skin. Of the pixels of gore: 0.5% for three of the men's caps (the worst ones of 23), 1 pixel in 11000
for two of the brutes'.

**Logs:**
- `dismember: X the flying head's neck: the left arm's gore cap closes it, a man's neck (left: group #5 ..., 6 part(s) with
  a mesh, 3.1 cm from that elbow's bind place; right: ...), at -0.4 0.0 147.1 in his bind pose; his neck stump closes his
  body; shown by the game's group worker`, or `... the flying head's neck left open: <why>`;
- 300 ms after the first copy: `decap: X the flying head's neck is CLOSED: N part draw(s) of its gore cap(s) from the
  head's own palette (left arm's: under the head; right arm's: not used), 0 without it`, or `shows NO cap (none of its
  draws came)`;
- `dismember: X his left arm came off after his head: ...` and `dismember: X the neck's gore caps hidden again (1): <why>`.

**Selftest:** `decap_selftest` `TestNeckCap`: the table, every cap placed with its own shape, and that the drawn-in rim
lies under the cap in a bent pose and in flight.
