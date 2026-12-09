# Armour: the catalogue, Jin's look, enemies' armour, armour as loot (research, 2026-12-09)

**The owner (2026-12-09):** "Pull all the armours you can. We'll need them for the loot tables
when we drop armours, and to give enemies different armour, if we can figure out how. The menu
character is a Legends Samurai, I believe the 'Ash' armour."

Branch `research/armour` from `test/rolling-24`. Static work only: pefile and capstone on the
pinned exe (`build/gamebuilds/steam-26564530/GhostOfTsushima.exe`, v1053.9.1110.1020), and the
player's own packages unpacked in `C:\Apps\_tools` (`got_gapack_misc_h\hero.xpps`,
`heroine.xpps`, `got_misc_c\core_common.sprig.xpps`, `got_meshes`, `got_bitmaps`), read only.
Nothing was run in the game. Clean room: public facts from the cited pages only; no other mod's
code or data. Tags: **[static]** read in the exe, **[data]** read in the packages, **[public]** a
cited source, **[guess]** not checked.

Deliverables:
- `docs/armour-catalogue.csv`: 1510 rows (section 1).
- `tools/armour_catalogue.py`: rebuilds the CSV and `src/game/ArmourKeys.h` from the player's
  copy. Only names, numbers and hashes are written.
- `gear.txt` word **`armour_probe`**: a read-only probe (section 5). It runs even when the gear
  is off. Code: `GearGame.cpp` `ArmourProbe`.

## Short answer

- **The catalogue has 1510 entries.** It has three layers.
  - **The game's own ids.** 336 gear kinds (`GEARK`: 106 helmets/hats/headbands, 55 masks,
    22 chest armours, 109 charms, 10 swords, 5 scabbards, 10 bows and others) and 481 Legends
    skins (`LEGSKINK`: 171 bodies in 4 classes, 93 helmets/hats, 92 masks, 45 sword kits,
    33 banners, 28 emotes, 18 swing effects, 1 headband).
  - **Names and hashes.** 354 of Jin's and the Legends heroine's gear meshes, and 220 dye
    material sets.
  - **Enemy options.** 119 enemy armour options.
- **Jin can very likely wear the Ash Samurai.** The mesh `hero_samurai_armor_legends_ash`
  (with `_blood`, `_ink`, `_volcanic`) is in **`hero.xpps`, Jin's own model package**, not the
  heroine's. Story mode loads that package. It is the same rig and the same gear system [data].
  **Ash, Blood and Ink are very likely the three "Damaged" skins**, `WarriorDamage01..03`. The
  Ronin class's hat has exactly three meshes, `hero_strategist_damaged_hat_ash|blood|ink`, and
  the skin enum has three `StrategistDamaged01..03` [data + static; the pairing is a guess,
  medium]. No public page names a Legends "Ash" armour. In the story, "Ash" and "Blood" are
  names of Iki wind shrines [public: pushsquare].
  - What is not known is **which call puts it on**: a dye (cosmetic) of `ChestSamurai`, or the
    Legends skin path (`SET_DISPLAYED_LEGENDS_SKIN_IN_SLOT`, Body = skin slot 2).
    `armour_probe` lists every cosmetic id of every gear kind, so one session answers it.
- **Changing Jin's look safely.** The gear manager's per-instance setters are known: the
  cosmetic `+0x8DE560`, the tier `+0x8DD7E0`, and equip `+0x8DDD00`.
  - **For Jin they also write the inventory**, which is the story save: the cosmetic per gear
    kind at inventory `+0x1580 + 8 * kind` [static].
  - So: in the VR menu's own yard save, use the setters freely. In a player's save, use only
    the **display** path, `SetDisplayedGearInSlot` (`+0x8DD9F0` through `+0x590520`). It
    changes what is drawn and never the inventory. The game redraws from the inventory on its
    own refreshes, so the mod re-applies after them.
- **Enemy armour is feasible now, with code we already have.** A Mongol's tribe costume is a
  *flavour option* of his prefab: `mongols_melee_tribe_01..05_costume`,
  `mongols_ranged_tribe_01..05_costume`, `mongols_heavy_tribe_01..05_costume`, helmets, and the
  Oni masks. All of them are listed in the always-loaded `core_common` [data].
  - `legends_enemies.txt`'s `looks` lines already hand extra flavour ids to the game's
    `ApplyFlavors` (`+0x590A40`) at each spawn (LEGENDS-LOOKS.md). A `looks
    mongols_heavy_tribe_03_costume` line is the first test, with no new code.
  - The limit: only looks that the enemy's own prefab carries. A Mongol cannot wear Jin's
    Sakai armour.
- **Loot plan.** Add an `Armour` item kind to `Gear.h`. The item is
  `{chest GEARK kind, cosmetic id, tier}` with a rarity that sets the drop table. Pick it up and
  press it to your chest to wear it. The old outfit drops at your feet as a pickup. The mod's
  inventory keeps it, and the look goes on through the display path (section 4).

## 1. The catalogue (`docs/armour-catalogue.csv`)

Columns: `name, hash, id, kind, source, class, theme, rarity, package, resident_in_story,
public_name`. Hashes use the game's name hash (`+0x4E0870`: lower case, `h = h * 101 + c`,
64 bits, as `LegendsLooks.h`). Ids are the exe's enum numbers.

| Layer | Rows | From | Kinds |
|---|---|---|---|
| `GEARK` gear kinds | 336 | exe names at `+0x17C07F0` | helmet 106 (`HeadHelmet01..105`, `HeadHelmetIntro`; helmets, hats and headbands share slot 0), mask 55 (`HeadMaskHalf01..40` slot 1; `HeadOniMask01..06`, `HeadSOTCMask`, `HeadLegendsMask`, `HeadTheEagleMask`, `HeadEagleTribeMask`, `HeadCatMask`, `HeadTenguMask`, `HeadKibaFudoMask`, `HeadTsurimanakoMask`, `HeadHashihimeMask` slot 2), armour 22 (`ChestSamurai` .. `ChestSakaiYoung`), charm 109 (`AccOmamori*`, `AccMinorCharm*`, `LegendaryCharm01..05`), sword 10, sword kit 5 (`Saya*`), bow 10 (with the Legends `*Mp`), Legends abilities 11 |
| `LEGSKINK` Legends skins | 481 | exe names, from `HalfMaskKamakura` to `TrailerMask01` | armour 171: `Warrior01..17` (Samurai), `Hunter01..17`, `Strategist01..16` (Ronin), `Assassin01..24`, each with `Raid01..03`, `Nature01..03`, `Damaged01..03`, `Volcanic01..03`, `Overgrowth01..03`, plus `WarriorKratos`, `HunterAloy`, `StrategistBloodborn`, `AssassinColossus`, `WarriorDD`, `*NGPlus*`, `MonkeyBody01..05`, `MongolBody*`, `IshikawaBody`, `RyuzoBody`, `YoungJin01..02`; helmet 93 (`Helm*`, `Straw*`, `MongolHelm*`); mask 92 (`HalfMask*`, `Mask*`); sword kit 45 (`Saya00..35`, `SayaIki01..08`, `SayaDD`); banner 33; emote 28; sword-swing effect 18 (`SwordSwingFxAsh`, `Blood`, `Ink`, `Volcanic00..02`, ...) |
| Gear meshes | 354 | `hero_*.xmesh` and `heroine_*.xmesh` (bodies, hair and props left out) | armour 183, helmet 71, mask 80, headband 20; 281 found in `hero.xpps` (Jin's package), 72 in `heroine.xpps` |
| Dye materials | 220 | numbered material sets `hero_<piece>_NN_mtl` (one row per armour family and set number) | e.g. Ghost armour sets 02..16, Ronin 02..16, Sakai 02..14, Traveler's 02..12, Kamakura (Gosaku) 02..08 |
| Enemy armour | 119 | enemy armour meshes and the tribe-costume option ids that `core_common` names | Mongol melee, ranged and heavy tribe costumes 01..06, their helmets, the Oni masks, samurai elite helmets and skirts, pirate outfits, straw hats |

The enum blocks around `LEGSKINK` name its slots and themes [static]:
- **`SKINSLOTK`**: Helmet, Mask, Body, Saya, Emote, SwordSwingFx.
- **`SKINTHEMEK`**: Raid, Nature, Damaged, Volcanic, DigitalDeluxe, SonyIp, Royal, Overgrowth,
  Iki.
- **`GEARSLOTK`**: ArmorHead, ArmorMaskHalf, ArmorMaskFull, ArmorChest, ArmorAcc1..6,
  WeaponAssassin, WeaponSword, WeaponBow, Grapple, Ultimate, Quiver, ToolBag, Saya, SayaTanto,
  QuickFire, Banner, Saddle, Saddlebag, RoleAbility, MissionAbility.
- **`RAREK`**: Common, Uncommon, Rare, Epic, Legendary, Cursed, Purified. In the data, rarity
  belongs to Legends items (augments), not to cosmetics. The CSV's rarity column is empty
  except for `LegendaryCharm*`; the loot design gives armour a rarity of its own (section 4).

**The Legends classes and the story outfits** (meshes and skins [data, static]; the pairing is a
guess unless marked):

| Legends class (exe) | Base outfit (gear kind) | Legends meshes on Jin's model |
|---|---|---|
| Samurai (`Warrior`) | `ChestSamurai`, Samurai Clan Armor | `hero_samurai_armor_legends_ash/blood/ink/volcanic`, `hero_samurai_helmet_rank_5_legends` (+ `_crest`, `_logo`), `hero_samurai_elite_helmet_legend`, `hero_kamakura_helmet_crest_legend`, `hero_sakai_armor_rank3_helmet_legend_crest` |
| Ronin (`Strategist`) | `ChestTraveler`, Traveler's Attire? | `hero_wandering_armor_legends_ash/blood/ink`, `hero_offbattle_legends_ash/blood/ink`, `hero_strategist_damaged_hat_ash/blood/ink`, `hero_samurai_ronin_straw_hat1_legends` |
| Hunter | `ChestArcher`, Tadayori's Armor? | `hero_archer_horizon_*` (the Aloy look) |
| Assassin | `ChestNinja`, Ghost Armor? | `hero_ghost_armor_legend_raid/volcanic` |
| all | | `hero_oni_mask_01..05` (`HeadOniMask01..06`) |

**Public names** (the CSV's `public_name` for the chests).
- **Story sets:** Broken Armor, Traveler's Attire, Ronin Attire, Samurai Clan Armor, Sakai
  Clan Armor, Ghost Armor, Fundoshi, Tadayori's, Gosaku's, Kensei, Mongol Commander's, Hero of
  Tsushima (Digital Deluxe) [public: powerpyx; fextralife Armor].
- **NG+, from Baku:** Deadly Rival's Attire (Ryuzo) and Archery Master's Attire (Ishikawa)
  [public: kotaku].
- **Iki:** Sarugami Armor. The four wind shrines give crossover *dyes*: Ghost of Sparta
  (Kratos) on the Sakai armour, Yharnam Vestments on Kensei, Armor of the Colossus, and
  Seeker's Attire (Aloy) on Tadayori's [public: pushsquare; gamesradar]. Those dyes are the
  `*_god_of_war`, `*_bloodborne`, `*sotc*` and `*horizon*` meshes.
- **Counts:** a fan wiki gives 81 armour dyes and 41 sword kits [public, search summary only:
  ghostfranchise.fandom.com/wiki/Dyes]. That fits the material sets and `Saya00..35` +
  `SayaIki01..08`.
- **Story dye names** (Ronin Attire: Noble Wanderer ... Seaside Duel; Sakai: Blood of the Clan,
  Light of the Victory, Ancestral Force, ...) are listed by knowll.com and fextralife. They are
  not yet paired with ids: the probe's cosmetic lists, in the menu's order, do that.
- **Legends:** the PlayStation crossover outfits were one per class [public: thegamer;
  screenrant; thesixthaxis 2021-01-13]: Kratos (Samurai), Aloy (Hunter), the Bloodborne Crow
  (Ronin), Colossus (Assassin). In the enum: `WarriorKratos`, `HunterAloy`,
  `StrategistBloodborn`, `AssassinColossus`.

`resident_in_story` is **yes** for the gear kinds of the base story and for what `hero.xpps`
(Jin's model) or `core_common` (always loaded) carry. It is **unknown** for Legends skins, Iki
kinds, the heroine and the streamed textures. `armour_probe` replaces "unknown" with the live
answer.

## 2. How Jin's outfit, dye, helmet and mask are set

[static; builds on HEAD-MASK-HELMET-RESEARCH.md 2.2, branch `research/head-mask-helmet`]

- **The gear manager**, the object at `+0x34D9050`, has 336 entries of 0x20 bytes,
  `{def*, GearInstance** list, int count}`, one per gear kind (`+0x8DAAF0`: `cmp edx, 0x14F`).
- **A GearInstance** has these fields:

  | Field | Meaning |
  |---|---|
  | `+0x28` | the def: `+0x30` its resources holder, `+0x60` the kind, `+0x78` the look asset's hash |
  | `+0x108` | the actor |
  | `+0x110` | the slot (`GEARSLOTK`; -1 not shown) |
  | `+0x130` | the tier |
  | `+0x138` | **the cosmetic (dye) id, a u64** (-1 the default) |
  | `+0x146` | hidden |

  `+0x8DAA80(mgr, slot, actor)` finds the instance in a slot; `+0x8DAAF0(mgr, kind, actor)`
  finds the instance of a kind.
- **The look asset** is found through the def's resource table: rows `{hash, object}` sorted
  signed (`+0x9D4D70`). It holds the **tiers** at `+0x50` (count `+0x58`) and the **cosmetics**
  at `+0x60` (count `+0x68`, 0x50 bytes each, the id first).
  - `+0x8D9210` accepts a cosmetic only if its id is in that list, or if it is -1. **So a dye
    belongs to one gear kind's look**: an "Ash" dye would be one of `ChestSamurai`'s look's
    cosmetics.
  - A tier or a cosmetic applies a list of groups to add or remove and material swaps on Jin's
    own model (HEAD-MASK-HELMET-RESEARCH.md 2.1). The numbered `_NN_mtl` sets are those swaps.
- **The setters** (each followed by the item refresh `+0x8DC9D0`):
  - **SetCosmetic `+0x8DE560(instance, id)`**: checks the id, stores `+0x138`, and **for the
    local hero (`+0x8E8A30`) writes the inventory** through `+0x52CD90(inventory, kind, id)`.
    That is `inventory + 0xE70 + 0x710 + 8 * kind`, or the other bank `+0x3160 + ...` when
    `+0x59A960` says so (very likely Legends). It marks the save dirty (`+0x91320`, `+0x525AB0`)
    and sends net message 0x4B.
  - **SetTier `+0x8DD7E0(instance, tier)`**: accepts 1 to the asset's tier count, and for Jin
    writes the inventory through `+0x52CE50`.
  - **Equip `+0x8DDD00`**. The scripts reach all of this with `EQUIP_COSMETIC`,
    `SET_EQUIPPED_COSMETIC`, `EQUIPPED_COSMETIC`, `ENSURE_GEAR_EQUIPPED` (the tester loadouts,
    CRUNCH-START-RESEARCH.md: run at hero spawn `+0x8AAA82` -> `+0x973C50`),
    `ENSURE_COSMETIC_EQUIPPED`, `GET_GEAR_EQUIPPED` and `IS_GEARK_EQUIPPED`.
- **Display only, no inventory:** `SetDisplayedGearInSlot` `+0x8DD9F0` (wrapper `+0x590520`:
  actor, slot, kind, cosmetic, tier). It sets the actor's displayed record. The game overwrites
  it at its own refreshes: equip, cosmetic or tier change, a load, a model swap, any HideGearMod
  change.
- **Legends skins** are drawn by their own command, `SET_DISPLAYED_LEGENDS_SKIN_IN_SLOT` (skin
  slots 0 to 5: Helmet, Mask, Body, Saya, Emote, SwordSwingFx), with the matching retract
  (EYE-ANCHOR.md; the handler's address in this build is still to be found). The Legends skins'
  helmet and mask bodies are LEGSKINK numbers, not GEARK kinds.

### Can a Legends dye go on Jin in story mode? The Ash Samurai test path

1. **The meshes are on his model.** `hero_samurai_armor_legends_ash` and its siblings are in
   `hero.xpps`, with Jin's story meshes [data]. The probe's first block says whether his loaded
   prefab carries them (the `csv lines` of the `hero_samurai_armor_legends_*` rows).
2. **Which id puts it on.** The probe logs `ChestSamurai`'s (GEARK 270) look: its tier count and
   every cosmetic id.
   - If one more cosmetic is listed than the story's Samurai Clan dyes (Spring Lion, Immaculate
     Warrior, Warrior's Darkness, Unburdened Heart, Raw Courage, two from Iki's Crimson Dye
     Merchant), the extra ones are the Legends looks [guess].
   - If the list holds only the story dyes, the Ash body is a Legends skin, put on through
     `SET_DISPLAYED_LEGENDS_SKIN_IN_SLOT` (Body, `WarriorDamage01`).
3. **The test, in the VR menu's yard save only** (VR-MAIN-MENU.md section 4.1):
   1. Equip `ChestSamurai` (the tester-loadout path or `+0x8DDD00`).
   2. Call SetCosmetic with each candidate id, in turn.
   3. Log whether `+0x138` holds the id afterwards (the probe's "wears" block shows it) and
      what the headset shows.
   4. Add the helmet: `hero_samurai_helmet_rank_5_legends` is on Jin's model too; its gear kind
      is one of `HeadHelmet01..105` (the probe's helmet looks show which). Add an Oni mask,
      `HeadOniMask01..06`.
4. **The risk.** The cosmetic list check (`+0x8D9210`) refuses an id that `ChestSamurai`'s look
   does not have. The bank switch `+0x59A960` may keep Legends cosmetics in the Legends bank.
   Neither touches anything outside the yard save.

**Changing Jin's look safely without the inventory:**

| Where | How | What it writes |
|---|---|---|
| VR menu yard (the mod's own save) | SetCosmetic / SetTier / equip, the game's own calls | the yard save's inventory only: harmless |
| A player's story save, mod gear (section 4) | display only: `+0x590520(actor, slot ArmorChest 3, kind, cosmetic, tier)`, re-applied after each refresh (hook after `+0x8DC9D0`, or once a second compare `+0x138`) | nothing; our gear file keeps the choice |
| Undo | retract (`+0x58F770`) and the game's own refresh `+0x8DC9D0` on the real instance | nothing |

## 3. Enemy armour

- **What enemy prefabs carry** [data, LEGENDS-LOOKS.md 1.3]. Each Mongol prefab's option lists
  in `core_common` (13 melee/ranged copies, 8 heavy copies) list the tribe costumes, hair,
  facial hair and the Oni masks. The `enemy-armour` rows hold their names and hashes:
  - `mongols_melee_tribe_01..05_costume`, `mongols_ranged_tribe_01..05_costume`,
    `mongols_heavy_tribe_01..05_costume`;
  - `mongols_heavy_tribe_06_costume_helmet`, `mongols_warlord_leader_helmet`,
    `mongols_grenadier_helmets`, `mongols_ranged_tribe_05_costume_shaman_helmet`;
  - the Oni masks;
  - samurai `samurai_male_elite_helmet_a/b`, pirates (Iki) `pirate_male_outfit_03_armor`, ...
- **How it is chosen** [static, LEGENDS-LOOKS.md 1.2]. `ApplyFlavors +0x590A40` runs once per
  person at his spawn. The flavours' slots pick one option each (random, in turn, or from a
  table), so the tribe costume is a slot of the `default` flavour family. An id added to that
  call is applied with its own options. The mod's `legends_enemies.txt` `looks` lines already do
  this (the hook on `ApplyFlavors`).
- **Design: "enemies wear different armour".**
  - The first test needs no code: `legends_enemies.txt` with `chance 1`, `looks_all`,
    `looks_probe`, and `looks mongols_heavy_tribe_03_costume`. `looks_probe` says per prefab
    whether the id is a row of its table, and `looks_replace` decides whether it replaces the
    game's pick.
  - Then a small table per archetype: melee to melee tribes, ranged to ranged, heavies to heavy.
    Pick a tribe per **group**: one camp wears one tribe, as a "clan" a fortress can show.
  - Oni groups get the Oni masks (already wired).
  - Rarity tie-in: an elite or a leader wears the `_helmet` / `warlord_leader` options and
    drops better loot.
- **Limits.**
  - Only options that the prefab carries: a costume swap never crosses prefabs. A Mongol cannot
    wear a samurai's armour; a ronin enemy needs a ronin prefab.
  - The flavour is applied once at spawn; a live enemy is not re-dressed.
  - Whether a costume id is a top-level flavour row or only an option inside a slot is what
    `looks_probe` answers. If only an option, the slot must be forced instead: the slot's
    option list at flavour `+0x60`, picked by `+0x4D3660` (LEGENDS-LOOKS.md 1.2), which is a
    second, larger step.

## 4. Armour in the gear loot

`Gear.h` today has kunai and smoke pouches and katanas (kinds, rarity, perks, the JSON save).
Armour fits the same frame:

- **The item:** `Kind::Armour` with `{chest kind (GEARK, e.g. 276 ChestSakai), cosmetic id (u64,
  -1 default), tier 1..3}` and a rarity.
  - The **rarity** comes from the look: a story base dye is Common or Uncommon, a merchant or
    shrine dye Rare, a Legends theme (Raid, Volcanic, Damaged) Epic, a crossover or the Legends
    Samurai Ash Legendary.
  - A **perk** comes from `RAREK`-scaled armour perks of our own (damage taken, stealth), as
    the story armours have.
- **The drop table** is built from the catalogue: the rows of kind `armour` and `dye` whose
  look the probe saw on a story session (resident only). Tables by enemy: a Mongol drops Mongol
  Commander's Armor rarely; samurai and ronin enemies drop the clan armours; Oni drop the
  Legends themes.
- **Pick up and equip.**
  - The pickup is an armour bundle (a folded cloth mesh of ours, or the gear kind's own look on
    the ground later).
  - **Press it to your chest** (the torso place `Spot::Chest`) to wear it: the look goes on
    through the display path (section 2), and the old outfit drops at your feet as a pickup.
  - Put it in the satchel to keep it. Helmets and masks: press the item to the head.
- **The save:** the mod's `tsushimavr_gear.json` keeps `{kind, cosmetic, tier}`. The game's
  inventory is never written in a story save, so removing the mod gives Jin back his own
  outfit.

## 5. The probe: `gear.txt` `armour_probe`

Read only. It runs with the gear on or off (`off armour_probe` is allowed).

- **Once per hero (each load):**
  - For each of the 336 gear kinds: the def, the instance count, the look hash, and whether the
    look asset was found. Then its tier count and its cosmetic ids (up to 32; an id that hashes
    to a catalogue row is tagged with the CSV line), and the cosmetic the inventory keeps for
    it in both banks.
  - A summary: how many kinds have a def and a look, and which of the CSV's hashed rows Jin's
    prefab table carries (by CSV line).
- **Every 10 s, logged on change:** what Jin wears. For each of his instances: the kind, slot,
  tier (of the look's count), the cosmetic id and its place in the look's list, the hidden byte,
  and the look hash, with the mode byte.

What one session answers: whether `ChestSamurai`'s look lists cosmetics beyond the story dyes
(the Ash question), which Legends meshes are live on Jin's model, every dye id per armour (the
loot table's ids), and which helmet kind is the rank 5 Legends helmet.

## 6. Risks and open questions

- The cosmetic ids are hashes of names we do not know. The probe gives the ids, and the
  menu's order pairs them with the public dye names (one look through the game's menu).
- `+0x59A960` (the bank switch) is very likely "in Legends"; Legends cosmetics may live only in
  that bank.
- `SET_DISPLAYED_LEGENDS_SKIN_IN_SLOT`'s handler in this build is not located yet (the old one
  is in EYE-ANCHOR.md).
- The display path is overwritten by the game's refreshes; the mod must re-apply (cheap, but
  one frame of the old look is possible).
- The Iki and Legends rows stay "unknown" for residency until the probe runs.

## Sources

- ghostoftsushima.wiki.fextralife.com/Armor; /Ghost+of+Tsushima:+Legends; /Cosmetic+and+Dye+Merchant
- powerpyx.com/ghost-of-tsushima-all-armor-set-locations-outfits-showcase
- knowll.com/g/1548/ghost-of-tsushima-armor-dyes
- gamewith.net/ghost-of-tsushima/article/show/20487
- ghostfranchise.fandom.com/wiki/Dyes (search summary only)
- kotaku.com/everything-you-need-to-know-about-ghost-of-tsushimas-ne-1845415114
- pushsquare.com/guides/ghost-of-tsushima-iki-island-wind-shrines-how-to-solve-blood-stained-shrine-shrine-of-ash-and-shrine-in-shadow
- gamesradar.com/ghost-of-tsushima-iki-island-wind-shrines
- thegamer.com/ghost-of-tsushima-legends-new-outfits/; wccftech.com/ghost-of-tsushima-legends-outfits/
- screenrant.com/ghost-tsushima-unlock-bloodborne-legends-outfit/; screenrant.com/ghost-tsushima-unlock-shadow-colossus-legends-outfit/
- thesixthaxis.com/2021/01/13/ghost-of-tsushima-dlc-legends-unlock/
- gamepressure.com/ghost-of-tsushima/rewards/zf11454
- Our docs: LEGENDS-GEAR.md, LEGENDS-LOOKS.md, VR-MAIN-MENU.md (`research/vr-main-menu`),
  HEAD-MASK-HELMET-RESEARCH.md and EYE-ANCHOR.md (`research/head-mask-helmet`),
  CRUNCH-START-RESEARCH.md (`research/crunch-start`).
