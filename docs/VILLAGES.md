# Villages: the table, the capture and the editor (design, for review)

Status: design only (2026-12-21). No code yet. The owner asked for "a tool to track and manipulate these
villages and control what they produce"; the editor is a web page on the PC.

## Why

The economy (`src/game/Economy.h`, merged into test/beta today) gives every village one trade, picked by a
hash of its id within its region (MACRO-LOOP.md 5.2). That's predictable per machine but not chosen: a
region can end up with no rice or no mint, and nobody can say "Azamo makes rice" on purpose. The roles
(headman, recruiter, smith, trader, MACRO-LOOP.md 6.1) depend on where the game's vendors stand, which
differs per village: smiths and traders stand in only 9 of the 14 villages (DIALOGUE-VOICE-RESEARCH.md).
So the design data needs one place, readable by people and by the mod.

## Two kinds of data, kept apart

| | What | Where | Who writes it |
|---|---|---|---|
| **Design** | what each village *is*: its trade, roles, cap, on/off | `villages.txt` in the game folder (new), defaults built into the mod | the owner (by hand or with the editor) |
| **State** | what is happening in this save: phase, stock, heat, fort level, last visit | the territory book, `TsushimaVR Territory\<slot>.txt` (exists, book v3) | the mod; the editor only in debug mode |

The design file never holds progress, and the book never holds design. A new save uses the same table; a
changed table applies to every save.

## villages.txt

A text file like the other mod files (docs/MOD-SETTINGS.md): one village a line, `#` comments, unknown words
logged and ignored, so an old mod reading a new file never breaks.

```
# villages.txt: what each village makes and who stands there (docs/VILLAGES.md)
# id                  name (for people)   region     trade    roles                  cap   on
0x9988E08C5C2AC3FC    Azamo               izuhara    rice     headman,recruiter,smith 3h   on
0x....                Komatsu Forge       izuhara    weavers  headman,smith,trader    3h   on
```

- **id**: the game's destination id, as the book has it (stable across loads). This is the key.
- **name**: only for people reading the file; the mod uses the game's own name at run time.
- **region**: `izuhara`, `toyotama`, `kamiagata`. Overrides the position-based region (KiLevel borders), so a
  village near a border can be placed on purpose.
- **trade**: one of the economy's nine (`rice bamboo weavers mine forge tannery silk mint timber`). Any trade
  in any region is allowed; the editor warns when a trade sits outside its usual region.
- **roles**: any of `headman recruiter smith trader`. The editor shows which roles have a game vendor nearby
  (from the capture), so a role without one is visible as "mod's own prompt" (MACRO-LOOP.md 6.1).
- **cap**: the stock's ceiling in hours of production (the economy's `capHours`, per village).
- **on**: `off` takes the village out of the economy (no production, no Collect), for testing or balance.

Missing file, missing line or a bad value: the built-in default for that village (today's hash pick,
`Economy.h TradeOf`), so the mod always works without the file. The mod logs, once at start, how many
villages came from the file and how many from defaults, and every line it could not read.

**Shipped:** the repo ships our own choices keyed by id (`res/villages.txt`), never game data: no names from
the game's files, no positions. Ids are numbers the mod already reads from the game at run time, like the
signatures it ships. The `name` column holds the village's common place name, written by us.

**Reload:** the mod re-reads `villages.txt` when its modification time changes (checked every few seconds
on the mod's worker, never on the game or XR threads), so the editor's changes show in a running game.

## The capture

A development switch, `villages_capture.txt` (registered in LauncherCore.h and uninstall.ps1, shipped off):
while on, the mod writes `TsushimaVR Territory\villages_capture.txt` with every village and fortress it has
read: id, the game's name, kind, the game's region index, position (x, y, z), the vendors within 100 m
(Swordsmith 15, Tailor 16, GeneralStore 18, by HERODESTK kind) and the Ki region from the borders. One pass
around the map in the headset fills it (or a save that has seen the whole island).

The capture stays on the owner's PC: it holds game-derived names and positions and is never committed. The
editor reads it to draw the map and to start `villages.txt` (one line per captured village with its
default trade and roles).

## The editor: `tools/villages.html`

One HTML file, no install and no server: open it in Chrome or Edge, point it at the game folder once (the
browser's folder access asks you to allow it), and it reads three files.

| Reads | For |
|---|---|
| `villages_capture.txt` | the villages, their positions (the map) and the vendors near each |
| `villages.txt` | the design: trade, roles, cap, on |
| the territory book (newest, or a chosen slot) | the live state: phase, stock, heat, fort level |

**Views**

- **Map:** every village as a dot by its position, coloured by phase, with the Ki region borders; click one
  to open it.
- **Table:** one row per village: name, region, phase, trade, roles, stock waiting (in items, by the
  economy's own numbers), time until full, cap, on. Sort and filter by region, trade or phase.
- **Region summary:** each region's trades (a missing trade is flagged), production per hour now, and the
  campaign's liberation tally (Campaign.h's rule).

**Editing**

- Design (always): trade, roles, region, cap and on, written back to `villages.txt`. The running game
  reloads it.
- Live state (debug mode only, a separate tick that says "this changes your save"): set a village's stock,
  phase or fort level in the territory book. The editor refuses while the book is newer than when it was
  opened (the game wrote it), copies the book to `<slot>.bak-<time>` before writing, and the mod reads the
  book again on the next load. Game memory is never written from the browser.

**The numbers match the game**: the editor's stock and payout maths is a JavaScript copy of Economy.h's
rules. A shared table of test cases (stock, phase, trade, expected items) is checked by `economy_selftest`
and by the editor's own test page, so the two can't drift.

## The order of work

1. **Table and loader** (no headset): `Villages.h` (pure: parse, defaults, validation) with
   `villages_selftest`; Economy.h reads the trade and cap from it instead of the hash; the reload check.
2. **Capture switch** (one headset pass to fill it): the writer in the territory game side.
3. **Editor, read-only**: map, table, region summary from the three files.
4. **Editor, design editing**: write `villages.txt`.
5. **Editor, debug state editing**: after the economy is wired into the game (Collect on the War page) and
   the craft-item probe has passed, since live stock only means something then.

## Open questions for the owner

1. Should the shipped `res/villages.txt` carry our hand-picked trade for each of the 14 villages (you choose
   them once in the editor), or ship empty so the defaults decide until tuned?
2. Roles: may a village without a game vendor still have a smith or trader (the mod's own prompt), or only
   where the game has one?
3. Should players see `villages.txt` as a mod setting they can change (documented in MOD-SETTINGS.md), or is
   it a developer file only?
