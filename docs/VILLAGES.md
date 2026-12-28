# Villages: the table, the capture and the editor

## How to use the editor

1. **Open `tools/villages.html`** in Chrome or Edge (double-click it). It needs nothing installed and asks
   nothing from the network. It starts on a made-up sample you can play with.
2. **Open your files.** `Open the game folder` reads everything and can save back. Chrome and Edge refuse any
   folder inside `Program Files`, where Steam installs by default. If the game is there, use `Choose files`
   and pick `villages.txt` (beside GhostOfTsushima.exe), then `villages_capture.txt` and `current.txt` (both
   in `TsushimaVR Save\<number>\TsushimaVR Territory`). Any of them alone works too.
3. **Change things.** Pick a village on the map or in the table. Set its trade, roles, cap and on/off; add
   vendors, drag them on the map, drag the arrow to turn them. Slanted values and the word "default" mean
   villages.txt doesn't say, so the mod's own default counts. `Regions` shows which trades nobody has.
4. **`Review and save`** shows what changes, then saves, keeping the old file as `villages.txt.bak-<time>`. With
   `Choose files` you get downloads instead: put `villages.txt` in the game folder yourself. A running game
   reads the new file within a few seconds.

**To get the map (the capture):** put an empty file named `villages_capture.txt` in the game folder and play
for a minute. The mod writes the villages, fortresses and the game's own vendors to a file of the same name in
the `TsushimaVR Territory` folder. **To log a spot for a vendor:** stand there, face the way it should face, and
click both sticks together (this also shows or hides the debug panel). It appears in the editor as `here 1`,
`here 2`. The capture holds names and places from the game: it stays on your PC, never in the repository.

## The design

Status: designed 2026-12-21 with the owner's answers folded in; steps 1 to 4 are built and untested in the game
(see "As built" at the end). The owner asked for "a tool to track and manipulate these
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
- **trade**: one of the economy's nine (`rice bamboo weavers mine forge tannery silk mint timber`). **Rice is what
  makes Food** (12 an hour against 2 from the others), which hires fighters and keeps villages fed
  ([MORALE.md](MORALE.md)), so rice should not all sit in one corner of the map. Any trade
  in any region is allowed; the editor warns when a trade sits outside its usual region.
- **roles**: any of `headman recruiter smith trader`, in any village, game vendor or not (the owner,
  2026-12-21: "we want to be able to place vendors wherever we want"). Where each one stands is a `vendor`
  line (below); a role with no line stands at the game's vendor if there is one, else at the village centre.
- **cap**: the stock's ceiling in hours of production (the economy's `capHours`, per village).
- **on**: `off` takes the village out of the economy (no production, no Collect), for testing or balance.

**Vendors, placed like the enemy spawner** (the owner, 2026-12-21). A `vendor` line puts a role at a spot:

```
vendor  0x9988E08C5C2AC3FC  smith   x=1234.5 y=-8765.0 z=12.0 yaw=90  look=smith   on
vendor  0x9988E08C5C2AC3FC  trader  x=1240.0 y=-8770.0 z=12.0 yaw=180 look=merchant on
```

A village may have any number of vendors, several of one role too (the owner, 2026-12-21: "Several
allowed"), each line its own, like the enemy spawner's entries. An optional `tag=smith_east` names one within
its village, so the editor can keep track of it; an untagged vendor is known by its place among its village's
vendor lines (the editor writes them back in the same order).

The village id it belongs to (it opens with that village's phase, MACRO-LOOP.md 6.1), the role, the spot in
the game's world (cm) and facing, and which look the vendor wears. The editor places them by clicking the
map, or with "here" from a position the capture logged in the headset. Positions are ours, so they ship.

What stands at the spot comes in two steps:
1. **A vendor point (works now):** the mod's own marker (a lantern and banner, drawn like the gadget meshes)
   and the mod's own prompt; walking up and pointing opens the role's page (Smith, Trader...). No person.
2. **A vendor person (after the follower probe):** a friendly person spawned at the spot, through the spawn
   system's own caller (`Vendor`, like Fortress and Relief), standing still and never fighting. This needs
   the friendly-spawn question answered first: the Ghost Host clones came out on the enemies' side in
   bout 384 (their team comes from the donor roster), so MACRO-LOOP.md's WP0-A part 2 probe decides it. If
   friendly people can't be spawned, vendors stay points, or move the game's own vendor person to the spot.

Missing file, missing line or a bad value: the built-in default for that village (today's hash pick,
`Economy.h TradeOf`), so the mod always works without the file. The mod logs, once at start, how many
villages came from the file and how many from defaults, and every line it could not read.

**Shipped:** hand-picked (the owner, 2026-12-21): `res/villages.txt` carries our chosen trade, roles and
vendor spots for each of the 14 villages, set once in the editor and tuned in the headset. It holds only our
choices keyed by id, never game data from its files. Ids are numbers the mod already reads from the game at
run time, like the signatures it ships; the `name` column is the village's common place name, written by us.

**A player setting** (the owner, 2026-12-21): documented in docs/MOD-SETTINGS.md like the other mod files,
registered in LauncherCore.h and tools/uninstall.ps1, and never written by the launcher (LauncherMayWrite).
Like every other mod file (ShippedDefaults.h), the mod writes the shipped `villages.txt` itself, once, when
the game folder has none, and never touches one that is there: an update never overwrites a player's
changes, and the mod logs when the player's file predates the shipped one.

**Reload:** the mod re-reads `villages.txt` when its modification time changes (checked every few seconds
on the mod's worker, never on the game or XR threads), so the editor's changes show in a running game.

## The capture

A development switch, `villages_capture.txt` (registered in LauncherCore.h and uninstall.ps1, shipped off):
while on, the mod writes `TsushimaVR Territory\villages_capture.txt` with every village and fortress it has
read: id, the game's name, kind, the village area's index, position (x, y, z), the vendors within 100 m
(Swordsmith 15, Tailor 16, GeneralStore 18, by HERODESTK kind) and the Ki region from the borders. The game
lists all its map locations at once, so a minute of play should fill it.

The capture stays on the owner's PC: it holds game-derived names and positions and is never committed. The
editor reads it to draw the map and to start `villages.txt` (one line per captured village with its
default trade and roles). Its lines are described at the top of `src/game/VillagesCapture.h`.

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
  economy's own numbers), time until full, cap, on. Sort by any column, filter by region, trade or phase.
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
rules. A shared table of made-up cases (`tests/data/village_cases.json`) is checked by
`village_cases_selftest` and by the page itself (`tools/villages.html?test`), so the two can't drift.

## The order of work

1. **Table and loader** (no headset), vendor lines included: `Villages.h` (pure: parse, defaults, validation) with
   `villages_selftest`; Economy.h reads the trade and cap from it instead of the hash; the reload check.
2. **Capture switch** (one headset pass to fill it): the writer in the territory game side.
3. **Editor, read-only**: map, table, region summary from the three files.
4. **Editor, design editing**: write `villages.txt`.
5. **Vendor points** (one headset session): the marker, the prompt and the role pages at a placed spot.
6. **Vendor people**: after the follower probe says friendly spawns work.
7. **Editor, debug state editing**: after the economy is wired into the game (Collect on the War page) and
   the craft-item probe has passed, since live stock only means something then.

## Decided (the owner, 2026-12-21)

1. Ship hand-picked trades, roles and spots for the 14 villages.
2. Vendors can be placed anywhere, like the enemy spawner (above).
3. `villages.txt` is a player setting.

## As built: step 1 (2026-12-21, untested in the game)

- `src/game/Villages.h` (pure; `tests/villages_selftest.cpp`): `Parse`, `Find`, `VendorsOf`, `DesignOf` /
  `PlanOf` (the file's fields, else the defaults), `Summarize` / `SummaryLine` / `ProblemLine` for the log,
  `Write` (the editor's side: `Parse(Write(t))` has the same design as `t`).
- **Names**: the words after the id that start with a capital or a non-ASCII letter (`Komatsu Forge`,
  `Ōmi`), or any text in double quotes; `-` for none. The fields after the name are told apart by their
  words, so their order is free; field words are lowercase in the file the editor writes.
- **Fallbacks**: a line with no id (or a vendor with no id or no role) is skipped and logged with its line
  number. A field's bad value (`0h`, `smith,cook`, `yaw=east`, half a spot) falls back for that field only.
  An unknown word is counted, logged and ignored. A field given twice on a line: the last wins.
- **Vendors**: any number per village, several of a role too; `VendorsOf` gives a village's in file order.
  Identity: the `tag=` word (letters, digits, `_`; unique within the village) when given, else the place
  among the village's vendor lines; `Write` keeps both, so parse, write and parse again change nothing.
- **Duplicates**: the same village twice: the last line wins. The same vendor twice (the same tag in a
  village; or, untagged, the same role, spot and look): the last wins in the first one's place. Two
  vendors of one role at different spots (or with different looks or tags) are two. The log says so.
- **Economy**: `Economy.h VillagePlan` (trade, cap, on) and overloads of `Accrue`, `MsToFull`, `Waiting`,
  `CollectRefusal`, `Collect` and `RaidHeld` that take it; `DefaultPlan` is the hash, the tuning's cap, on.
  Off: no production (the stock is kept), Collect refused; a held raid still pays.
- **Shipped**: `ShippedDefaults.h` writes `villages.txt` once with only its format in comments; the
  owner's picks replace it later (an unchanged shipped file is brought up to date by `SwitchMigrate.h`).
  Registered in `LauncherCore.h` (DevSwitches: listed read only, never written) and `tools/uninstall.ps1`.
- **Reload**: `src/game/VillagesGame.cpp`, a feature-table row on the control thread: the file's time and
  size are looked at every 2 s, and a change reads it again and logs the summary and each problem.
  `villages::Current()` gives the last table to any thread. The economy plays by it (MACRO-LOOP.md 5.4).

## As built: steps 2 to 4 (2026-12-22, untested in the game)

- **Capture**: `src/game/VillagesCapture.h` (pure; `tests/villages_capture_selftest.cpp`) writes, reads and
  merges the file; `VillagesCaptureGame.cpp` reads the game. The map locations can only be read on the game's
  thread (`OccupationGame.h`), so a compact copy is taken there every 15 s of play and the rest (merging,
  writing) is done on the control thread, where `villages.txt` is read.
- **Nothing is lost**: a second session adds to the file. A place keeps its first position (a map marker can
  follow the player after a reload); lines a newer mod wrote are kept; a file that can't be read is not
  written over.
- **`area`** is the territory book's village-area index (`Liberation.h AssignRegions`), the game having no
  link of its own between camps and villages. **The name** is the game's text for the location's map label;
  that the label is a text id is a guess until a capture shows names. Without one the editor shows the id.
- **"here"** is the existing chord of both stick clicks, only listened to while the switch is on.
- **The page's copy of the rules** sits at the top of `tools/villages.html`, each part naming its C++ file.
  Change a rule in the C++ first, add a case, fill in its answer from `village_cases_selftest --print` (read it
  before you keep it), then change the page until its tests pass too:

  ```
  chrome --headless=new --user-data-dir=<a temporary folder> --allow-file-access-from-files
         --virtual-time-budget=60000 --dump-dom "file:///<repo>/tools/villages.html?test"
  ```

  The page's title becomes `PASS` or `FAIL <n>`. Opened by hand, it asks for the cases file.
- **Edits** rewrite only the changed words of a line: comments, unknown words and spacing stay. A new vendor
  gets a tag of its own (`smith_1`), and its role is added to the village's roles if it was not there.
- **Saving** reads the disk again first, and once more just before writing. If the file changed, it offers
  to reload or to merge; a value changed on both sides is asked about.
- **The fortress bonus** in "Full in" counts the fortresses of the village's region that are yours and not
  under a raid, as the game does (`EconomyPlay.h FortressesFreed`). The page does not show Food or morale's share
  of the work yet (docs/MORALE.md), so a Steady or Loyal village fills a little sooner than it says.
- **Vendor points** (step 5): walking up to one opens its talk ([DIALOGUE.md](DIALOGUE.md), 2026-12-28, untested in the
  headset). No marker is drawn there yet.
- **Not built**: editing live save state (step 7), vendor people (step 6).
