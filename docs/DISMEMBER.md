# Dismemberment: a killing cut takes the head or a limb off

> **Status (2026-12-10):** 🧪 experimental (README). Not confirmed in the headset.

2026-12-06, branch `feat/dismember` (from `feat/parry-tune` d68298a). **UNTESTED IN GAME**: built
and checked offline (`dismember_selftest`, 100 checks, with the pinned exe). Research:
`build/housekeeping/captures/DISMEMBERMENT-RESEARCH-2026-12-06.md`.

Code: `src/game/Dismember.h` (the rules, no game code), `src/game/DismemberGame.cpp` (the
game's side), one call in `RealHit.cpp` per place a real hit lands (`ToDismember`), and
`dismember::Step` on the camera update in `CameraProbe.cpp`.

## What it does

The game has dismemberment as script natives it never calls itself. The mod calls them on a
killing real hit:

1. **Every real hit** (the blade's own, Mushin's strike, a hit on an animal) goes to the probe
   and the cut (`dismember::NoteHit`).
2. **A cut, not a slap.** It must kill (the hit's damage reaches his health), not be a thrust,
   have DamagePower's power `power` or more (1.0: a firm cut), and cross the limb at `across`
   degrees or more (45). The angle is between the limb's axis and the plane the blade sweeps
   (the blade, hilt to tip, and its motion): 90 is a clean cut across, 0 a slice along it.
3. **The part.** On an enemy with Jin's 655-joint rig (the probe compares the joint hashes at
   the neck, arms and legs), the bone the blade met: the neck (12-17), an upper arm or forearm
   (499-505-513, 546-553-561), a thigh or shin (595-597, 616-618), within a few cm of the
   meeting point, and its axis. Otherwise the height above his feet: the head from 145 cm, the
   legs under 85, the body between (an arm cannot be told), and the axis upright.
4. **He must die.** The cut waits up to 1.5 s for his death (life state 3, or no health and not
   downed): the game's script takes a hit an image or more after it is made.
5. **The gates** (each logged as `not cut: ...`): never Jin, his allies, any horse, Kage-Kubi's
   target (its own head cut stays), an animal only if it has rows; the game's Blood option on
   (`ignore_blood_option` overrides); he has rows, a free slot of three, was not cut already;
   at most `max` pieces lie about (6; the game despawns them after 10 to 20 s); the code found.
6. **The row.** Which of his fragment rows is the part: first the row table (`row <hex>
   <part>` in dismember.txt, then `kKnownRows` in Dismember.h, empty until a bout tells), then
   **learned**: the row whose part groups hide the physics entry the blade's ray struck (each
   group's u16 range `[+4, +6)` indexes person+0x300's 0x28-byte entries, and the ray gives one
   of them). With neither: no cut, and the log lists his rows.
7. **The cut**: `SETUP_DISMEMBERMENT(person, free slot, row key)` (+0x6A1010), the slot read
   back as set, then `DISMEMBER(person, slot, -1)` (+0x68F3D0). SEH-wrapped: a fault turns the
   cut off until the game restarts.
8. **The push**: a mid hook in DISMEMBER (+0x68F6EE, just after +0x9D4D00 made the piece) hands
   the piece over while the mod's own call runs. Its vtable must say kind 36
   (CDismemberFragment) and its +0x178 must be the velocity thunk (+0x591F50 calling +0x93F840,
   which stores the velocity at +0x1E0). The velocity: along the blade's motion at `push` (0.3)
   of its speed, at most `push_most` (900 cm/s), and `lift` (150 cm/s) up. The game's own is
   50 cm/s along the piece's own motion. Read back from +0x1E0 for the log.
9. **Blood** (only with the game's Blood option on): `SET_BLOOD_LEVEL(person, 1, blood)` (the
   body's blood, as the native calls +0x591870). `spot` also calls ADD_BLOOD_AT_POS_JOINT
   (+0x587250) at the cut, with guessed amounts: **off by default**, its floats' meanings are
   not known.

## The cut before the finisher (2026-12-07, bout 227)

With `finishers.txt` every killing swing pressed X for the game's finisher, so the cut never had
the kill (bout 227: no dismemberment at all). Now, when a swing would become the finisher,
`dismember::Qualifies` first asks whether its cut would take a part off: a killing cut, not a
thrust, `power` and `across` as set, the neck or a limb (by bone, by height or by the row table),
a row for it (the table, a learned collider, or `head_row`), and his state (Blood option, rows,
slots, pieces). If so, the swing is the player's own killing hit (its damage raised to his
health if the game's own attack would have killed but the swing alone would not), the finisher
is not started, and the cut follows his death as before. Every other kill stays the finisher.
The log: `finisher: swing N would kill X: the cut takes his HEAD off (struck head at 152 cm, by
height; ...): row 0 ..., piece kind 538 (the row table): the player's own killing cut, NO
finisher`, or `... no cut: <why> (...; his rows 0:...(kind 538, 0 ranges) 1:...): X for the
game's finisher`.

**The rows.** Bout 227's enemies (model F496EF4DCE: swordsmen, spearmen) all had two rows,
`218BEF2E38174589` (piece kind 538) and `3D1DB7463D0B575C` (piece kind 573), each hiding four
groups, with physics ranges 0-0: a struck collider never falls in a row, so only the table or
`head_row` can name one. The game folder's dismember.txt names the first as the head, a guess:
the cut's log line names the row, its piece kind and how it was chosen, and says how to rename
it if what fell was not the part. `head_row 0` or `head_row 1` is the quick A/B.

## The head, 2026-12-10

The owner: "The head doesn't come off, but the arms come off with the finisher ... it would be
nice to have the head cut off finisher working for all enemies. Except for maybe the brute".

**Root cause (the logs of 2026-12-10, tsushimavr.2.log):**

- The two rows every basic class has (model F496EF4DCE: swordsmen, spearmen, the Halberdman),
  `218BEF2E38174589` (piece kind 538) and `3D1DB7463D0B575C` (kind 573), are the **left and right
  arm**, not a head. Each hides four groups: two of the class's own, whose hashes differ between
  the rows by exactly `6 * 101^4` (the game's name hash `h = h * 101 + c`, with `l` against `r`
  five letters from the end: `...l_xxxx` and `...r_xxxx`, on every class), and two shared by
  every class (`C60389A33098BD01`, `8B24E4F8810B0E94` against `2114D7672729799F`,
  `6321E1D9CCA24B7A`). The game arms them in his slots 0 and 1 at his spawn (`slots 2A609FCAA70
  2A609FCAD10 0` = the rows' data) and its own finisher cuts them: the arms the owner saw. The mod
  never cut anything (no `cut by swing` line in any log).
- The game folder's dismember.txt has `row 218BEF2E38174589 head`: the left arm named the head.
  So "the table says head" in the probe, and a neck cut could only have taken the left arm.
- No row is a head on the basic classes. Only the Halberdman (prefab 2A6047C7E00) has a third
  row, `0F7FD04893972489` (piece kind 14, two groups of 19 and 18 mesh parts), armed in his
  slot 2: the only head candidate seen.
- Every group's physics range is 0-0, so a struck collider is never in a row (`in no row`), and
  the struck entry 4 of 17/18 is the chest: struck from 88 to 177 cm. Enemies are not Jin's rig,
  so the neck was told by height only (145 cm and up, which takes in the shoulders).

**What changed:**

- The two arms are built in (`kKnownRows`, verified): dismember.txt cannot rename them (a `row`
  line that does is logged as IGNORED), and `head_row` never takes a row the table names.
- The neck by his own joints, on any rig: `c_head` (`0xF49650839C`, his joint 14 in the logs)
  and the neck's base (`c_neck1`, `c_neck`, `c_neck2`..`c_neck4`, the first he has). Within
  14 cm of the line from the neck's base up through the head joint (and 0.6 of the neck's length
  past it), it is the neck at any height; at the head's height but away from it, the body.
  Without a neck joint, within 18 cm of the head joint.
- A neck cut takes a row named head, else his first row the table does not name (the
  Halberdman's `0F7FD04893972489`, a guess, logged as such), else `head_row`. With none: `not
  cut: he has no head row`.
- `finisher keep` (the default): the game's finisher plays where it plays today; a qualifying
  neck cut is queued, and his head comes off when he dies in the finisher (up to 4 s). A limb
  cut is the finisher's own. `finisher replace` is bout 227's way.
- The row's slot: the one the game armed with it already (the Halberdman's three are all taken),
  else a free one with SETUP first.
- Brutes keep their heads (`skip_brutes on`): his archetype's name has `Brute` (Brute, OniBrute,
  OniBruteElite, BloodBrute).

**What is still missing (answered below, "The head's groups"):** a head for the swordsmen and spearmen. Their definitions have no head
row, so the game's DISMEMBER has no head piece to make for them. That needs a row of the mod's
own (a fragment def hiding the head's groups, copied from an arm's and re-pointed), and which of
their ~140 groups are the head is not known: the next research (log every group's hash and mesh
range for a basic swordsman and match them to the head's mesh parts).

**Logs:** `dismember: HEAD off <person> (<archetype>) by swing N in the game's finisher: row R
<key>, piece kind K (<how>; collider entry E / joint J, neck joint N, D cm from the neck's line,
by his neck joints), slot S (armed by the game | set up by the mod)`; refusals `dismember: head
not cut: <person> (<archetype>) by swing N (...): <why>`; at the finisher, `finisher: swing N
would kill X: the game's finisher plays, and his HEAD comes off when he dies in it (...)`.

## The head's groups, 2026-12-10 (research/head-fragment)

The task: the head off for every non-brute enemy. Static analysis of the player's own unpacked
copy (`core_common.sprig.xpps`, the `*.xmesh` names; nothing of it is in the repository) settled
which groups are the head, and found why an arm row cannot simply be re-pointed at them.

**The groups are named after his meshes.** A group's hash is the game's name hash
(`h = h * 101 + lower(c)`) of `<mesh>_grp`, or `<costume>_<part>_grp` for a part inside a costume
mesh. Proved by the game's own rows (every hash below is from the 2026-12-10 probe logs):

| Row | Its groups (body index = name) | Stump |
|---|---|---|
| `218BEF2E38174589`, left arm (piece kind 538) | 37 = `mongols_body_l_hand_grp`, 34 = `mongols_body_l_fingers_grp`, the class's forearm and sleeve (`mongols_body_l_forearm_grp` on the 137-group class) | 5 |
| `3D1DB7463D0B575C`, right arm (kind 573) | `mongols_body_r_hand_grp`, `..._r_fingers_grp`, `..._r_forearm_grp` | 7 |
| `0F7FD04893972489`, the Halberdman (kind 14) | 27 = `mongols_06_head_grp`, 21 = `mongols_warlord_leader_helmet_grp` | 66 = `mongols_neck_stump_grp` |

So the Halberdman's third row is **his head**: the game authored a head row for him alone.

**A basic swordsman** (definition 2A60472E830 in the logs, 149 groups; the same table is in the
package at +0x10E90A8, its records' mesh ranges match the probe's: group 37 mesh 326-330, 34 mesh
304-308, 6 mesh 6-12):

- the head: 24-29 `mongols_01_head_grp` .. `mongols_06_head_grp` (one shown per man; the game
  hides the others), 61 `mongols_head_hair_long_grp`;
- hair: 47-52 eyebrows (six), 53-57 `mongols_facial_hair_v1..v5_grp`, 60 `mongols_hair_pigtails_grp`,
  64, 65, 73, 74 the oni masks' hair;
- gear: 14 `mongols_melee_tribe_02_helmet_grp` (his costume's helmet), 58-59 the grenadier
  helmets (and tassel), 63 and 66-67 the melee oni masks, 69-71 `mongols_proto_helmet_*_grp`,
  72, 75, 76 the ranged oni masks;
- the stump: 68 `mongols_neck_stump_grp`;
- 0-23 his costume (belt, boots, pants, shirt, sleeves, the arm caps), 30-46 the body, 77-148
  groups with no mesh (mesh range 0-0).

Every mongol class in the package has the same head set (spearmen, archers, the shield and
sword classes: 133 to 149 groups, a stump each); the brutes (`mongols_heavy_*`, 105 to 115
groups) have their own heads and no stump; the Japanese men (bandits, ronin, 309 to 422 groups)
have `jpm_01..10_head_grp`, their hair, beards, straw hats and masks and, on three of their
four definitions, the stump `jpm_01_neck_decapitated_grp` (the 422-group one also
`ped_male_01_neck_decapitated_grp`: both are shown). `tools/head_groups.py` writes them all to `src/game/HeadGroups.h`
(205 hashes and kinds, numbers only: 39 head, 90 hair, 73 gear, 3 stumps, since 2026-12-17 with the bandits' and
ronin's packages).

**Why not a copy of an arm row.** A row's `data` is an entity template for the flung piece, and
the piece is **a model of its own**, not his: DISMEMBER spawns it from `data` (+0x5A3B10(data,
...)), and the fragment def's show list (+0x350, parallel to the hide list) indexes the piece's
own groups. The left arm's def in the package hides body groups [6, 12, 37, 34], stumps [5] and
shows piece groups [0, 1, 2, 3]; the piece's own group index (4 groups, the same four names) and
its four records follow it, their mesh ranges 0-6, 6-12, 12-16, 16-20: the piece model holds
exactly the arm's 20 mesh parts. A copy of the arm row hiding the head's groups would hide his
head and fling **an arm**. Only the Halberdman's row carries a head piece model (head 06 and the
warlord's helmet), and no other head piece template was found in the packages. `[def+0x50]`
("piece kind") is the piece's joint: 538 and 573 are the forearms (joint 573's hash on the logged
rig is `r_forearm`, 533 and 568 `l_arm` and `r_arm`), 14 is `c_head`.

**What the mod does (`head_row own`, the default):** on a qualifying neck cut (riding the game's
finisher as before), the game's head row where his definition has one (a row hiding a head group
by name: the Halberdman's, a flying head); else **the mod's own head**: the game's own group
workers, called as DISMEMBER calls them (found from DISMEMBER's own calls, +0x130, +0x172 and
+0x26D, and checked by their first bytes), hide every head, hair and gear group he still shows
(`+0x58EFF0(person, record)`: mesh, physics, children, and his removed bits) and show his neck
stump (`+0x5875A0`). Blood as for any cut. **No piece flies** (there is no head model to fling);
the head is gone and the neck capped. Fail safe: his sorted group index must read back whole
(every record in his table), his removed bits must read, at least one head group must still show,
and at most 64 groups (DISMEMBER's own limit; 35 on a swordsman, 62 on the largest, the 422-group Japanese
definition); a fault in a worker
turns the cut off until the game restarts. No slot is used, so his slots armed by the game do not
refuse it.

**Verified:** the names (the game's own rows hide exactly these hashes; the selftest checks
them); the head set of every class in the package; the piece model of the arm row (the package);
the workers and their arguments (disassembly, DISMEMBER's own calls; selftest on the pinned exe).
**Not verified (one live run):** that the workers called from the camera update after his death
look right (the head gone, the stump shown, no floating helmet), and whether any group without a
name in the table carries a head mesh on a class not in the package.

**One live run (`groups` and the cut):**

1. Put `groups` in dismember.txt (beside `power 0.8`). Start the game from the launcher.
2. Fight a basic swordsman, a spearman and a bandit; kill each with a flat swing at the neck that
   the game turns into its finisher.
3. Look for: his head gone at his death in the finisher, a neck stump, no helmet or mask left
   floating; the arms still come off in the game's own finishers.
4. Send the lines `dismember: groups`, `dismember: HEAD off` and `head not cut`. Each enemy kind's
   first hit logs his groups (`HEAD`, `hair`, `gear`, `STUMP` marked, `hidden` for those the game
   hid), what his own head would hide and show, and each row's hide>show pairs and joint.
5. Then take `groups` out again.

**Logs:** `dismember: the group workers found (from DISMEMBER's calls: is-removed +0x589160,
remove +0x58EFF0, add +0x5875A0)` at the start; `dismember: HEAD off <person> (<archetype>) by
swing N in the game's finisher: the mod's own head (no game head row): hid H of G head group(s)
(heads h, hair a, gear g), 0 head(s) still shown after (reads back), showed 1 neck stump(s) of 1;
no flying piece; ...`; refusals `head not cut: ...: none of his groups is a head by name` or `his
head groups are all hidden already`; at the finisher `...: the mod's own head: G head group(s),
1 shown, 1 stump(s) (the mod's own head: his head groups by name), slot -1 (none: the game's group
workers)`.

**Next (a flying head):** a head piece needs an entity template whose model holds his head
meshes. Leads: the template's resource array (`[data+0x10]`, 0x20-byte entries, count
`[data+0x18]`) and how +0x5A3B10 builds the piece's model from it; the Halberdman's head
template (only where his definition is loaded).

## The game's own pieces, 2026-12-14 (fix/dismember-meshes)

The owner: "there's still a mingling of meshes when the heads pop off and the limbs pop off". The mod never
cuts an arm itself (no `cut by swing` line in any log). The arms that come off are the game's finishers'
own. DISMEMBER takes a joint argument. With -1 it flings the piece. With a joint's hash it **attaches the
piece to that joint of his** (`+0x93E340(piece, person, index, 0x13)` at DISMEMBER +0x3EF) and returns,
until the script's DROP_DISMEMBER_FRAGMENT (`+0x68FC80(person, slot)`) lets it go. Once the mod's ragdoll
writes his corpse's pose, a piece still hanging there is carried by his ragdolled limb, which is hidden,
through his body, and the script's drop may never come. A piece that is let go falls at the game's 50 cm/s
straight down into the corpse, because the game's physics does not see the mod's ragdoll.

What changed: the piece's hook (+0x68F6EE) now also notes the game's own cuts. It reads the person (r15),
the joint argument (`[rsp+0x120]`) and the slot's data (`[rsp+0x110]`), all checked against the pinned exe
by the selftest. On the camera update, each is logged (`flung to the world` or `HANGS on his joint J`) and
watched for up to 8 s (`Dismember.h NextPieceStep`):
- still hanging when the ragdoll takes him, or `piece_drop_ms` after his death: the game's own DROP for its
  slot (`DROPPED ...`);
- let go (by the game or by the drop): pushed `piece_away` away from his body's middle (half way from his
  feet to his neck) towards the cut limb's joint, keeping its own motion across the ground, `lift` up, at
  most `push_most` (`pushed away from his body ...`).

The hanging case is read from the code, not yet seen live. The first bout's `the game's own cut` lines
tell which way the finishers cut.

## Mushin dismembers every kill, 2026-12-14 (feat/mushin-dismember)

The owner: "Mushin should dismember every time, so we need to change that." The log of 15:15
that day: Mushin's strike killed a Halberdman at 130 cm, "body, by height", and nothing came off
("no row is known for the part struck"): his rows are his two arms (and the head is the mod's own
or his head row), and a body cut named neither.

With `mushin always` (the default) every kill in Mushin's focus (its strike, any real hit in it,
the dash's own kill effects: `Blow::mushin`) goes the same `NoteHit` / `Cut` way as any cut, with
the part chosen by `AimMushin` (Dismember.h, tested in `dismember_selftest` TestMushin):

1. **The neck** where the blade met it (his `c_head`/`c_neck*` joints, or Jin's neck bone): the head.
2. **Above his shoulders** (his `l_arm`/`r_arm` joints by name; without them the neck's height,
   138 cm): the head.
3. **Near an arm** (within 15 cm of his upper arm or forearm, `l_arm`-`l_forearm`-`l_hand` by
   name, Jin's names): that arm, by the game's own row for it (as its finishers cut it). An arm
   with no row, or one the game refuses at the cut (no row, slots taken, its setup refused:
   `MushinFallsBack`), is the head instead.
4. **Anywhere else**: the head, Mushin's signature.

The head is the usual head: the game's head row where he has one (the Halberdman), else the mod's
own head (`head_fly fragment` by default, the clean stump when it cannot fly). No power, angle or
thrust test; brutes, bosses and duelists, `head_gap` and `max` do not refuse it. What still does,
because the game cannot do it or the player said so: no head groups by name (`NoHeadGroups`), no
rows, an animal's head, Jin, allies, horses, Kage-Kubi's own target (its cut takes the head), the
game's Blood option, `parts`. The wait for his death is 4 s (the slowed world).

**Log**, one line per Mushin kill: `mushin-dismember: kill <id> (<archetype>) by swing N (<via>):
CUT <part>: <how>|NOTHING came off (<part>): <why>; aimed <part> (<why>), struck <part> at H cm,
D cm from the nearest arm[; the arm was refused, so the HEAD was tried]`, after dismember's own
lines.

## dismember.txt

On **without the file** (probe and cut, following the game's Blood option). Words on any line:

| Word | Default | What |
|---|---|---|
| `off` | | nothing at all |
| `probe` | | the probe's logs only, no cut |
| `on` | yes | the probe and the cut |
| `quiet` | | no probe lines |
| `power <x>` | 1.0 | the least DamagePower power for a cut (0 to 3) |
| `across <deg>` | 45 | the least angle across the limb (0 to 90; 0 tests none) |
| `push <x>` | 0.3 | of the blade's speed, to the piece (0 to 2) |
| `push_most <cm/s>` | 900 | at most |
| `lift <cm/s>` | 150 | up |
| `blood <level>` | 1 | the body's blood level after a cut (0 none) |
| `spot` | off | also blood at the cut (amounts guessed) |
| `ignore_blood_option` | off | cut although the player turned Blood off (still no blood) |
| `max <n>` | 6 | pieces at once |
| `parts head arms legs` | all | which may be cut |
| `row <hex> <part>` | | that row is that part: `head`, `arm`, `arm_l`, `arm_r`, `leg`, `leg_l`, `leg_r` |
| `head_row own\|game\|off` | own | own: the game's head row for the man whose head and helmet it is (the leader; bout 368), else the mod's own head (below); game: his own rows only, guesses included; off: no head cut |
| `head_row <i>` | -1 | with no row named head, a neck cut takes his row i (an A/B; means `game`) |
| `groups` | off | log every group of each enemy kind once, on its first hit (read only) |
| `head on\|off` | on | a neck cut takes the head |
| `skip_brutes on\|off` | on | brutes keep their heads |
| `finisher keep\|replace` | keep | keep: the game's finisher plays and the head comes off in it; replace: the cut kills instead of the finisher |
| `head_fly fragment\|clean\|puppet` | fragment | fragment (2026-12-14): the clean stump AND a flying head, his head's meshes drawn with a palette of their own (docs/DECAPITATION.md "The flying head's own palette"); anything it cannot do falls back to clean. clean: the game's own decapitation look (head groups hidden, the stump shown, the skeleton untouched); puppet: the old flying head (its neck stretches; docs/DECAPITATION.md "Bout 322") |
| `head_gear rigid\|hide` | rigid | rigid (the default since bout 368, 2026-12-17): the head's gear the game simulates (the Oni masks, their hair and ropes, hanging hair, a helmet's fur) flies rigid on the flying head as it sat in his bind pose; hide: it is hidden with the cut and the rest of the head flies (docs/DECAPITATION.md "Bout 368") |
| `neck_cap on\|off` | on | 2026-12-17: the flying head's neck closed with one of his arms' own gore caps (docs/DECAPITATION.md "The head's neck closed"). Off hides it at once; on takes the next head |
| `neck_cap_out <cm>` | 0 | live: that cap farther out of the neck, or into it (-15 to 15) |
| `neck_cap_size <x>` | 1 | live: its size, of what closes the neck (0.2 to 4) |
| `neck_cap_turn <deg>` | 0 | live: turned about the neck |
| `neck_shrink <x>` | 0.36, a brute's 0.42 | live: how far the skin of the collar is drawn in to the neck's end (0.2 to 1; 1: the wide collar as the mesh has it) |
| `body_cap on\|off` | on | a man with no neck stump (a brute) gets his other arm's cap on his shoulders (taken at the cut) |
| `body_cap_up <cm>`, `body_cap_size <x>` | 0, 1 | live: that one, higher and larger |
| `game_pieces drop\|keep` | drop | a piece the game's finisher left hanging on his joint is let go with the game's own DROP once the ragdoll takes him, or `piece_drop_ms` after his death |
| `piece_drop_ms <ms>` | 1500 | that wait after his death (0 to 10000) |
| `piece_away <cm/s>` | 200 | every game piece is pushed this fast away from his body across the ground, and `lift` up (0: the game's own 50 cm/s only) |
| `mushin always\|rules` | always | always: every kill in Mushin's focus takes a part off (below, "Mushin dismembers every kill"); rules: Mushin's kills follow the words above (its strike still needs no power or angle). Also `mushin always off` and `mushin_always on\|off` |

## The logs

At the start: each piece of the game's code `found` or `NOT found` (by its place, or its
signature), the Blood option and the piece's hook. Then:

- `dismember: probe <person> (vtable ...): definition ... (model ..., IS_BLOODY ..., stage
  table ...), N fragment row(s), N group(s), N joint(s) (Jin's rig | NOT Jin's rig), N physics
  entries, slots ...`, once per definition, and one line per row: its key, its fragment def's
  class (0x2EA), and each group it hides with its hash, mesh and physics ranges and children
  (`CHILDREN` marks a group with attachments: a hat or helmet), and its stumps.
- `dismember: probe hit <person> by swing N (a real hit): collider X = entry i of n, in row(s)
  R | in no row; nearest joint j (hash, cm); <part> (bone | by height) at H cm; across A deg;
  power P, KILLS`: for every real hit. **This line tells which row is which part**: hit his
  head and see which row holds the entry.
- `dismember: <person> HEAD cut by swing N (a real hit; power 1.40, across 72 deg, the neck):
  row 0 <key> (learned: its groups hold the struck collider) slot 0, piece <F> (vtable
  +0x1172778) pushed 7.5 m/s (reads back ...; despawn tick ...); his blood level 1.00`.
- `dismember: not cut: <person> by swing N (a real hit, head at the neck): <why>`.

## What is verified and what is not

- **Verified (disassembly, 2026-12-06; `dismember_selftest` on the pinned exe):** SETUP and
  DISMEMBER and their natives' thunks; the hook site's bytes and the call before it; the
  piece's vtable +0x20 (kind 36) and +0x178 -> +0x93F840 storing at +0x1E0; DROP's pairing of
  +0x178 with the velocity getter +0x93FE50; the game's push of 50; SET_BLOOD_LEVEL's native
  (mode 1); ADD_BLOOD_AT_POS_JOINT's argument order (from its native); the Blood option byte
  through the prefs writer that saves it as `show_blood`; the group table, the record's physics
  range into person+0x300's 0x28-byte entries; the rig's joint count and hashes.
- **Found while building it:** with joint -1, DISMEMBER moves the piece off his children to the
  world (+0x849830 -> vtable +0x30), so DROP's walk over person+0x2C8 does **not** find it
  afterwards; hence the hook.
- **Not verified (the first bout tells):** that the calls run cleanly on the camera update;
  which row is which part for each class; whether the struck physics entry lies in a row's
  ranges (the probe line says "in row(s)" or "in no row"); whether enemies share Jin's rig;
  the push's look; `spot`'s amounts; whether `show_blood` 0 means off (the name says so).

## In the headset

1. Fight a basic swordsman with the default (no file). Swing flat at his neck to kill.
2. Look for: his head (or whatever row it is) falls off and is flung along the swing; blood on
   him; no crash. A wrong part falling is harmless: the log names the row.
3. Send the log lines `dismember:`; then name the rows with `row <hex> head` and so on, or add
   them to `kKnownRows`.
4. If the Blood option is off in the game's settings: `not cut: ... Blood option off`.
