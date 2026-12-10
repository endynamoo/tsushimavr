# Legends gear in single player: drops, pick-up, equip, stash (research, 2026-12-09)

**The owner (2026-12-09):** "Research how to pull the Legends equipment system and pull it directly
into the single-player system, replacing Jin's system, so we can start making the weapons enemies
have the weapon drops from Legends mode. As you kill enemies they drop kunai, smoke bombs (gear),
you pick it up and put it on you, and drop your other one, or you can stash it. Brainstorm how you
stash these things; you start building your inventory, and this is where we start adding RPG
elements. Pull them straight from Legends to keep it simple, then tweak. A brand new single-player
RPG."

Branch `research/legends-gear` from `test/rolling-21`. Research and design only: nothing in the
mod changed, no probe built (section 6 specifies one). Static work: pefile and capstone on the
pinned exe (`build/gamebuilds/steam-26564530/GhostOfTsushima.exe`, v1053.9.1110.1020) and the
extracted packages in `C:\Apps\_tools` (`got_misc_c\core_common.sprig.xpps`, `core_tsu`, `core_iki`,
the 34 `got_misc_m\m_lm_*`), read only. Clean room: public sources for the facts about Legends
(cited), our own reading of the game; no other mod's code or data.

Tags: **[public]** a cited public source, **[static]** read in the exe or the packages, **[guess]**
inferred and not checked. Offsets are from the image base (`+0x...`), as in RE-NOTES.md.

## Short answer

- **Legends' gear is the game's "augment" system, and its code and scripts are in story mode
  too.** Every Legends item is an *augment*: a 0x50-byte record in the game's one inventory object
  (`+0x1CF52B0`, the same object that holds the story's arrow and bomb counts and is saved), with a
  kind, a rarity, a level and stat rolls. The script functions (`CREATE_AUGMENT`, `EQUIP_AUGMENT`,
  `LIST_AUGMENT`, `RAND_AUGMENT_KIND`, `RAND_PASSIVE_KIND`, `SET_RARITY`, `POWER_LEVEL`, ...) are
  native in the exe, and the scripts that call them are in **`core_common`**, which every session
  loads, not in the `m_lm_*` mission packages [static].
- **All the effects run through one stat array that the story uses too.** Story charms and Legends
  perks both end up as floats in the hero's stat array (`hero + 0x43A8 + 4 * stat`, 276 named
  stats: `MeleeDamageScale`, `KunaiClipSize`, `SmokeBombHealScale`, `DamageVsOniScale`,
  `LegendaryEquipCount`, ...) [static]. The rarity enum is the game's own: **Common, Uncommon, Rare,
  Epic, Legendary, Cursed, Purified** [static].
- **Recommendation: (a) a mod-owned inventory.** Our own item records (using the Legends kinds,
  rarities and perk names as the data), our own save file next to the game's, physical pick-ups
  built on the weapon system and force pull, and effects applied where the mod already owns the
  outcome (the hits-to-kill damage, the gadget counts the game already exposes). Writing Legends
  augments into Jin's real inventory (b) would put records the story never makes into the story
  save, through code whose story-mode behaviour nobody has seen. That is a later step, behind a
  probe.
- **Stash v1: a hip satchel** you physically put things into (a body slot like the torso
  gadgets), holding 6 items, with its contents also kept at each liberated fortress's **gear rack**
  later (the fortress system's reward).
- **Beta slice (Fri 2026-12-18), about 5 days of work:** enemies drop a kunai pouch, a smoke-bomb
  pouch or a katana "blade" with a rarity and one Legends perk. Pick it up: the gadget goes on
  the torso slot, the old one drops; the katana's perk applies to the hits-to-kill multiplier. A
  hip satchel holds 6. Everything is saved to `tsushimavr_gear.json`.

## 1. How Legends gear works (public facts)

All from public sources; the subagent's survey, 2026-12-09. Launch-era guides (2020-21) unless
dated.

### Slots, Ki, rarity

- **Five gear slots:** katana, ranged weapon, charm, Ghost Weapon 1, Ghost Weapon 2 [public:
  gamepressure.com/ghost-of-tsushima/rewards/zf11454; thesixthaxis.com 2020-10-23 "Legends legendary
  items list"]. One charm (inferred from the five-slot list).
- **Ki (gear level).** Every item has a Ki level; the player's Ki is the average of the five.
  It does not change raw damage; it gates which difficulties you may enter [public:
  thesixthaxis.com 2020-10-24 "gear XP farming guide"]. Gold soft-caps at 105, the launch hard cap
  110 (weekly Nightmare) [public: twinfinite.net/?p=621885]; **Gear Mastery** (2021-08-20) takes an
  item 110 to 120: 2,000 Essence, binds it to the class, 5 challenges at +2 each ("Honed Blade":
  100 melee kills) [public: laggygaming.com/ghost-of-tsushima/gear-mastery-system/].
- **Rarity:** rare and epic below legendary; legendaries appear near Ki 105 [public:
  thesixthaxis.com 2020-10-23]. The game's own enum has seven: Common, Uncommon, Rare, Epic,
  Legendary, Cursed, Purified [static, section 2.2]. Colours were not found in public sources.
- **Perks:** a legendary has one major perk and two minor ones [public:
  gamertweak.com "ghost-of-tsushima-legends-all-legendary-item-guide"]. Only **one legendary may be
  equipped** (two with the Ronin's rank-18 "Legendary" perk) [public: thesixthaxis.com 2020-10-23;
  ghostoftsushima.wiki.fextralife.com/Ronin+Abilities+and+Perks]. The game's stat for that is
  `LegendaryEquipCount` [static].
- **Legendary examples** [public: thesixthaxis.com 2020-10-23]:

| Slot | Item | Effect |
|---|---|---|
| Katana | Masamune's Edge | 20% chance of double melee damage |
| Katana | Demon Cutter | staggering has a 30% chance to throw nearby enemies |
| Katana | Yonitsune's Hand (as the source spells it) | 30% chance to knock down staggered enemies |
| Katana | Master's Katana | switch between any stance |
| Ranged | Stone Skipping Bow | headshots ricochet |
| Ranged | The Weightless Spirit | arrows do not drop |
| Ranged | Heaven's Sting (blowgun) | 20% chance to kill a non-Oni outright |
| Ranged | Forbidden Medicine | bombs heal allies |
| Charm | Enjo's Remorse | +15% damage at full health |
| Charm | Benkei's Last Stand | 15% chance to negate arrow damage |
| Charm | Last Breath | survive a fatal hit, heal 50, once per 5 min |
| Charm | Shogun's Fortitude | immune to flash and poison |
| Charm | Sacred Iron | melee attackers are Weakened |
| Ghost 1 | Spirit Kunai | a kunai kill cuts all cooldowns by 15 s |
| Ghost 1 | The Touch of Heaven | sticky bomb that heals allies |
| Ghost 2 | Kenji's Shared Brew | healing gourd that heals allies too |
| Ghost 2 | Mist of Yagata | smoke bomb that heals |
| Ghost 2 | Lady Sanjo's Surprise | 15% chance to make enemies hallucinate |
| Ghost 2 | Bottle of Liquid Courage | heals less but refills 1 to 3 Resolve |

  Each of these has its kind in the exe's augment enum (section 2.2): `MeleeCrit`,
  `MeleeKnockdown`, `MeleeThrow`, `MeleeAll`, `RicochetHeadshots`, `AntiGravityBow`, `LethalDarts`,
  `HealingBombs`, `FullStrength`, `ArrowImpervious`, `LastBreath`, `Immunity`, `WeakeningArmor`,
  `KunaiRegen`, `StickyBombHeal`, `HealingGourdAoE`, `SmokeBombHeal`, `DirtHallucinate`,
  `ResolveGourd` [static; the pairing by meaning is a guess, a strong one].

### Drops and rewards

- **Ki of the drops by difficulty:** Bronze to 35, Silver to 80, Gold to 105; Nightmare 110
  [public: kotaku.com "how to quickly level up in Ghost of Tsushima's co-op mode"; twinfinite].
- **Chests, not corpses:** a story mission gives a chest per chapter plus a completion reward;
  survival one every 5 waves; **Oni treasure enemies** drop an extra higher-Ki item [public:
  kotaku, same]. Gear is equipped between matches, from the profile menu [public:
  blog.playstation.com 2020-10-16 "7 essential gameplay tips"]. So Legends has **no pick-up of
  gear in the world**: "kill, drop, pick up" is new to us.
- **Currencies:** Magatama is in-match only, spent at shrines on "Gifts" [public: PS Blog
  2020-10-16]; Essence, Honor and Blessing are the meta currencies; dismantling gives Essence and
  Honor [public: twinfinite.net "Legends tips and tricks" p.2]; **reroll** (the whole item, its
  property or its perk) and **reforge** (+1 Ki each, 105 to 110 in five) [public: thesixthaxis
  2020-10-24; blog.hyperx.com/article/11073]. **Cursed** gear is purified by a ritual to a
  Purified token [public: laggygaming.com/ghost-of-tsushima/cursed-gear/].
- Sucker Punch first tried gear "more like the single-player systems" and moved to loot as "a
  better fit for replayable gameplay" [public: blog.playstation.com 2022-03-18 "finding the fun in
  multiplayer"]. That is the owner's direction exactly.

### Classes

- **Samurai, Hunter, Ronin, Assassin**; each has a class ability and an ultimate (L1+R1 with full
  Resolve), and earns class charms and ranged weapons [public: blog.playstation.com 2020-10-05;
  2020-10-16]. Classes unlock at ranks 8 and 15; each has perk tiers (Ronin: +50% ghost weapon
  damage, +1 max Resolve, +1 legendary slot ...) [public: fextralife Ronin page]. Gear was shared
  across classes until Mastery bound it [public: laggygaming gear mastery]. The exe's names agree:
  `WarriorRank`, `HunterRank`, `StrategistRank`, `AssassinRank`, charm kinds `CharmWarrior`,
  `CharmHunter`, `CharmStrategist`, `CharmAssassin` [static].

### Single player, by contrast

- **Fixed weapons** upgraded at vendors with supplies and materials: swordsmith (supplies, iron,
  steel, gold), bowyer (bamboo, yew, wax wood), armorer (linen, leather) [public:
  samurai-gamers.com upgrade materials guide]. Bomb levels take predator hides [public: fextralife
  Crafting].
- **Charms:** 2 major (gold) and 4 minor (silver) slots, unlocked at Inari shrines, e.g. Dual
  Destruction I/II (5% / 10% double damage), Immunity (15% arrow negation), Fortitude (20% to
  survive a lethal hit) [public: ghostoftsushima.wiki.fextralife.com/Omamori+Charms]. Several story
  charms are the same effects as Legends perks (Immunity = `Immunity`, Dual Destruction =
  `DoubleDamageChance`), and New Game+ sells Legends-named charms [public: fextralife
  Baku+the+Voiceless]: one stat system under both [static, section 2.3].
- **Ghost weapons** are chosen with R2 + the D-pad (kunai left, smoke down, sticky up), the
  throwables on L2 [public: redbull.com stealth gadgets guide]; their upgrades are Technique
  points (kunai 2, then 3 with Hidden Blade) [public: gamingbolt.com ghost weapons guide]. The counts
  are craft items in the inventory (RE-NOTES.md "Arrows, darts and bombs").

## 2. What is in the game (our static analysis)

### 2.1 The two systems share one inventory object

- **The inventory** is the static object at `+0x1CF52B0` (RE-NOTES.md "Arrows, darts and bombs").
  It holds three **banks** chosen by the mode byte `+0x1D865F8` (0: `+0xC50`, 1: `+0x2F40`, 2:
  `+0x4AE0`), each with the craft-item counts, Resolve's copy and the quick-fire choice [static,
  known]. Mode 1 is very likely Legends (it gets its own ghost-weapon loadout and Resolve factor
  `+0x5616A0`) [guess, medium].
- **Augments (Legends items) are NOT banked**: a single growable array at inventory `+0x2D50`
  (pointer) / `+0x2D58` (count), **0x50 bytes per item** [static]. Its finder `+0x523280(inventory,
  id)` and the field setters `+0x52B8C0` ... `+0x52C0D4` all start at the fixed `+0x2D50`.
- **Every setter marks the save changed**: `inc [inv+0x91320]`, `or [inv+0x91324], 8`,
  `inc [inv+0x9131C]` when `[inv+0x91318]` is set, then `+0x525AB0(inv, 0, 8)` [static]. So the
  augment list is **part of the same saved inventory blob** as the story's counts, charms and gear.
  The inventory is about 0x91330 bytes [static].

### 2.2 The augment record and its enums

The record (0x50 bytes), from the setters [static; names of fields are guesses where marked]:

| Offset | Size | Meaning |
|---|---|---|
| `+0x00` | u32 | augment id (unique; the finder compares it) |
| `+0x04` | u32 | index into the augment **info** table (below) [setter `+0x52B8C0`] |
| `+0x0C` | u32 | set from a computed value (`+0x52C03A`) [unknown] |
| `+0x10` | u32 | augment **kind**, 0..0x77 (120); setting it also sets the "new" flag `inv + 0x2CD8 + kind` (`HAS_NEW_AUGMENT`) [setter `+0x52B960`] |
| `+0x14` | u32 | [guess: rarity] (`+0x52BC27`) |
| `+0x28` | u32 | [guess: level / Ki] (`+0x52BB08`) |
| `+0x2C` | u8 | [guess: bound / mastery] (`+0x52BEEE`) |
| `+0x30` | u32 | [guess: stat roll] (`+0x52BE4E`) |
| `+0x34` | u8 | a flag the equip code skips on (`+0x95B92D`: "not this one") [guess: destroyed] |
| `+0x38` | u64 | [guess: perk / passive hash] (`+0x52BF7D`) |
| `+0x48` | u32 | [guess: equipped slot] (`+0x52BDBD`) |

The **info** table (the item definitions): `[[+0x34EA180] + 0x28] + 0x50`, count `+0x58`, **0xF0
bytes each**; its `+0` is the slot kind (the equip code compares it per slot), `+4` another index.
A second table at `+0x60` / `+0x68`, **0xC0 bytes each**, is read by `+0x960100` (one argument, the
index; returns its first qword) [static; guess: the passives / perks]. Whether `[+0x34EA180] + 0x28`
is filled in a story session is the first question for the probe (section 6).

The game's own enums (the exe's name arrays, `.data`) [static]:

- **Rarity**: Common, Uncommon, Rare, Epic, Legendary, Cursed, Purified (names at `+0x17C4A68`).
- **Perk slots on an item**: `Stat1`, `Stat2`, `Trait` (and the script properties
  `AUGMENT_STAT_KIND_ONE`, `AUGMENT_STAT_KIND_TWO`): two stat rolls and one trait, as in Legends.
- **Augment kinds** (`AUGMENTK`, `+0x17C4D80`, 51 names): katanas `MeleeWater`, `MeleeMoon`,
  `MeleeStone`, `MeleeWind` (the four stances), legendary katanas `MeleeAll`, `MeleeCrit`,
  `MeleeKnockdown`, `MeleeThrow`, `BrutalLightning`, `MeleeParryChain`; ranged `RangedMedium`,
  `RangedLong`, `RangedBlowgun`, `RangedThrow`, legendary `RangedMultishot`, `RicochetHeadshots`,
  `AntiGravityBow`, `LethalDarts`, `HealingBombs`; charms `DefenseBase`, `CharmMelee`,
  `CharmRanged`, `CharmStealth`, `CharmDefense`, `CharmUtility`, `CharmWarrior`, `CharmHunter`,
  `CharmStrategist`, `CharmAssassin`, legendary `LastBreath`, `ArrowImpervious`, `FullStrength`,
  `Immunity`, `WeakeningArmor`, `MonkeyDodge`, `LightningSlash`, `MegaDrum`; ghost weapons
  `Kunai`, `DirtThrow`, `StickyBomb`, `SmokeBomb`, `Caltrops`, `HealingGourd`, legendary
  `KunaiRegen`, `StickyBombHeal`, `DirtHallucinate`, `StickySmokeBomb`, `SmokeBombHeal`,
  `CaltropWeaken`, `HealingGourdAoE`, `ResolveGourd`.
- **Stat groups** (charm rolls): `Melee`, `Ranged`, `Stealth`, `Defense`, `Utility`; weapon
  groups `Sword`, `RangedBow`, `RangedDart`, `RangedThrow`, then the six ghost weapons.
- **Gear kinds** (`GEARK`, `+0x17C07F0`, the story's and Legends' together): helmets, masks,
  `AccOmamori01..24` (story charms), **`LegendaryCharm01..05`**, `AccMinorCharm01..80`, chests,
  `SwordKatana...`, `Mediumbow`, **`MediumbowMp`**, `Longbow`, **`LongbowMp`**, `Blowdart`,
  **`BlowdartMP`**, `Throw`, **`ThrowMp`**, `RoleAbilityHealburst / Vanish / Vampsword /
  Huntershot`, `UltimateBrutalStance / Shadowstep / Highmoon / Strategist / Flurry` (and
  `UltimateFlurrySinglePlayer`), `Quiver`, `ToolBag`, `QuickFire`, `Saddlebag`. The `Mp` kinds are
  the Legends ranged weapons' models and are in the same table as Jin's.
- **Stats** (the hero's float array, 276 names from `+0x17C57A0`; stat *i* at `hero + 0x43A8 + 4i`):
  among them `MeleeDamageScale` (120), `RangedDamageScale` (143), `DoubleDamageChance` (40),
  `FullHealthHPDmgAmount` (68), `ArrowImperviousChance` (5), `LethalDamageSurvivalChance` (113),
  `KunaiClipSize` (105), `KunaiDamage` (108), `SmokeBombClipSize` (186), `SmokeBombHealScale`
  (189), `StickyBombDamageScaleRadius` (182), `ToolDamageScale` (199), `HealingGourdHeal` (240),
  `DamageVsOniScale` (224), `LegendaryEquipCount` (246), `LootHeal` (222), the `Cursed*` stats
  (253 to 265) [static; index = name position, as RE-NOTES.md's stat 148 and 167 confirm].
- Dismantle and Legends-progress counters name the same items: `DismantleMeleeStone`,
  `DismantleKunai`, `DismantleSmokeBomb`, `CraftLegendary`, `ReforgeToLegendary`, `GearBind`,
  `GearMaster`, `GearPurify` [static].

### 2.3 The code: script natives, all in the exe

Each script function is registered with a 64-bit id and a native (the same "shift by one" as
RE-NOTES.md: the function stored with a name belongs to the name before it) [static]. The augment
block, in order, at `+0x30A638` to `+0x30C41B`:

| Script name | Id | Stored function |
|---|---|---|
| `HAS_NEW_AUGMENT` | `0x698A67583733E930` | `+0xCE6050` |
| `AUGMENT_COUNT_EQUIPPED` | `0xD692F880816E39B8` | `+0xCF39E0` |
| `GET_AUGMENT` | `0xA2043BAB4CB9BF55` | `+0xCE6070` |
| `AUGMENT_EQUIPPED` | `0x9645CE281F5FE6AC` | `+0xCF3B40` |
| `LIST_AUGMENT` | `0xC02B5269349D9BFC` | `+0xCE6350` |
| `IS_AUGMENT_INFO_VALID_FOR_ARCHETYPE` | `0x8345B6A87B780FEE` | `+0xCF3990` |
| `AUGMENTID_STARTER` | `0xE91C3748F8564488` | `+0xCE6320` |
| `EQUIP_AUGMENT` | `0x0B082E9015F39976` | `+0xCF39D0` (jumps to `+0x95B910`) |
| `DESTROY_AUGMENT` | `0x538DC26B0F8BEA08` | `+0xCE63B0` (`+0x95C830`) |
| `POWER_LEVEL` | `0x085D919012269ECD` | `+0xCF3E40` |
| `POWER_MAX_IN_SLOT` | `0x26280DFBF7923AF6` | `+0xCE6400` |
| `RAND_AUGMENT_KIND` | `0xE14835E352D67281` | `+0xCF3AC0` |
| `IS_PASSIVE_VALID`, `RAND_PASSIVE_KIND`, `LIST_PASSIVES` | | `+0xCE64B0`, `+0xCF3D10`, `+0xCE6430` |
| `RAND_CHALLENGE`, `LIST_CHALLENGE` | | `+0xCF3C30`, `+0xCE61F0` |
| `CREATE_AUGMENT` | `0x2D7AFE4C3A9A323A` | `+0xCF3E20` (`+0x960100`) |
| `PASSIVE_DESCRIPTION` | | `+0xCF3E00` |
| `SET_RARITY` (`+0x30FF76`) | `0x116F0DBCAEB7AA80` | `+0xCF3E80` |

- `+0x95B910(?, id)` (stored with `EQUIP_AUGMENT`): finds the augment in the inventory, takes its
  info's slot kind, and walks the equipped list at `+0x1CF8000` (`inv + 0x2D50`, 0x50 stride)
  for the one in the same slot, then swaps [static, partly read]. That is the **equip with
  auto-unequip of the slot's old item**, exactly our "drop the other one".
- `+0x95BBE0` (stored with `LIST_AUGMENT`, four arguments) filters by slot (0x17, 0x18, 2 are
  slot values) [static, not decoded].
- The augment manager's own code is at `+0x95A000` to `+0x961000`; the inventory's at `+0x51A000`
  to `+0x52C200`; the add that grows the list at `+0x51B6B0` to `+0x51B880` [static].

**Where the scripts that use them live.** Counting the ids in the packages (8-byte matches)
[static]:

| Package | Ids found |
|---|---|
| `core_common` (loaded always) | `CREATE_AUGMENT` 3, `EQUIP_AUGMENT` 3, `LIST_AUGMENT` 24, `GET_AUGMENT` 12, `DESTROY_AUGMENT` 47, `AUGMENT_EQUIPPED` 20, `RAND_AUGMENT_KIND` 12, `SET_RARITY` 2, the properties `AUGMENT_KIND` 30, `AUGMENT_SLOT_KIND` 120, `AUGMENT_STAT_KIND_ONE` 13, `RARITY` 121, `POWER_LEVEL` 48, `LIST_LEGENDARY_REROLL_KINDS` 47, `LOOT_CLASS` 23, `GEAR_KIND` 28 |
| `core_tsu`, `core_iki` | none of the augment ids (`core_iki` one `LOOT_CLASS`) |
| the 34 `m_lm_*` | none of the augment ids; only `GRANT_GEAR` (18 to 200 each) and `m_lm_menu` one `POWER_LEVEL` |

So the **Legends gear logic (creating, rolling, equipping, destroying items) is script code in
`core_common`**, the package every session loads, and the Legends missions only *grant* gear
[static; the counts can include chance matches but the pattern is clear]. Whether that code
*runs* in story mode is a different question: its entry points are Legends menus and mission ends.

### 2.4 Loot in the story

- `CLootTable` / `SLootTableData` (`LOOT_TABLE`, `LOOT_CLASS` with `LootCommon`, `LootUncommon`,
  `LootRare`, `LootAmmo`, `LootHeal`), `CLootNpcsComponent` (looting bodies:
  `CompEventLootNpcsLooted`, `LootWithInteract`), `DROP_LOOT`, `ADD_LOOT_ITEM`,
  `MINIMUM_LOOT_COUNT`, and the NPC flag `AllowDropLoot` 0x40000 (RE-NOTES.md, NPC behaviour
  flags) [static]. The story's body loot is craft items (arrows, supplies): it ends in the adjust
  `+0x8E26C0` from `+0xAA788B` / `+0xAA7D7B` (RE-NOTES.md) [static].
- Hero stats `AmmoLootScale`, `ArrowLootScale`, `LootHeal` scale it [static].
- No code path from the story's body loot to augments was found. The Legends names
  `LegendsGearDrop`, `LegendsPickup` and `GearDropped` are event / sound / UI names [static; guess
  that they are the end-of-match reward screen's].

### 2.5 The save

- The inventory blob (counts in three banks, the story's gear and charms, **and the augment
  list**) is one save object; every setter marks it changed [static]. A load copies it without
  the setters (RE-NOTES.md, "A load copies the banks from the save without the setter").
- Legends' own progress is separate network/profile data (`LegendsTUSSave`, `LegendsAccount`)
  [static, names only]: in Legends, items may come from the server's save, not the local one.
- **Risk:** an augment we add to the story inventory is written into the story save. If the
  story's scripts or UI meet a record they never expect (the gear menu lists gear, the Legends
  menu lists augments), the effect is unknown; if the info table is not loaded in story mode, a
  record pointing into it is read as index-out-of-range (the code guards with `cmp ecx, [rdx+0x58]`
  and falls back to 0, then **reads `[0]`**, which would crash: `+0x95B966` `xor ecx, ecx` then
  `mov esi, [rcx]`). That alone rules out (b) without the probe.

## 3. Options for "kill, drop, pick up, equip or stash"

### (a) Mod-owned inventory: **recommended**

Our own item records and save; the game's items only as **looks** (meshes, the gadget models
we already draw) and its systems only where the mod already writes them.

- **The record:** `{id, slot, kind (the Legends AUGMENTK name), rarity (the game's 7), level
  (Ki, 1..120), perks: up to 3 (Stat1, Stat2, Trait) as {stat name, value}, legendary name}`.
  Data straight from Legends: the kinds, rarity names, the perk names = the game's stat names
  (section 2.2), values from the public list (section 1) until the probe reads the real info
  table.
- **Applying effects** (no game call needed for v1):
  - Katana perks: a multiplier on the hits-to-kill floor (`HitsToKill.h`: the floor times the
    strike's power, up to `bonus`). `MeleeDamageScale +x%` and `DoubleDamageChance` become "the
    floor times (1 + x)" and "a chance for 2 strikes' worth"; `DamageVsOniScale` against Oni
    archetypes (`LegendsEnemies.h` knows them). Pure, selftested.
  - Ghost weapons: the slot holds **which** gadget the torso slot gives and **how many**: the
    count is the game's craft item (kind 15 kunai, 16 smoke, 17 sticky), set through the game's
    own adjust `+0x8E26C0` / setter `+0x52C970` (already found and signature-backed:
    `CraftCountGet`). `KunaiClipSize +1` is "max 3 instead of 2" enforced by us.
  - Legendary ghost weapons (`SmokeBombHeal`, `StickyBombHeal`, `KunaiRegen`, `ResolveGourd`): our
    own effect on the game's throw (heal Jin on a smoke bomb: Resolve/health setters found in
    RE-NOTES.md "Jin's Resolve").
  - Later: the hero stat array (`hero + 0x43A8`), which the game's own systems read for these
    exact effects. Writing it is easy; whether the game recomputes it from charms (and overwrites
    us) is not known: probe first.
- **Save:** `tsushimavr_gear.json` in the game folder (or `%LOCALAPPDATA%\TsushimaVR\gear\<save
  slot>.json`), written on change and on the game's own save event; nothing in the game's save
  changes, so a broken file costs only our gear, never the story.
- **Risks:** low. No game save change, no story flags, no UI. The cost: our effects are ours
  (not the game's exact Legends numbers) until the probe reads the info table.

### (b) Inject Legends augments into Jin's real inventory

- Needs: the info table loaded in story mode (unknown), calling the add (`+0x51B6B0`) and setters
  (`+0x52B8C0` ...), then `EQUIP_AUGMENT`'s `+0x95B910`; and the code that turns equipped
  augments into hero stats must run outside Legends (not found; likely gated by the mode byte).
- **Risks: high.** The records go into the story save (section 2.5); a missing info table
  crashes the equip (`+0x95B966`); the story's gear menu, its charms and the Legends menus share
  this inventory. Reversible only by deleting the records again before every save.

### (c) Hybrid (the path after the beta)

Keep (a)'s records and save as the truth, and let the game do the effects it already does well:
equip the matching **story** gear or charm (the game's `ENSURE_GEAR_EQUIPPED` / gear manager, the
2 + 4 charm slots) and write hero stats for the rest. Augments in the real inventory only if the
probe shows the info table and the stat path are alive in story mode.

### VR interaction (all options)

- **Drops are physical things on the ground.** A killed enemy drops his weapon already
  (`ForeignWeapon*`, force pull for every weapon, the dropped-weapon finder's highlight). A gear
  drop is a **new dynamic entry** in the weapon table (`WeaponObjects.h`, `ObjectKind::Holder`
  for pouches, `Blade` for katanas) with the gadget mesh we already draw (`GadgetCounts.h`,
  torso_gadgets meshes) and the rarity as the highlight's colour (grey, green, blue, purple,
  gold; red cursed). Force pull works on it for free.
- **Pick up, equip, drop the old one.** Grip it; bring it to the matching body slot (the torso
  gadget places, the left hip for a katana): it snaps in, our inventory equips it, and the old
  item **drops at your feet** as a physical thing (so you can change your mind). Bring it to the
  satchel instead: it is stashed (section 4).
- **Reading an item:** hold it and look at it: a small floating card (the floating UI we already
  have) with name, rarity, Ki and perks; a haptic tick per rarity tier.

## 4. Stashing in VR (brainstorm)

| Idea | Feel | Cost | Notes |
|---|---|---|---|
| **Hip satchel** (right hip / small of the back) you put things into with the grip | very physical, fast in a fight | low: a body slot like the torso gadgets, a reach test | limit 6 to 8 items; pulling out shows them one at a time or as a fan |
| Horse saddlebags (the game has a `Saddlebag` gear kind and the horse's craft-item share already) | natural; overflow like Iki's arrows | medium: the horse's pose | "the horse carries the rest" (the game already spills ammo to the horse) |
| **Gear rack at a liberated fortress** | the fortress reward; a place to go back to | medium: a world spot per fortress, laid-out props | ties to FORTRESS.md's take/hold loop: a held fortress gets a rack, its stash shared between racks |
| Shrine / camp chest | classic RPG | medium | fits camps, less physical |
| Wrist menu (look at the left wrist) | quick list, sort, dismantle | medium: UI | best for management, worst for feel |
| Inventory by slot limits (1 katana, 2 ghost, 1 charm worn; satchel N; racks unlimited) | keeps choices meaningful | low | Legends' own five slots |
| Dismantle into a currency (`Essence`-like) at a rack | the Legends loop | low after racks exist | rerolls / reforge later |

**Recommended for the first prototype: the hip satchel**, 6 items, on the right hip, behind the
quiver's arrow-grab spot (the left hip is the katana). Put an item in: it vanishes with a sound
and a haptic. Grip in the satchel with an empty hand: the items fan out in a small arc in front of
the hand (the floating UI's layout), pick one. Full: the satchel refuses (a bump haptic) and the
item stays in hand. Next step: fortress gear racks as the unlimited stash and the place to
dismantle.

## 5. RPG layer v1

- **Rarity tiers** (the game's names): Common, Uncommon, Rare, Epic, Legendary (Cursed and
  Purified later). Colours ours: grey, green, blue, purple, gold.
- **Item level** 1 to 120 like Ki, rising with the fortress tier or the enemy (an Oni drops +10);
  for v1 it only scales the perk values.
- **Perks** (names = the game's stat names, values from Legends' public list for legendaries):

| Slot | v1 perks (stat) | Applied by |
|---|---|---|
| Katana | `MeleeDamageScale` +5..15%; `DoubleDamageChance` 5..20% (Masamune's Edge 20%); `DamageVsOniScale` +10..25% | HitsToKill floor multiplier |
| Kunai | `KunaiClipSize` +1; `KunaiDamage` +x; legendary `KunaiRegen` | our max over the game's count; HitsToKill for kunai kills |
| Smoke bomb | `SmokeBombClipSize` +1; legendary `SmokeBombHeal` (heal on deploy) | max; our heal |
| Sticky bomb | `StickyBombDamageScaleRadius`; legendary `StickyBombHeal` | game's explosion (later) |
| Charm (v2) | `FullHealthHPDmgAmount` (Enjo's Remorse +15% at full health), `ArrowImperviousChance` 15%, `LethalDamageSurvivalChance` | HitsToKill / the damage hook |

- **Rolls:** a drop rolls slot by the enemy's weapon (a swordsman drops a katana or kunai, an
  archer a ranged item later, a brute a sticky bomb), rarity by a table (60 / 25 / 10 / 4 / 1 %,
  Oni shifted up one tier), then 1 perk (Common, Uncommon), 2 (Rare, Epic), 3 with a named
  legendary (Legendary). Only one legendary equipped (`LegendaryEquipCount` 1), as in Legends.
- **Save format** (`tsushimavr_gear.json`, versioned):

```json
{ "version": 1, "next_id": 42,
  "equipped": { "katana": 7, "ghost1": 12, "ghost2": 0, "charm": 0 },
  "satchel": [ 15, 21 ],
  "items": [ { "id": 7, "slot": "katana", "kind": "MeleeCrit", "name": "Masamune's Edge",
               "rarity": "Legendary", "level": 60,
               "perks": [ { "stat": "DoubleDamageChance", "value": 0.20 } ] } ] }
```

  Id 0 is "the game's own" (Jin's katana, the game's kunai), so an empty or missing file means
  vanilla.

## 6. The beta slice (Fri 2026-12-18)

Smallest playable: **enemies drop a kunai pouch, a smoke-bomb pouch or a katana with a rarity and
one perk; pick it up into its body slot and the old one drops; a hip satchel holds 6; all saved.**
Off without `gear.txt` (a development switch, in the launcher list and `tools/uninstall.ps1`). (Planned so; as built, section 8: on with no file, and shipped `on`.)

| Step | What | Where | Est. |
|---|---|---|---|
| 0 | **Probe** (`gear.txt probe`): log the augment list (`inv+0x2D50/0x2D58`, each record's 0x50 bytes), `[[+0x34EA180]+0x28]` and its tables' counts (`+0x58`, `+0x68`), the hero stats 120, 40, 105, 186, 224 each 10 s; once in story, once after a Legends match if the owner plays one. Read only | `GearProbe` in `CameraProbe.cpp` | 0.5 d |
| 1 | `Gear.h` (pure): item, rarity, perks, rolls, the JSON save, the slot rules; `gear_selftest` | `src/game/Gear.h` | 1 d |
| 2 | Drops: on an enemy's death (the hooks the hits-to-kill and ragdoll code already have), roll; spawn a pickup as a dynamic weapon-table entry with the gadget mesh / a katana mesh and a rarity highlight | `GearGame.cpp`, `WeaponObjects.h` | 1 d |
| 3 | Equip by body slot: a gadget brought to the torso gadget place swaps (the count through the game's setter, the old pouch dropped as a pickup); a katana brought to the hip swaps the **perk** (the mesh stays Jin's in v1) | `TorsoGadgets.h`, `NativeDraw.h` hooks | 1 d |
| 4 | Effects: the katana perk in the HitsToKill floor; the clip sizes as our max | `HitsToKill.h` | 0.5 d |
| 5 | Hip satchel: put in, take out (the fan), limit 6, refusal haptic; the item card on look | new `Satchel.h` + floating UI | 1 d |
| 6 | Headset test, tuning, the TEST-SHEET rows | | 0.5 d |

About **5.5 days**; Wed 12-09 to Fri 12-18 leaves room for one test cycle. Cut order if short:
the satchel's fan (take out the last put in), then katana drops (gadgets only).

## 7. Risks and open questions

- **The game's save**: none with (a); high with (b) (section 2.5).
- **Gadget counts vs our slots**: the game refills and spends kunai / bombs itself (scripts,
  rewards, the horse's share). Our "max" fights the game's own max (`hero + 0x40D8 + kind * 4`);
  v1 should clamp after every change the count hook already logs.
- **Is Jin able to throw a gadget he has not unlocked?** RE-NOTES.md: the game only offers a
  quick-fire tool whose ability Jin has. Early in a new game (no new story yet) a kunai drop may
  not be throwable; the slice must check `+0x8E7EF0` and say so on the item card.
- **Katana looks**: Legends katanas are stance kinds, not separate meshes in the gear kinds; a
  "new katana" in v1 is a perk and a highlight, not a new blade.
- **Open**: which mode the byte `+0x1D865F8 == 1` is; the 0xF0 info record's layout; whether
  `[+0x34EA180]+0x28` exists in story mode; whether the hero stat array is recomputed from
  charms (writing it is the cheap path to the game's own effects). The probe answers the first
  three in one session.

## 8. Built: the beta slice (feat/gear-slice, 2026-12-09)

Architecture (a), not yet tried in the headset. `gear.txt`: on with no file (shipped `on`),
`off`, `probe`. Code: `src/game/Gear.h` (pure, `gear_selftest`), `src/game/GearGame.cpp`,
glue in `CameraProbe.cpp` (`DriveGear`, the force pull's dynamic entries, the count setter's
hook) and `RealHit.cpp` (`StrikeFloor`).

- **Drops**: an enemy within 30 m who leaves the world's living-foe list with no health rolls
  by his hits-to-kill class (normal 15 %, brute / elite 35 %, Oni 60 %, boss 100 %; Oni and
  bosses one rarity better). Kunai pouch, smoke-bomb pouch or katana, one perk (section 5).
- **Looks**: the mod's own gadget meshes tinted by rarity (grey, green, blue, purple, gold):
  the kunai pair, the smoke bomb. They are hidden behind the game's surfaces with
  `game_depth.txt` (shipped), as the torso gadgets are; the highlight and the marker stay over
  everything, by design. The weapon finder lights and marks them; the force pull takes them.
- **A katana is the game's own blade** (`src/game/GearLook.h`, feat/gear-katana-visual): the
  dead enemy's own sword when he had one (`enemy_weapons.txt take`, shipped, follows it), else
  a loose sword within 3 m; the item rides on it. The game draws it (mesh, light, shadow,
  depth), and a grip or the force pull takes it as any enemy weapon (ForeignWeapon.h); its
  highlight and finder marker take the rarity's colour (`shaders/highlight.hlsl` hue). Let it go
  at the katana's hilt or the left hip: the perk is equipped (the enemy's blade falls, an
  enemy weapon again); at the satchel: stashed; elsewhere it lies on the blade. Fallbacks, to
  the old marker (a kunai blade at 2.2x): no `take`, no sword of his and none near (1.5 s
  wait for his to be followed), his sword kept in his dead hand 5 s, or the blade despawned.
  A give-back (a swap, a refusal) rides a loose sword within 1.5 m, else the marker. Every
  choice is logged: `gear: look of ...`.
- **Equip**: let go at the body slot (kunai: the left forearm's kunai place; smoke: over the
  right shoulder; either pouch: the sticky bomb's place on the right chest; katana: its hilt
  or the left hip). The old item drops at Jin's feet. A pouch fills his count to the game's
  most plus its clip perk; the count setter keeps that over the game's refills. A pouch for a
  gadget he has not unlocked (his most 0) is refused with a bump and drops.
- **Satchel**: let go at the right hip behind the quiver (belt -20, -17, -4 cm) to stash; 6
  max (full: a bump, it drops). Grip there with an empty hand: the last one comes out. The fan
  was cut; no item card yet.
- **Save**: `tsushimavr_gear.json` in the game folder, written by the control thread after a
  change (temp + rename); a broken file is set aside as `.json.bad`. Ground pickups are not
  saved (they last 15 min, 12 at most).
- **The probe** logs `gear probe:` lines every 10 s: the augment list, the info tables, the
  mode byte, Jin's stats and his gadget most.

## Sources

- gamepressure.com/ghost-of-tsushima/rewards/zf11454
- thesixthaxis.com/2020/10/23/ghost-of-tsushima-legends-legendary-items-list/
- thesixthaxis.com/2020/10/24/ghost-of-tsushima-legends-gear-xp-farming-guide/
- twinfinite.net/?p=621885; twinfinite.net/guides/ghost-of-tsushima-legends-tips-tricks/2/
- laggygaming.com/ghost-of-tsushima/gear-mastery-system/; laggygaming.com/ghost-of-tsushima/cursed-gear/
- gamertweak.com/ghost-of-tsushima-legends-all-legendary-item-guide
- kotaku.com/how-to-quickly-level-up-in-ghost-of-tsushima-s-co-op-mo-1845462414
- gamingbolt.com/ghost-of-tsushima-patch-1-15-tweaks-gear-drops-for-legends-multiplayer
- blog.playstation.com/2020/10/05/ghost-of-tsushima-legends-and-new-game-out-october-16/
- blog.playstation.com/2020/10/16/7-essential-gameplay-tips-for-ghost-of-tsushima-legends-out-today/
- blog.playstation.com/2022/03/18/ghost-of-tsushima-legends-finding-the-fun-in-multiplayer/
- blog.hyperx.com/article/11073/the-max-level-in-ghost-of-tsushima-legends
- thegamer.com/ghost-of-tsushima-legends-honor-essence-farming/
- ghostoftsushima.wiki.fextralife.com/Ronin+Abilities+and+Perks; /Omamori+Charms; /Crafting; /Baku+the+Voiceless
- gamerant.com/ghost-of-tsushima-legends-best-techniques-of-classes/
- samurai-gamers.com/ghost-of-tsushima/upgrade-materials-guide/
- redbull.com/gb-en/ghost-of-tsushima-stealth-gadgets-weapons-guide
- gamingbolt.com/ghost-of-tsushima-guide-all-ghost-weapons-and-upgrades
