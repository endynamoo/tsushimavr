# Claws and gauntlets with retractable blades: research (2026-12-14)

**The ask.** The beta gate "new weapons" lists "hand-to-hand weapons such as iron claws and
gauntlets with retractable blades". The owner moved it to research ("that item... we need to
research that"). README roadmap: "Hand-to-hand: the launching kick after a perfect forearm parry,
the charged punch, and claws and gauntlets in the weapon system." This is research only: no
feature code. Branch `research/claws-gauntlets`.

Sources are marked [static] (names read from a read-only copy of the exe, build v1053.9.1110.1020),
[data] (names of the unpacked game files in `C:\Apps\_tools\got_meshes`, listed only, nothing
copied), [code] (this repo), [public] (cited).

## Short answer

- **The game has no claw, gauntlet, tekko, hidden-blade or fist weapon**, as a mesh, a weapon
  type, a gear slot or an exe name. Its only "hidden blade" is a Legends kunai technique.
- **Everything else is already here.** `HandWeapon.h` has the hand-weapon class with data-only
  stubs (`IronClawsDef`, `GauntletDef`) and the retractable blade's state (`BladeState`), all
  run through `hand_weapon_selftest`. The forearm kunai is already drawn on the forearm, lit by
  the scene, with occluders (`GadgetMesh`, `TorsoGadgets.h`). The fists' hits, guards, stagger,
  wear and buzz already go through the hand-weapon def.
- **Recommended first version: "the wrist blade".** A gauntlet with one kunai-shaped blade under
  each wrist. A wrist flick with a closed fist shoots it out past the knuckles, and a second
  flick or an open hand pulls it back. It cuts and stabs through the blade's existing paths
  (gash, dismemberment) and guards like a bracer. Iron claws (three short blades on the
  knuckles) follow as a second def with the same code. About **16 h** for the wrist blade, and
  **+4 h** for the claws.
- **Before Friday:** it does not fit safely under this week's feature freeze. A slim slice
  (equip by switch, flick, blade drawn, edged hits; about 10 h) fits only if the owner opens a
  slot by Tuesday night, so it can be tested on Thursday. Otherwise it is the first item after
  the beta.

## 1. What the game has

### 1.1 Weapon types (the 80, `WeaponTypes.h`) [static, code]

There is no hand, claw or fist weapon among the 80. The short blades are `Tanto` (6),
`GrenadierDagger` (46), `ThrowingDaggerMongol` (52; ammo, no model in the hand) and the
`TantoSaya` (42). The only "hand" entries are the flags `RightHand` (77) and `LeftHand` (78), the
hands as storage, not weapons. `StealthKill` (5) is an action.

### 1.2 Exe strings [static]

A search of every ASCII and UTF-16 string for claw, gauntlet, tekko, knuckle, bracer, vambrace,
hidden blade, wrist blade, fist, katar, shuko, neko-te, kakute, forearm, unarmed, hand-to-hand
and punch finds only the following:

| Found | What it is |
|---|---|
| `EmoteRallyFist` | an emote |
| `SET_UNARMED_GAIT_SET` | a script native: the walk set for an unarmed Jin in scripted scenes |
| `RETRACT_*` (`RETRACT_DISPLAYED_GEAR`, `RETRACT_HORIZONTAL_PULL`, `IS_RETRACTED`, ...) | the grapple rope, the scripts and the gear display; nothing to do with blades |
| `AllInTheWrist`, `MongolArmorGloves` (next to `MongolArmorBoots`, `MongolArmorHelmet`) | they sit among the trophy names (`BoundInBlood`, `CursedNoMore`, `ToHaveAndToHold`): a trophy and armour pieces, not weapons |
| `AssassinTanto` (GEARK 306), `WeaponAssassin` (a GEARSLOTK) | the Legends Assassin's weapon slot holds **the tanto** |
| `Kunai*`, `Tanto*` (`TantoStab`, `TantoSlash`, `TantoStabClean`, `TantoWithdraw`, `KunaiDamage`, ...) | the tanto's assassination moves, the kunai's stats |

### 1.3 Legends classes [static, code]

`docs/LEGENDS-GEAR.md` and `docs/ARMOUR.md` list the kit. The four classes (Samurai/`Warrior`,
Hunter, Ronin/`Strategist`, Assassin) have the gear slots `GEARSLOTK`: ArmorHead, masks,
ArmorChest, ArmorAcc1..6, **WeaponAssassin**, WeaponSword, WeaponBow, Grapple, Ultimate, Quiver,
ToolBag, Saya, SayaTanto, QuickFire, Banner, Saddle, Saddlebag, RoleAbility and MissionAbility.
**There is no hand or arm slot.** The Assassin's weapon is `AssassinTanto`. Its skins
(`Assassin01..24`, `LEGSKINK`) go in the skin slots Helmet, Mask, Body, Saya, Emote and
SwordSwingFx, again with no hands. "Hidden Blade" in Legends is a technique that gives one more
kunai (2 to 3) [public: gamingbolt.com ghost weapons guide, as cited in LEGENDS-GEAR.md], not a
blade on the arm.

### 1.4 Meshes (names only) [data]

From the 2,372 unpacked `.xmesh` names:

| Mesh | Use for us |
|---|---|
| `hero_ghost_throwing_dagger` | the bound kunai pair on the Ghost armour. **Already in `assets/gadget_models.bin`** (`tools/gadget_models.py`), drawn as `kKunai`/`kKunaiWorn`, with our own procedural kunai as a fallback |
| `loot_throwing_daggers_geom`, `mongol_dagger_grenader_01/02_geom` | rigid daggers (loot, the grenadier's): other blade shapes for the same pipeline |
| `tanto_kaede_geom`, `tanto_ryuzo_geom` | rigid tanto blades (NPCs'): a longer gauntlet blade |
| `hero_ishikawa_costume_gauntlet` | an armour part on Jin's skeleton (in `hero.xpps`), presumably the archer's arm guard; skinned |
| `hero_mongol_armor_armguard` | the same: an arm guard piece of an armour, skinned |
| `mongols_heavy_tribe_03/04_glove(armor)_*`, `mongols_heavy_tribe_05/06_costume_armguard_*`, `mongol_glove_set_a_zc` | enemy glove and arm-guard pieces, skinned to the Mongol skeleton |
| `hero_body_hands`, `hero_samurai_armor_rank_2_3_wrist_ropes` | Jin's hands and wrist ropes |

None of these is a claw or a bladed gauntlet. The bear's claws are part of its skin
(`bear_aml_bear`).

### 1.5 Animations

None are needed. In VR the player's hands drive Jin's arms. Jin's punches and the parry kick are
already the mod's own (no game move: `ParryKick.h`, `PunchDash.h`, `Raiken.h`). The game has no
claw moves to borrow, and the exe's unarmed name (`SET_UNARMED_GAIT_SET`) is a walk set only.

## 2. With no mesh: options from the game's own assets

The rules: no outside assets, and features must work without game-derived files
(`no-unshippable-dependencies`). So every shape needs a procedural fallback, as the kunai has.

| Option | How | Looks | Cost | Notes |
|---|---|---|---|---|
| **A. The kunai as the wrist blade** | `GadgetMesh` draws `kKunai` (the game's kunai from `gadget_models.bin`, else ours) under the wrist, along the forearm; it slides out past the knuckles by the blade's share (`BladeState`) | good: game texture, scene-lit, occluded | low: the forearm kunai already does this (`TorsoGadgets.h` `Anchor::Wrist`, bouts 107 to 118 placed it) | **recommended v1**. Scale about 1.4x long for a 30 cm reach |
| **B. Three kunai as iron claws** | three `kKunai` at 0.6x, fanned 2.5 cm apart over the knuckles, points along the fingers | fair: reads as claws (cf. the historical shuko and tekagi [public: en.wikipedia.org/wiki/Shuko]) | low after A | v1.1 |
| **C. A tanto blade from `tanto_kaede_geom`** | add it to `tools/gadget_models.py` as a new shape | better for a long blade | +2 h (Blender export, a fallback shape) | after v1 |
| **D. Jin's real tanto on the forearm** | pose the game's tanto object (type 6) on the forearm, as its sheath is posed on joint 594 today (`TANTO.md`) | best: the game's light, shadows and depth | medium to high: it takes the tanto from its own system (hold, sheath, Kage-Kubi, force pull) | not v1; one blade only |
| **E. An arm guard mesh (`hero_mongol_armor_armguard`, `hero_ishikawa_costume_gauntlet`)** | export through the same pipeline, drawn rigid on the forearm | the "gauntlet" body | medium: skinned parts in bind pose, sized to the bracer | optional. Jin's own armour already has bracers (6.5 cm from the forearm's line, `SWORD-BODY.md`), so the gauntlet can just be his bracer plus the blade |
| F. Procedural only | our own blade shapes in `GadgetMeshData.h` | plain | lowest | the fallback for A to C, always shipped |

An armour part cannot be loaded on Jin by the game itself (it is skinned into its armour and
loaded with it, `GADGET-RENDER-PLAN.md` 1.3). Options A, B, C and E therefore draw it with our
renderer, as the kunai and the gourd are drawn.

## 3. How it plugs into our systems

### 3.1 The weapon system (`HandWeapon.h`, `Weapon.h` WeaponDef/ClassSpec) [code]

- Already there: `HandWeaponDef` (strike surfaces with `edged` and `blade`, block surfaces,
  `RetractBlade`, `SpeedBand`, `StaggerRule`, `wear`, `feel`, `equippable`), `BladeState`
  (`Extend`, `Retract`, `Toggle`, `Update`, `SurfaceNow`), and the stubs `IronClawsDef` (claws at
  0.8 of the katana's hit, to 22 cm, edged; knuckles 0.5) and `GauntletDef` (armoured knuckles
  0.6; a wrist blade 2 to 32 cm at 1.0, out in 0.12 s, in in 0.18 s; a plate guarding 40 cm,
  parries at 280/560 cm/s).
- Missing: **which def each hand wears.** Today the bare hands are hard-wired at four places:
  `RealHit.cpp` `PunchMeet` (l. 8116) and l. 8463, `CameraProbe.cpp` l. 11104 (the knuckles'
  capsules), and the parry kick's `KickAmount` caller. One accessor,
  `handweapon::Worn(side, config)`, returns `BareHands(config)` or the equipped def, and all four
  call it. Nothing changes for bare hands, and the selftest's frozen copies prove it.
- A worn weapon has no `ClassSpec` row (it is not taken from an enemy), no grips and no throw.
  `WornDef` already sets that.

### 3.2 The collision layer (`CollisionLayer.h`, `ColliderOf`) [code]

The audit's row "Bare hands / gauntlets (future)" has the world (HandTouch), hits (knuckles) and
guards (arm guards); body, pair, lying and force pull are n/a.

- A claw or a wrist blade is a few short blades on the fist. Give `CollisionSpec` a
  `Build::Worn`, and add `ColliderOf(const HandWeaponDef&, const BladeState&, side)`, which makes
  one `Collider` per **live** strike surface (`SurfaceNow`: the length as far as it is out),
  material Steel, layers `kWorld | kHits | kGuard`. These are the same views as a blade, with the
  segment in the hand's frame instead of a hilt's.
- **World:** while a blade is out, its tip joins the hand's stop (`HandTouch.h` has five
  spheres; the blade adds the `BladeTouch` points of the segment). The blade stops at walls
  before the fist does, so it cannot be pushed into a rock.
- **Own body:** not needed in v1. The blade lies along the forearm when in and along the fingers
  when out, so it only meets Jin's body as the hand does. The renderer's occluders hide what
  sinks into the bracer.
- **Guard / clash:** an out blade is a steel guard segment (`BlockHit.cpp MeetArms` gets a
  surface of material Steel). An enemy blade it meets sparks and clangs as a blade parry, while
  the bracer stays a blunt arm guard. This is the claws' "catch the blade" moment.
- **Pair, lying, force pull:** n/a (worn, never held, dropped or thrown).

### 3.3 Hand-to-hand (punch, Raiken, the punch dash, the forearm guards) [code]

- **Punch hits:** `PunchMeet` takes the surface that met (the knuckles, a claw or the blade)
  instead of `strikes[0]`. The knuckles keep the blunt path (`BluntTarget`, stagger, knock-down,
  launch). An **edged** surface makes a blade `Hit` with a hilt and tip (the segment in the world)
  and goes through `ToDismember`/`BlowToDismember`, so gashes and dismemberment come for free.
- **Raiken** (the hands' Mushin) and the **punch dash:** they already call `PunchMeet`, so they
  cut while the blades are out. Rule for v1: Raiken's flurry keeps its no-one-hit-kill design.
  The blade's share scales the damage, and dismemberment only happens on a kill.
- **Charged punch / launch:** knuckles only (an edged hit does not launch). If the blade is out
  at MAX, the charge is spent as a **charged stab** (x2 damage, a deep gash, no launch). Not
  needed in v1.
- **Parry kick:** unchanged (the kick is a leg). `KickAmount` reads the worn def's hardest strike.
- **Forearm guards:** the gauntlet's plate replaces the arm guard (`blocks[0]`: 40 cm, easier
  parries).
- **Fist seal, one-hand seal, Ibuki, Raiken stance:** fists at the chest or ribs. The blades stay
  as they are (no extend) while the thumb is on the rest, so the signs are not changed.

### 3.4 Gear and inventory (`Gear.h`) [code]

- Add `Kind::HandWeapon` (the item: `IronClaws` or `WristBlades`, a rarity, one perk) and
  `Slot::Hands` (both hands as one pair). Equipping gives back the old pair, as the katana slot
  does, and it saves in `tsushimavr_gear.json` (versioned, so the bump is one field).
- Where the player gets one in v1: the war table / hub chest, or `hand_weapons.txt` naming the
  pair. Drops from enemies come later (a Mongol heavy's gloves, for the story's sake).
- Perks from the game's stat names that fit: `MeleeDamageScale`, `DoubleDamageChance`.

### 3.5 Damage, bleeding, dismemberment [code]

- **Cuts vs blunt:** `StrikeSurface::edged` already says it. Blunt is the knuckles and the plate:
  the punch path, no blood. Edged is a claw or the blade: a blade `Hit`, with `gash::NoteHit`
  streaks along the swing and one deep spot for a stab.
- **Blood profile:** add `BladeId::Worn` (`WeaponBlood.h`, `DismemberGame.h` Blow::bladeId)
  with the tanto's profile at about 0.5, so its blood goes on the blades' drawn mesh (or nowhere
  in v1). Today `BladeId` is katana, tanto or foreign.
- **Dismemberment:** claws are short (12 cm past the knuckles). Allow limbs on a kill, never the
  head (no decapitation by claws). The wrist blade (30 cm) is tanto-like: it follows the tanto's
  rules. Both are `dismember::Config` rows and selftest cases.
- **Stagger:** an edged strike staggers as a punch does (`StrikeStaggers`), with a lower `wear`
  for claws (0.10: they cut more than they batter).

## 4. Gestures

| Gesture | Detect | Conflicts | Verdict |
|---|---|---|---|
| **Wrist flick** (a closed fist snaps back, the hidden-blade motion) | the controller's angular speed about its own lateral axis over `flick_speed` (about 600 deg/s) and an arc over 40 deg, with the fist closed (grip + trigger) and the hand near still in translation. `BladeCleaning.h` FlickDetector is the model (its chiburi needs a held weapon; here the hands are empty, so they never both fire) | a punch is translation, not rotation. A hook punch rolls the wrist a little: `flick_still` (the hand under 250 cm/s) separates them | **v1: extend.** A second flick retracts |
| Open hand | grip and trigger let go for 0.4 s | none: an open hand cannot cut | **v1: retract** (also on grabbing anything, the reins, a ladder, the katana into that hand, a cutscene) |
| Fist = out | blades out whenever the fist is closed | the jutsu signs, Ibuki and Raiken are fists. Climbing grips | rejected as the default; a `gesture fist` option |
| Thumb press (stick click) | the right stick click is crouch / Kage-Kubi, the left one is run (`CONTROLS.md`) | taken | rejected |
| Thumb rest | the seals, Ibuki, Raiken and the standoff use it | taken | rejected |

- **Cuts vs stabs:** the swing's way against the blade's axis. A jab along the fingers (within
  about 30 deg of the blade's line, `jab` true, as the punch already measures it) is a **stab**:
  the surface's `jab` bonus (claws 1.4, blade 1.5), `thrust` true, and one deep gash spot. A
  sweep across it is a **cut**: the slash path and a streak. A backhand with the claws out still
  cuts (claws are edged on their backs in this design; the plate guards).
- **Feel:** a sharp double tick in the hand when the blade locks out, and a softer one when it
  goes in (the `xr::` pulses). A steel "shink" would need a game sound: the kunai draw is a
  candidate (`GAME-SOUND.md`), but not in v1.
- **Log:** `handweapon: right WRIST BLADE OUT (a flick 720 deg/s over 55 deg)`, `... IN (the
  hand opened)`, `... no flick: the hand moved 410 cm/s (a punch)`, every 10 s while worn
  `handweapon: wearing the wrist blades; left in, right out; 3 cuts, 1 stab`.

## 5. Feasibility

| Piece | Feasible | Built already | Hours | Risk |
|---|---|---|---|---|
| Hand-weapon class, stubs, blade state | yes | **yes** (`HandWeapon.h`, selftest) | 0 | none |
| Worn def per hand (4 call sites) | yes | no | 2 | low: frozen-copy selftest |
| Wrist-flick detector + blade state per hand | yes | detector pattern in `BladeCleaning.h` | 2.5 | false flicks on hook punches: tune `flick_still` |
| Drawing the blade (option A) | yes | the forearm kunai (`GadgetMesh`, occluders, scene light) | 2.5 | the place under the wrist: one bout of "record the spot" |
| Edged hits: gash, dismemberment, stabs | yes | the blade paths (`BlowToDismember`, `gash`) | 3 | a Hit without a weapon object: Blow::weapon 0 is already allowed |
| Collision: world stop, steel guard | yes | `HandTouch`, `MeetArms`, `ColliderOf` | 2.5 | low |
| Gear kind and slot, save | yes | `Gear.h` slots, the save | 1.5 | the save's version bump |
| Switch, shipped defaults, launcher, uninstaller, docs, UML | yes | patterns | 1 | none |
| Headset test and tuning | yes | - | 1.5 | - |
| **Wrist blade v1 total** | | | **~16.5** | |
| Iron claws (option B: three kunai, three surfaces, no decap) | yes | the def | +4 | readability of three kunai as claws |
| Tanto-shaped blade (option C) | yes | the pipeline | +2 | the fallback shape |
| Arm-guard mesh (option E) | probably | the pipeline | +3 | skinned bind pose, fit to the bracer |
| Jin's real tanto as the blade (option D) | risky | the tanto's posing | +8 | fights the tanto's own systems |
| Game-made claws or bladed gauntlet | **no** | - | - | no such asset exists |

## 6. Recommended first version: "the wrist blades"

A pair of gauntlets (Jin's own bracers), each with one blade (option A, the kunai, about 1.4x
long) hidden along the underside of the forearm.

1. **T1, worn def per hand** (2 h): `handweapon::Worn(side, config)`. `PunchMeet`, l. 8463,
   `CameraProbe.cpp` l. 11104 and the parry kick read it. The switch is `hand_weapons.txt`
   (`wear wrist_blades|iron_claws|none`, `gesture flick|fist`, `flick_speed`, `flick_arc`,
   `flick_still`, `open_ms`). Add it to the selftest.
2. **T2, the gesture** (2.5 h): `WristFlick.h` (pure), per hand `BladeState`, the retract rules
   (open hand, a grab, a held weapon, riding, menus, cutscenes), the log lines and the
   selftest.
3. **T3, the look** (2.5 h): `GadgetMesh` draws `kKunai` at the wrist anchor. In: along the
   forearm (`TorsoGadgets.h` kunai spot, mirrored per hand). Out: slid by `SurfaceNow`'s share
   so the point is 32 cm from the wrist past the knuckles. Occluder at the bracer.
4. **T4, edged hits** (3 h): `PunchMeet` takes the meeting surface. An edged surface builds a
   blade `Hit` (hilt/tip from the segment) into `BlowToDismember` with `BladeId::Worn`. Stab or
   cut by `jab`. No decapitation for claws. Selftest the surface choice and the rules.
5. **T5, collision** (2.5 h): `Build::Worn` and `ColliderOf(HandWeaponDef, BladeState)`, with
   the out blade's tip in the hand's world stop and a steel guard surface in `MeetArms`. Cases in
   `collision_layer_selftest`.
6. **T6, gear** (1.5 h): `Kind::HandWeapon`, `Slot::Hands`, the save version, and one in the
   war-table chest.
7. **T7, release chores** (1 h): `ShippedDefaults.h`, the launcher row, the uninstaller,
   `MOD-SETTINGS.md`, `CONTROLS.md` (a "Wrist blade" row: flick out, open hand in), README,
   `ARCHITECTURE-UML.md`.
8. **T8, the headset** (1.5 h): see below.

Then **v1.1, the iron claws** (+4 h): `IronClawsDef` with three `kKunai` at 0.6x on the knuckles,
always out (no flick), each a strike surface, limbs only.

**The headset test for v1** (`hand_weapons.txt` with `wear wrist_blades`; katana sheathed,
hands empty):

1. Close the right fist and flick the wrist back: `handweapon: right WRIST BLADE OUT`. The blade
   slides out past the knuckles with a double tick. Open the hand: `... IN (the hand opened)`.
2. Throw hook punches without flicking: `no flick: the hand moved ... (a punch)`, and the
   blade stays in.
3. Blade out, slash a bandit: `punch: ... the wrist blade ... a CUT`, with blood streaks. Stab
   him (a straight jab): `... a STAB`, one deep spot. Kill with a cut: a limb may come off
   (`dismember:` lines).
4. Blade out, push the fist at a wall: the tip stops at it. Block a sword with the out blade:
   sparks and the steel clang (`armguard: ... steel`).
5. Make the one-hand seal and Raiken's stance: no blade comes out.

## 7. Before Friday?

The beta week is under a feature freeze (`beta-week-plan`), and README line 56 lists claws and
gauntlets under "if there's room" as research. Full v1 is about 16.5 h plus a test bout.

- **Fits only as a slice, and only if the owner opens a slot by Tuesday night:** T1, T2, T3, T4
  and T7 (about 11 h, two agents in parallel: T1+T4 and T2+T3). The gear slot (T6) and the
  collision (T5) wait, so the blade passes through walls and does not clash, and it comes from
  the switch file. That keeps the beta gate line honest ("gauntlets with retractable blades")
  but is rough.
- **Recommended:** keep the README line as "being researched" for Friday, and build v1 whole as
  the first item after the beta. The class, the stubs and the selftests are already in place.

## Sources

- [static] `GhostOfTsushima.exe` v1053.9.1110.1020, a read-only copy: string search (names only).
- [data] `C:\Apps\_tools\got_meshes\meshes` file names (2,372 `.xmesh`); nothing copied.
- [code] `src/game/HandWeapon.h`, `Unarmed.h`, `RealHit.cpp` (`PunchMeet`, `BlowToDismember`),
  `CameraProbe.cpp` (the knuckles' capsules), `CollisionLayer.h`, `CollisionSpec.h`, `Gear.h`,
  `WeaponTypes.h`, `WeaponBlood.h`, `DismemberGame.h`, `Gash.h`, `BladeCleaning.h`,
  `TorsoGadgets.h`, `render/GadgetMeshData.h`, `tools/gadget_models.py`; docs
  `WEAPON-SYSTEM.md`, `COLLISION-LAYER-AUDIT.md`, `GADGET-RENDER-PLAN.md`, `LEGENDS-GEAR.md`,
  `ARMOUR.md`, `TANTO.md`, `CONTROLS.md`.
- [public] Shuko / tekagi (hand claws): https://en.wikipedia.org/wiki/Shuko. Tekkō:
  https://en.wikipedia.org/wiki/Tekk%C5%8D. Legends "Hidden Blade" technique: gamingbolt.com
  ghost weapons guide (as cited in `LEGENDS-GEAR.md`). Background only; no code or assets.
