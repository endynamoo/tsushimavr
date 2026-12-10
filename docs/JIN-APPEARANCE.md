# Jin's appearance: any head, and a woman's body from Legends (research, 2026-12-10)

**The owner (2026-12-10):** "We need to research how to swap Jin's head to whichever head we want.
To also make the body be swappable with the archer model from Legends, so that when people make
their samurais, if they want to play a woman, they can play a woman." And later: "The woman's model
will need VRIK, but thankfully it shouldn't be any different from what we did for Jin."

Branch `research/jin-appearance` (from `test/combined-2026-12-10c` e655a96b). Static work only:
pefile and capstone on the pinned exe (`build/gamebuilds/steam-26564530/GhostOfTsushima.exe`,
v1053.9.1110.1020), and the player's own packages unpacked in `C:\Apps\_tools` (`got_gapack_misc_h\
hero.xpps`, `heroine.xpps`, `got_misc_c\core_common.sprig.xpps`, the mesh names in `got_meshes`),
read only. The rigs were read with our own script that follows the skeleton layout the MIT-licensed
GoT Blender Toolkit (Dave349234) documents in its importer; nothing of it ships. Nothing was run in
the game. Only names, hashes, joint numbers and offsets are written here. Tags: **[static]** read in
the exe, **[data]** read in the packages, **[live]** in a log, **[guess]** not checked.

## Short answer

- **There is a woman's body in the installed game, and it is built on Jin's skeleton.** The
  Legends heroine is the package `heroine.xpps` (Jin's is `hero.xpps`). Her rig has **658 joints**
  to Jin's 655. **590 joint names are shared**, and every shared body joint sits at **the same rest
  place to the millimetre**: hips 100.7 cm, the neck, the skull, the hands 71.2 cm out, the same
  arm (13.43 / 29.18 / 24.08 cm) and leg (40.12 / 41.02 cm) lengths [data]. The differences are
  her face (68 joints only she has), a few arm and leg helper joints only Jin has (65), and the
  **order**: almost every joint has another number on her rig (her `c_head` is 15, Jin's 17; her
  left hand 543, his 513).
- **The VR body works on her unchanged through a name map.** Every joint the mod's IK, fingers,
  head, legs and weapons use exists on her rig by name, except four foot-helper bounds that her
  rig simply does not have. So: build each joint number from the rig's own name table at load
  (`Appearance.h` `MapRoles`, already written and tested), and the same IK code and the same
  lengths apply. Section 3 lists every joint and its number on both rigs.
- **The game already knows how to swap the whole hero model.** `+0x79C140` picks the hero's model
  package: in a Legends session, by the Legends gender, `heroine` (gender 1) or `hero`; otherwise
  the world's own choice (the flashback's `young_hero`, whose 634-joint rig the mod already meets)
  or `hero` [static]. The hero spawn (`+0x707280`) and a hero refresh (`+0x91A3D4`, which swaps
  `[+0x200]`, the hero's model class) take what it returns. So "play a woman" is very likely the
  game's own Legends path, pointed at in story: **approach (b)**.
- **Her model is not loaded in story** [static, guess until the probe runs]: the package set
  builder `+0x79C820` adds `hero` and `heroine` only in a Legends session. Loading her in story is
  the main unknown, and the first live question (`appearance.txt` `probe` answers it).
- **A different head on Jin is not a parts swap.** Jin's model has exactly one head,
  `hero_head_grp` [data]. Its other groups are hairs (14), the beard, headbands and masks: those
  can be chosen through his own groups (a hairstyle and beard choice, **approach (a)**, cheap).
  Any other face (the heroine's `jpf_01_head`, a villager's `jpm_01..10_head`, a named character)
  belongs to another model and is skinned to that model's own face joints; it cannot be shown on
  his model. A real head choice means drawing another character's model posed from Jin's
  skeleton (**approach (c)**), or the whole-model swap (b) for the heroine's face.
- **Built:** `appearance.txt` with the word `probe` (read only, off by default). It logs Jin's rig
  by name (Jin's own, or a remap needed), the Legends byte and gender, which hero models are
  registered (is the heroine's loaded?), and which head, hair and body groups his model has and
  shows. Untested.

## 1. How Jin's look is put together

### 1.1 The model package and its groups [data]

- **`hero.xpps`** holds Jin's model: his skeleton (655 joints, one `60SE` skeleton), his body in
  pieces (`hero_body_torso`, `_chest`, `_shoulders`, the upper, lower and fore arms, `_hands`,
  `_fingers_1/2_l/r`, `_legs`, `_lowerbody`, `_feet`), **one head** (`hero_head`), the beard
  (`hero_hair_beard`), 14 hairs (`hero_hair_ronin`, `hero_hair_sakai_rank1`,
  `hero_shimura_rank2_hair` and `_ponytail`, `hero_kamakura_hair_rank3`, the archer buns, the
  hairs under the cat, Hashihime, Tsurimanako, Kibafudo, Kitsune and Tengu masks, ...), headbands,
  masks, helmets and the armours (281 gear meshes, ARMOUR.md), and the young Jin costume.
- Each mesh is a **group** of the model, named `GameHash("<mesh>_grp")` (the game's name hash
  `+0x4E0870`: lower case, `h = h * 101 + c`). Groups are shown and removed by `AddGroup
  +0x587700` / `RemoveGroup +0x58F150`, found by `FindGroup +0x58D4E0`, their removed bits at
  `[pawn+0x4F0]` (LEGENDS-LOOKS.md 1.1, HEAD-MASK-HELMET-RESEARCH.md 2.1).
- **`heroine.xpps`** is the Legends heroine: her skeleton (658 joints), **one face**
  (`heroine_jpf_01_head`, group `jpf_01_head_grp`), six eyebrow sets named after face-scan actors
  (`heroine_jpf_eyebrow_*`), seven hairs (`jpf_01_hair` and `_02.._05`, `jpf_02_hair`, a Tomoe hair,
  an Ikeda hair), the Hunter's (archer's) look (`heroine_reiko_hunter_*`, the Aloy outfit,
  `heroine_jpf_hunter_hair`, four hunter headbands, blindfolds, `heroine_archer_hat_*`), the
  Samurai Legends `heroine_legends_ash/blood/ink`, `heroine_samurai_guardian_costume` (with a Kaede
  hair), `heroine_ronin_armor_rank_2`, a few helmets, and her versions of the masks. Her body
  pieces are named `reiko_*` (`reiko_default_visibility`, `reiko_body_upper_arms`) and borrow
  `masako`/`ped_female` arms and hands [data; "Reiko" is very likely the heroine's internal name,
  guess].
- **Her masks keep Jin's group names**: `hero_mask_half_fox_grp`, `hero_mask_half_menpo_grp`,
  `hero_sakai_armor_rank3_mask_grp`, ... are groups of her model too. The gear system shows a
  mask by its group, so **the same gear id shows the female version on her**. Her helmets and
  armours have their own names (`heroine_sakai_rank1_helmet_grp`, ...) and there are **only 72 gear
  meshes in her package against 281 in Jin's**: most story armours have no female version (they
  were never in Legends) [data]. A story armour on her would show nothing, or her bare body.

### 1.2 Which model the hero gets [static]

| Address | What it does |
|---|---|
| `+0x79C140` | The hero's model package name. If `+0x59A960` (the byte `+0x1D865F8` is 1: a Legends session) **and** the package `+0x8EF910(gender)` is registered: that one. Else the world's choice `+0x6CBDA0(+0x33C9CF0)`, else the hash of a name string at `+0x1CF7A5C`, each only if registered. |
| `+0x8EF910` | `gender == 1 ? "heroine" (0x656200C58322) : "hero" (0x672E5CE)` |
| `+0x522CF0` | the Legends gender: `[+0x1CF52B0 + 0x2814]`, -1 means the default `[+0x1206BF8]` |
| `+0x79C280(name)` | the registered hero model of that package: the list of resource kind 0xE2 at `[+0x1ED1FD0 + 0x194C8 + 0xE2*0x10]`, next `[node+0x70]`, the package `[[node+0x28]+0xB8]`; 0 if not loaded |
| `+0x79C820` | the package set: in a Legends session it adds **both** `hero` and `heroine` (the table `{hero, heroine}` at `+0x14B3C60`) |
| `+0x8EF8D0` | a pawn class's virtual: its package is `young_hero` (0x3D62DE5AC49FCA6B) if its definition says so, else `hero` |
| `+0x707280` | hero spawn: `+0x79C140` then `+0x79C280` |
| `+0x91A3D4` | a hero refresh state: `+0x79C140`, `+0x79C280`, and if it differs from `[this+0x200]` it swaps the reference (release `+0x842890`, add `+0x8427A0`) and goes on (`+0x79C5A0`) |

So the game swaps the **whole hero model** by package, with its own skeleton: in Legends
(male / female) and in the flashback (`young_hero`, 634 joints; HeroRig.h). Animations play on
any of these rigs; the game drives them by joint name [guess, strongly suggested: young Jin and
the heroine use the hero's own moves]. `GENDER` is also a script native on a person and `GENDERK`
an enum (Male, Female) [static].

### 1.3 Gear, dyes, hair on top [static, ARMOUR.md 2]

The gear manager's instances (`+0x34D9050`) carry the kind, slot, tier and dye; a look applies a
list of groups to add or remove and material swaps on the hero's model. The display path
`SetDisplayedGearInSlot +0x8DD9F0` changes only what is drawn. Hair follows the armour's look (each
armour's look adds its hair group), so a hairstyle choice must be re-applied after each gear refresh.

## 2. The Legends archer and the other classes

- **The classes are not separate models.** Legends' four classes (Samurai `Warrior`, Hunter,
  Ronin `Strategist`, Assassin) are the hero or the heroine model wearing class skins
  (`LEGSKINK`: 171 bodies, helmets, masks; ARMOUR.md 1). "The archer" is the **Hunter**: on the
  heroine, `heroine_reiko_hunter_overgrowth` (+ headband), `heroine_reiko_raid`,
  `heroine_reiko_hunter_aloy_costume_lower_body` and `_extra`, `heroine_archer_hat_rank2/3` and their
  straps, `heroine_jpf_hunter_hair`, `heroine_jpf_hunter_headband_01..04`, `heroine_jpf_hunter_blindfold`
  [data].
- **Female body and head keys:** the package `heroine` (`0x656200C58322`), her face
  `jpf_01_head_grp`, her hairs `jpf_01_hair_grp` .. `jpf_hair_tomoe_grp`, her body
  `reiko_default_visibility` and the `reiko_*` / `heroine_*` groups above [data].
- **Her voice:** not looked at. Legends had female voice lines; story dialogue is Jin's recorded
  voice and stays his [guess].
- **Spawning her in single player:** not tried. The game spawns her only as the Legends hero
  [static]; there is no separate NPC prefab of her found.

### 2.3 Her rig against Jin's [data]

Read from the two packages' skeletons (`60SE` block: joint count, the parent list, the rest pose)
and their name tables (one u64 hash per joint, the same hashes as the live rig's table that
`DismemberGame.cpp` `Rig` reads at `[[def+0x190]+0x18]+0x20`):

| | Jin (`hero`) | Heroine (`heroine`) |
|---|---|---|
| joints | 655 | 658 |
| names shared | 590 | 590 |
| parents of shared joints | | the same for 588 of 590; the 2 others are shoulder helpers (Jin's 541 and 589 hang from the clavicle, hers from `c_spine3`) |
| only on this rig | 65: face (28, under joint 18), spine helpers 2 and 6, chest helpers 494..497, arm helpers 504, 551, 552, shoulder helpers 538..540, 542, 586..588, 590, forearm twists 506/507, 554/555, finger helpers 520, 529, 568, 577, **knee/foot helpers 601..606, 622..627** | 68: face (66, under her joint 16), one under `c_head`, one under `c_spine3` |
| rest pose of the body | | **identical** for every shared body joint (checked hips, neck, `c_head`, the hands, the feet) |
| head joint (Jin's 18) rest height | 165.9 cm | 166.5 cm |
| blocks | each arm, leg and the head are one contiguous block | the same, contiguous, shorter (arm 35 joints to 45, leg 15 to 21, head 516 to 477) |

## 3. What the existing VR body needs from a rig, and her numbers

The mod addresses Jin's joints by number everywhere (`kHeroJoints = 655` in 12 files; joint
numbers in 44). The table below is `Appearance.h` `kRoles` (83 roles): every joint the IK and the
weapons use, by name hash, with its number on both rigs. Names where the hash is known.

| Role | Jin | Heroine | Used by |
|---|---:|---:|---|
| root `c_root` | 0 | 0 | everything |
| hips `c_hips` | 3 | 2 | HeroRig.h kHips, NativeLegs.h kHips, the body block 3..636 |
| spine `c_spine`, `c_spine1`, `c_spine2` | 4, 5, 7 | 3, 4, 5 | lean, the chest block |
| chest `c_spine3` | 10 | 8 | the arms' parent, `kJointChest` |
| neck `c_neck`, `c_neck1..4` | 12..16 | 10..14 | HeroRig.h, EyeAnchor.h neck 12..61 (her 10..63) |
| skull `c_head` | 17 | 15 | HeadFirst (EyeAnchor.h, NearCull.h), Dismember |
| head (Jin's 18) | 18 | 16 | the camera anchor, `kJinHead`, the head block 17..493 (her 15..530) |
| L clavicle `l_shoulder`, upper `l_arm`, forearm `l_forearm`, hand `l_hand` | 498, 499, 505, 513 | 531, 532, 537, 543 | NativeArms.h kArms, BONE-MAP.md, FingerPose.h, GrassTouch, NativeSword |
| L arm block end | 537 | 565 | NativeArms.h `last` |
| R clavicle, upper, forearm, hand (`r_*`) | 545, 546, 553, 561 | 570, 571, 576, 582 | as left |
| R arm block end | 585 | 604 | |
| L fingers: thumb base, index base..3, middle base..3, little base..3, ring base..3, thumb 1..3 | hand + 0, 3..6, 8..11, 12..15, 17..20, 21..23 | hand + 0, 3..6, **7..10, 11..14, 15..18, 19..21** | FingerPose.h kChain (fixed offsets from the hand: **wrong on her past the index**) |
| R fingers | hand + the same | hand + 0, 3..6, **7..10, 11..14, 15..18, 19..21** | |
| L hip `l_upleg`, knee `l_leg`, ankle `l_foot`, toe `l_ball` | 595, 596, 597, 598 | 609, 610, 611, 612 | NativeLegs.h kLegs |
| L ankle block end, foot helpers, knee block end, leg block end | 600, 601..604, 611, 615 | 614, **none**, 619, 623 | NativeLegs.h |
| R leg (`r_upleg`, `r_leg`, `r_foot`, `r_ball`, ...) | 616..619, 621, 622..625, 632, 636 | 624..627, 629, **none**, 634, 638 | |
| scabbard (katana stored) | 592 | 606 | ScabbardDef.h, NativeDraw.h |
| tanto sheath | 594 | 608 | Tanto.h |
| `c_prop_1` (katana drawn, the arrow) | 637 | 639 | many |
| `c_prop_2` (the bow, the spare) | 639 | 641 | many |
| sockets 641..654 (RagdollRig, NativeTurn) | 641..654 | 643..656 | the same names, +2 |

Also by name, not number: Dismember's `c_head` / `c_neck*` (already by name: works on her as is).

**What changes for her, and what does not:**
- The **lengths are the same** (NativeArms.h `kUpperCm 29.18`, `kForearmCm 24.08`, NativeLegs.h
  `kThighCm 40.1`, `kShinCm 41.0`), so the solvers need no new numbers.
- **Every number changes.** A role map read from the rig's name table at load replaces the
  constants: Jin's rig maps to his own numbers (nothing changes for him), hers to hers. The
  blocks (the head 17..493, the arm and leg blocks) become "from role X to role Y" on her rig;
  both rigs keep each block contiguous.
- **Fingers:** FingerPose.h's offsets from the hand become roles (her middle finger starts at hand
  + 7, Jin's at + 8).
- **Legs:** her rig has no foot-helper block (601..604): `footHelper..footHelperLast` is empty on her.
- **The gates:** HeroRig.h `RigFilter` takes only 655 (or the young Jin's 634 in the flashback) as
  Jin; a 658-joint job is ignored today, and the camera falls back to the game's. It must accept
  a rig whose role map is complete (`Classify` = `Remapped`). The 12 files that test `== 655` go
  through the same check.
- **The head hidden from the view** (Headwear.h, HeadwearKeys.h) works by the render keys of Jin's
  `hero_*` head, hair, mask and helmet meshes (generated by `tools/headwear_keys.py`): the
  heroine's `heroine_*`/`jpf_*` meshes need their keys added the same way (the script over her
  meshes). The near cull (`kHeadFirst..kHeadLast` 17..493) becomes her 15..530.
- **The proxy body** and anything that uses `proxy_body.bin`-free geometry from Jin's mesh shapes:
  her shoulders and chest differ in shape; the collision capsules by joint still fit (same
  skeleton) [guess].

**Recommendation for the IK (the owner's "no different from what we did for Jin"):** keep every
solver as it is and put **one role map** under it: `appearance::MapRoles` over the live rig's name
table, run once per rig, and every joint constant read through it (`Joint(Role::LeftHand)`). With
Jin's rig the map is his own numbers, so nothing changes for him; with the heroine's, the same
IK runs on her. That is a mechanical change across the 44 files that name joints, best done one
subsystem at a time (arms and hands first, then legs, head, weapons), each checked on Jin first.

## 4. The ways, ranked

| | Way | Feasibility | What breaks | Work |
|---|---|---|---|---|
| **(a)** | **Parts inside Jin's own model**: hair, beard, headband by his own groups (`AddGroup`/`RemoveGroup` on the game's thread, re-applied after each gear refresh), the dye/armour through the display path (ARMOUR.md 2) | High: his own groups and the game's calls | Nothing structural; a gear refresh resets hair (re-apply); some hairs clip with some helmets | Small: a table of hair groups, a re-apply after `+0x8DC9D0` |
| **(b)** | **The whole hero model swapped to the heroine** at the game's own decision point `+0x79C140` (return `heroine` when the choice says so and her model is registered), with her package loaded in story (the Legends test in `+0x79C820`, or loading `heroine` on its own) | Medium: the game does exactly this in Legends; the unknown is loading her package in story and what story code expects of the hero | The VR body until the role map (3); story armours with no female mesh (most of them); cutscenes animate Jin's face joints (her 66 own face joints stay at rest: a stiff face) and his voice stays; any story check on the hero's model; the young Jin flashback keeps `young_hero` | Medium-large: the package load (unknown), the hook, the role map, the head-hide keys, an outfit table limited to her Legends outfits |
| **(c)** | **Another character drawn as Jin** ("puppet"): Jin's model hidden, another pawn spawned and its pose copied from Jin's every frame by joint name (the pose hook `+0xB2E6AC` already sees every job) | Low-medium: needs a way to spawn the other model in story, to hide all of Jin's groups, and the other rig's body to match | Shadows, cutscenes (the game films Jin), hit boxes stay Jin's, two pawns' cost; a villager rig's proportions differ from Jin's (only the heroine's are the same) | Large |
| (c') | **A head only**: (c) with the other model's body groups removed and Jin's head removed: Jin's body with another face | Low: a neck seam unless the rigs match (the heroine's do) | as (c) | Large |
| (d) | Changing the packages on disk | Not allowed: no game data ships, and the player's files are never written | | |

**Recommended:** (a) for hair and beard now; **(b) for the woman's body**, because the game has
the switch, the rig is Jin's body skeleton with the same proportions, and the mod's IK carries
over through one name map. (c) only if (b)'s package cannot be loaded in story.

## 5. The plan: "make your samurai"

`appearance.txt` (the player's file; the war table writes nothing, AGENTS.md):

```
body heroine        # or: body jin (default)
hair jpf_01_hair_03 # a hair group of the chosen body
beard off           # Jin only
probe               # the read-only log (built)
```

1. **Probe** (built, read only). One session in story and one in Legends (both genders) answers:
   is the heroine's model registered in story, what the gender word holds, which hair groups his
   model shows, and that the role map reads Jin's rig as "Jin's own".
2. **Hair and beard** (a): the group table from the probe, applied after the gear refresh. Small,
   reversible (the game's own groups; removing the file gives the game's look back at the next
   refresh).
3. **The role map** under the IK (section 3), done on Jin first with no visible change; selftests
   per subsystem with both rigs' tables (`appearance_selftest` already checks the heroine's
   numbers).
4. **The heroine in story** (b): load her package (find the loader `+0x79C820` feeds), then hook
   `+0x79C140` to return `heroine` while `body heroine` is set and her model is registered. First
   in the VR menu's yard save (the mod's own), never a player's save until stable. Then the
   head-hide keys for her meshes, then an outfit table of her Legends outfits (Hunter, Samurai
   Ash/Blood/Ink, Ronin rank 2, the guardian costume).
5. **War table / loadouts:** the samurai's look is a loadout field (`body`, `hair`, `beard`,
   `outfit` + dye), saved in the mod's own JSON beside the gear (`tsushimavr_gear.json`), written
   into `appearance.txt` only by the player. The war table shows the choices; Legends' class skins
   become the "class" outfits.

## 6. The probe: `appearance.txt` `probe` (built, untested)

Read only: nothing is written or called. Once per Jin (and when his model or rig count changes,
or the file changes), in play:

| Log | What it says |
|---|---|
| `appearance: probe: Jin <pawn>, model data <def>: rig N joints; Legends byte B, Legends gender G ...: the game would pick ...` | his rig's size; `+0x1D865F8` (each read only where its code matches) and the gender word |
| `appearance: probe:   hero model K: <node>, package <hash> (hero / heroine / young_hero / another)` then `N hero model(s) registered; the heroine's IS loaded / is not loaded` | whether her model is resident in this session |
| `appearance: probe: 83 of 83 VR-body joints found by name, 0 elsewhere ...: Jin's own` | the role map on the live rig (a line per role that moved) |
| `appearance: probe: his model has N groups`, then `hero_hair_ronin_grp: shown` ... | his head, hair and body groups and whether each is shown |

**The live test (flat is enough):**
1. In the game folder, make `appearance.txt` with one line: `probe`. Start from the launcher.
2. Load the story save. When Jin stands in the world, quit to the title.
3. Send `tsushimavr.log`'s `appearance:` lines. Expected: `rig 655 joints`, `Legends byte 0`,
   `83 of 83 ... Jin's own`, one hero model registered (`hero`), `the heroine's is not loaded`,
   and his shown hair group (with the beard).
4. If Legends can be started from the menu: start a Legends match as a woman with the same file
   and send the lines: expected `rig 658 joints`, `Legends byte 1`, `gender 1`, two hero models
   (`hero`, `heroine`), `79 of 83 ... another rig with every joint the VR body needs`, and a line
   per moved joint. (Legends is online; only if the owner chooses to; skip otherwise.)

## 7. Risks and open questions

- Loading `heroine` in story: the loader that `+0x79C820`'s set feeds is not read yet.
- The `+0x6CBDA0` world override and the name string at `+0x1CF7A5C` are not decoded (the
  flashback's `young_hero` is the likely user).
- Story code that checks the hero's model or face (cutscenes, the mirror-like scenes, the
  injured upper body `hero_injured_upper_body_grp`) [guess].
- Her face in cutscenes: Jin's facial animation names only the shared face joints.
- The gender word's default `[+0x1206BF8]` and whether writing `[+0x1CF52B0+0x2814]` is saved:
  not to be written in a player's save.
- Legends is online multiplayer: the mod does not touch it (AGENTS.md scope); the Legends test in
  section 6 is only a reading.

## Code

- `src/game/Appearance.h`: `kRoles` (83 joints the VR body uses: Jin's number, the name hash,
  the heroine's number), `MapRoles`, `Classify`, the group names, `PickedModel`, `Parse`.
- `src/game/AppearanceGame.cpp`: the `probe` (read only), the feature row `appearance`.
- `tests/appearance_selftest.cpp`: the hashes, the table against the names, Jin's and the
  heroine's rigs mapped, the finger offsets, the words.
