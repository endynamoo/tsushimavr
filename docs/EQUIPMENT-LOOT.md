# Equipment, inventory and loot (design and v1, 2026-12-14)

The owner, 2026-12-14: "Let's start fleshing out VR menu features ... We need an equipment
system and inventory so we can equip to the equipment screen and start building loot."

This is the foundation for loot. It **extends what exists** and adds no second item model:

| Exists | Where | What this design does with it |
|---|---|---|
| The mod's gear: item, rarity, perk, 7 slots, satchel, drops, save | `Gear.h`, `GearGame.cpp` (gear.txt) | THE item model and THE inventory. New kinds, slots, perks and fields go here. |
| Per-save equipment records keyed by the save's bytes | `Equipment.h`, `EquipmentGame.cpp` (equipment.txt) | Carries the gear inventory per save: a `<key>.gear.json` beside each `<key>.equip`. |
| The Equipment page (views over the game's inventory and the mod's gear) | `InGameMenuEquipment.h`, `GameInventoryGame.cpp` (inventory.txt) | Reworked: paper doll left, inventory right, an item view with stats. |
| Taken enemy weapons and their numbers | `ForeignWeapon.h` (`ClassSpec`, `NumbersOf`) | The loot table's weapon classes and names; a kept weapon's perks scale them. |
| The back's two slots (one carried enemy weapon and one shield) | `BackSlot.h`, `ForeignWeaponGame.cpp` (back_slot.txt) | The physical half of the Back slot. |
| Jin's buffs (damage taken, Resolve) | `JinBuffs.h`, `JinBuffsGame.cpp` | Defence and Resolve perks go in through `SetExtra("your gear")`. |
| The new-item banner | `ItemBanner*.h` (item_banner.txt) | "New: <item>" when loot first enters the inventory. |

Switches: no new file. **gear.txt** (on with no file) runs the items, drops, page actions and
stats; **equipment.txt** (on with no file) carries them per save. Both are already in the shipped
defaults, the launcher's developer list and the uninstaller.

## 1. One item model (`gear::Item`)

| Field | Meaning |
|---|---|
| `id` | the inventory's own number (0: none; the game's own gear stands) |
| `kind` | katana, kunai pouch, smoke-bomb pouch, armour, **taken weapon**, **charm** |
| `rarity` | Common, Uncommon, Rare, Epic, Legendary (the game's own names; colours grey/green/blue/purple/gold) |
| `level` | Ki 1..120 (by the enemy's class and the rarity) |
| `stat`, `value` | ONE perk, its value in a range per rarity (a better rarity is never worse) |
| `source` | dropped (an enemy's loot), taken (a weapon you took or slung), found (the world, later), crafted (later), own (your own armour given back by a swap) |
| `type` | a taken weapon's game weapon type (7 katana, 8/9 sabers, 15 spear, 16 halberd, 17 round shield, 33 mace ...) |
| `fresh` | the "new" marker: set when it first enters the inventory, cleared when the item is opened on the page |
| armour only | `gearKind` (GEARK), dye, tier, theme, Legends skin, `own` |

Perks (`gear::Stat`). The first five are the game's hero stat names (Legends'); the rest are ours:

| Perk | Kinds | Applied through |
|---|---|---|
| MeleeDamageScale | katana, charm | the hits-to-kill floor (RealHit's strike floor, `gear::FloorScale`) |
| DamageVsOniScale | katana, charm | the same, against the Oni tribe |
| DoubleDamageChance | katana | the same, twice the floor by chance |
| KunaiClipSize / SmokeBombClipSize | pouches | Jin's most of that gadget (`ClampCount`) |
| Defence | armour, charm | Jin's damage taken, x(1 - sum), at least x0.5 (`jinbuffs::SetExtra`) |
| ResolveGain | charm | Jin's Resolve gains x(1 + sum) (`jinbuffs::SetExtra`) |
| TakenHit | taken weapon, charm | a taken weapon's share of the katana's hit (`Foreign::damage`, thrust, haft) |
| TakenLight | taken weapon, charm | a taken weapon's weight, x(1 - sum), at least x0.5 (`def.spec.mass`) |

A taken weapon's own perk acts on weapons of **its type** only; a charm's on every taken weapon.
The weight and damage share are the "stats" the owner asked for; they change the numbers the
weapon system already has (`ForeignWeapon.h` ClassSpec `damage`, `mass`), never a new path.

## 2. The inventory

- **Capacity 24** (`kSatchelSize`): the hip satchel is now the inventory's physical mouth.
  Letting go of a piece at the satchel, or anywhere close to the body that is not its slot
  (within 40 cm of the chest's middle), puts it in. Held out at arm's length and let go, it drops.
  A grip at the satchel with an empty hand still takes out the last one in.
- **Sorting** (the page's Sort row cycles): newest first (the "new" ones on top), by slot, by rarity.
- **New markers**: "NEW" on the list until the piece is opened.
- **Stacks**: the mod's items are each one of a kind (rolled perks), so they do not stack. The
  consumables (kunai, bombs, arrows, supplies) stay the game's own counts, shown read only under
  "Gadgets & ammo" (the game's inventory). Stacking duplicate charms is for later.

## 3. The equipment slots

| Slot | v1 | Body |
|---|---|---|
| Katana (main weapon) | built | the katana's perk; the blade stays yours |
| Back (a carried weapon) | **built** | a kept taken weapon; physically the back slot's weapon (back_slot.txt) |
| Head, half mask, full mask, chest | built | the display path (SetDisplayedGearInSlot, display only) |
| Charm 1, 2, 3 | **built** | data only (perks) |
| Ghost weapon 1, 2 (the gadget belt: kunai, smoke) | built | the pouches' clip perks |
| Off-hand (tanto, shield) | design | a held shield already guards its side (ShieldGuard.h), a stowed one hangs on the back (BackSlot.h); a shield item would ride it as the Back item does |
| Arms / bracers, legs | design | the game's gear kinds have no separate arm or leg display slot (GEARSLOTK 0..3 only): perks only, later |
| Gourd, sticky bomb belt | design | the same as the pouches once the game's most is read for them |
| Bow / quiver | design | the game's bow is its own (inventory slot 21); a quiver item would add arrows the way a pouch adds kunai |

### Taken weapons: what is possible

The mod **cannot make a game weapon** (BackSlot.h `CanRemake` is false: its game object is gone
after a load, and no spawn of a weapon object is known). So:

- The first time you take or sling a weapon of a type you have not kept, a Common kept item of
  that type goes into the inventory ("New: Common enemy's spear"). Better ones drop as loot.
- A kept weapon goes into the **Back** slot only while a weapon of its type is physically on you
  (in a hand or slung). Otherwise it is refused: "take an enemy's spear in hand or sling one first".
- While equipped, its perk scales the real weapon of that type when you take it in hand.
- After a load the physical weapon is gone (as today: the record drops it); the item stays.
- If a weapon spawn is found later (`CanRemake`), equipping would make the real weapon: the item
  already carries its type.

## 4. Equip and unequip

The menu queues an action by item id; GearGame runs it on the game's thread with the same rules
as the hands: Wear (from the inventory; what was worn there goes back into it), To the inventory,
Drop (it appears in front of your view at chest to waist height and falls to the ground: GearDrop.h,
2026-12-16). A pouch for a gadget not unlocked is refused; a kept weapon without its
physical one is refused. After each change the stats are summed again (`gear::TotalsOf`) and
handed to their systems: the floor (read on every hit), the pouch counts, Jin's buffs, the taken
weapon numbers (read at each take).

## 5. Loot tables v1 (`Loot.h`)

1. **Whether**: the class's chance (normal 15%, brute/elite 35%, Oni 60%, boss 100%) plus 5% per
   fortress level (0..3; the game side passes 0 until the territory book's level is wired in).
2. **What**: a weighted kind per class:

   | class | katana | pouches | armour | taken weapon | charm |
   |---|---|---|---|---|---|
   | normal | 2 | 2+2 | 2 | 3 | 1 |
   | brute | 1 | 1+1 | 3 | 3 | 1 |
   | elite | 3 | 1+1 | 2 | 2 | 2 |
   | Oni, Oni brute | 2 | 1+1 | 3 | 1 | 3 |
   | boss | 3 | 1+1 | 3 | 1 | 3 |

3. **Rarity**: 60/25/10/4/1%, one tier better for an Oni, Oni brute or boss, and for fortress
   level 2 and up.
4. **A taken weapon's type**: the dying enemy's own weapon when the mod follows it (the swords,
   poles, maces, axes, shields of `ForeignWeapon.h`), else by class: normal a saber, spear or
   pike; brute a mace, heavy axe or tall shield; elite the elite sword, glaive or halberd; Oni and
   bosses the katana, bladed staff or glaive.
5. **Armour**: the existing table by tribe (`kArmourTable`), now with a Defence perk.
6. **Charms**: one perk each (melee, against Oni, Defence, Resolve, taken hit, taken weight),
   named by it ("Blade charm", "Oni-slayer charm", "Iron charm", "Resolve charm", "Taker's charm",
   "Feather charm").

In the world: the drop lies at the enemy's feet with the mod's marker tinted by rarity (a
katana may ride on his sword as before), is lit by the weapon finder and can be force pulled.

## 6. Persistence

- **Per save**: when the game writes a slot, equipment.txt's hook writes `<key>.equip` and now
  `<key>.gear.json` (the gear inventory as it is) beside it, `<the save folder>\TsushimaVR
  Equipment\`. When the game reads a slot whose key has a gear file, the inventory becomes that
  file's. With none (a save from before this build): the inventory carries over, logged. Pruning
  removes both files together.
- **Live**: `tsushimavr_gear.json` in the game folder is still written on every change (the
  fallback and the last state).
- **Never the game's save**: nothing here writes the game's inventory or save.
- A broken file is never half used: the gear file is read strictly (`gear::FromJson`).

## 7. The page

- **Equipment** (left): the paper doll, one line per slot group (katana, back with what is on you,
  head and mask, armour, belt, charms) and the summed stats. Right: Inventory n/24 (k new), Worn,
  Gadgets & ammo, Materials, The game's gear, Jutsu, Loadout.
- **Inventory** (left): five items per part with NEW markers, sorted. Right: those five, Sort,
  Next, Back.
- **Item** (left): name, rarity and Ki, the perk, what it does, what is worn there now. Right:
  Wear it / To the inventory, Drop it, Back.

Player-facing text says "you" and "your"; never he or Jin.

## 8. v1 as built (2026-12-14, untested in the headset)

- `Gear.h`: kinds Taken and Charm; slots Back and Charm 1..3; perks Defence, ResolveGain,
  TakenHit, TakenLight; `source`, `fresh`, `type` on the item (saved, optional on read);
  inventory 24; `SortedSatchel`, `MarkSeen`, `TakenRefusal`, `TotalsOf`, `TakenScales`; a let-go
  within 40 cm of the chest keeps the piece; armour rolls a Defence perk.
- `Loot.h`: `RollLoot` (the table in section 5), `KeptFromTake`, the charm names.
- `GearGame.cpp`: deaths roll `RollLoot` with the enemy's followed weapon type; the first take
  or sling of a type keeps a Common item; "New: <item>" banners; the stats pushed to Jin's buffs
  as "your gear"; the menu's Seen action; the per-save gear file through
  `equipment::Attach`.
- `ForeignWeaponGame.cpp`: a take's hit share and weight scaled by `gear::TakenScale`.
- `JinBuffsGame.cpp`: `SetExtra` keeps each part's buffs (the war table's and your gear's).
- `ItemBanner*`: a lead-in other than "Got: ".
- `InGameMenuEquipment.h` / `GameInventoryGame.cpp`: the page of section 7.
- Tests: `gear_selftest` (slots, rules, stats, sort, new marks, the save's new fields and a file
  from before), `loot_selftest` (the table), `in_game_menu_selftest` (the page).

Log lines to look for: `gear: ... dropped by ... his weapon type N`, `gear: STASHED ... in the
inventory ... (new: banner)`, `gear: KEPT the first enemy's ...`, `gear: your gear's stats: ...`,
`jin buffs: with the war table and your gear's: ...`, `foreign: your gear on the ...`,
`equipment: saved the gear inventory's file for ...`, `gear: the save read (key ...): its gear
file is your inventory now`.

## 9. Later

Crafting and vendors (the `crafted` and `found` sources), more perks per item (Legends' 2 to 3),
fortress level wired from the territory book, stacking charms, the off-hand slot riding the
shield guard, the gourd and sticky pouches, a quiver, and the piece's own look on the ground.

## Sources

- Ghost of Tsushima Legends gear: docs/LEGENDS-GEAR.md (public sources cited there).
- The mod's own research: docs/VR-INVENTORY-RESEARCH.md, docs/EQUIPMENT-PERSISTENCE.md,
  docs/ARMOUR.md, docs/MORE-WEAPONS.md.

## 8. The Inventory page (2026-12-15)

The owner, 2026-12-15: "We need to have an inventory system in the VR menu too."

What a player saw before: the menu's first page listed War table, Equipment, Make your samurai,
Settings, Jutsu, Training yard; no "Inventory". The inventory was a row inside Equipment, and in
every log of 12-14 and 12-15 that page was the **read-only fallback with no rows**: the menu's
`Setup` ran after the VR inventory had added its Equipment page and put its own read-only one over
it (`AddLocked` replaces by name). The logs also show the Equipment page was never opened (every
page opened was the War table or the samurai creator).

Now (`src/game/InGameMenuInventory.h`, the game side in `GameInventoryGame.cpp`, inventory.txt):
- **Inventory** is the first entry of the first page's column (`AddPage(..., at = 0)`); `Setup`
  no longer replaces a page that is already there.
- Top: the satchel n/24 (k new), what is worn, the back slot and what is slung, the game's kunai and
  smoke-bomb counts, supplies and flowers, the summed stats; rows for the five groups with counts,
  Sort, and a link to Equipment.
- Groups: **Worn** (the mod's worn pieces; the weapon slung, and the shield), **Weapons** (katanas
  and kept enemy weapons in the satchel; your own katana, tanto and bow, read only), **Gadgets &
  ammo** (pouches; the game's ammo and gadget counts, read only), **Satchel** (armour, charms),
  **Materials** (the game's materials, supplies, flowers, read only). Six a part, Next.
- A piece: **Inspect** (its perk, what it does, what it replaces), **Equip**, **Unequip** (into the
  satchel; "stash" in the log), **Drop it** (it appears 70 cm in front of your eye along the view's
  heading, 55 cm under it, and falls to the ground found by a ray (a wall in the way: 25 cm in front);
  marked and force-pullable; with no world to put it in, it is removed). Before 2026-12-16 it lay on
  the ground 80 cm along Jin's root's forward, which in VR is often 70 deg off where you look.
- Logs: `inventory: the Inventory page opened: ...` (the counts by group), `inventory: the Inventory
  page: <row> -> the <view> view`, `inventory: the Inventory page asks to <action> #id`, then
  GearGame's `gear: EQUIPPED / STASHED ... from the VR menu`, `gear: DROPPED ... from the VR menu
  (...): it appears at (...), 70 cm in front of your eye by the view's heading (N deg from Jin's
  forward ...)`, `gear: the ground under ...: found by a ray, ...`, `gear: ... LANDED at (...) after
  0.46 s, on ...`. The menu's `page main -> added ("<name>")` now names the page.
