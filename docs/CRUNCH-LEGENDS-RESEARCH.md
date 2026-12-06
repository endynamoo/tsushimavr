# Legends content for the open world (Big Crunch spike 3)

Research spike 3 of docs/BIG-CRUNCH-0.2.md (branch `docs/big-crunch`), for step 0.2d: what the single-player open world can use from Legends mode. 2026-12-05.

**Method.** Everything here is [static]: pefile and capstone on a scratch copy of the pinned
exe, plus the names of files in the game's archives (from the copies unpacked earlier for
docs/ASSET-PIPELINE.md) and the readable names inside them. Nothing was run in the game.
No game data is in this repository; only names, addresses and method. Addresses are offsets
in the image, as in RE-NOTES.md. Script property and native addresses come from the
registrar's descriptors (RE-NOTES.md, "The script VM's natives"); where a descriptor's
function was read by a heuristic parser, the "shift by one" doubt applies and it is marked
*(fn: medium)*.

Confidence: **high** = read in code and consistent from two sides; **medium** = read in code,
the meaning inferred; **low** = a name or a guess, nothing more.

## Summary

1. **Legends is not a separate game or archive.** It is one exe, one shared archive set
   (`cache_pc/psarc/gapack_*`), and a **mode** switch. Its content is spread through the same
   packages as the story: meshes in `gapack_meshes`, mission packages `m_lm_*.sprig` in the
   mission archive, task trees and class upgrades in `game.sprig`, which the story loads too.
2. **Legends missions are on the story's islands.** The mission catalogue is split by world:
   `tsu`, `iki` and `raid_a`. Only the raid (Iyo, `m_lm_raid_a_*`) is a world of its own.
   Survival, story and team-fight maps are places on Tsushima and Iki with Legends set
   dressing streamed in by their mission package.
3. **Oni and spirit enemies are ordinary archetypes** in the one 82-entry table the open
   world uses (AnimalKind.h): flag 0x8000 marks them. Their meshes (Mongol bodies plus oni
   masks and hair) sit in the shared mesh archive. The game can change a character's
   archetype at runtime (`+0x69DE50`), and that reloads its archetype data.
4. **Classes are a field on Jin.** `CHero+0x4080` holds the Legends class; it is -1 in the
   story. The four classes are Warrior (Samurai), Hunter, Strategist (Ronin) and Assassin.
   Their role abilities and ultimates are code in the shared exe, gated by that field and by
   "IsLegends" conditions in data.
5. **Recommendation:** in 0.2d, make Legends-style **loadouts from the story's own gear**
   (our own perks on top), and treat Oni enemies and Legends abilities as two **live probes**
   (below), not as plan items. Do not try to enter Legends mode or load the raid world.

## 1. How Legends mode is loaded

### The mode

| What | Where | Confidence |
|---|---|---|
| Game mode byte: 1 = Legends (2 = another mode, not named) | `+0x1D865F8` | medium |
| "Is Legends" (`cmp byte [+0x1D865F8], 1`) | `+0x59A960`; mode 2: `+0x59A970` | high |
| Sound package chosen by mode: `legends_mode_sound.sprig` or `single_player_sound.sprig` | `+0x5B7499..+0x5B74BC` (calls `+0x59A960`) | high |
| `REQUEST_ENTER_LEGENDS_MODE` (native) | `+0xCFA250` -> `+0x86B9E0` | high (fn), medium (meaning) |
| `legends_mode` script global (getter) | `+0xBF8C30` reads `+0x180AF34` | medium *(fn: medium)* |
| `LEGENDS_AVAILABILITY_STATE`, `LEGENDS_ARENA_LOCAL`, `LEGENDS_MODE_DIFFICULTY` | getters `+0xBF78B0`, `+0xBF7C00`, `+0xBF8C00` read bytes/ints at `+0x34D8794`, `+0x34D8795`, `+0x34D8798` | medium *(fn: medium)* |
| Restart flags (RE-NOTES "The clock"): 0x4 LegendsMissionAbandoned, 0x40 ForceLegendsTrainer, 0x200 ReplayLegendsMission, 0x800 TriggerDevLoadout | names at `+0x8320A0` | high (names) |

- No direct write to the mode byte was found (no `mov byte [rip]` to it); it is set through
  a pointer or a block copy. `+0x86B9E0` only acts when the mode is **already** Legends
  (it sets `[obj+0x145]` and calls `+0x55BE50`); the function after it, `+0x86BA30`, acts only
  when it is not. So entering Legends is a session restart into the other mode, not a load
  inside the story session.
- The exe ties Legends to an online account: "Legends mode unavailable for the current
  user, boot to title in an attempt to recover", "Unable to complete sign-in flow, wait for
  player to enter Legends manually", matchmaking, `LegendsTUSSave` (the class progress is
  saved online), "Failed to load legends savedata". **Not something the mod should drive.**

### Worlds and packages

- Archives: `cache_pc/psarc/` holds only `gapack_bitmaps_*`, `gapack_meshes`, `gapack_misc_*`,
  `lang_*_audio`, `music_*`. **No Legends-only archive.**
- Mission catalogue packages: `game_missions_all`, `game_missions_tsu`, `game_missions_iki`,
  `game_missions_raid_a`.sprig (listed together in `game.sprig`). The task roots in
  `game.sprig`: `t_root_legends_mode_tsu_missions`, `t_root_legends_mode_iki_missions`,
  `t_root_legends_mode_raid_a_missions`, `t_root_legends_mode_tsu_general`. So Legends
  missions are assigned to the worlds `tsu` and `iki` (the story's), and `raid_a` (the Iyo
  raid only). Confidence: medium (from names; the world of each single mission was not read).
- Story chapters are tasks `t_legends_izuhara`, `t_legends_toyotama`, `t_legends_kamiagata`:
  the three provinces of the story map.
- **The 34 Legends mission packages** (`gapack_misc_m`, prefix `m_lm_`):
  - Survival: `4p_survival_01..06`, `4p_survival_01_nm_a`.
  - Story missions: `tengu`, `hwacha`, `boats`, `shieldman`, `invisible_enemies`,
    `soul_link`, `spirit_arrow`, `radial_boon`, `hero_attunement`, `training`, `menu`.
  - Team fight: `teamfight_01..04`.
  - Raid trials: `trials_village`, `_ridge`, `_overlook`, `_obelisk`, `_fortress_front`,
    `_fortress_mid`, `_blood_ritual`, `_boss`.
  - Raid: `raid_a_01..03`, `raid_a_01_nm`.
  - Each is 1 to 10 MB: mission data, scripts and set dressing, not terrain. The terrain is
    the world's.
- Legends set dressing in the shared mesh archive: 47 `lm_*` meshes (blood vines, roots, the
  survival vine gate, Legends trees), `bridge_legends_b_jp`, `building_castle_tenshu_a_legends`,
  23 `iyo_*` meshes (the raid boss).
- `core_common.sprig` (shared by both modes) contains `is_in_legends_mode()`: common scripts
  branch on the mode.

## 2. Can the open world load or spawn Legends enemies?

### The archetype table is shared

The table the open world uses (`src/game/AnimalKind.h`, names `+0x17CA5F0`, flags
`+0x1821E80`) already includes the Legends enemies. By the flags (high confidence for the
values, medium for the bit names):

| # | Archetype | Flags | Notes |
|---|---|---|---|
| 51 | OniBrute | 0x04008031 | |
| 52 | OniShieldman | 0x04008025 | |
| 53 | Crowmaster | 0x04008025 | |
| 54 | OniDog | 0x12008022 | animal, pack (AnimalKind: hostile) |
| 55 | UnaThrall | 0x04008025 | |
| 56 | Una | 0x04080025 | no 0x8000; 0x80000 as Ronin (13 Samurai has 0x40000) |
| 57 | Uchitsune | 0x04008025 | |
| 63 | OniLord | 0x04008025 | |
| 64 | OniArcher | 0x04008049 | archer bits as Archer (3) |
| 65 | OniBerserker | 0x04008025 | |
| 70-73 | OniBruteElite, OniShieldmanElite, OniLordElite, OniArcherElite | + 0x00400000 | 0x400000 = elite |

**0x8000 is the Oni/Legends bit**: set on these and on no story archetype. (Iki's own
specials, WeaponMaster, Shaman, BloodBrute, IkiFinalBoss, carry 0x4000.)

- **Archetype data**: `+0xB60FD0(id)` returns `[[+0x35044E0] + 0x80][id]` for id up to 0x51,
  or -1. `+0x35044E0` is one data object, set by its load hook `+0xB61090` (store at
  `+0xB610AC`) and cleared at `+0xB610F9`. One registry for all 82, so the Oni rows are
  very likely filled in the story too (medium; **probe P1** checks it).
- **Changing an archetype at runtime is a game feature**: `SetArchetype` `+0x69DE50`
  (already in `Signatures.h`) writes `+0x3E84`, reloads the data pointer `+0x3FE8` from
  `+0xB60FD0`, and moves the character between the archetype's groups in its component at
  `+0x16F8` (`+0xA2EFF0`, `+0xACDC70` out, `+0xACBB30` in); Shaman (0x4A) gets extra work.
  Scripts reach it through the `archetype` property (descriptor `+0x185E8A0`, getter
  `+0xBF8820` *(fn: medium)*); `archetype_sets` / `IS_IN_ARCHETYPE_SET` (`+0xCFE290` ->
  `+0x691990`) test sets of them.
- **Meshes**: the Oni look is Mongol bodies plus parts in the shared mesh archive
  (`mongols_melee_oni_mask_01/02`, `mongols_heavy_oni_mask`, `mongols_heavy_oni_hair`,
  `mongols_legends_bust`, `mongols_heavy_01_legends_bust`). The character **prefabs** that
  put those parts together could not be located: the packages' names are hashed. The Oni
  spawn tasks (`t_roadblock_x1_oni_brutes`, `t_fort_x2_oni_lord`, `t_caravan_x3_oni_dogs`,
  ...) are in `game.sprig`, but their spawners are almost certainly in the `m_lm_*` mission
  packages, which the story never streams.

### Spawn pools

The systemic manager (RE-NOTES.md "Open-world spawns") spawns groups that the game's data
gives each pool; a pool has a kind (`+0x20`, not decoded) and streams its group before it
spawns (states 4 and 5, `+0x9FD038`). Nothing in it reads the mode or the archetype: a
pool is as Legends-capable as its group's prefab. There is no pool whose group is an Oni,
and we know of no way to give a pool a new group. **Not reachable as is** (medium).

### Streaming a Legends package in the story

No path found. The exe names one mission package directly (`m_lm_training.sprig`, at
`+0x99F847`, a name compare, not a load), and the sound package switch above is chosen by
the mode, not by request. Loading an `m_lm_*` package in the story would need the mission
system's own loader, which was not traced. **Not reachable** (low confidence that it is
impossible; high that it is costly).

### Reachable / not reachable

| Content | Reachable from the open world? | Confidence |
|---|---|---|
| Oni archetype numbers, flags, data | yes (shared table, shared registry) | high / medium (data loaded) |
| Oni behaviour on a story enemy (SetArchetype) | probably: a supported runtime change | medium; probe P2 |
| Oni look (masks, hair) | no prefab path; meshes exist | low |
| Oni spawned by the systemic pools | no | medium |
| Legends mission packages (`m_lm_*`) | no | medium |
| Survival / story / team-fight places | the places yes (same islands), the Legends dressing no | medium |
| The raid (Iyo, world `raid_a`) | no | high |

## 3. Classes, abilities and gear as loadouts

### What the classes are

- **Names**: the flags-to-name function `+0x82AF10` gives 0x1 Warrior, 0x2 Hunter,
  0x4 Strategist, 0x8 Assassin, 0xF Roles, 0x10 Story, 0x20 Adventurer, 0x30 Legend,
  0x40 RaidWorld, 0x80 Mastery, 0x100 Teamfight (high). Strategist is the Ronin class,
  Warrior the Samurai.
- **Jin's class**: `LEGENDS_MODE_ARCHETYPE` is a property at **`CHero+0x4080`** (descriptor
  `+0x1862398`). It is set to -1 in the hero's constructor (`+0x8DEF45`; also `+0xB7716C`
  in the horse's), written by a script setter at `+0xCF9398`, and read by `+0x8EED60`: if
  `[hero+0x4070]` is set and the class is not -1, that is the class; else, for the local
  hero (`[+0x34DBC30]`), it asks `+0x522CF0(+0x1CF52B0)`, very likely the Legends profile.
  High for the field and the -1; medium for the profile.
- **Upgrades**: `+0x8EF140` (bound to `APPLY_LEGENDS_ARCHETYPE_UPGRADES` *(fn: medium)*)
  asks the Legends manager (`[+0x34D89A0]`, `+0x865FA0`) with the class from `+0x8EED60`.
  The upgrade tasks are in `game.sprig`: task groups
  `tgrp_legends_archetype_{warrior,hunter,strategist,assassin}_upgrades`, 16
  `legarchuptask_<class>_<tier>_<n>` each. Data, not code.
- **Abilities and ultimates** (names in the exe): role abilities `RoleAbilityHealburst`,
  `RoleAbilityVanish`,
  `RoleAbilityVampsword`, `RoleAbilityHuntershot`; ultimates `UltimateBrutalStance`,
  `UltimateShadowstep`, `UltimateHighmoon`, `UltimateStrategist`, `UltimateFlurry` and
  **`UltimateFlurrySinglePlayer`** (a single-player variant exists; who uses it was not
  found). Tuning names: `HunterShotRadiusScale`, `AssassinDamageScale`,
  `ChainAssassinationTargets`, `RoleAbilityCooldownReduction`, `UltimateGain*`. Script
  natives: `IS_ASSASSIN_WEAPON` (`+0xBF79D0`), `ASSASSIN_GADGET_AVAILABLE` (`+0xBF81E0`),
  `ASSASSIN_GADGET_EQUIPPED` (`+0xBF9560`), `BEST_ASSASSIN_GADGET` (`+0xCE9F00`),
  `IS_IN_HUNTER_SHOT` (`+0x8763A0`), all *(fn: medium)*. Conditions `IsLegends` /
  `IsNotLegends` and `IsSpiritBow` are in a name table (no direct code reference): data
  can gate any ability on the mode.
- **Gear**: Legends gear is item data with Legends-only systems (power level, cursed and
  purified gear, reforging, `LegendaryCharm01..05`, the online save). Class armour meshes in
  the shared archive: `hero_samurai_armor_legends_{ash,blood,ink}`,
  `hero_ghost_armor_legend_{raid,volcanic}`, `hero_offbattle_legends_*`,
  `hero_kamakura_helmet_crest_legend`; the `Hunter01..17`, `Assassin01..24`,
  `HunterRaid01..`, `AssassinRaid01..` skin names.
- **Dev loadouts**: `TESTER_LOADOUT` objects (`CTesterLoadout`, the data object's load hook
  `+0x992970`), `INCLUDE_TESTER_LOADOUT` (`+0xCFF2C0` -> `+0x973C20`), `ADD_TESTER_LOADOUT`
  (a list property at 0x6B0) and the restart flag 0x800 TriggerDevLoadout (also
  `TriggerDevWarpOrUwarpLoadout`). A shipping build keeps the machinery; whether any tester
  loadout data ships was not checked. Low.

### Can they be granted in the story?

- **Legends class (field `CHero+0x4080`)**: writable, but the abilities behind it also need
  the role-ability input path, the ultimate meter, the Legends manager's upgrade rows and
  data gated by `IsLegends`. Setting the field in the story is a probe (P3), not a plan.
  Low confidence that it does anything useful; medium that it does not crash (the getter
  handles any value but -1 by returning it).
- **Legends gear**: tied to the online Legends save and its gear systems. Not reachable.
- **Loadouts from story gear**: the story's own armour sets, charms, ghost weapons and
  techniques are already the game's (spike 1 covers how they are unlocked and granted).
  **Reachable**: this is the 0.2d path.

## 4. Recommended use for 0.2d

1. **Loadouts, not Legends classes.** Four VR "classes" built from story gear and our own
   systems, named after the Legends roles so players recognise them:
   - Samurai: heavy armour, stances, the mod's posture and block work (Damage.h, Clash.h).
   - Hunter: the bow set, the mod's VR bow and arrow assist (BowPhysics, ArrowAssist).
   - Ronin: healing (the gourd, TorsoGadgets), allies from freed villages (0.2c).
   - Assassin: the tanto, kunai, smoke, sneak work (TANTO.md, SNEAK.md).
   Unlocked by freeing regions (the plan's progression). Each is a set of game items plus
   mod settings; no Legends data needed. On the war table it is a rack to pick from.
2. **Oni as a late "spirit raid" variant, only if P1 and P2 pass.** A raid on a freed
   village where some attackers are turned Oni by `SetArchetype` after they spawn. They
   will look like Mongols (no masks) unless a prefab path turns up; a red light or our own
   VR overlay could carry the theme. If P2 fails, drop Oni from 0.2.
3. **Legends places as defence sites.** The survival and story maps are spots on the
   islands. Read their positions (live, from a Legends session once, or from the mission
   data later) and use them as hand-made raid or ambush sites (the plan's "our own
   locations").
4. **Do not** enter Legends mode from the mod, load `m_lm_*` packages, or touch the raid
   world: online sign-in, a separate save and a session restart, for content we cannot keep.

## 5. Live probes (next session, read-only first)

- **P1, Oni data in the story**: with the census on, read `[[+0x35044E0] + 0x80][i]` for i =
  51..57, 63..65, 70..73 and log non-null. Done when: all non-null in a story save (Oni
  usable) or any null (stop).
- **P2, one Oni by SetArchetype**: on a systemic Brute (10), call `+0x69DE50(brute, 51)`
  (OniBrute) from a debug key; watch the census, its attacks and its health; then a
  Shieldman (1) to 52. Done when: it fights without a crash for a whole bout. Record it
  (record-every-test).
- **P3, Jin's class field**: write 0..3 to `CHero+0x4080` with `[+0x4070]` set, log what
  `+0x8EED60` returns, press the role-ability input. Expect nothing; done when the result is
  logged. Undo by writing -1.
- **P4, where the arenas are**: if the owner has Legends access, log Jin's position at each
  survival map's start (no mod hooks in Legends otherwise).

## Not done

- The mission system's package loader (how a mission streams its `m_lm_*` package).
- Which world each single `m_lm_*` mission uses (only the catalogue's split is known).
- Prefabs: which package defines the Oni characters' prefabs (hashed names).
- `pool+0x20` (the pool's kind) and how a pool's group is chosen.
- Who calls `UltimateFlurrySinglePlayer`.
