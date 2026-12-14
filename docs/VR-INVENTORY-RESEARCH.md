# The VR inventory: taking over the game's gear menu from our VR menu (research, 2026-12-14)

Branch `research/vr-inventory` (from `test/beta`, bf0eaa4c). **Research only: no feature code.**
Target: the beta, Fri 2026-12-18.

**Status (2026-12-14, branch `feat/vr-inventory`): the Friday version (section 5, tasks 1-5) is
built, untested in the headset.** `inventory.txt` (shipped `on`; `game`, `probe`, `off`);
`GameInventory.h` + `GameInventoryGame.cpp` (the snapshot, followed from the setters' code);
the Equipment page (`InGameMenuEquipment.h`: Worn, Satchel, item, Take off, Gadgets & ammo,
Materials, the game's gear, links to the jutsu and loadout pages); wear, stash and drop through
`gear::RequestFromMenu` on the game's thread; the Gear tab (screen 32 focused) sent to our page
by one B and `ingamemenu::OpenPage`; `kMaxPages` 7. Also from 1.4: `items.txt` now hooks the slot
table's setter `+0x52D770` too (a piece never acquired is kept out of the slot table; the chest
is let through into an empty slot so the body keeps one after a load).

The owner (2026-12-14): "The next thing I want to research is how we can override the single
player inventory system for our VR menu inventory system, and that would be nice to get into
beta." Also: "finish the VR menu equipment and war table systems. They work very well for the
framework structure that they already have." A jutsu loadout and a samurai creator are planned
for the same menu.

Tags: **[static]** read in the pinned exe (v1053.9.1110.1020, `build/gamebuilds/steam-26564530`,
a copy in a scratch folder, pefile + capstone); **[live]** seen in `tsushimavr.log` (the game
folder, read only; this morning's session, 09:18 to 09:29); **[doc]** an earlier note of ours
(named); **[guess]** inferred. Clean room: no other mod's code or data; no game data in the repo.
Offsets are RVAs.

## Short answer

- **The game's inventory is one static object, `+0x1CF52B0` (~0x91330 bytes), saved whole**
  [doc + static]. Everything the gear menu shows is in it: craft counts (ammo, gadgets,
  crafting materials and **Supplies**, the currency, all one enum of 48 kinds), and a gear bank
  (story `+0xE70`, Legends `+0x3160`) with **what is equipped in each of 25 gear slots**, an
  acquired byte, a dye and a tier per gear kind (section 1). Every setter marks the save changed.
- **The equip path is native and found** [static, high]: `Equip +0x8DDD00(instance, on, slot,
  writeInventory)` checks the slot is enabled and the kind fits it, takes off what was there,
  writes the slot table through `+0x52D770(inventory, slot, kind)` and posts the "gear changed"
  event 0x23A. `+0x8E20F0` walks all 25 slots and equips Jin **from** the slot table (spawns,
  loads, loadouts). The game's Gear tab is script (no native list or cursor, GAME-MENU.md) that
  reaches these natives through `EQUIP_COSMETIC`, `SET_EQUIPPED`, `ENSURE_GEAR_EQUIPPED` and the
  like. **Nothing is known to happen only in the menu's code**, apart from "new" badges and the
  menu's own trainers (section 2.3).
- **The mod already has most of the pieces** (section 3): the in-game VR menu with its pages
  (`InGameMenu.h`, `AddPage`), a read-only **Equipment placeholder page**, the mod-owned gear
  inventory with equip slots and a 6-item satchel (`Gear.h`, `tsushimavr_gear.json`), per-save
  equipment records (`Equipment.h`, `TsushimaVR Equipment\<hash>.equip`), the game's grants and
  item notices blocked at the source (`items.txt`), the war table page, and the menu button that
  never sends START.
- **Recommended design: a view and controller, not a second truth** (section 4). The game's
  inventory stays the truth for the game's items (counts, Supplies, weapons, tools, what the
  game's slots hold); the mod's records stay the truth for mod items (Legends gear, armour
  loot, enemy weapons, later the jutsu loadout and the creator's look). The VR inventory reads
  both and writes each only through its owner's path. No mirroring, so nothing can drift.
- **The Friday version** (section 5): an Inventory page that replaces the Equipment placeholder.
  It shows the game's counts and slots read only, lets you equip and stash the mod's own gear from
  the menu, and sends the game's Gear tab to our page. No writes to the game's save. Five tasks,
  about 1.5 to 2 days for one agent. Equipping the game's own gear (save writes, with a backup)
  and a physical or grid inventory wait for after the beta.

## 1. The game's inventory model

### 1.1 Where things live

| What | Where | Read / write | Tag |
|---|---|---|---|
| The inventory | static `+0x1CF52B0`, ~0x91330 bytes; the save's dirty flags `+0x91318..+0x91324`, then `+0x525AB0` | saved whole with the slot | [doc ITEMS-AND-INVENTORY.md 2.1, LEGENDS-GEAR.md 2.1] |
| Craft counts (CIK, 48 kinds) | bank by the byte `+0x1D865F8` (`+0xC50`, `+0x2F40`, `+0x4AE0`); Jin's count `bank + 8 + kind*4`, the horse's `bank + 0x114 + kind*4` | getter `+0x8E3B80`, setter `+0x52C970`, adjust `+0x8E26C0` (pickups, buys, rewards, scripts) | [doc RE-NOTES.md "Arrows, darts and bombs"; GadgetCounts.h] |
| Jin's maximum per CIK | hero `+0x40D8 + kind*4` (0: not unlocked) | read | [doc] |
| **Gear bank** (story `inv + 0xE70`, Legends `inv + 0x3160`, picked by `+0x59A960`) | see 1.2 | setters below | [static, this note] |
| Legends augments | `inv + 0x2D50` / `+0x2D58`, 0x50 each | setters `+0x52B8C0..` | [doc LEGENDS-GEAR.md 2.2] |
| The gear's live objects | gear manager `+0x34D9050`, 336 kinds, instances (`+0x110` slot, `+0x130` tier, `+0x138` dye) | `+0x8DAAF0` find by kind, `+0x8DAA80` find by slot | [doc ARMOUR.md 2] |
| Item state as tasks | `cosmetic_*`, `guptask_<set>_upgrade_NN`, `t_train_*`, `huptask_*` | the task graph | [doc STORY-STAMP.md] |

**The craft item kinds (CIK)**, read from the name table at `.data +0x17C0540` [static]:
0..5 arrows (`ArrowNormal`, `Fire`, `Heavy`, `Piercing`, `Explosive`, `Spirit`), 6..9 darts,
10..18 bombs and throwables (`AmmoFlashBomb`, `Noisemaker`, `Bell`, `FireBomb`, `ConcussionBomb`,
`AmmoThrowingDagger` 15 = kunai, `AmmoSmokeBomb` 16, `AmmoStickyBomb` 17, `AmmoFireBlade`),
19..41 the crafting materials (`IngredCoreBamboo`, `Gunpowder`, `Oil`, `Ore`, `Toxin`,
`IngredUpgrade*` hides, bone, cloth, feather, gold, steel, herb, sinew, silver, talon, venom,
`IngredCoreLinen`, `Leather`, `Silk`, `Yew`, `WaxTree`), **42 `Supplies`** (the currency),
43 `Hide`, 44 `Flowers` (the dye currency), 45 `TestItem`, 46 `SurvivalCurrency`,
47 `NGPFlowers`. After 47 the table goes on with reward kinds (`GoldMission`, `Warcamp`,
`Haiku`, `Donation` ...), which are not counts. **So one read covers ammo, gadgets, materials
and money.**

### 1.2 The gear bank (new, [static, high])

Read from the four inventory setters and the slot walker:

| Bank offset | What | Setter |
|---|---|---|
| `+0x00 + slot*4` | **the equipped gear kind in each slot**, `GEARSLOTK` 0..24 (-1: empty) | `+0x52D770(inv, slot, kind)` |
| `+0x64 + kind` | acquired (byte per `GEARK`, 336) | `+0x52D5D0(inv, kind, value, flag)` (SetGearAcquired; hooked by `items.txt`) |
| `+0x710 + kind*8` | the dye (cosmetic id, u64; -1 the default) | `+0x52CD90` (from SetCosmetic `+0x8DE560`) |
| `+0x1190 + kind*4` | the tier | `+0x52CE50` (from SetTier `+0x8DD7E0`) |
| `+0x16D0 + kind*4` | a per-kind int, zeroed by the grant pass | `+0x52D8C0` [what: guess, a "new" marker] |
| `inv + 0x2600 + kind` (Legends `+0x48F0`) | a per-kind byte | `+0x52D830` [guess: seen / new badge] |

Every setter compares first and returns if nothing changes; otherwise it writes, marks the save
changed and (for some) posts an event. The 25 slots (`GEARSLOTK`, ARMOUR.md): ArmorHead,
ArmorMaskHalf, ArmorMaskFull, ArmorChest, ArmorAcc1..6 (charms), WeaponAssassin, WeaponSword,
WeaponBow, Grapple, Ultimate, Quiver, ToolBag, Saya, SayaTanto, QuickFire, Banner, Saddle,
Saddlebag, RoleAbility, MissionAbility. `+0x8E20F0` loops `0..0x19` over exactly these.

### 1.3 How items are changed

- **Equip `+0x8DDD00(instance, bool on, int slot, bool writeInventory)`** [static, high]. 16
  callers: the task property pass (`+0x6C942E`), the tester-loadout / script natives
  (`+0x9715A1` in `+0x9712E0`), the slot walker `+0x8E20F0`, itself (taking the old piece off),
  the gear manager (`+0x8DA300..`), and a cluster at `+0x71BFA0` / `+0x725B50` [what: unknown].
  On equip it:
  1. checks the slot is enabled (a byte per slot: charm slots open as the story goes,
     `ENABLE_GEAR_SLOT_ON_COMPLETE`) and that the kind may go in that slot (a mask per kind);
  2. takes off whatever was in the slot;
  3. for the local hero (`+0x8E8A30`) with `writeInventory`, writes the slot table through
     `+0x52D770`;
  4. refreshes the actor's look (`+0x8DC9D0`, via `+0x590520`) and posts event 0x23A at
     `+0x8DE043` and through `+0x8D5CD0` at `+0x8DE3D9`. **SetGearAcquired posts the same event
     0x23A** (`+0x52D687`).
- **Equip from the inventory `+0x8E20F0`** [static, high]: for each of the 25 slots it reads the
  bank's slot table (lea `inv + 0xE70` / `+0x3160` at `+0x8E2194`), finds the gear instance and
  calls Equip. So **the slot table is what Jin wears after a load or respawn**. Callers: a spawn
  path, `+0x5198CC` (by the experience writer `+0x519030`), `+0x9175A8`, `+0x8F6835`, and the
  tester loadout `+0x97149C`.
- **Counts:** the adjust `+0x8E26C0` (scripts' `ADJUST_CRAFT_ITEM_COUNT`, pickups `+0xAA7D7B`,
  shops, rewards), `SET_CRAFT_ITEM_COUNT`, `FILL_ITEM_INVENTORY`, `REFILL_CRAFT_ITEM_KIND`,
  `TRY_FILL_CRAFT_ITEMS_FROM_OVERFLOW` (the horse's saddlebag overflow) [doc + static names].
- **Grants:** task properties `GIVE_GEAR_ON_*`, `GRANT_GEAR` -> `+0x6C8B90` -> SetGearAcquired
  (ITEMS-AND-INVENTORY.md 5.3). Script natives: `SET_GEAR_ACQUIRED`, `ENSURE_GEAR_EQUIPPED`,
  `ENSURE_COSMETIC_EQUIPPED`, `ENSURE_GEAR_SLOT_UNEQUIPPED`, `EQUIP_COSMETIC`,
  `SET_EQUIPPED_COSMETIC`, `GET_GEAR_EQUIPPED`, `IS_GEARK_EQUIPPED`, `IS_GEAR_SLOT_ENABLED`,
  `CHOOSE_BEST_EQUIP_SLOT`, `EQUIPPED_GADGET_KINDS`, `TRY_ENSURE_GADGET_EQUIPPED`,
  `ADD_TESTER_LOADOUT` [static, names from the exe; native addresses not mapped in this note].
- **Saved:** the whole inventory goes into the slot file with everything else. The mod sees the
  write through NxSave's `Write +0x473F90` and the read through `Read +0x4731E0`
  (EQUIPMENT-PERSISTENCE.md 1) [doc].

### 1.4 A live finding: gear notices with no grant call

This morning's log [live]: `hud notice: kind 1 GearReceived ... STAMPED OUT` seven times (09:25:28
and 09:25:51, just after `fade::ToBlack`) and `kind 45 GearCosmeticAcquired`, but **no `items:
the game's grant ...` line in the whole session**, although `items: the game's gear grant hooked`
is logged at 09:18:25. So these items did not come through SetGearAcquired (a pass would be logged
too). Equip posts the same event 0x23A (1.3), so the likely source is an equip-driven path:
`ENSURE_GEAR_EQUIPPED`, the tester loadout `+0x9712E0`, or the spirit start's gifts [guess,
medium]. The notice itself came from a script's `CreateMessage` (`+0xD16540`) [live].
**What this means for the inventory:** `items.txt`'s block does not see every way an item
arrives. The VR inventory must read the bank (1.2) instead of trusting only the grant hook.
For whoever owns `items.txt`: hook the equip's write (`+0x52D770`) or the slot walker as well.

## 2. The game's own gear menu

### 2.1 Its screens [doc GAME-MENU.md 1.3]

| Screen (id) | What | Reached by |
|---|---|---|
| 31 GameMenu | the tab bar: Map, Journal, **Gear**, Techniques, Collections, Rewards, Options | START (our menu's "Game menu" row) |
| **32 ItemsPage** | **the Gear tab**: swords, armour, bow, charms, dyes, masks, hats, sword kits | LB / RB on the tab bar |
| 33 GearUpgrades | the smith's and armourer's upgrades (tiers for Supplies and materials) | walking up to the vendor |
| 59..62 | the shops (dyes for Flowers, the merchants) | walking up to the vendor |
| 25 ToolSelect, 24 StanceSelect, ArrowHudSelect, QuickFire | the D-pad wheels: gadgets, arrows, stances | held D-pad (HUD, not menus) |

The menu's lists, tabs and cursor are script, built out of CUi / CTextBox. The lit row is
only a text colour, so the mod can read which tab and row are lit, but not drive them
natively. The probe (`game_menu.txt probe`) reads screens, tabs and rows.

### 2.2 Keeping it from opening

What the mod does already [doc VR-MENU.md, InGameMenu.h]: the menu button opens our VR menu
and **never sends START** (`menu_button.txt vr`, shipped). The game's menus open only through our
"Game menu" row. The Gear tab is one LB / RB away from there.

Options to take the Gear tab away, cheapest first:

| # | How | Risk | Verdict |
|---|---|---|---|
| a | **Watch screen 32** (`GameMenu.h` reads the 88 screens every image). When ItemsPage becomes the focus, send the game **B** once (its own back: it closes the game menu from a tab's top level, [live, bouts 189/197]), then open our VR menu on the Inventory page | low: buttons are the game's own path; one B | **Friday** |
| b | When ItemsPage becomes the focus, send RB (skip to Techniques) | low; but the player can never stay in Gear, and it bounces back if they press LB | fallback to (a) |
| c | Hide `+0x6F9220` / `SetActive(menu, 0)` `+0x7D7D10` on screen 32 | medium: the menu's script keeps its tab state; the mod uses this only on cards (`Progression.h`) | no |
| d | Our own "Game menu" row opens on Map, never Gear | the tab the menu opens on is the last one used [live, bout 189] | not controllable |
| e | Replace the whole game menu (Map, Journal, Techniques ...) | too much for the beta | no (GAME-MENU.md 5 keeps those on the floating screen) |

Keep 33 (the smith's upgrades) and the shops as the game's for the beta. They spend Supplies
and materials and set tiers, and our panel would have to replace a whole economy.

### 2.3 What breaks if the Gear tab never runs

- **Equipping:** nothing is lost. The tab's scripts call natives that land in Equip
  `+0x8DDD00` and the slot table (1.3); `+0x8E20F0` re-equips from that table at spawns
  [static]. An equip done another way leaves the same state.
- **Charm effects:** [guess, medium] the hero's stats (`hero + 0x43A8`, 276 floats) follow from
  the equipped charms natively, on equip. Charms are blocked by `items.txt` today anyway.
- **Trainers:** `t_train_items_page_unlocked`, `t_train_loadouts`, `t_train_charm_acquired`,
  `t_train_first_item_*` complete when the tab is visited ([live] the Journal and Map tabs did
  so in bout 249). Left active, they would nag. The nags are stamped already (`items.txt notices`:
  `MenuTutorial` 32, `Reminder` 55), and the spirit start's tutorials pass completes trainers
  (`tutorials::PassNow`) [doc].
- **"New" badges** (`OnIsNewChanged`, the per-kind bytes in 1.2) stay set. Harmless: our page
  shows its own "new" mark.
- **The game's armour loadouts** (Options, Game, "Enable Armor Loadouts") need the Gear tab to set
  them up; they are not reachable. Harmless: the war table's loadouts are ours.
- **Upgrades and dyes** happen at the vendors (33, 59..62), not in the Gear tab, so they keep
  working.

## 3. What the mod already has

| Piece | Files | What it does | State |
|---|---|---|---|
| In-game VR menu | `src/game/InGameMenu.h` (pure: routing, pages, state machine), `InGameMenuGame.cpp/.h` (XR side, `AddPage`, `Close`), `InGameMenuPanel.h` (picture); docs VR-MAIN-MENU.md 4.6, VR-MENU.md | menu button opens it; Resume, Game menu, Map, the added pages, Quit; lasers, stick + A, B back; pause via `menu_button.txt pause` | built, in the headset |
| Page framework | `ingamemenu::AddPage(name, PageFn, RowFn)`; `PageContent {title, lines, rows, dots}`; `PageRow {id, label, enabled, toggle, ticked}` | **limits:** `kMaxPages` 5, `kMaxLines` 10, `kMaxRows` 6, no scrolling; `PageFn` has no arguments, so a page's sub-view lives in its owner (the war table switches views by row id) | built |
| Equipment page (placeholder) | `src/game/InGameMenuEquipment.h` | read only: the mod's worn gear per slot, "Jin's own" katana and tanto, satchel count, "Changing gear here is coming" | built; meant to be replaced by `AddPage("Equipment", ...)` |
| War table | `WarTable.h`, `WarUpgrades.h`, `WarTableGame.cpp`; docs WAR-TABLE.md | Map and Loadouts views on one page; buffs through `jinbuffs::SetExtra`; save `tsushimavr_war_table.ini` in the player folder | built; untested in game; loaded in this morning's log |
| Mod-owned gear | `Gear.h` (pure), `GearGame.cpp/.h`, `GearLook.h`; docs LEGENDS-GEAR.md, ARMOUR.md 4 | drops on kills, pickup, equip by gesture into 7 slots (Katana, Gadget1, Gadget2, Head, MaskHalf, MaskFull, Chest), 6-item hip satchel, perks, armour **display only** (`+0x590520`), save `tsushimavr_gear.json` **in the game folder, one for all saves** | built |
| Equipment records | `Equipment.h`, `EquipmentGame.cpp`; EQUIPMENT-PERSISTENCE.md | per save (key = FNV-1a of the save's bytes), `<key>.equip` text records: katana, tanto, enemy weapons, places, gadget counts; unknown lines carried | built; logs `equipment: saved auto.sav ...` [live] |
| Grants and notices blocked | `ItemGrants.h/Game.cpp` (`items.txt grants block`, `notices stamp`), `ItemBanner.h` (`itembanner::Show(name)` for the mod's loot), `PromptStop*`, `Progression.h` | game armour, helmets, masks, charms and horse gear never reach the inventory; item, unlock and tutorial notices never reach the HUD | built; live in today's log |
| Gadget counts | `GadgetCounts.h`, `InfiniteArrows.h` | reads Jin's craft counts from the bank (signature-found) | built |
| Mod save folder | `ModSave.h`, `ModSaveGame.h` (`PlayerFolder()`, `SavesBase()`), backup to `TsushimaVR Save\backup-<time>\` (story stamp) | the game saves in `<game>\TsushimaVR Save\<steam id>\` | built |

**Three persistence scopes today:** the gear in one file for all saves (game folder); the war
table per player folder; the equipment per save. A VR inventory should not add a fourth
(section 4.3).

**Page budget:** Equipment, War table and Settings are added today. A jutsu loadout page and a
creator page make five, `kMaxPages`. Raise it to 7 (one constant plus the main page's layout
check in `in_game_menu_selftest`), or the next feature has nowhere to go.

## 4. Design

### 4.1 Source of truth: a view over both owners (recommended)

| Option | For | Against |
|---|---|---|
| (A) **Our VR inventory as the only truth**, the game's inventory mirrored from it | one model for everything | the game's save already holds the game's items whole. Scripts ask `IS_GEAR_ACQUIRED` and `CRAFT_ITEM_COUNT`, `+0x8E20F0` re-equips from the slot table at every load, and pickups, shops and rewards change counts all the time. Mirroring both ways means a sync race on every count, and a crash between the two saves breaks one of them |
| (B) **A view and controller** (recommended): game items read live from the game's inventory and changed only through the game's own calls; mod items owned by the mod's records | no copy that can drift; the game's save stays valid if the mod is off; the mod's gear survives a broken game save and the other way round | two kinds of row on one page (shown together, so the player never sees the split) |

Under (B), which item belongs to which owner (with `items.txt grants block`, the shipped default):

| Item | Owner | VR inventory does |
|---|---|---|
| Arrows, darts, bombs, kunai, smoke and sticky bombs (CIK 0..18) | game | show counts and maximums; equipping a pouch is the mod's (Gear.h `ClampCount` on the game's count) |
| Materials, Supplies, Flowers (CIK 19..44) | game | show counts |
| The katana, tanto, bows, sword kits (GEARK 292..312), tools, abilities | game (the block lets them through) | show what the slot table holds; the kit (owned, on the belt) is the equipment record's |
| Armour, helmets, masks, charms, horse gear | **mod** (the game's grants are blocked) | Gear.h loot: equip, stash, drop |
| Legends gear (katanas, pouches), enemy weapons | mod | as today, plus menu actions |
| Jutsu loadout, the creator's look, the war table's class | mod | their own pages; the Inventory page links to them |

### 4.2 Syncing

- **Game to view:** a snapshot read on the game's thread: once a second while the menu is open,
  and once when it opens. It holds the 48 counts and maximums, the 25 slots, the acquired bytes
  for weapons and tools, and the tiers of the equipped kinds. Pure struct, SEH-guarded reads,
  addresses found by the setters' signatures (the `GadgetCounts.h` way), and logged once
  as found or not. No hooks are needed for the view.
- **View to game:** only queued requests that the game's thread runs, as the mod already does for
  gear, the war table and the game's Hide. For the beta, **no write into the game's inventory**:
  mod gear goes on through Gear.h's existing equip (display path `+0x590520`, counts through the
  game's own adjust).
- **Later, game gear from the menu** (after the beta): `Equip +0x8DDD00(instance, 1, slot, 1)` on
  the game's thread, the instance from `+0x8DAAF0`, refused unless the kind is acquired and the
  slot enabled (the function checks too). It writes the slot table and the save picks it up.
  Gate it as in 4.3.
- **The mod's own records:** fold `tsushimavr_gear.json` into the per-save `.equip` record
  (`gear ...` lines; the record already carries unknown lines), so that loading an old save gives
  back that save's gear, the owner's "it should remember your entire equipment system". After the
  beta; for Friday, keep the file and say so in the page's footer.

### 4.3 Save safety

- The view never writes. The Friday version writes nothing of the game's.
- Any later feature that writes the game's inventory (equip of game gear, granting the blocked
  items into the real inventory, dyes) must: (1) back up the player's save folder once per
  launch before the first write, with the story stamp's backup (`TsushimaVR Save\backup-<time>\`,
  kept by the uninstaller); (2) write only through the game's own setters (they mark the save
  dirty and keep its checks); (3) never touch the save file or the blob directly; (4) log every
  write (`inventory: equipped <kind> in <slot> (the game's inventory; save backed up at ...)`).
- The mod's records keep their temp-file-and-rename writes and their checksums (Equipment.h).
- `save.txt original` (the player's Documents saves) should keep every game-inventory write off.
  The view stays on.

### 4.4 The page (the existing framework)

One page named **"Equipment"**, which replaces the placeholder through `AddPage`. Sub-views by row
id, as the war table does:

- **Worn** (first view): one line per mod slot and the game's sword, bow and kit ("Katana:
  Legendary, Masamune's Edge (Ki 60)"; "Bow: the game's half bow"). Rows: `Satchel`,
  `Gadgets & ammo`, `Materials`, `Loadout & jutsu` (links to their pages).
- **Satchel:** up to 6 rows, one per item (`[E]` equip, then a second click on the same row:
  `Drop`), and `Back`.
- **Gadgets & ammo / Materials:** lines only (10 per view; `Next` / `Back` rows for the second
  half of the materials).
- Player-facing text stays gender-neutral ("your own katana", not "Jin's own"). The placeholder's
  "Jin's own" lines change with it.

## 5. The Friday-sized first version

**Scope:** the game's inventory read only + equip and stash of the mod's gear from the menu + the
game's Gear tab sent to our page. No game-save writes. Switch `inventory.txt` (shipped `on`):
`on`, `game` (the Gear tab left alone; the page still shows), `probe` (log the snapshot and the
redirects, do nothing), `off`.

| # | Task | Files | Size |
|---|---|---|---|
| 1 | **Inventory snapshot**: a pure `GameInventory.h` (struct, CIK names 0..47, slot names 0..24, text for the page, selftest) + the game side reading 1.1/1.2 (bank byte, counts, maximums, slot table, acquired for 292..332, tiers of what is worn) through signature-found addresses (from the setters `+0x52C970`, `+0x52D770`, `+0x52CE50`), SEH, once a second while the menu is open. Log `inventory: snapshot: N kinds counted, slots ...` once, then on change | new `src/game/GameInventory.h`, `GameInventoryGame.cpp`; `tests/game_inventory_selftest.cpp` | 0.5 day |
| 2 | **The Equipment page** replacing the placeholder: the views of 4.4; mod gear from `Gear.h`, the game's from task 1; gender-neutral texts | `InGameMenuEquipment.h` (rewrite), `InGameMenuGame.cpp` (register with a RowFn), selftest cases | 0.5 day |
| 3 | **Equip, stash and drop from the menu** for mod gear: a small request queue in `GearGame` (`RequestEquipFromSatchel(i)`, `RequestStash(slot)`, `RequestDrop(i)`), run in `gear::Update` on the game's thread through the same code as the gesture path (old piece to the satchel when there is room, else at the feet; pouch counts through the game's adjust; armour through the display path). `itembanner::Show` for feedback; haptic tick | `GearGame.cpp/.h`, `Gear.h` (pure rules: satchel swap), `gear_selftest` | 0.5 day |
| 4 | **The Gear tab sent to ours**: in the screen watch (`GameMenuGame.cpp`), when 32 ItemsPage becomes the focus with `inventory.txt on`: press B once (`xr/ViGEmGamepad.h` PressB, through `PadPressArbiter`), wait for the game menu to close, open our VR menu on the Equipment page (new `ingamemenu::OpenPage(name)`). Once per opening; logged `inventory: the game's Gear tab opened: sent back, our Equipment page opened` | `GameMenuGame.cpp`, `InGameMenuGame.cpp/.h`, `InGameMenu.h` (OpenPage in the state machine + selftest) | 0.5 day |
| 5 | **Wiring and docs**: `inventory.txt` in `ShippedDefaults.h`, LauncherCore dev switches, uninstaller; `kMaxPages` to 7 for the jutsu and creator pages; README rolling line, TEST-SHEET entry, ARCHITECTURE-UML.md; this note's status line | as named | 0.25 day |

**Headset check** (for the test sheet): open the VR menu, Equipment. The page shows your
counts (arrows, kunai, Supplies) matching the game's HUD, and your worn mod gear. Pick a Legends
katana from the satchel: it is in your hand slot / at the hip, the old one goes to the satchel.
Open the game menu, LB/RB to Gear: the game menu closes and our Equipment page opens. Log lines:
`inventory: snapshot`, `gear: equipped ... from the VR menu`, `inventory: the game's Gear tab
opened: sent back`.

**Risks:** B on a Gear sub-list goes back one level, not out. Task 4 presses B again while 32 is
still the focus (at most 3, 0.3 s apart). The bank byte changes with Legends mode (`+0x59A960`),
so the snapshot follows the same test as the setters. The counts' maximum is per hero object, so
read it only while Jin is known.

## 6. After the beta

1. **Equip the game's own gear from the menu** (bows, sword kits, game armour on old saves):
   `+0x8DDD00` with the inventory write, behind the backup rule of 4.3. First map the natives of
   `EQUIP_COSMETIC` / `ENSURE_GEAR_EQUIPPED` to confirm the argument order live.
2. **The mod's gear per save:** `tsushimavr_gear.json` folded into the `.equip` records (4.2).
3. **The blocked grants into our satchel:** when `items.txt` blocks a piece of armour, give it
   to the player as mod loot instead (a Gear.h armour item) with a banner. This is the owner's
   "block it and make our own" carried through. Also cover the equip path of 1.4.
4. **A real inventory surface:** a grid with icons (the panel is CPU text today), item names from
   the game's language package (GAME-MENU.md 2.1's text lookup), and a wrist or chest panel in
   play.
5. **Upgrades, dyes, shops** as our panels (33, 59..62), only if the vendors' screens become a
   problem in VR (they work on the floating screen today).
6. **Charms as mod loot** (`LegendaryCharm*`, Legends `Charm*` augment kinds), with their stats
   through `jin_buffs` as the war table does.
7. Map the `+0x71BFA0` / `+0x725B50` Equip callers, the `+0x16D0` and `+0x2600` per-kind fields,
   and the charm stats recompute.

## Sources

Static: the pinned exe (a scratch copy): `+0x8DDD00`, `+0x8E20F0`, `+0x52D5D0`, `+0x52D770`,
`+0x52D830`, `+0x52CD90`, `+0x52CE50`, the CIK names at `+0x17C0540`, the exe's script property
and native names. Live: `tsushimavr.log` 2026-12-14 09:18..09:29 (equipment, items, hud notice,
wartable, vr menu lines). Ours: ITEMS-AND-INVENTORY.md, LEGENDS-GEAR.md, ARMOUR.md,
EQUIPMENT-PERSISTENCE.md, MOD-SAVE.md, GAME-MENU.md, VR-MENU.md, VR-MAIN-MENU.md, WAR-TABLE.md,
RE-NOTES.md, `build/housekeeping/captures/UI-DISABLE-RESEARCH.md`,
`VR-EQUIP-RESEARCH-2026-12-06.md`. No web sources were needed. No other mod's code.
