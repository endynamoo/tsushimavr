# The female samurai: her VR body, her outfits, her voice (research, 2026-12-18)

**The owner (2026-12-18):** "We will probably need a vrik body of a female samurai so the voice can
match this can be handed to the agent or be a subs own work since it will take research". Also:
"so we can start creating our own Onryo's". Player text stays "the onryō", "the samurai", "you".

Branch `research/female-samurai` from `test/beta` 493f8efdf. Research only: no feature code.
Builds on [SAMURAI-CREATOR-RESEARCH.md](SAMURAI-CREATOR-RESEARCH.md) 7-10,
[JIN-APPEARANCE.md](JIN-APPEARANCE.md) 2-3, `src/game/Appearance.h` (`kRoles`, `MapRoles`). The
parallel branch `feat/head-row` builds the role map and a guarded `body heroine` swap; this plan
starts where that lands.

Sources, read only: the player's own `hero.xpps` and `heroine.xpps` (unpacked from
`gapack_misc_h.psarc` into a scratch folder), `core_common.xpps` (unpacked earlier, scratch), the
voice archive's file list (`lang_english_audio.psarc`), the pinned exe (v1053.9.1110.1020), and the
game folder's logs of 2026-12-17/18 (`tsushimavr.log`, `.1` to `.10`). Only names, hashes, joint
numbers, positions and counts are written here. New tool: `tools/heroine_rig_report.py` (prints
every number of sections 1 and 2 from the two packages). Clean room: VRIK (a Skyrim mod) is only the
owner's word for "a full VR body"; nothing of it was looked at or needed.

Tags: **[data]** read in the packages, **[static]** the exe, **[live]** a game log, **[code]** this
repo, **[guess]** not checked. Nothing was run in the game.

## Short answer

- **Her VR body is the hero's VR body.** Her skeleton is the hero's body to the millimetre: every
  shared trunk, arm, hand, finger, leg and weapon joint at the same rest place (0.00 cm apart),
  the same shoulders (36.4 cm), arms (29.18 / 24.08 cm), legs (40.12 / 41.02 cm), hips (100.7 cm)
  [data]. No new IK, no new lengths, no scale. Her **eyes are 1.5 cm lower and 1 cm further back**
  (168.1 cm against 169.6 cm), her face is her own (66 face joints). So the "VRIK body of a female
  samurai" is the existing IK pointed at her joint numbers.
- **What the role map must also carry: blocks, not only points.** The mod moves joints in
  **ranges** ("the chest and everything below it: 10..590"). On her rig two shoulder helpers hang
  from the chest instead of the clavicle, and one of them is her **last joint (657)**: her chest's
  block is `8..604 + 657`, not one range. Every block constant needs a per-rig list of ranges
  (section 1.4), and the ragdoll's block finder (`RagdollDrive.h BlocksByName`) would refuse her rig
  as it reads today (`Outside` at joint 657) [data + code].
- **She is resident in story, every session.** All four sessions of 12-18 with `appearance.txt
  probe` (08:51, 10:00, 10:23, 12:40) log `3 hero model(s) registered; the heroine's IS loaded in
  this session` [live]. The swap at `+0x79C140` needs no package load.
- **Her outfits are few and her own.** Her model has 190 groups against his 958; only **24 are
  shared** (the 19 half masks and helmet masks, the 5 Oni masks) [data]. No story armour, hair,
  helmet or Legends set of his exists on her. Hers: the Hunter (overgrowth, raid, hats, headbands,
  blindfolds), Samurai Ash / Blood / Ink, Ronin rank 2, the guardian costume, 3 helmets, 10 hairs,
  1 face, 6 brows. 104 of her groups had no known name; 11 rows are now named (section 7.2: the
  Samurai and Hunter costumes, her arms and hands, her weapons), 93 remain (87 of them empty).
- **Her voice: the Hunter's voice `yuna` is female and already plays in story.** Today's logs show
  `b_exert_combat_damage~yuna`, `_sword_block`, `_dodge`, `_swing_light`, `_death`,
  `b_exert_jump_light`, `b_exert_land_soft/_hard` found and played through the creator's voice hook
  [live]. Legends gives each class ONE voice, whatever the character's gender (the exe's table has
  exactly 4: shimura, yuna, ishikawa, ryuzo) [static], so the other three are male. The game's own
  voice fallback table names **yuna, yuriko and masako** as the effort voices behind every female
  villager voice [data]; **Masako** (a samurai lady of the story) is the second candidate, unproven.
- **A male voice still leaks today**: with a class chosen or with silence chosen, 8 of the hero's
  efforts still played in his voice in today's logs (`b_exert_combat_dying~hero`, `_dash`, `_kill`,
  `_kick_injured`, `_swing_double`, `b_exert_land_hard_injured`, `b_exert_bite_damage`,
  `b_exert_assassination_struggle_quiet`) [live]. On a woman that would be the loudest mismatch:
  it must be fixed before the woman ships (HeroVoice is the class-sounds agent's file).
- **Moves:** the game animates by joint name (the young hero's 634-joint rig plays the hero's moves
  in the flashback, seen live in bouts 174 and 253) and her body joints are his, so combat,
  finishers and traversal should play as on him [live for the mechanism, guess for her]. Legends
  had no horses, so **riding on her was never shipped by the game** [guess from public knowledge]:
  the first thing to watch.

## 1. The body

### 1.1 The skeleton [data, `tools/heroine_rig_report.py`]

| | Hero (`hero.xpps`) | Heroine (`heroine.xpps`) |
|---|---|---|
| Joints | 655 | 658 |
| Names shared | 590 | 590 |
| Only on this rig | 65: spine helpers 2, 6; face 168, 379..404, 412; chest helpers 494..497; arm helpers 504, 506, 507, 551, 552, 554, 555; finger helpers 520, 529, 568, 577; shoulder helpers 538..540, 542, 586..588, 590; knee/foot helpers 601..606, 622..627 | 68: 66 face joints under her head (16), 1 under the skull (520), 1 under the chest (567) |
| Shared joints that moved | | trunk and sockets 0 of 39; each arm 1 of 36 (the shoulder helper, 11.7 cm); each leg 1 of 15 (the ankle block's last helper, 1.4 cm); the head 448 of 449 (her face) |
| Shared joints with another parent | | 2: hero 541 (parent the L clavicle 498) = her 566 (parent the chest 8); hero 589 (parent the R clavicle 545) = her **657** (parent the chest 8) |
| Depth-first, parents before children | yes | yes (her 657 is a child of 8 placed last) |

### 1.2 Her proportions against his (rest pose, cm; +x forward, +y left, +z up, from the root)

| | Hero | Heroine | Apart |
|---|---|---|---|
| Hips `c_hips` | 3: (4.1, 0, 100.7) | 2: the same | 0.00 |
| Chest `c_spine3` | 10: (-0.3, 0, 131.1) | 8: the same | 0.00 |
| Neck `c_neck` | 12: (0.3, 0, 152.8) | 10: the same | 0.00 |
| Skull `c_head` | 17: (3.3, 0, 164.8) | 15: the same | 0.00 |
| Head (the camera's joint) | 18: (7.2, 0, 165.9) | 16: (7.2, 0, 166.5) | 0.63 |
| Eyes `l_eye` / `r_eye` | 492/493: (11.4, ±3.4, 169.6) | 529/530: (10.2, ±3.4, 168.1) | **1.8-1.9** |
| Jaw | 485: (5.2, 0, 162.8) | 522: (4.0, 0, 162.3) | 1.3 |
| Upper arms (shoulder joints) | 499/546: 36.4 apart, 147.0 up | 532/571: the same | 0.00 |
| Hands | 513/561: 71.2 out | 543/582: the same | 0.00 |
| Arm: upper / forearm | 29.18 / 24.08 | 29.18 / 24.08 | |
| Leg: thigh / shin | 40.12 / 41.02 | 40.12 / 41.02 | |
| Hip joints, knees, ankles, toes | 595/596/597/598 | 609/610/611/612 | 0.00-0.01 |
| Every finger joint | | | 0.00 |

So her body is **his skeleton**: in Legends the heroine's mesh is skinned on the same bones. How
tall her mesh reads (hair, the top of the head) is not in the skeleton [guess: about his height,
her eyes 1.5 cm lower].

### 1.3 What the VR body needs to fit her

| Part of the VR body | On her | Change |
|---|---|---|
| The view's anchor (head joint + `eye_offset.txt`, EyeAnchor.h; HeroRig.h `kHead` 18) | her head is 16; her eyes 1.5 cm lower, 1 cm back | the head by role; a per-body eye offset (about -1.0 forward, -1.5 up against his; check in the headset) |
| Auto calibration (AutoCalibrate.h `kJinEyeUpCm` 169, shoulders 147, arm 29.18 + 24.08) | shoulders and arms the same | only the eye height: 167.5 instead of 169 (a 1 % reach change; optional) |
| Arms (NativeArms.h `kArms` {499, 505, 513, 537}, {546, 553, 561, 585}) | {532, 537, 543, 565}, {571, 576, 582, 604} | roles (already in `kRoles`) |
| Forearm twist (ForearmTwist.h `kTwist`: chains 501..503, 508..510; rigid 505, 506, 507, 511, 512; right +47/+48) | chains **534..536, 538..540**; rigid 537, 541, 542 (she has no 506/507: they carry no skin on him either); right 573..575, 577..579; rigid 576, 580, 581 | new roles for the six chain joints a side, the rigid list without the missing two |
| Fingers (FingerPose.h `kChain` offsets from the hand) | index +3..+6, **middle +7..+10, ring +15..+18, little +11..+14, thumb +19..+21** (his +8.., +17.., +12.., +21..) | the finger roles already in `kRoles`, not offsets |
| Legs (NativeLegs.h `kLegs`) | {609, 610, 611, 612, 614, -, -, 619, 623}, {624, 625, 626, 627, 629, -, -, 634, 638} | no foot-helper block on her (the 4 roles `kRoles` marks optional) |
| Spine bend and twist (NativeSpine.h `kSpine` {4,594} {5,594} {7,590} {10,590}) | **{3: 3..608 + 657}, {4: 4..608 + 657}, {5: 5..604 + 657}, {8: 8..604 + 657}** | blocks as range lists |
| Saddle lift (NativePosture.h `kUpperFirst..kUpperLast` 7..590) | 5..604 + 657 | the same |
| Near cull in the saddle (NearCull.h 10..590, head 17..493) | 8..604 + 657; head 15..530 | the same |
| Head collapse fallback (EyeAnchor.h `kHeadFirst..kHeadLast` 17..493) | **15..530** (her face is 516 joints to his 477) | the same |
| Body cull (BodyCull.h sets 17-493, 494-497, 538-544, 586-590) | head 15-530; collar: none (his 494..497 do not exist; her 567 sits there); shoulder pads: 566, 568, 569 (his 541, 543, 544) and 657 (his 589) | per-rig sets |
| Legs block (NativeLegs.h `kBodyLast` 636: "hips and below" 3..636) | 2..638 + 657 | the same |
| Weapons and sockets (ScabbardDef.h 592/594, `c_prop_1` 637, `c_prop_2` 639, sockets 641..654) | 606/608, 639, 641, sockets 643..656 (+2) | roles (in `kRoles`); done 2026-12-18: every carried thing's joint (+0xF0, read and written) and the palette reads outside the pose hook go through `WeaponJoint.h` (`weapons::Joint` / `HisJoint`) |
| The ragdoll on the player (RagdollDrive.h `kJinRoleLast`, `BlocksByName`) | the spine's block on her ends at 608 and the chest's at 604, but 657 carries his 589's name (inside his blocks): **`Outside`, the rig refused** [code read, not run] | a rule for a named joint whose parent on this rig is a role above (her 657 and 566 belong to the chest) |
| Self blood seam (SelfBlood.h `kSeamJoint` 509/557, `kSeamElbow` 505/553, 9.7 cm from the wrist) | 539/578, 537/576; **her hands and forearms are other meshes** (`masako_body_hands_gloved`, `ped_female_body_hands_l/r`, `jpf_body_arms_l/r`, `reiko_body_upper_arms`): the seam is very likely elsewhere [guess] | re-measure on her meshes (blood agent) |
| Rig gates: HeroRig.h `RigFilter` (655, or 634 in the flashback), and `== 655` / `kHeroJoints` in 19 files (CameraProbe.cpp 12, SpiritStart.h 6, DeathProbe, HitReact*, Dismember*, DecapGame, RagdollRig, StoryStampGame, InfiniteArrows, ReinAttachProbe ...) | 658: today `Use::Ignore`, the headset falls back to the chase camera | accept a rig whose `Classify` is `Remapped` |
| The head hidden in the view only (Headwear.h; `PublishHeadKeys` in SamuraiCreatorGame.cpp reads the draw keys of **his** head-piece names on the live model) | on her only the 24 shared masks would be found: **her face, brows and hair would stay in her own view** | her list: face `jpf_01_head`, brows `jpf_eyebrow_*` (6), hairs (10 + `heroine_archer_hat_hair`), helmets and hats (section 2), masks |
| The shadow | the hide is view-only (draw keys), so her shadow keeps her head | nothing |
| The proxy body (`proxy_body.bin`, ProxyBody.h: his mesh) | his shape | not for her; already a legacy path |

**The 4 missing roles** of `kRoles` on her are the foot-helper bounds (L/R "foot helper first" and
"last": his 601..604 and 622..625). She has no knee/foot helper block at all (his 601..606,
622..627 are among his-only joints), and `Optional()` already lets `Classify` say `Remapped`.
**Not in `kRoles` and needed** (above): the twist chains (12 joints), the shoulder helpers (her 566,
568, 569, 657), and the blocks as range lists.

### 1.4 The role map, extended (for `feat/head-row`'s map; nothing edited here)

Points by name are not enough; each subsystem needs "the block that turns with role X". The rule
that fits both rigs: **a role's block is its subtree**. Both rigs list parents before children, so a
subtree is a few ranges. From the package (the live parent table was never found, RagdollDrive.h
2026-12-11), as data beside `kRoles` (numbers only, no game data):

| Block | Hero | Heroine |
|---|---|---|
| hips (`c_hips`) | 3..636 | 2..638 + 657 |
| spine `c_spine` / `c_spine1` | 4..594 / 5..594 | 3..608 + 657 / 4..608 + 657 |
| `c_spine2` / chest `c_spine3` | 7..590 / 10..590 | 5..604 + 657 / 8..604 + 657 |
| neck / skull / head | 12..493 / 17..493 / 18..483 | 10..530 / 15..530 / 16..519 |
| L clavicle / upper arm / forearm / hand | 498..542 / 499..537 / 505..537 / 513..537 | 531..565 / 532..565 / 537..565 / 543..565 |
| R clavicle / upper arm / forearm / hand | 545..590 / 546..585 / 553..585 / 561..585 | 570..604 / 571..604 / 576..604 / 582..604 |
| L hip / knee / ankle | 595..615 / 596..611 / 597..600 | 609..623 / 610..619 / 611..614 |
| R hip / knee / ankle | 616..636 / 617..632 / 618..621 | 624..638 / 625..634 / 626..629 |

A selftest can carry both columns and check every subsystem's blocks on both rigs.

## 2. Her outfits [data]

Her model's 190 groups, 85 named from the 2370 mesh names (`heroine_`, `heroine_hero_` and `hero_`
tried off each name), 1 more from the gear catalogue (`reiko_quiver`), 104 unnamed (since named
further: section 7.2):

| Row | On her model (group names) | Note |
|---|---|---|
| Face | `jpf_01_head` | one face |
| Brows | `jpf_eyebrow_chenlynn`, `_chungcharlet`, `_kawamurachihiro`, `_linchristine`, `_misawayoko`, `_takahashialpha` | named after face-scan actors (real people): player text must say "Brows 1..6" |
| Hair | `jpf_01_hair`, `jpf_01_hair_02.._05`, `jpf_02_hair`, `jpf_hair_tomoe`, `jpf_ikeda_hair`, `jpf_hunter_hair`, `samurai_guardian_kaede_hair` (+ `samurai_guardian_kaede_hairband`), `heroine_archer_hat_hair` (under a hat) | 10 hairs |
| Look: Hunter | `reiko_hunter_overgrowth` (+ `_headband`), `reiko_raid`, `reiko_hunter_aloy_costume_lower_body` + `reiko_hunter_aloy_extra`, `reiko_quiver` | the Aloy pieces are another franchise's crossover costume: leave them out of the creator and the clips [recommendation] |
| Look: Samurai | `heroine_legends_ash`, `_blood`, `_ink` | on him the same pieces are add-ons over the Samurai rank 3 set; her base is `masako_costume` (85 parts, named in 7.2) [the name; guess that the themes go over it] |
| ~~Look: Ronin~~ Helmet: Ronin hat 2 | `heroine_ronin_armor_rank_2` | a hat and hood, not an outfit (7.6) |
| Look: guardian | `samurai_guardian_costume` | |
| Body pieces | `reiko_body_upper_arms`, `jpf_body_arms_l/_r`, `masako_body_arms_elbow`, `masako_body_hands_gloved`, `ped_female_body_arms_r`, `ped_female_body_hands_l/_r`, `reiko_weapons_legends` | borrowed arms and hands; also `reiko_body_arms`, `reiko_body_hands` (7.2); her torso and legs are inside the costumes (no bare body group) [guess] |
| Helmet, hat, headband | `heroine_sakai_rank1_helmet` (+ `_dynamics`), `heroine_shimura_rank3_helmet` (+ `_dynamics`), `heroine_samurai_helmet_rank_5_legends`, `heroine_archer_hat_rank2_3`, `_rank3` (+ straps), `heroine_ghost_headband` (+ `_dynamics`), `jpf_hunter_headband_01..04`, `jpf_hunter_blindfold`, `jpf_hunter_aloy_blindfold` (+ `_ear`) | label the Sakai helmet "Clan" as on him |
| Mask | his 19 group names (`hero_mask_half_*`, `hero_mask_tengu_crow`, `hero_digital_deluxe_mask`, `hero_ghost_armor_rank3_mask`, `hero_kamakura_armor_mask`, `hero_sakai_armor_rank3_mask`, `hero_samurai_elite_mask`), `oni_mask_01..05`, and her own `heroine_sakai_armor_rank3_mask`, `heroine_samurai_elite_mask` | **the creator's Mask row works on her as is** for 24 of its options |

- **Shared with his model: 24 groups, all masks.** Hair, Beard, Look and Helmet rows name his
  groups: none is on her. The creator must swap those rows' option lists when the body is hers.
- **No female version** of any story armour (Ghost, Clan, Samurai 1-3, traveller, Kamakura,
  Sarugami, Mongol, Adachi, Ishikawa, Ryuzo, the kimono, ...), any of his 20 hairs, the beard, his
  56 helmets and hats, the Assassin (ghost raid) set, the Hunter seeker and the Ronin rank 3.
- **What the game shows on her with story armour on** is not known: the gear refresh asks for his
  groups, which she does not have [guess: nothing is added, her default pieces stay]. The swap's
  first run must log her shown groups by hash (the 93 still unnamed among them: `heroine::kUnnamed`).

## 3. Her voice

### 3.1 What exists [data, static, live]

- **The class voices** (`+0x1208500`): exactly four, `shimura`, `yuna`, `ishikawa`, `ryuzo`, in the
  archetype order Samurai, Hunter, Ronin, Assassin; the next word is a small number, not a fifth
  name [static, re-read]. No gender in the pick, so in Legends a class has one voice for both
  bodies as far as this table goes. **Yuna is the only female class voice.**
- **Yuna's efforts play in story** [live, today's logs, the creator's Sounds row on Hunter]:

| Line asked for (the hero's) | Found and played |
|---|---|
| `b_exert_combat_damage` | `~yuna` (8 times) |
| `b_exert_land_soft`, `_land_hard` | `~yuna` (8, 1) |
| `b_exert_combat_sword_block` | `~yuna` (4) |
| `b_exert_jump_light` | `~yuna` (3) |
| `b_exert_combat_dodge`, `b_exert_death` | `~yuna` (2, 2) |
| `b_exert_combat_swing_light`, `_swing_light_injured` | `~yuna` (1, 1) |
| `b_exert_combat_dying`, `_kill`, `_kick_injured`, `b_exert_land_hard_injured`, `b_exert_bite_damage` | **`~hero` (male) played anyway** |
| 7 other lines | silent (no such file for the class) |

  Her barks in the archive (45): `b_combat_taunt` (the standoff call), `b_exert_breathe`,
  `_injured`, `_tired`, `b_exert_lift_light`, the horse's coax and pet, and the Legends buddy lines
  (`kill_last_enemy`, `help`, `revive`, ...). These effort files are not loose files of the voice
  archive (its 29380 names have no `b_exert_combat_*` of the hero or of yuna); they come from
  somewhere the resolver reaches (very likely a resident pack) [data + live].
- **The game's voice fallback table** (core_common `+0x64DCF00` on, rows of speaker -> fallback
  speakers): `gv_female01 -> yuriko`, `gv_female02 -> yuna`, `gv_female03 -> yuna`,
  `gv_female04 -> yuriko`, `gv_female05 -> masako`, `gv_fesamurai01/02 -> gv_female01/02`,
  `gv_ikifemale0N -> gv_female0N -> yuna/yuriko`; male rows end at `gv_male0N`/`gv_brs0N`. The same
  block lists line fallbacks (`b_exert_combat_damage_lite/_medium/_heavy -> b_exert_combat_damage`)
  [data]. So the game itself uses **yuna, yuriko and masako as the efforts of every woman** it
  voices [data, medium-high on the meaning].
- **Other female speakers** (files in the archive): masako 682 (10 barks: taunt, breaths, horse,
  help, revive), yuriko 342 (the same 10; an old woman's voice), tomoe 120 (no barks),
  `gv_fesamurai01` 14 / `02` 12 (taunts and chatter only), `gv_female01..05`, `ped_female*`.
- **The hero's in-bank efforts** (`hero` bank, event `0x8000A271`) and breaths are male and are
  dropped by `creator.txt grunts off` (the default) [code, SAMURAI-CREATOR 9.4].
- No gender switch exists in Wwise names or code [static, SAMURAI-CREATOR 3.3].

### 3.2 How the creator's Sounds row should pair with the body

| Body | Sounds default | Options |
|---|---|---|
| Hero (his model) | as today (none = silence) | Samurai (shimura), Hunter (yuna), Ronin (ishikawa), Assassin (ryuzo) |
| Heroine | **Hunter's voice (yuna)** | yuna; **Masako** (new speaker `masako`, after a probe proves her combat efforts); none |

- With `body heroine` the male class voices stay choosable (the player decides) but are not the
  default; the row's label should name the voice, not a gender.
- **Before a woman ships, the hero's own voice must never play** (the 8 leaks above). That is the
  class-sounds agent's `HeroVoiceGame.cpp`: why the resolver returns a `~hero` file when asked with
  speaker `yuna` or the silent speaker is not known [live symptom, cause not read]; the voice log's
  "of the hero's own that played anyway" counter already shows it (non-zero at 10:16 and 10:18
  today).
- Cutscene and scripted lines open files by name through other loaders (`+0x724C40`,
  `+0xABD8D9`) that the hook does not cover: the hero's dialogue in a cinematic stays his [static,
  SAMURAI-CREATOR 7.3]. The beta has no story mode, so this is beta-later.

## 4. Animations

- **Mechanism** [live]: the young hero's 634-joint rig plays the hero's moves in the flashback
  (bouts 174, 253; HeroRig.h), so the game binds animations by joint name, not number. Her body
  joints are his by name and place, so the same clips fit her bones [data].
- **Legends played** the story's sword combat (stances, dodges, parries), the bow and the ghost
  weapons on her model [recollection of the shipped game, not checked here: medium]; which
  traversal moves (climbing, the grapple) Legends used is not checked.
- **Gaps to watch** [guess]:
  - **Riding**: Legends had no horses; riding on her model was never shipped. Her cloth and hair
    simulation in the saddle is untested by anyone.
  - **Story-only moves**: the down / revive (Legends had its own downed state), the story's
    assassination variants, the paired kills on enemies (same skeleton: aligned), swimming,
    the injured walk: never seen on her.
  - **Face**: her 66 own face joints get no story facial animation (cutscenes): a still face.
    Unseen in VR except in the preview or a mirror.
  - **Helpers**: his 65 own joints (twists, knee/foot helpers) have no counterpart; her mesh is
    skinned without them, the game drives what she has.
  - **Shoulder helpers** 566 and 657 follow her chest, not the clavicle: when the IK lifts her arm
    they stay with the chest by the game's own design.

## 5. The staged plan (after the role map lands)

Each stage is its own branch and switch word; every new log line is one clear line; nothing writes
the game's save (the model is picked at spawn; the Legends gender word is never written).

| # | Stage | Risk | Tests | Headset / flat check |
|---|---|---|---|---|
| 0 | **Fix the hero-voice leak** (class-sounds agent, HeroVoiceGame.cpp): no `~hero` file plays when the class voice or silence is chosen | low | samurai_creator_selftest | the voice log's 60 s tally "0 of the hero's own that played anyway" for a whole fight |
| 1 | **Role map v2** (on `feat/head-row`'s map): add the twist chain roles, the shoulder helpers, and **blocks as range lists** (section 1.4); move each subsystem to it on the hero first, no visible change: arms, fingers, twist, legs, spine and saddle, near/body cull, head collapse, weapons, ragdoll (`BlocksByName` learns the parent-moved joints), self blood | medium: many files other agents edit; one subsystem per commit | appearance_selftest with both rigs' tables; each touched subsystem's selftest | a normal bout on the hero: arms, fingers, legs, sword, riding unchanged; `appearance: probe: 83 of 83 ... Jin's own` |
| 2 | **The swap, read the result** (`body heroine`, guarded, OFF by default; head-row builds the hook): `RigFilter` takes a `Remapped` 658-joint rig as the body; the probe logs her `MapRoles` verdict live (expect 79 of 83, 4 optional missing) and **her shown groups by hash** after spawn and after each gear refresh | high: first time a story hero spawns as her | flat, in the VR menu's yard save only (never a player's save), quit to title | flat: does she spawn, what does she wear, does anything crash on load, refresh or death |
| 3 | **Her VR body in the headset**: the eye offset per body (-1.0 forward, -1.5 up to start), her head hide list (face, brows, hairs, her helmets), auto calibration with her eye height | medium | eye_anchor_selftest, the head-hide list's selftest | her face and hair never in her own view; her hands on the controllers; the shadow shows her head; fingers curl on the grip; sheathe/draw on her hip (606) |
| 4 | **Her looks in the creator**: when the body is hers, the Hair, Look, Helmet, Brows rows list hers (section 2), Beard hidden, Mask kept; Aloy pieces left out; brows labelled by number | low-medium: her base body under a look may show holes (the same lesson as his Samurai set, SAMURAI-CREATOR 8.2) | samurai_creator_selftest (her option lists, one-word buttons) | the out-of-body preview: every option shows something; no holes |
| 5 | **Her voice**: Sounds default Hunter's voice (yuna) with her body; a read-only probe asks the resolver for `masako` on the 12 effort lines, then Masako as an option if she has them | low | samurai_creator_selftest | a fight: hits taken, dodges, blocks, swings, landings, death all in one female voice; no male grunt |
| 6 | **Moves on her**: a play-through of the hub and a raid: combat, finishers, dodge, parry, bow, climb, grapple, **riding**, swimming, the down, death and the ragdoll | medium (riding: unknown) | none new | recorded bouts; the owner's eye on riding and cloth |

**Beta-later:** facial animation in cutscenes (a still face); story dialogue in a female voice
(cinematic loaders); female versions of story armours (none exist: only a puppet or our own
meshes); a live body change in the preview (the model is picked at spawn: the creator applies it at
the next load); the class efforts of `legends_mode_sound` (not loaded in story, SAMURAI-CREATOR 9.3);
more female voices (villager voices fall back to yuna/yuriko/masako anyway).

**Who does what:** stage 0 the class-sounds agent; stages 1-3 a high-effort agent with the role
map's author (one subsystem per commit, the hero's bout as the gate); stages 4-5 the creator's
owner; stage 6 the owner in the headset. Estimate: stage 1 two to three days, 2-3 one day with
tests, 4-5 one day.

## 6. Unknowns, and how each is settled

| Unknown | Settled by |
|---|---|
| What she wears with story gear on; her 93 unnamed groups | stage 2's group log after spawn and refresh |
| Does story code expect his model anywhere (the injured upper body, scripted scenes) | stage 2 flat run, then stage 6 |
| Why `~hero` files still play | stage 0 (read the resolver's fallback, `+0xAC8290`) |
| Masako's combat efforts | stage 5's resolver probe |
| Her mesh's height and where her arm/hand mesh seam is | stage 3 preview; the blood agent for the seam |
| Riding on her | stage 6 |

No probe was built on this branch: the rig, the proportions, the blocks and the groups are
settled from the packages (`tools/heroine_rig_report.py`), and her residency in story is already
logged every session. The remaining unknowns all need the swap (stage 2) or the voice hook (stage
0 and 5), which belong to other agents' files today.

## 7. Built: stages 3-5's data and rules (`feat/heroine-data`, 2026-12-18)

The owner approved the plan ("Approved let's get it done"). This branch adds the data and the
pure rules of stages 3, 4 and 5 as three new headers and a selftest; **nothing in the mod calls
them yet**. The head row (`feat/head-row`: role map, the guarded `body heroine` swap) and the
class-sounds agent (the voice leak, stage 0) own the files that will call them (7.4). Untested in
the game: every look below is a guess from the names until stage 2's group log.

### 7.1 The files

| File | What | Reads |
|---|---|---|
| `src/game/HeroineView.h` | `Body` (`BodyOf("heroine")`), the per-body head (`kHeroHead`, `kHeroineHead`: skull, head joint, eyes, the head's joint block, rest numbers), the eye-offset rule (`EyeOffsetFor`, `EyeUpCmFor`, `HeadJointOf`), her head-hide list `kHeadPieces` (67 groups: 7 face, 12 hair, 27 masks, 21 helmets), `GroupHash`, `HeadPieceOf` | nothing (std only) |
| `src/game/HeroineLooks.h` | her 95 named groups `kGroups` (kind, hash, parts, rows), the 93 unnamed `kUnnamed`, the 24 shared `kShared`; her rows' options (`HerOptions(Row)`: Hair 10, Brows 6 in the Beard row's place, Look 8, Mask 25, Helmet 13; Sounds the creator's), `OptionsFor(body, row)`, `HerRowTitle`, `HerRowKey`, `HerOptionIndex`, `HerSets` (creator.txt `set` for her keys), `HerMeshesOf`, `HerPlan` (the creator's plan on her groups; `#<16 hex>` names a group by hash) | SamuraiCreator.h (`Option`, `Row`, `Look`, `Config`, `GroupWant`) |
| `src/game/HeroineVoice.h` | the Sounds pairing (`DefaultSounds`, `SoundsAfterBodyChange`, `Offered`, `FemaleVoice`), the Masako probe (`ProbeAsked`, `kEffortLines` 17, `EffortLineOf`, `MasakoProbe`) | HeroVoice.h (`kClassSpeakers`, `NameHash`) |
| `tests/heroine_data_selftest.cpp` | 172 checks (179 with `--install`; 2026-12-18, 7.6): the tables against the package's counts and hashes, the rows, the plan, the view, the voice | the three headers |

### 7.2 What the package says (new since sections 1-2) [data]

- **The group record** (64 bytes; the index's offset is from the package's data section, `+0x490`
  in `heroine.xpps`): u16 at `+0`/`+2` the group's **part range**, `+4`/`+6` a **child-object range**,
  `+12`/`+14` its **subtree in the group list** (a group with children spans them), `+20`/`+22` a
  **simulated-part range**. The records follow the names in byte order of `<name>_grp`.
- **11 more rows named** (a search of the hashes with the mesh names' words): `masako_costume` (85
  parts; children `masako_l_shoulder_armor`, `masako_r_shoulder_armor`, each 1 part, each listed
  twice), `masako_weapons` (34), `reiko_costume_upper_body` (64), `reiko_costume_lower_body` (24),
  `reiko_body_arms`, `reiko_body_hands` (6 each), `reiko_weapons` (18). So her **Samurai** is
  `masako_costume` and her **Hunter** `reiko_costume_*`; the two shoulder pieces are very likely
  what hangs from her chest's shoulder helpers (566, 657).
- **93 rows still unnamed**: 5 with no parts and one child object each (names before `hero_d...`),
  **one with parts** (`0xEDE61A457479B209`: 12 parts, simulated, between the two Hunter costume
  pieces by name: a Hunter piece [guess]) and **87 empty** (no parts, no objects; names after
  `samurai_guardian_kaede_hairband`). Searches with the exe's 117 663 identifiers found none.
- **One more mask of hers**: `hero_mask_half_white_mustache` is on her model, not on his. Her masks:
  24 shared + it + her own Clan 3 and Elite = 27.
- **Her eye offset exactly** (cm, rest pose): his eyes from his head joint (4.00 forward, 3.70 up),
  hers from hers (2.96, 1.56): **-1.04 forward, -2.14 up** on `eye_offset.txt`; in the world 1.08
  back and 1.51 lower; her head joint 0.63 higher.

### 7.3 The rules (and the guesses)

- **Rows on her body**: Hair 1..10 (Hair 10 is the guardian's hair with its band), Brows 1..6 in the
  Beard row (the groups name face-scan actors: never in player text or save keys), Look (Hunter,
  Hunter moss, Hunter raid, Samurai, Samurai Ash / Blood / Ink, Guardian; no Ronin, 7.6), Mask (25: the
  creator's keys show the same mask on her, Clan 3 and Elite hers), Helmet (Clan, Shimura,
  Legends, Ronin hat 2, Hunter hat 2 / 3, Ghost band, Band 1..4, Moss band, Blindfold). No face row (one face).
  The crossover pieces (`aloy`) are never offered and are hidden under a chosen look or helmet.
- **Guesses** (all from names, until the stage-2 log): the themes (moss, raid, Ash, Blood, Ink) go
  over their costume, as his Legends themes do; Guardian wears the plain arms
  (`jpf_body_arms_*`, `ped_female_body_hands_*`); the hats' rank 2 and 3 share `rank2_3`; the
  unnamed simulated piece belongs to the Hunter. creator.txt `set look hunter <groups>` (her keys,
  `HerSets`) tries others without a build; `#<16 hex digits>` names a group by hash.
- **The plan** (`HerPlan`) follows `creator::Plan`: a row's whole kind hidden first, then the
  chosen groups shown; the face and her props (`masako_weapons`, `reiko_weapons`,
  `reiko_weapons_legends`, `reiko_quiver`) are never touched. A hat shows the hair made for under
  it; with a Hair row choice too, both show (as on him).
- **Her view**: `PublishHeadKeys` on her reads the 67 `kHeadPieces` (his name rule `HeadHideOf`
  would miss 11: her face, 6 brows, the hairband, 3 blindfolds); the eye offset on her is the
  player's `eye_offset.txt` plus (-1.04, -2.14); the auto calibration's eye height 167.5; the
  head's joint block 15..530; the camera's head joint 16.
- **Her voice** (since 2026-12-22 each body keeps its own: section 8.2): the Sounds row defaults to the Hunter's (`yuna`) when the body becomes hers and
  the row is on none (a none chosen later stays); every class stays offered; the page names the
  class, never a gender. **Masako**: creator.txt `masako_probe` logs, once a line, whether
  `<line>~masako` resolves for 17 effort lines (the 9 the Hunter's voice answered, the 8 that
  leaked), then a summary; she is offered only if she answers at least 9. Log only.

### 7.4 Wiring list (who calls what; nothing of it is done on this branch)

| Where (owner) | Call | When |
|---|---|---|
| SamuraiCreator.h `Plan` (head row) | `heroine::HerPlan(l, c)` instead when `heroine::BodyOf(l.body) == Body::Heroine` | every plan |
| SamuraiCreator.h `OptionsOf` users: `PickedOption`, `Describe`, `Page`, `Click`, `MeshesOf`, `OptionIndex`, `LookOf`/`LookJson` (head row) | `heroine::OptionsFor(heroine::BodyOf(l.body), r)`; on her `HerOptionIndex(r, key)`; the page's row title `HerRowTitle(r)` (Beard reads "Brows") | page, click, save |
| SamuraiCreator.h `ParseConfig` (head row) | `c.sets` += `heroine::HerSets(text)` (her `set` keys; his parser refuses them) | creator.txt read |
| The body change (head row, where `l.body` is set) | `l.pick[Sounds] = heroine::SoundsAfterBodyChange(old, new, pick)`; each mesh row re-picked by key: `HerOptionIndex(r, oldKey)` (a mask keeps its key, e.g. `oni_3`) | `body heroine` chosen |
| The save (head row) | keep the row keys as today (`beard` holds her brows' keys `brows_N`); her keys only mean anything with `body heroine` | write/read |
| SamuraiCreatorGame.cpp `PublishHeadKeys` (head row) | on her, loop `heroine::kHeadPieces`: `GroupOf(pawn, def, heroine::GroupHash(p.group))`, part `Face/Hair/Mask/Helmet` -> `headwear::Part::*` (same names) | once per model |
| SamuraiCreatorGame.cpp census (`PublishMissing`, the stage-2 group log) | names by hash: `heroine::GroupOf(hash)` (name, kind), else `kUnnamed` (log the hash) | after spawn, after each gear refresh |
| CameraProbe.cpp, where `g_eyeForward`/`g_eyeUp` are read (camera's owner) | `heroine::EyeOffsetFor(body, {forward, up})` when the posed rig is her 658 joints; the head joint `heroine::HeadJointOf(joints)` (or the role map's `head`) | every frame (constants) |
| EyeAnchor.h head collapse `kHeadFirst..kHeadLast`, NearCull's head (camera's owner) | `heroine::HeadOf(body).blockFirst/.blockLast` (15..530 on her) | the collapse fallback |
| AutoCalibrate.h `kJinEyeUpCm` (camera's owner) | `heroine::EyeUpCmFor(body, kJinEyeUpCm)` | calibration |
| HeroVoiceGame.cpp, the resolver hook `+0xAC8290` (class-sounds agent) | if `heroine::ProbeAsked(creator.txt)` and `i = EffortLineOf(line)` and `probe.Wants(i)`: call the original resolver once more with speaker `heroine::kMasakoHash` into a scratch result, `Log("%s", probe.Note(i, found).c_str())`, and `Log("%s", probe.Summary().c_str())` once `probe.Done()`; the real call unchanged | each hero effort line |
| creator.txt docs (head row) | the words `body heroine`, `masako_probe`, `set <row> <her key> <groups or #hash>` | |

Log lines (when wired): `heroine voice: probe: b_exert_combat_damage~masako: FOUND (a file of
hers) (1 of 17 lines asked; log only, nothing played)` and `heroine voice: probe: masako has 5 of
17 effort line(s) asked (the Hunter's voice answered 9 of 17): fewer than the Hunter's voice: not
offered` (the selftest's examples).

### 7.5 Wired (`feat/heroine-wire`, 2026-12-18; untested in the game)

Everything stays behind creator.txt `body heroine` (not by default): with the hero's model worn
nothing of it runs (his lists, his plan, his eye offset, every joint number his).

| 7.4 item | Done | Where |
|---|---|---|
| Plan, OptionsOf users, row titles | `Look::body` is now the body the look is on; every row reads `heroine::OptionsFor(body, r)` (`OptionsForBody`), `Plan` returns `HerPlan` on her body, titles and log keys `HerRowTitle`/`HerRowKey` (Beard reads "Brows"); `Click` refuses a row her body has none of (Band) | SamuraiCreator.h |
| ParseConfig | each `set` line also read by `HerSets` (the raw line, so `#<hash>` words survive the comment strip); her sets are tagged (`MeshSet::her`): his `MeshesOf` skips them, her `HerMeshesOf` reads only them. A key both lists have (`hunter`, `samurai_ink`, ...) gives a set for each body. `masako_probe` understood | SamuraiCreator.h, HeroineLooks.h |
| The save | `LookJson` writes her keys under the same row keys (`beard` holds `brows_N`); `LookOf` reads `body` first and its keys against that body's lists | SamuraiCreator.h |
| The body change | `heroine::ChangeBody`: each row re-picked by key, Sounds by `SoundsAfterBodyChange`; the head row's two retired rows (`her_hair`, `brow`) carried to her Hair/Brows by their group. The game side moves the current look to the worn model's body (`SyncBodyLocked`: the control thread's tick, the page, a click), only after a model was read this run | HeroineLooks.h, SamuraiCreatorGame.cpp |
| The Head view on her | Hair, Brows, Back (no Band row: her bands are Helmet options); the head row's `her_hair`/`brow` rows are no longer shown (kept for old saves) | SamuraiCreator.h |
| PublishHeadKeys | on her model the 67 `kHeadPieces` by `GroupHash` | SamuraiCreatorGame.cpp |
| The census (stage 2) | on her model `WatchOwnHer` walks the model's own group index every 2 s and logs when the shown set changes: her named groups (with their kind), her unnamed rows by hash, and hashes not in her table at all; `PublishMissing` checks her options against the model (by `WordGroupHash`) | SamuraiCreatorGame.cpp |
| Camera | `EyeOffsetNow()`: `EyeOffsetFor` while her 658-joint rig is the mapped one (`rigmap::ArmedCount`), at all four readers of `eye_offset.txt` (the view, the centring, the saddle lift, the cutscene view); the calibration's eye height by `EyeUpCmFor` (`CalibrationJin`) | CameraProbe.cpp |
| Not done on purpose | `HeadJointOf`, `HeadOf(body).blockFirst/Last` for EyeAnchor/NearCull: the VR body runs on a copy in HIS order (RigMap.h), so his 18 and 17..493 ARE her head and face there; her numbers would be wrong inside the pose hook | |
| Masako probe | in the resolver hook, the line asked first with `masako` into the same `out` (the real call writes it again, as the silence's second ask does), found only if the file's speaker is `masako` (`MasakoFile`); not with the pawn's own voice field set | HeroVoiceGame.cpp |
| Role map gaps | `rigmap::WornJoint` (his number on the mapped rig, `WornOf`): GrassTouchGame.cpp's arm joints, CameraProbe.cpp `ReadHero`'s head fallback. `rigmap::HisNamesFor`: the five readers that learn "Jin's names" from the player's pawn (Ragdoll, HitReact, HitReactBody, Decap, Dismember `SharesJinsRig`) used to fail on her 658 joints (enemy ragdolls, hit reactions and severed heads would stop while she is worn); they now use his names read earlier in the run | RigMap.h, RigMapGame.*, those files |

Checked and not a gap: `BloodGame.cpp` (reads the request's own joint, the game's number),
`GashGame.cpp` (a blade's root), `MoveSolveGame.cpp` (`rbp+0x278` is a stack slot),
`RescueGame.cpp` (a brain's field), `KanashibariGame.cpp` and `DeathProbeGame.cpp` (enemies),
SpiritStart/StoryStamp (`camera::HeroJoints` already says 655 for the mapped rig).

Still open: `RagdollDrive.h BlocksByName` on HER rig (657 `Outside`) matters only if the player's
own body is ever handed to the ragdoll or the hit reactions (not seen); the self-blood seam
(SelfBlood.h) on her meshes; the 8 leaking `~hero` efforts (stage 0, the class-sounds agent).

### 7.6 One look that showed nothing: the Ronin (`fix/heroine-look`, 2026-12-18)

The owner (bout 407): "one armor look for the women doesnt work." Read from the install
(`heroine_data_selftest --install`, the meshes skinned at rest, cm up her body):

| Look (her row) | Reaches | Verdict |
|---|---|---|
| Hunter, Hunter moss, Hunter raid | 1..158, 1..158, 1..162 | dressed |
| Samurai, Samurai Ash / Blood / Ink | 1..160, 1..160, 1..170, 1..165 | dressed; the three themes sit 10-18 cm off the costume (add-ons on the chest, shoulders and back) |
| Guardian | 1..162 | dressed |
| **Ronin** (`heroine_ronin_armor_rank_2` + the plain arms) | **150..187** | **a hat (58 cm wide) and a hood only**: she has no torso or leg group, so the look showed her head, hat, arms and hands and nothing else |

Fix: the piece is a head piece (`Kind::Head`), the Helmet row's **Ronin hat 2** (his key
`ronin_hat_2`, kept across a body change) and in her view's head hide (`kHeadPieces`, 68); the
Ronin look is gone from her row (a save's `look ronin` on her reads as the game's own), and the
Kannagi class dresses her as the Guardian (`Classes.h lookHer`). The selftest now checks that every
look shows a whole outfit (`kWholeOutfits`), and with `--install` measures every look (feet under
15 cm, shoulders over 140) and every helmet (nothing under 120 cm; the Ronin hat 150..187, the
others 130..206).

The pieces line's "1 NOT" on every Samurai look (`masako_l_shoulder_armor shown, 0 part(s)`) was not
a missing piece: the shoulder pieces are listed twice in her index, a full row and an empty one,
and the binary search (ours and the game's FindGroup `+0x58D4E0`, the same search) lands on the
left piece's empty row. The left piece is part 736 of the costume's 736..820 (the right 737, 1294
triangles each), so AddGroup on the costume shows it. The line now reads the twin with the parts
("(its twin row)").

## 8. Choosing her: one choice, one change (`feat/woman-flow`, 2026-12-22; untested in the headset)

v0.4.0's README: "The woman samurai works, but choosing her will be more streamlined next week."

### 8.1 What choosing her took before [live: the logs of 2026-12-18]

**A. A start with the Woman saved** (bouts 398, 403, 405, 406, 407, 409: every start):

| # | Step | Log | Verdict |
|---|---|---|---|
| 1 | The first hero of the start is the Man | 403 17:54:59.476 `BODY REFUSED: the heroine's model NOT given (the hero's own rig not seen yet in this run ...)`; before it `rigmap: ... does not read as his rig (... -1 joints)` | **extra**: her rig is mapped by his joint names, never read early |
| 2 | Her look is moved onto his lists, and saved | 408 19:10:15.521 `BODY CHANGE (the model worn): ... hair game, beard game ... (was hair hair_7, brows brows_6 ...)` | **her hair and brows lost at every start** |
| 3 | The bridge asks the game's autosave after 2 s | 403 17:55:08.285 `SWAP to the Woman: calm 2.0 s; the game's autosave asked` | a second dark load |
| 4 | The Samurai page opens over it (the spirit start's page, or the player's); the menu's pause keeps the game from saving | 403 17:55:14.290, 406 18:26:15.021, 407 18:31:02.556, 409 19:17:10.209 `REFUSED: the game did not write auto.sav in 6 s` | **silently ignored**: the row says Woman, the Man is worn, nothing tries again |
| 5 | The row clicked twice (Man, Woman), the menu closed by hand | 403 17:55:16.084 and .761, then `SWAPPED` at 17:55:25.401; 407 and 409 the same | **extra**; in 406 it was not done: the Man all session, with her voice |

**B. An existing save, from the Samurai page:** Samurai, then Head (**a page deeper**), then Body; the
voice changes at the click, on the Man (**half applied**); close the menu by hand; 2 s, the dark load
(about 3 s: 403, 407, 409); open the menu again for her hair and look (**a second trip**). Her first
look keeps only the keys both bodies have, and **his own look is lost** (403 17:55:25.773: `was hair
kitsune, beard hidden, look assassin_fire`).

**C. A new save through the spirit start:** the page's Woman closed nothing, Rise closed the menu and
the wake smoke played, then the screen went dark for the swap [code read: no log has a real spirit
start with this page; `test` opened it in all of the above].

**D. Back to the Man:** as B; hair, beard and armour gone, and her voice stayed on him unless it was
the same run.

**E. A class picked on her** gave her a man's voice (407 18:33:18.604 `CLASS: Yaiba (the look Samurai
Blood, the voice Samurai; ...) ... (body heroine)`).

Death, a loaded save and fast travel already gave the body chosen (the model pick `+0x79C140`; 407
18:35:40, 409 19:19:23).

### 8.2 Now

**One click on Body** (Man / Woman), first on the Samurai page's first view (and still on the Head
view). The page stays 1.2 s (time to click back), closes, the screen goes dark for the game's own
respawn, and **the page opens again on the new body**. The engine gives a model only to a new hero
(research 13.1), so the dark load itself cannot be avoided.

| State (`BodyBridge.h`) | The page says (first line) |
|---|---|
| asked | "Woman: a moment of dark, then back here."; or what is in the way: "once the fight is over.", "once you are off the horse.", "once you are back on your feet.", "when this menu closes.", "the game is still loading that body." |
| loading | "Woman: changing now." |
| applied | nothing |
| held | "Woman: can't save here. At the next load."; "the game said no. Click again."; "that did not work. Click again."; "not in this version of the game." |

- **Interrupted is not refused:** a menu, a death, a cutscene or another load between the click and
  the load puts the change back to waiting; it goes on by itself. A save the game does not write is
  asked twice, then held; a load or a death gives the body anyway. A model pick that says no is held
  at once (each try is a dark screen).
- **Body, look, voice, hands and class outfit change together, when the body does.** Nothing changes at the
  click. (The hands and arms are part of each look's groups, and the VR body's joints follow the rig.)
- **Each body keeps its own look and voice** (`"other"` in tsushimavr_look.json, per save slot;
  `HeroineLooks.h MoveToBody`). The first time a body is worn its look comes from the other's by key;
  hers starts with the Hunter's voice. An option that body does not have is the game's own.
- **A class on her** sets her set and the Hunter's voice; the Sounds row still offers all four.
- **The first hero of a start can be hers:** the mod keeps his rig's name hashes in
  `tsushimavr_rig.txt` (made on the player's machine, with the exe's stamp; not shipped, not needed).
  A start that ended before a hero was in the world is not repeated: the next one goes the old way.
- **The spirit start's page** stays open over the change: the wake smoke waits, Rise after it.
- A death right after the click keeps the choice (it is written into auto.sav's record at the click).
- A save loaded by the player meanwhile is never moved to the old spot.

### 8.3 What to look for in the log

```
creator: row "body:next": Body: Woman (worn now: Man)
creator: body bridge: ASKED: the Woman chosen, the Man worn: ...
creator: body bridge: the Samurai page closes for the swap, and opens again after it
creator: body bridge: SWAP to the Woman (try 1): calm 0.6 s; the game's autosave asked (...)
creator: body bridge: LOADING: the look is kept with auto.sav: ...
creator: body bridge: APPLIED: the Woman worn after 3.0 s (...)
creator: BODY CHANGE (...): the Woman worn, its own look brought back: ...; the voice Hunter (`yuna`); kept for the other body: ...
creator: body bridge: the Samurai page opens again
rigmap: his rig's names kept in tsushimavr_rig.txt: the next start's first hero can be the Woman
rigmap: his rig's 655 names read from tsushimavr_rig.txt (...)      <- the next start, then BODY: ... given instead
```

`INTERRUPTED`, `NOT YET` and `HELD` name what stopped it.

### 8.4 Not known until the headset

- Whether the game allows its autosave on the spirit start's shore, and what the shore looks like
  after that load.
- Whether her model is registered at the very first pick of a start (else `BODY REFUSED: ... not loaded`
  and the bridge swaps as before), and whether anything else wants the Man first.
- Whether 0.6 s after the menu closes is enough for the game to write (the logs wrote 27 to 59 ms
  after an ask at 2 s); a miss is asked again.

## Addresses and offsets (build v1053.9.1110.1020)

| What | Where |
|---|---|
| The hero's model pick; package registered | `+0x79C140`; `+0x79C280` |
| Class voices (shimura, yuna, ishikawa, ryuzo) | `+0x1208500` (4 names, then other data) |
| Line resolver; the pawn's voice override | `+0xAC8290`; `[pawn+0x3EA0]` at `+0xAC8430` |
| Voice fallback table (speakers, then lines) | `core_common.xpps` file `+0x64DCF00`..`+0x64DD3D0` |
| Her group index (190 rows); his (958) | `heroine.xpps +0x146470`; `hero.xpps +0x13AD0` |
| Her group records (64 bytes each, 7.2) | `heroine.xpps +0x1434F0`..`+0x146470` (file): the index's offsets `0x143060`.. plus the data section's start `+0x490` |
| Her skeleton descriptor; his | `heroine.xpps +0x143130`; `hero.xpps +0x2A50` |
