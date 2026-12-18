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
  1 face, 6 brows. 104 of her groups have no known name (her body and class pieces, very likely).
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
| Weapons and sockets (ScabbardDef.h 592/594, `c_prop_1` 637, `c_prop_2` 639, sockets 641..654) | 606/608, 639, 641, sockets 643..656 (+2) | roles (in `kRoles`) |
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
tried off each name), 1 more from the gear catalogue (`reiko_quiver`), 104 unnamed:

| Row | On her model (group names) | Note |
|---|---|---|
| Face | `jpf_01_head` | one face |
| Brows | `jpf_eyebrow_chenlynn`, `_chungcharlet`, `_kawamurachihiro`, `_linchristine`, `_misawayoko`, `_takahashialpha` | named after face-scan actors (real people): player text must say "Brows 1..6" |
| Hair | `jpf_01_hair`, `jpf_01_hair_02.._05`, `jpf_02_hair`, `jpf_hair_tomoe`, `jpf_ikeda_hair`, `jpf_hunter_hair`, `samurai_guardian_kaede_hair` (+ `samurai_guardian_kaede_hairband`), `heroine_archer_hat_hair` (under a hat) | 10 hairs |
| Look: Hunter | `reiko_hunter_overgrowth` (+ `_headband`), `reiko_raid`, `reiko_hunter_aloy_costume_lower_body` + `reiko_hunter_aloy_extra`, `reiko_quiver` | the Aloy pieces are another franchise's crossover costume: leave them out of the creator and the clips [recommendation] |
| Look: Samurai | `heroine_legends_ash`, `_blood`, `_ink` | on him the same pieces are add-ons over the Samurai rank 3 set; her base is very likely among the unnamed groups [guess] |
| Look: Ronin | `heroine_ronin_armor_rank_2` | |
| Look: guardian | `samurai_guardian_costume` | |
| Body pieces | `reiko_body_upper_arms`, `jpf_body_arms_l/_r`, `masako_body_arms_elbow`, `masako_body_hands_gloved`, `ped_female_body_arms_r`, `ped_female_body_hands_l/_r`, `reiko_weapons_legends` | borrowed arms and hands; her torso and legs are unnamed [guess] |
| Helmet, hat, headband | `heroine_sakai_rank1_helmet` (+ `_dynamics`), `heroine_shimura_rank3_helmet` (+ `_dynamics`), `heroine_samurai_helmet_rank_5_legends`, `heroine_archer_hat_rank2_3`, `_rank3` (+ straps), `heroine_ghost_headband` (+ `_dynamics`), `jpf_hunter_headband_01..04`, `jpf_hunter_blindfold`, `jpf_hunter_aloy_blindfold` (+ `_ear`) | label the Sakai helmet "Clan" as on him |
| Mask | his 19 group names (`hero_mask_half_*`, `hero_mask_tengu_crow`, `hero_digital_deluxe_mask`, `hero_ghost_armor_rank3_mask`, `hero_kamakura_armor_mask`, `hero_sakai_armor_rank3_mask`, `hero_samurai_elite_mask`), `oni_mask_01..05`, and her own `heroine_sakai_armor_rank3_mask`, `heroine_samurai_elite_mask` | **the creator's Mask row works on her as is** for 24 of its options |

- **Shared with his model: 24 groups, all masks.** Hair, Beard, Look and Helmet rows name his
  groups: none is on her. The creator must swap those rows' option lists when the body is hers.
- **No female version** of any story armour (Ghost, Clan, Samurai 1-3, traveller, Kamakura,
  Sarugami, Mongol, Adachi, Ishikawa, Ryuzo, the kimono, ...), any of his 20 hairs, the beard, his
  56 helmets and hats, the Assassin (ghost raid) set, the Hunter seeker and the Ronin rank 3.
- **What the game shows on her with story armour on** is not known: the gear refresh asks for his
  groups, which she does not have [guess: nothing is added, her default pieces stay]. The swap's
  first run must log her shown groups by hash (the 104 unnamed among them).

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
| What she wears with story gear on; her 104 unnamed groups | stage 2's group log after spawn and refresh |
| Does story code expect his model anywhere (the injured upper body, scripted scenes) | stage 2 flat run, then stage 6 |
| Why `~hero` files still play | stage 0 (read the resolver's fallback, `+0xAC8290`) |
| Masako's combat efforts | stage 5's resolver probe |
| Her mesh's height and where her arm/hand mesh seam is | stage 3 preview; the blood agent for the seam |
| Riding on her | stage 6 |

No probe was built on this branch: the rig, the proportions, the blocks and the groups are
settled from the packages (`tools/heroine_rig_report.py`), and her residency in story is already
logged every session. The remaining unknowns all need the swap (stage 2) or the voice hook (stage
0 and 5), which belong to other agents' files today.

## Addresses and offsets (build v1053.9.1110.1020)

| What | Where |
|---|---|
| The hero's model pick; package registered | `+0x79C140`; `+0x79C280` |
| Class voices (shimura, yuna, ishikawa, ryuzo) | `+0x1208500` (4 names, then other data) |
| Line resolver; the pawn's voice override | `+0xAC8290`; `[pawn+0x3EA0]` at `+0xAC8430` |
| Voice fallback table (speakers, then lines) | `core_common.xpps` file `+0x64DCF00`..`+0x64DD3D0` |
| Her group index (190 rows); his (958) | `heroine.xpps +0x146470`; `hero.xpps +0x13AD0` |
| Her skeleton descriptor; his | `heroine.xpps +0x143130`; `hero.xpps +0x2A50` |
