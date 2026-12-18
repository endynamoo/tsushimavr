# Inventory and Equipment v2: each piece as its own game model (2026-12-18)

The owner (2026-12-18): "In the same sense we gotta do inventory and equipment v2 now with 3d models
instead of the same kunai for everything, the 2d references can come from the art the VR menu is doing."
Then: "It would be nice just to directly draw the model from the game model you get too, so it's all
cohesive and unified."

Branch `feat/inventory-3d`. Switch `item_models.txt` (shipped present; `off` keeps the words). Status:
**built, read against the real install offline (item_model_selftest --install), NOT seen in the headset.**

Tags: **[data]** read from the player's own archives (names, hashes, sizes, offsets only; nothing of
the game's is in the repo), **[built]** in the code and its self-test, **[guess]**.

## Short answer

- The mod reads each item's mesh **straight from the player's install at runtime** (no file made, no
  game data shipped or copied): `cache_pc/psarc/gapack_meshes.psarc` for the `.xmesh`, and the mesh's
  metadata record from whichever `gapack_misc_<x>.psarc` package the game keeps it in. The places are in
  a generated index (`src/game/ItemModelIndex.h`: 30 item meshes and 4 lying samurai bodies for the spirit start's dead samurai (docs/SPIRIT-CREATOR.md stage B), 260 records, their entries' name hashes and the records'
  offsets), checked byte by byte at runtime (the hash, the counts, the formats, every index in range).
- The model is drawn **on the CPU into the menu's own picture** in the menu's ink look (light ink on the
  dark panel, a rim in the rarity's colour, a paper line along the silhouette): `src/game/ItemInk.h`. The
  panel is one quad, so both eyes see the same thing; the GPU and the headset frame rate are untouched.
  A worker thread at the lowest priority reads and draws; the XR thread only blits ready pictures.
- The Equipment page's views (`InGameMenuEquipment.h`) show the pieces as tiles (Worn: two rows of
  five; Inventory: a shelf of the part's five; the Item view: the piece large, turning slowly, with its
  name, perk and place under it). Pieces with no mesh (charms, chest armour, the smoke-bomb pouch) show
  the menu art's icon (feat/menu-art), once that branch is merged and wired (one line, below).
- "Look" on the Worn view opens the Samurai page, whose preview is the game's own body wearing the set.

## 1. Where an item's model is [data]

| Step | What | Notes |
|---|---|---|
| Archive | DSAR of LZ4 blocks around a PSARC | `ClassBank.h` documents both; `classbank::Dsar` reads them |
| Entry | the PSARC table is **sorted by the MD5 of the name**; the manifest (entry 0) lists the names alphabetically | so an entry is found by `MD5("/meshes/<name>.xmesh")`, not by the manifest's order (the first index made used that order and drew trees and torii gates for katanas) |
| `.xmesh` ("SMBS") | u64 at 24 the buffers' start; u32 at 40 the submesh count; per submesh {u64 hash, u32 index offset, u16 lod, u8 streams n, u32 x n stream offsets} | the lod's high byte is the detail class (lower is finer); u16 indices first, then the streams; attributes can share a stream (position at +0, a half float at +6 of the same 8 bytes) |
| Record | at hash-24 {f32 offset xyz, f32 scale}; the hash; u64 at +32 the attribute count; u32 at +72 the index count; the attribute table right after at +96 (24 bytes each: format, stride, count) | not in a mesh-named package: found by scanning the misc archives for the hashes (tools/item_models/): 159 of the 218 item records in `gapack_misc_h` (`hero.xpps`, `heroine.xpps`), the rest (and the 42 of the bodies) in `gapack_misc_c` |
| Formats | 3252492 position 3 x s16 snorm x scale + offset; 3254029 position 3 x f32; 3252233 normal 10:10:10:2; 2205445 uv 2 x f16 | the game's cm, z up |

The layout was read in the player's files and cross-checked against the public description in the MIT
"Ghost of Tsushima Toolkit for Blender" (Dave349234, `importer/core.py`, `utils.py`): facts only, no code
of it is used (clean room). Textures are NOT read yet (the menu's ink look does not need them; see 5).

## 2. Which mesh shows which item (`ItemModelTable.h`)

| Item | Mesh | Known or guessed |
|---|---|---|
| Katana by stance: Water, Moon, Stone, Wind; Masamune's Edge | `katana_shimura_geom`, `katana_kaede_geom`, `katana_disciple_geom`, `katana_shimura_geom`, `katana_kaede_geom` (gold rim) | the meshes are the game's; the pairing is ours [guess]. Only three whole katanas (blade and hilt in one mesh) were found: `katana_adachi_geom`, `katana_masako_geom` and `katana_ryuzo_geom` are hilts alone (their blades are other meshes), `iyo_sword_geom` a fitting |
| Your own katana, tanto, bow | `katana_shimura_geom`, `tanto_kaede_geom`, `bow_medium_hero_rank1_geom` | Jin's own sword mesh was not found by name: stand-ins [guess] |
| Kunai pouch | `hero_ghost_throwing_dagger` (the game's kunai pair) | the mesh the forearm kunai came from |
| Helmets 01-04, half masks 01-04 | Sakai rank 1, samurai elite, monkey rank 1, Kamakura helmets; cloth, skull, menpo, wolf half masks | numbers matched by us [guess] |
| Tengu, Kiba Fudo, Oni masks 01-05 (06 = 01) | `hero_mask_tengu_crow`, `hero_mask_kibafudo`, `hero_oni_mask_0N` | by name |
| Kept weapons by game type | Mongol swords, spear (the poles), round and tall shields, axe, grenadier dagger, a wakizashi for type 7 | the kind's look [guess] |
| Chest armour, charms, smoke-bomb pouch, mace, torch | none: the menu art's icon | chest pieces are skinned sets in their rest pose |

## 3. How it is drawn [built]

- `ItemModel.h`: the parse and the checks; the detail class: the finest within **9000 triangles**; the
  pose: head gear (masks, helmets) from the hero's front (+x, z up: the records keep them where they sit
  on his head), anything else along its thinnest axis from the side its surface faces; a long thing lies
  along the picture's diagonal (flatter in a wide picture) and rocks 32 degrees about its length, a round
  one turns. Each fills the picture by its own outline (the same scale at every step of its turn).
- `ItemInk.h`: an orthographic z-buffered raster, 2 x 2 samples a pixel, light from the upper left, the
  shade mapped from a warm ink to the paper, the rarity's colour as a rim, a paper line on the silhouette
  and the creases. Both sides of every face. Premultiplied, the panel's channel order.
- `ItemShelf.h`: the cells' plates, the model or else the icon, the rarity's line at the foot, a
  vermilion mark for a new piece; the Equipment page's tile grid; the turn (one round in 9 s, 72 steps,
  8 pictures a second at most, only for the Item view's piece).
- `ItemModelGame.cpp`: the worker (lowest priority) reads a mesh the first time a cell asks for it,
  keeps the model, draws the pictures asked for (32 kept); the menu blits under a short lock.
  `InGameMenuGame.cpp` draws the cells over the kept page picture each time it is sent, and sends it again
  when a picture is ready or a turning cell's step comes.

## 4. Budget [built, measured offline]

- Read from the install: about 1 ms a mesh on the worker, once a session each (item_model_selftest
  --install, 30 of 30 read). 300 to 6800 triangles a model at the detail drawn (the wakizashi 16 500).
- A picture: 1 to 6 ms on the worker for a 220 x 196 one; a 9216-triangle ball at 110 x 98 in 1 to 2 ms.
- The XR thread: only blits (10 cells of 110 x 104 at most) when the panel's picture is sent anyway.
  The turning piece sends the panel's picture 8 times a second while the Item view is up (the lasers'
  dots already send it every frame they move).
- Memory: the models read (at most the 30 indexed, about 0.3 MB each) and 32 pictures.
- Nothing while the page is closed: the worker sleeps (it wakes on a cell's ask, else every 100 ms to
  look, doing nothing).

## 5. Next

1. **Icons**: after feat/menu-art merges, wire `itemshelf::IconSource()` to `menuart::Library::Get`
   (the names in `ItemModelTable.h IconOf` are the menu art's), and take its rarity colours.
2. **The world's pickups** (GearGame.cpp `ShapeOf`: a kunai for a katana, a scroll for a charm, a smoke
   bomb for the rest): the same models as GPU shapes of the gadget painter (scene-lit). Needs the
   painter to take shapes made at runtime (its shape table is fixed today).
3. Jin's own katana mesh (the hero's sword kits), the game's own item-to-mesh rows instead of our pairing,
   and the textures (`game.sprig.texmeshman`, the `.sps` bitmaps) for a coloured look if the owner wants
   one beside the ink.
4. A rescan (`tools/item_models/`) after a game update: the runtime refuses changed records and logs it.

## Logs

- `item models: item_models.txt there: the Equipment page shows each piece's own game model ...`
- `item models: <mesh> read from the install: N part(s) of detail class C, T triangles, V vertices, box ...`
- `item models: <mesh> NOT read from the install (<why>): its icon is shown instead`
- `item models: N picture(s) drawn in the last 10 s on the worker (lowest priority): X ms each, the longest Y ms`
- `vr menu (in game): N item cell(s) on the page: M with the game's model, K with an icon, B bare ...`

## Tools

`tools/item_models/item_models_scan.cpp` (finds the records' places) and `item_models_index.py`
(`--targets`, `--write`: checks each place and writes `src/game/ItemModelIndex.h`). Both read only.
