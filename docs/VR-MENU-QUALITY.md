# The in-game VR menu: quality pass (2026-12-18)

The owner, 2026-12-18: "Have a sub iterate on the vr menus that still need to be brought to the same
quality I think it was primarily the equipment screen but I haven't check the others."

The art pass (phase 1 3c166f1e3, phase 2 b19aeb60e) gave the menus header paintings, an icon on every
button and known line, plates, tiles, and "pictures before words": a hero picture at the top left and
grids of large pictures with a caption under each (the Samurai, Jutsu, Settings and Inventory > group
pages). This pass looked at every in-game page and sub-view against those (the Samurai page and the
Jutsu pages are the bar) and brought the weak ones to it.

## How the pages were looked at

`build\bin\menu_ink_selftest.exe --preview DIR` draws every page with the mod's own code (the same
`ig::Draw` the headset gets; the 3D item models are drawn as their icons, since the game's meshes are
read only at runtime), `skill_tree_selftest.exe --preview DIR` the Jutsu pages, and
`python tools/menu_ink_image.py --raw DIR` lays them over a made-up dusk into `docs/menus/`
(a `before_<page>.rgba` beside a page gives the before/after pair). The pages added for this pass:
every Equipment view with item_models.txt off and on, Inventory with models, the War table's map and
loadouts (`QualityShots` in tests/menu_ink_selftest.cpp).

## The audit

Page: what fell short -> what was done.

### Equipment (the main one)

| View | What fell short | Now |
|---|---|---|
| Worn (models off) | Nine text lines (the paper doll), a strip of eight 64 px tiles low down with a big gap above it; the Inventory row's label cut ("Inventory 5/2..(1..."); the stats line with no icon | The paper doll is a grid of ten slot cells (2 x 5, as the Samurai page): each slot's name at its top, its piece in its rarity's frame with "Ki 60" under it, an empty slot greyed with "your own" or "none"; the doll's lines stand under the cells. Over it: Ki and stats (ki icon), the satchel's count, the money, the tanto and bow. Pointing at Worn lights the worn pieces and names them under the grid. The Inventory row is one word with a gold NEW pill |
| Worn (item_models.txt on) | Ten 110 px model tiles at the very top with no slot names or Ki, the words under them in a different layout from the words-only page | The same grid; the models in the cells' pictures (AddGridModels), the slot names and Ki round them |
| Inventory (models off / on) | Off: a numbered text list. On: a shelf of models with the names again under it | The pieces as a grid (the Inventory page's group view): number or NEW at the top, rarity frame, Ki under; the lit row lights its piece and shows its name under the grid |
| Item | The plate at the bottom left (above Back) with a big empty middle; models on: a 584 x 196 model box with a thin rarity line and no rarity, Ki or name beside it; the Back row with the satchel's icon | A large hero (160 px) at the top left: the piece in its rarity's frame (models on: its model turning there, AddHeroModel), the rarity in its colour, Ki in gold and the name beside it; under it a line each for the perks (perk icon), where it goes (equip / worn icon) and its source; Back has the back arrow |
| Smith | Plate at the bottom; the Reroll costs on one line cut ("...its valu..."); the Upgrade row's palisade icon; Back with no icon | The piece as the hero (96 px; its model with models on); a line each with its picture: Upgrade (new anvil icon), Reroll a perk, Reroll its value (respec), Salvage (new broken-blade icon), the stock (supplies); Upgrade, Reroll, Salvage, Confirm and Back rows with those icons |
| Reroll | Plate at the bottom, the cost line cut | Hero, the perks, "Cost: ... a new perk." and "Its value only: ... Each reroll doubles them." on their own lines |
| Worn list (Take off) | Text lines | The worn pieces as a grid (slot name at the top, Ki under), each lit by its row |
| Gadgets & ammo | Plain text list ("Arrows 24 of 30"), no pictures | A grid: a cell a kind with its own picture (new arrows, dart, bomb icons; kunai and smoke pouches), "24/30" at the top, the name under |
| Materials | Plain text list, one icon (supplies) | A grid with new pictures (ore, steel, cloth, wood, flowers; supplies), the count at the top |
| The game's gear | Plain text list | The game's weapons as the hero ("4 of 25 slots"), a picture on every slot's line (helmet, armour, tanto, katana, bow, quiver, tool bag...) |

Also: the grids' badges (a slot's name, a count, NEW) sit on a dark slip so they read over the
rarity frames (every grid: Samurai, Jutsu, Inventory too).

### Inventory

| View | What fell short | Now |
|---|---|---|
| Groups (the first view) | Text lines, the satchel's plate at the bottom left, a gap between | The satchel as the hero ("5 / 24 carried", "1 new piece"), the lines under it with icons (kunai, ki), and the five groups as a grid (count at the top, greyed when empty), each lit by its row |
| Inspect (item_models.txt on) | BUG: the top of the page blank (the Equipment item view's blank lines for its model copied, the model not), no picture at all | The Equipment item view whole: the large hero with its turning model |
| Group (Weapons, ...) | Already a grid (phase 2) | Unchanged |

### The other pages

| Page | Verdict |
|---|---|
| Samurai (main, Head view) | The bar: grid of what is worn, icons on every row. No change |
| Jutsu (first view, schools, an art, learn, loadout, replace, respec) | Hero and grids (phase 2). Fine. Minor: a long art's text is cut at the page's last line (Urami's "Mark three, ..."): unchanged |
| Settings | Grid of its rows (phase 2). Fine |
| War table: Tales | Rows with the tale icon, the chosen row and its TRACKED tag, the confirmation toast. Fine |
| War table: map | Fell short: nine plain lines, only Loadout with an icon. Now: a picture on every line (Mongols' banners, yours the win flag, upgrades the palisade, raid risk and a place under threat the red flag, freed places the win flag, the legend the map) |
| War table: loadouts | Class icons on the rows. Fine |
| Training | Fell short: three plain lines, then four full-width rows ("Next: 3 Dodge"), the prompt cut at its first line. Now (TrainingPage.h, pure, checked by training_yard_selftest): a side page; the lesson is the hero (its own picture, e.g. crossed blades for Block and parry, its name, "11 of 12", "1 of 4 so far"); under it the whole prompt wrapped to three lines, the lessons done, the next lesson and the yard's state, a picture each; Start/Leave, Reset, Sparring and Next in the right column (Next one word, ticked when that lesson is done) |
| Paused (the first page), Quit | Painting, icons. Fine |
| The map card | The game's own map (the Map button opens it): not ours |

Not changed anywhere: the second Back on side pages (the row Back goes up a level, the foot Back to
the first page): both are used.

## Rules kept

- One word a button (in_game_menu_selftest's OneWord checks; the Inventory row is "Inventory" now,
  its count in the Satchel line and a NEW pill, PageRow::badge).
- Gender-neutral text (NoJin checks).
- One flat quad; the pictures are composed once per state into the kept picture (menuink::Painter),
  no per-frame work added. The large hero's model turns as the old large model did (8 pictures a
  second while it is up, ItemShelf.h kStepMs); the smith's views show the model still.
- The new icons (smith, salvage, arrows, bomb, dart, ore, steel, cloth, wood, flowers) are painted by
  tools/menu_art_bake.py like the rest; no game image. The game's models stay runtime-only.

## Pictures

Before/after pairs in docs/menus/ (`menu-<page>-before-after.png`), and each page alone
(`menu-<page>.png`).
