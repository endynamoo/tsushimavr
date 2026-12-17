# Item ids and spawning: real items in the inventory (research, 2026-12-16)

The owner (2026-12-16 ~14:10, headset): "The item dropped as a kunai but it was a shield, so how is
it supposed to work? If I want to have things in my inventory and drop them later, we need item IDs
and addresses for it to actually work."

Why it happened (tsushimavr.log 14:00:40): item #12 "enemy's round shield" was the Common item kept
at the first take of a type 17 (EQUIPMENT-LOOT.md 3). It never had a game object, so the menu's
Drop (GearDrop.h) laid the mod's marker, a kunai blade at 2.2x (GearGame.cpp `ShapeOf`). The real
shield the player held was let go (Dynamic) and the game's cleanup removed it later.

This page is for Day 4's inventory redesign (INVENTORY-REDESIGN-NOTES.md). Research only: nothing
here is built, and no game file was written. Tags: **[static]** my own reading of a read-only copy of
GhostOfTsushima.exe, build v1053.9.1110.1020 (md5 9cdf2ca5..., capstone); **[live]** a log line;
**[repo]** the mod's code or docs; **[lead]** fits, not proven; **[unknown]** a probe must say.
Clean room: no other mod's code or data was used. Addresses are offsets from the image base.

---

## 0. The short answer

1. **A game weapon or shield has a stable id: its gadget kind and style.** Every carried thing's
   data (`[w+0x28]`) holds its **kind** at `+0x330` (int: 7 katana, 17 round shield ...; the "type"
   the mod already logs) and its **style** at `+0x338` (a 64-bit id; -1 is a kind's default)
   [static: the game's own lookups compare exactly these two, `+0xB16937` and `+0xB1694B`].
   The pair is what the game itself uses to make one.
2. **The game makes weapons from a factory registry, keyed by (kind, style).** Scripts register a
   template per pair (`REGISTER_GADGET_FACTORY(template, kind, style)`). The registry is a global
   array at **`+0x1821C48`** (pointer) / **`+0x1821C50`** (count), 0x18 bytes an entry:
   `{template (weak ref) +0x0, kind int +0x8, style u64 +0x10}` [static].
   - **`+0xB16BC0(kind, style)`** makes a new weapon object from it, **attached to no one**, and
     returns it (or 0) [static]. A script native wraps it (`+0xD0A9B0`, name not resolved).
   - **`ENSURE_GADGET` = `+0xB16900(holder, kind, style)`** gives a holder that weapon. It makes it
     if missing, and **destroys a held one of the same kind but another style** first. That is how
     enemies get their weapons, torches at night (kind 54, style -1, `+0x68C44A`) and how Jin's own
     gear shows its weapon (`+0x8DE25A`) [static].
   - So `BackSlot.h CanRemake` can become "the registry has a live template for (kind, style)".
3. **Keep-alive is feasible with the game's own calls.** A dropped weapon is a free root entity:
   `DROP_GADGET` leaves it with no holder (`+0x5A8` = 0), no parent, and its hit window shut. Keeping
   one needs four things: Keyframed (already done by the take), **hidden** with the engine's own
   hide `+0x848240` (and shown again with `+0x8465D0`), its **cleanup deadline held** (already done
   by `keep`), and a **weak reference** so the mod knows when the game frees it (`+0x8427A0` /
   `+0x842890`) [static]. Nothing survives a load: a load ends every root entity, so after a load the
   item is **remade from its (kind, style)**.
4. **Armour, charms, pouches and Legends augments are data, not objects.** They need no spawn: they
   are the mod's `gear::Item` (and the game's gear kinds or augment records). Consumables (kunai,
   arrows, bombs) are counts in the inventory banks; the game has no lying-in-the-world pickup for
   them in the story.

Recommended Day 4 order: run the read-only probe first (section 4, P1), then build keep-alive
(works without the factory), then spawn-from-factory as the load fallback (section 5).

---

## 1. Keep-alive: store the real object, drop the same object later

### 1.1 What a held or dropped weapon is tied to

| Tie | Where | After the game's drop | While the mod holds it |
|---|---|---|---|
| Holder (who carries it) | `w+0x5A8`; its owner `[[w+0x5A8]+0x28]` | **0**: `DROP_GADGET` calls `+0x87C700(w, 0)` at `+0xB0C7A2`, which takes it out of the holder's list (`+0xB1DBE0`) [static] | unchanged (0) |
| Parent joint | `w+0x38`, joint `+0xF0`, attached `+0xF4` | detached, `+0x849830(w, 0, 3)` at `+0xB0C7C9` [static] | 0 (the take refuses one still parented) [repo] |
| Hit window | `w+0x778` | closed, `+0x87C470(w, 0)` [static] | closed |
| Attached effect | `w+0x5E0` | ended, `+0x849E30` [static] | none |
| Physics | body `w+0x300`, kind `+0x33C` (0 Fixed, 1 Keyframed, 2 Dynamic) | Dynamic, with the drop's velocity and spin [static] | Keyframed, `+0x9E4770` [repo, live: `foreign: TOOK ... Keyframed`] |
| Place | local `+0x100/+0x110/+0x120`, world `+0x150` | the solver's | written each image, then TransformChanged `+0x5930B0` [repo] |
| World state | byte `+0xE2`: bit 0 hidden by itself, bit 1 hidden by a parent, bit 2 (4) in the world | in the world | in the world (`WriteToGame` refuses otherwise) [repo] |
| Cleanup list | `+0x14AFE10`, first list, 16-byte entries `{thing, deadline, distance}` | added by `+0x70F380(list, w, 7000 cm, lifetime)` at `+0xB0C844` [static] | deadline moved by `keep`, 30 s ahead while taken [repo, live: `eweapon: KEPT ...`] |
| A second list | `+0x3497A18`, through `+0x70F140(list, w, 1)` at `+0xB0C859` | added [static] | **[unknown]**: what reads it (a lead: things on the ground that others may pick up) |
| Save | none | not saved | not saved |

So after a drop nothing outside the two lists points at the weapon, and the mod already owns the
physics and the place. The dead enemy's unspawn cannot take it: it is no longer his.

### 1.2 Park (into the satchel)

On the game's thread (as `DoTake` runs now), for the object `w` let go at the satchel:

1. Keep it Keyframed (it already is), velocity and spin zero (`+0x591F50` / `+0x591F80`) [repo].
2. **Hide it: `+0x848240(w)`.** It sets `+0xE2` bit 0 and, when the thing is in the world, calls
   its `vtable+0x48` to leave the world [static]. The game uses the same pair for gadgets a holder
   hides (`+0xB1C612`) and shows (`+0xB1C5FC`), so a hidden gadget is a normal game state. Whether
   bit 2 (in the world) and its physics body go with it is **[unknown]** (probe P2).
3. **Hold its cleanup deadline**: write `0x7FFFFFFF` into its entry (as `keep` writes a deadline
   now, `EnemyWeaponProbe.h CleanupEntryOf`). A hidden thing is "out of sight", so the cleanup would
   remove it at its next due time (`+0x70F950`) [static]. Look again every 5 s. No list-removal
   function was found; do not edit the list's layout.
4. **Register a weak reference**: `+0x8427A0(w + 0x10, &slot)`, where `slot` is a pointer in the
   mod's own static memory set to `w` [static: the registry stores its templates the same way at
   `+0xB1D654..+0xB1D65E`]. When the game frees `w`, it writes 0 into `slot`. Before forgetting it,
   `+0x842890(w + 0x10, &slot)`. This is the safe answer to "is my pointer still that weapon"
   (a vtable check alone can meet a new weapon at the same address).
5. Record in the satchel item: the mod's id, `type` (kind), the new **`style`** (u64), and the
   runtime slot. Tell `enemyweapons` it is taken (`SetTaken`), so its follower does not drop it.

### 1.3 Restore (the menu's Drop)

1. If `slot` is 0: the object is gone, go to the spawn path (2).
2. **Show it: `+0x8465D0(w)`** (clears bit 0, enters the world unless a parent hides it) [static].
3. Write its place with `WriteToGame` (GearDrop.h's start: 70 cm in front of the eye, 55 cm under
   it) [repo].
4. Dynamic (`+0x9E4770(w+0x300, 2)`), velocity zero (a drop, not a throw) [repo: `DropSlotNow`].
5. Deadline: now + `keep` (`EnemyWeaponProbe.h ClockAfter`); `SetTaken(w, false)`; unregister the
   weak reference. From here it is a loose enemy weapon again: the force pull, a grip, the back slot
   and the gear's ride all work on it as today.

Equip from the satchel works the same way: show, then the take's hold (into the hand) or the back
slot (`ForeignWeaponGame.cpp SlotState`), which already keeps one real object alive while slung.

### 1.4 What breaks it

| Event | What happens to a parked object | Handling |
|---|---|---|
| Save | nothing; the object is not in the save | the gear file (EQUIPMENT-PERSISTENCE.md) saves kind and style |
| Load, death and checkpoint, quit to the menu | the world ends its root entities (`+0x9A0AA0` -> `+0x849E30`) and the cleanup lists are emptied (`+0x710550`) [static, SPAWN-NEVER-APPEARS.md] | the weak slot reads 0; remake on demand (section 2). A log-only hook on `+0x710550` says it once: "the parked objects went with the load" |
| Fast travel, long rides | **[unknown]**: a root entity with no streaming cell may live on; the cleanup's own test is "out of sight or 70 m" only after its deadline | P3 answers; the weak slot covers both outcomes |
| The 70 m rule | only after the deadline; the deadline is held | none |
| The mod unloads | every parked object shown at its last place and handed back (as `Remove()` drops the back slot now) | `Remove()` |

### 1.5 How many

The satchel holds 24 items, but not every item needs its object. A parked weapon costs one entity, its
model instance and a physics body outside the world; the meshes are shared [guess]. Start with **at
most 8 parked objects** (a switch word), oldest first to fall back to "remade on drop". Log the count
every 10 s while any is parked. Measure frame time and memory in the P2 bout before raising it.

---

## 2. Spawn: make the game's own weapon or shield

### 2.1 The factory registry [static]

- **Registration:** the script native `REGISTER_GADGET_FACTORY(template, kind, style = -1)` (the
  function stored with the name before it, `+0xCF2DE0`, by the registrar's shift by one, RE-NOTES.md)
  calls `+0x659200`, then **`+0xB1D540(template, kind, style)`**: finds the entry for (kind, style) or
  adds one, then stores the template as a **weak reference** (`+0x8427A0`). So an entry's template
  turns to 0 when the template object dies (for example when the package that holds it unloads).
  Which templates are registered, and when, is script data: **[unknown]**, probe P1.
- **Lookup:** `+0xB16C40(kind, style)` returns the entry or 0.
- **Make:** `+0xB16BC0(kind, style)`: the entry's template; `+0x5A3AB0(template, 0)` (the template's
  own instance call, `vtable+0x1C0`); `+0x9D4CA0` (its first entity); the entity's class must be
  0x18 (a gadget), else 0. **No holder, no place, no world add.**
- **Ensure (give to a holder):** `+0xB16900(holder, kind, style)`: as above, then
  `+0x87C700(gadget, holder)`. The holder's own update (`+0xB1C530`, flag 8) then shows every gadget
  it does not hide with `+0x8465D0`. That is how a made gadget enters the world [static].
- **The loadout:** `+0xB1EAD0(holder, kinds, styles)` makes a holder's list exactly those pairs (it
  ends the others), from the death and loadout handler `+0xB33C10` [static].
- **The natives, corrected for the shift by one** (each function is stored with the name before
  it, checked on all of them): `GET_GADGET_IN_SLOT` `+0xCF7920`; `ENSURE_GADGET` `+0xCF7750`
  (-> `+0xB16900`); `FIND_GADGET` `+0xCE9FA0`; `DROP_GADGET` `+0xCE9ED0` (-> `+0xB0C490`, as
  SIGNATURES.md has it); **`DESTROY_GADGET` `+0xCF7730` (-> `+0xB0C370(holder, kind)`**: unhold,
  then `+0x849E30`); `DROP_WEAPONS` `+0xCE9EE0` (-> `+0xB0C940`); `SET_GADGET_HIDDEN` `+0xCEA200`
  (a byte per kind in a hide set, then `+0xB1C630`); `IS_GADGET_HIDDEN` `+0xCF7A50`.
- **Styles seen in code:** -1 (the default of a kind: the torch 54 at `+0x68C443`), and fixed ids:
  `0x2C3E988E360299` and `0x0EE4D35950FD31AB` (a katana 7 with its scabbard 41, two looks),
  `0xF230A2F676` (a spear 15), all at `+0xA852D5..+0xA852ED`. Jin's gear data gives a kind at
  `+0x64` and a style at `+0x70` (`+0x8DE243..+0x8DE24F`), so Jin's sword kits and bows are styles
  of kinds 7, 10, 11 [static; which gear is which: **[unknown]**].

### 2.2 The minimal safe call (game thread only)

```
// once: the registry entry exists and its template is alive
entry = FindFactory(kind, style)                 // +0xB16C40
if (!entry || !*(void**)entry) -> not remakeable now (log it; the mod's marker as today)
w = MakeGadget(kind, style)                      // +0xB16BC0; 0: refused (log)
// w belongs to no one and is not shown yet
ShowEntity(w)                                    // +0x8465D0
WriteToGame(w, place in front of the eye)        // ForeignWeaponGame.cpp, TransformChanged
SetMotionKind(w + 0x300, Dynamic)                // +0x9E4770
CleanupAdd(0x14AFE10, w, 7000 cm, keep s)        // +0x70F380 (xmm2 distance, xmm3 lifetime),
                                                 // so the game removes it in time, as its own drops
```

- **Never call `ENSURE_GADGET` on Jin's holder** with a kind he carries (7 katana, 41 scabbard, 6
  tanto, 10/11 bows, 13 quiver ...): with another style it **destroys Jin's own** first
  (`+0xB16958..+0xB16965`).
- The alternative with the game's whole drop: `+0x87C700(w, holder)` then `DROP_GADGET(holder,
  kind)`. It also adds the second list and the drop event, but needs a holder with no other gadget
  of that kind (a dead enemy's), and its launch is the holder's speed plus 1 to 5 m/s. Keep it as
  the fallback if `ShowEntity` alone does not bring a made gadget into the world (P4).
- **Unknowns for P4:** whether `+0x5A3AB0` puts the new entity under some parent (`w+0x38`), what
  `+0xE2` reads right after the make, and whether a made gadget with no holder draws, collides and
  lights like a dropped one.

### 2.3 The other spawns the owner listed

| Wanted | What the game has | Status |
|---|---|---|
| Enemy death drops | the handler `+0xB33C10` calls `DROP_GADGET` for every kind 0..0x3C [repo, static]; `+0xA5CE60`, `+0xA85770` too | a drop of an existing object; the factory makes new ones |
| Loot containers and bodies | `CLootTable`, `CLootNpcsComponent`, `DROP_LOOT`, `ADD_LOOT_ITEM` (`+0xCF96A0` stored); body loot ends in the count adjust `+0x8E26C0` (`+0xAA788B`, `+0xAA7D7B`) [static, LEGENDS-GEAR.md 2.4] | counts, not objects |
| Jin's sword when he dies | the same death handler (a lead; Jin's gadgets are in his holder `[jin+0x9C8]`) | not needed: a death is a load |
| Weapon racks, impaled bodies | static scenery (`rack_swords_a_gm`, `corpse_*_impaled_*`) [repo: ENEMY-WEAPONS research 2] | not objects; not spawnable |
| Legends items (via the bridge) | augment records in the inventory (`+0x2D50`, 0x50 each: id u32 `+0x0`, info index `+0x4`, kind `+0x10`; 51 info rows) [repo: LEGENDS-BRIDGE.md 4.1] | data: name, description, rarity, Ki for the menu; never a world object |
| Consumables as world pickups | none in the story: loot is counts (`ADJUST_CRAFT_ITEM_COUNT`, banks `+0xC50`/`+0x2F40`/`+0x4AE0`, `InfiniteArrows.h CountAt`). The ammo spawn `+0xBABA70(kind, matrix)` makes a flying ammo object (kunai 18, smoke 19, ... `LegendsPickup` 22) [repo: SmokeAtPoint.h] | a kunai or bomb item stays a count; a `LegendsPickup` (22) as a touch pickup is a lead only |
| Armour | gear kinds (GEARK, 336) shown by the display path `+0x590520` [repo: ARMOUR.md] | data; on the ground it stays the mod's bundle marker |

---

## 3. The table

| Item kind | Stable id | Keep-alive | Spawn known | Save and load |
|---|---|---|---|---|
| Taken sword / pole / heavy (types 7, 8, 9, 15, 16, 33, 44, 45, 47, 48, 49, 50, 53, 59) | gadget kind `def+0x330` + style `def+0x338` | **yes** (section 1; the back slot already keeps one) | **yes, if a template is registered**: `+0xB16BC0(kind, style)` | object gone; remade from (kind, style) on Drop or Equip; else the marker |
| Taken shield (17 round, 18 tall, 56 buckler) | same | **yes** | same | same |
| Enemy bows (19, 20), torch (54), grenades (21) | same | possible, not taken today | same (torch: style -1) | same |
| Katana item (mod perk) | mod id; could carry a katana style (kind 7) | n/a (Jin's blade stays his) | a real katana on the ground: kind 7 with a registered style | data |
| Kept item with no object (#12 today) | mod id + `type`; **no style** recorded | none | by "the first live template of that kind" (style unknown) | data |
| Armour, head, mask | GEARK + dye + tier | n/a | not an object | data (gear file) |
| Charms | mod id + perk; Legends `LegendaryCharm01..05` GEARK, AUGMENTK | n/a | no | data |
| Kunai, smoke-bomb pouch | mod id; craft kinds for the counts | n/a | counts only (`+0x8E26C0`) | data + the game's banks (saved) |
| Arrows, bombs, supplies | craft kind (`CountAt`) | n/a | counts only | the game's own save |
| Legends augment | augment id u32 + AUGMENTK + info index | n/a | `CREATE_AUGMENT` is script (`+0x960100`), not used | in the game's inventory blob (do not write it, LEGENDS-GEAR.md 2.5) |

---

## 4. Probes (read only first; words for `enemy_weapons.txt`, to build first on Day 4)

None of these words exist yet. P1 is read only and about 60 lines in `EnemyWeaponProbeGame.cpp`; P2 and
P4 write and must stay behind their own words (dev only, never in the shipped defaults).

| # | Word | Reads / writes | The player does | Lines that answer |
|---|---|---|---|---|
| **P1** | `factories` | read: the registry `+0x1821C48`/`+0x1821C50` at load and when its count changes; each followed weapon's style `def+0x338` | Load a save, ride to a camp, kill a swordsman, a spearman and a shieldman. Fast travel once and kill one more. | `eweapon factories: N registered (k with no template): kind 17 (round shield) style 0x... template ...  vtable +0x... \| ...`; on each death `... type 17 style 0x... REMAKEABLE (a live template)` or `NOT remakeable (no template now)` |
| **P2** | `park_test` | write: a weapon let go at the satchel is hidden (`+0x848240`), deadline held, weak slot; after 20 s shown again at its place and Dynamic | Take a dead enemy's shield, let go at the satchel, wait 20 s, watch it come back. Once more, then walk 100 m away and back. | `eweapon park: HID <w> (+0xE2 a -> b, motion kind 1, deadline held)`; `... SHOWN after 20.0 s (+0xE2 b -> a), landed at (...)`; `... weak slot cleared at N s (the game freed it)` |
| **P3** | `park_test` (same) | as P2 | Park one, fast travel, then save and load. | after the travel: `still parked` or `weak slot cleared`; after the load: `eweapon: the cleanup lists were emptied (a load): k parked objects went with it` |
| **P4** | `make_test` | write: on the first `factories` entry of kind 17 (or the word's `make_kind N`), `+0xB16BC0`, then show, place 1 m ahead, Dynamic, cleanup add 120 s | Stand by a fresh kill, press the debug key once. | `eweapon make: MADE <w> kind 17 style 0x... (+0xE2 x, parent P, holder 0); SHOWN; it fell to the ground at ... (drawn: look)`; or `REFUSED: no template` |

Read the log after the bout (no forms). The player's part of P2 to P4 takes about 5 minutes.

---

## 5. Build plan for Day 4

| Step | What | Effort | Risk |
|---|---|---|---|
| D4-0 | P1 probe (read only) + the style on every `eweapon` death line + a log-only hook on `+0x710550` | 1 h | low |
| D4-1 | `gear::Item.style` (u64, **saved as a hex string**: a JSON number cannot hold 64 bits), set at each take, sling and first keep; selftests for the round trip and for old files with no style | 1 h | low |
| D4-2 | Keep-alive: `RealItems` (pure state + selftests: park, restore, slot cleared, cap 8, oldest falls back) and the game side (hide, deadline, weak ref; show, place, Dynamic); the menu's Drop and Equip use it before the marker | 4 h | medium: the hide's effect on physics (P2), the second list `+0x3497A18` |
| D4-3 | Spawn fallback: Drop or Equip of an item with no live object -> `+0xB16BC0(kind, style)` when its template lives (style unknown: the first live one of that kind), show, place, Dynamic, cleanup add; else the marker, logged with the reason | 3 h | medium-high until P4: the made gadget's world state |
| D4-4 | Load: the hook clears every parked slot, the items stay; the back slot's record (Equipment.h, `CanRemake`) remakes its weapon with the same call | 1 h | low |
| D4-5 | Signatures for the new calls (below) in SIGNATURES.md, checked at install; one switch word to turn real items off (marker only) | 1 h | low |

Order: D4-0 and the P1 bout first; D4-1 and D4-2 do not wait on it. Build D4-3 only if P1 shows live
templates for the enemy kinds near a camp. About 1.5 days in all.

Signatures (unique in `.text`, rel32 and rip displacements as `??`) [static]:

| Name | Offset | Pattern |
|---|---|---|
| MakeGadget | `+0xB16BC0` | `40 53 48 83 EC 20 4C 63 05 ?? ?? ?? ?? 48 8B 05 ?? ?? ?? ??` (its two rip reads give the registry) |
| FindFactory | `+0xB16C40` | `4C 63 05 ?? ?? ?? ?? 48 8B 05 ?? ?? ?? ?? 4F 8D 0C 40 4E 8D 04 C8 49 3B C0 74 11 39 48 08` |
| EnsureGadget | `+0xB16900` | `48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 48 8B 41 40` |
| ShowEntity | `+0x8465D0` | `0F B6 81 E2 00 00 00 A8 01 74 32 84 C0 78 2E 24 FE` |
| HideEntity | `+0x848240` | `0F B6 81 E2 00 00 00 A8 01 75 17 0C 01 88 81 E2 00 00 00` |
| WeakAdd | `+0x8427A0` | `48 89 5C 24 08 57 48 83 EC 20 48 83 39 00 48 8B FA 48 8B D9 75 0E 48 89 11` |
| WeakRemove | `+0x842890` | `4C 8B CA 48 3B 11 75 08 48 C7 01 00 00 00 00 C3` |
| SetHolder | `+0x87C700` | `4C 8B DC 53 55 48 81 EC F8 00 00 00 48 8B 81 A8 05 00 00` |
| CleanupAdd | `+0x70F380` | `48 85 D2 0F 84 45 01 00 00 48 89 5C 24 10 56 48 83 EC 50` |
| DestroyGadget | `+0xB0C370` | `48 83 EC 28 48 8B 41 40 48 63 49 48 48 8D 0C C8` |

Risks across all steps: every call on the game's thread only (as `DoTake`); `__try` round each call
with a fault latch; a template that dies between the lookup and the make (do both in one call, as
the game does); an object freed under us (the weak slot); the shift by one in the registrar (checked
here by what each function does, not by its name's place).

## Sources

- Static reading of GhostOfTsushima.exe v1053.9.1110.1020 (a read-only copy), my own analysis.
- The repo: EnemyWeaponProbe.h (cleanup list), ForeignWeapon.h / ForeignWeaponGame.cpp (take, hold,
  back slot), BackSlot.h, GearDrop.h, GearGame.cpp, Gear.h, docs/MORE-WEAPONS.md, docs/EQUIPMENT-LOOT.md,
  docs/INVENTORY-REDESIGN-NOTES.md, docs/LEGENDS-BRIDGE.md, docs/LEGENDS-GEAR.md,
  docs/ITEMS-AND-INVENTORY.md, docs/SPAWN-NEVER-APPEARS.md, docs/RE-NOTES.md, docs/EFFECTS.md,
  captures/ENEMY-WEAPONS-RESEARCH-2026-12-07.md.
- tsushimavr.log, 2026-12-16 14:00 (the drop of #12) and 09:27..09:42 (`eweapon: KEPT`, `keep over`,
  `GONE ... the game cleared it`).
