# Inventory and Equipment redesign: notes for Day 4 (research, 2026-12-16)

The owner (2026-12-16, headset): a UI/UX redesign of the Inventory and Equipment pages that looks
like the Legends equipment/inventory screen, reachable from the bridge, with the VR menu built that
way. This page is research only; nothing here is built. It sums up what the Legends screen is (from
public descriptions and from the game's own UI data that our probes and the bridge can read), what
the bridge offers to reach it, and how our VR menu could mirror it.

Tags: **[public]** a cited source, **[static]** read in the exe (earlier notes), **[live]** in a log,
**[guess]** inferred. Clean room: public facts and our own reading of the game only.

## 1. The Legends gear screen

**What public sources say** (launch-era guides, 2020-21):

- **Where it is:** Legends' main menu, then **Character**, then **Gear**: "a good look at all of the
  weapons and charms you currently possess" [public: twinfinite.net, "Ghost of Tsushima Legends
  tips and tricks" (quoted from a search result; the page refused a direct fetch)]. Gear is changed
  between matches from that menu [public: blog.playstation.com 2020-10-16, "7 essential gameplay
  tips", cited in LEGENDS-GEAR.md 1].
- **Five slots:** Katana, Ranged weapon, Charm (talisman), Ghost Weapon 1, Ghost Weapon 2 [public:
  gamepressure.com/ghost-of-tsushima/rewards/zf11454]. **Ki** is the power level of what is
  equipped and gates the difficulties [public: thesixthaxis.com 2020-10-20, "Legends guide: tips and
  tricks for beginners"]; it is the average of the five [public: thesixthaxis.com 2020-10-24, in
  LEGENDS-GEAR.md 1].
- **One inventory for every class:** "all characters share the same inventory" [public:
  thesixthaxis.com 2020-10-20].
- **Actions on a piece:** Square opens the modifications screen (reroll the item, its property or
  its perk); X reforges (Blue or better); **hold Triangle for two seconds to dismantle** (not the
  starter items) [public: twinfinite.net tips, as above]. Rarity shows as a colour (green normal,
  blue rare, and up) [public: same].
- Not found in public text: the exact panel layout (where the list, the card and the character
  sit). Before drawing it, Day 4 should find a public description of it (a guide, or a video's
  narration) and cite it; section 3 is our proposal, not a copy.

**What the game's own UI data says** (no Legends screen is opened by the mod):

- The game has 88 screens ("UI maps", GAME-MENU.md 1.1) [static]. Legends' are 37..54 and 66..72,
  by the exe's own names: `LegendsMenu` 37, `LegendsMenuTabs` 38, `LegendsRolesTabs` 39 (the class
  tabs), `LegendsEssence` 40, **`LegendsPlayerOverview` 41**, `LegendsCustomStory` 42 ...
  `LegendsRoles` 48, `LegendsOptionsMenu` 49, `LegendsMissionInfo` 50, `LegendsSocial` 51,
  **`LegendsCrafting` 52**, `LegendsLeaderboards` 53 (src/game/GameMenu.h). The gear view is most
  likely `LegendsPlayerOverview` under `LegendsMenu`'s tabs, with reroll/reforge in
  `LegendsCrafting` [guess]. Story's gear is `ItemsPage` 32 (the Gear tab), a different screen.
- The items behind it are the game's **augments**: one list in the inventory object (`+0x2D50`,
  0x50 bytes each: kind, rarity, level/Ki, two stats and a trait), the definitions in the augment
  manager (51 kinds, 120 passives with `PASSIVE_DESCRIPTION`), five equip slots, and a "new" flag per
  kind (`HAS_NEW_AUGMENT`) [static: LEGENDS-GEAR.md 2, LEGENDS-BRIDGE.md 4.1]. In story the list and
  the definitions are **populated** [live: `gear probe: ... x 51 ... POPULATED`, 2026-12-15/16].

## 2. What the bridge offers to reach it

| Way | What it gives | Use for the redesign |
|---|---|---|
| The augment data, read only (`gear probe`, LEGENDS-BRIDGE.md 4) | the game's item names, descriptions, rarities, Ki and stats, in story, without the mode byte | the page's names and perk text in the game's own words; our `gear::Item` stays the truth (4.3's mirror is later) |
| The screen reader (`game_menu.txt probe`, GameMenu.h) | which of the 88 screens is up, its lit row's text | nothing to open: Legends' screens are script-driven (`t_menu`, `TRIGGER_UI`) and some natives are online; **we never open them** (LEGENDS-BRIDGE.md 4.3) |
| The hub (`title_scene.txt legends`, LEGENDS-HUB-MENU.md) | `tsu` + `m_lm_menu` as the VR main menu's backdrop, no session (untested) | the redesigned page as a panel page of the hub's VR main menu, next to New game / Continue |
| The game's Gear tab (inventory.txt `on`) | the tab is sent back (B) and our Equipment page opens [live] | stays the way in from the game's own menu |

So "reachable from the bridge" means **our page, fed by the bridge's data and shown in the hub and
in play**, not the game's Legends screen itself (it needs the Legends session).

## 3. How our VR menu could mirror it

The VR menu today (InGameMenu.h): one flat panel, a title, up to 10 text lines on the left and 8
one-word rows on the right (`side`), pure builders with self-tests (InGameMenuInventory.h,
InGameMenuEquipment.h). A Legends-like page needs a few new layout pieces, each pure and tested:

1. **The slot column (left):** a card per slot, Legends' five first: Katana, Ranged (the game's
   bow, read only), Charm, Ghost 1 (kunai pouch), Ghost 2 (smoke-bomb pouch); then ours: Head,
   Mask, Chest, Back, Charms 2-3. Each card: the piece's name, a **rarity colour bar**, its Ki,
   "NEW". The total **Ki** (average of the worn pieces, as Legends) at the top.
2. **The centre:** the samurai in the worn armour (the menu body, `ShowMenuSamurai`, display only)
   or, until that is shown, the stats line (`StatsText`: hit, damage taken, Resolve).
3. **The list (right):** the satchel's pieces **for the chosen slot**, sorted by Ki or rarity
   (`SortedSatchel`), rarity-coloured, NEW first; 6 per part with Next.
4. **The item card (under the list):** name, rarity, Ki, perk lines in the game's words (from the
   augment data when the bridge gives it), and a **compare** line against what is worn there
   ("+3.1% hit over your katana's").
5. **Actions, one word each (the OneWord rule):** Equip, Unequip (greyed and said when the satchel
   is full, as now), **Drop as a hold** (Legends' hold-to-dismantle feel; the piece then falls in
   front of you, GearDrop.h), Inspect. No reroll/reforge/dismantle currencies in the beta.
6. **Framework work:** a `cards` layout kind beside `dots` and `side` in `PageContent`, a tint per
   row (the rarity hue, GearLook.h `RarityHue`), a card region, and hold-to-confirm rows (the
   laser held 1 s on the row, a ring filling). The pages keep their ids and actions
   (`open:`, `wear:`, `stash:`, `drop:`), so GameInventoryGame.cpp's row handling stays.

**Order for Day 4:** (1) the layout pieces and their self-tests, (2) the Equipment page rebuilt as
the slot column + list + card (the Inventory page's groups fold into it: Worn = the slot column,
the satchel = the list), (3) the hold-to-drop row, (4) the game's names and descriptions from the
augment data, behind a check that the info index is in range (LEGENDS-BRIDGE.md 4.4 risk 2), (5)
the page in the hub's panel once the hub runs.

## Sources

- twinfinite.net, "Ghost of Tsushima Legends tips and tricks" (2020-10):
  https://twinfinite.net/guides/ghost-of-tsushima-legends-tips-tricks/ (and its page 2)
- thesixthaxis.com, "Ghost of Tsushima Legends guide: tips and tricks for beginners" (2020-10-20):
  https://www.thesixthaxis.com/2020/10/20/ghost-of-tsushima-legends-guide-tips-tricks-for-beginners/
- gamepressure.com, "GoT Legends: Rewards": https://www.gamepressure.com/ghost-of-tsushima/rewards/zf11454
- blog.playstation.com, "7 essential gameplay tips" (2020-10-16), as cited in LEGENDS-GEAR.md 1
- Ours: GAME-MENU.md, LEGENDS-GEAR.md, LEGENDS-BRIDGE.md, LEGENDS-HUB-MENU.md, VR-INVENTORY-RESEARCH.md,
  EQUIPMENT-LOOT.md, src/game/GameMenu.h, src/game/InGameMenu.h
