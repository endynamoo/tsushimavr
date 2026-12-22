# Fortress reactions: won → restored, lost → fortified (research + design, 2026-12-14)

Branch `research/fortress-react` (from `test/beta` bf0eaa4c). Research and design only: no feature
code. It feeds beta-week wave 2, items 6 and 7 (`build/housekeeping/captures/BETA-WEEK-PLAN.md`).

The owner (2026-12-14): *"when I died, it would recognize that a fortress attempt failed, and when I
killed everybody, it would notice that it was won ... once we win, maybe we can restore it and have
villagers show up, and then that's when shops and things show up ... if a fortress fails, it should
get fortified. We should make it so it becomes more Mongolian ... more enemies when they win, so
that there's like a give and take. And if we lose, like if you die at a fortress, then well, I guess
it's fine for now."*

Tags: **[live]** seen in the owner's logs, dumps or task snapshots; **[static]** read from the exe
or from the repo's code; **[join]** two live outputs joined offline here; **[guess]** inferred, not
checked. No game data is in this note: names, ids, counts and addresses only. The mission names come
from the name table in the player's own unpacked `game.sprig.xpps` (as STORY-STAMP.md names its ids);
the tool that read it is not committed.

## Built (feat/fortress-react, 2026-12-14): untested in the headset

`fortress_react.txt` (shipped `on`), `FortressReact.h` (pure, `fortress_react_selftest`) and
`FortressReactGame.cpp`. Tasks 1 to 7 of 4.3, with these differences:

- The book is `territory 2` (`fort restore fails` appended); a death's fortify is put back after the
  reload that follows it (a slot read reloads the book).
- Death verdict: a place being cleared within `leave` fails its attempt (the book's move,
  `Jin died in it`); an occupied place within `clear` with its alarm up (2+), or Mongols up within 60 m of the onryō, is fortified directly,
  once per 10 min. Riding off, a raid lost (`-> lost`) and fortress.txt's counter LOST fortify too.
- The ladder finds the garrison by place (hostile rosters within `camp`, else the nearest within
  300 m), not by mission. Members are added out of view. Level 3's "dead around it" and the drawn
  marker are not built.
- Towns: Komatsu and Azamo only (`towns`). The guard for `_cleared`: no town step while its own
  liberation mission is in play (1..3) or a scene is playing; a scene starting within 30 s of
  `_cleared` is logged. `no_cleared` skips that step. Refugee camps' `_shops` are not built.
- War table: a tally line ("Dug in 1/2/3 Restored n, m shops") and a level or stage per listed
  place. Rings and house marks on the dots need InGameMenu's dot drawing and are not built.
- Testing (dev only, 2026-12-15): add the word `dev` to fortress_react.txt, then either the war
  table's two rows ("Test: nearest place level +1", "Test: nearest place won", run when the menu
  closes; a "Test:" line names the nearest place, its distance and level) or the words
  `test_level <place> <0..3>`, `test_won <place>` (= `free`), `fortify <place>`, where `<place>` is
  `komatsu`, `azamo`, a 0x id or `nearest`. Each logs one `fortress_react: TEST ...` line. Without
  `dev` they are ignored (logged once).
- After the first headset test (2026-12-15): `range` is 300 m (a camp's whole area). A level
  change shows an in-headset banner ("Farmstead: fortified (level 2): +4 Mongols, an Oni", with
  "(within 300 m)" when farther). A test's level grows the garrison in view too, raises level 2's
  alarm at once, and the signal smoke is one bomb per level stacked 2.5/8/14 m up. Raising a freed
  place re-occupies it (book freed -> raided -> lost, the map through fortress.txt's raid retake).
- The camp "won" request: asking only the liberation mission Complete was NOT taken while it was
  Active (log 2026-12-15 09:02). The restore now asks its open tasks (Locked/Available/Active)
  Complete first and runs the queue, then the mission, as the story stamp completes rows before
  missions. A test's "won" asks the game first and frees the book only if the game took it; a
  real free the game did not take logs "the book holds it freed, the game does NOT".
- Not possible yet: Mongol props (banners, tents, fires) at a place (no prop path, 3.3); the
  watchtower pools: 0 MongolTertiary pools matched near Farmstead in the test.
- A death counts as a failed attempt (the owner): within `clear` of an occupied place, its alarm up
  (2+) or Mongols up within 60 m of the onryō. Each death logs the nearest place and why.

## The answer in short

1. **The game's own "won → restored" is three ambient missions per town, and we can drive them.**
   An occupied town carries `m_am_<town>_occupied`; liberating it turns that Unavailable and turns
   `m_am_<town>_cleared` (the people) and `m_am_<town>_shops` (the merchants) on. Seen in the owner's
   task snapshots for Komatsu and Azamo [live]. For a camp, it is its NotOccupied "Ambient" mission
   `m_am_<camp>` (the freed camp's life), which `fortress.txt restore` already sets Available [static,
   repo]. All of these go through the task graph's state request the mod already uses
   (`+0x6C2520` → `+0x6C5B80`, the TaskGraphGate).
2. **"Fortified" has no single game switch, but the pieces exist.** Re-occupying a camp (built:
   liberation → Available, Ambient → Unavailable), more garrison through the one spawn system
   (`spawnsys::Spawn`, caller Overrun/Fortress), the encounter's alarm (`+0xA59240`, built), Oni in
   the garrison (overrun towns, built), a smoke column (`smokeatpoint`, built), and, for the places
   that have one, the game's own Mongol ambient missions (`m_am_azamo_occupied`,
   `m_am_komatsu_occupied`, `m_am_yarikawa_mongols`, `m_am_yarikawa_stronghold`,
   `m_am_komoda_stronghold`, `m_am_port_izumi_mongols`, `m_am_akashima_lighthouse_fort`,
   `m_am_fort_koyasan`, `m_am_iki_stronghold`). **Placing loose props (banners, tents) is not
   possible yet**: no prefab-at-a-point path is known outside the systemic manager's proxies.
3. **What decides won / failed today is `TerritoryGame.cpp` + `Liberation.h` `Decide`**: Clearing →
   Freed (garrison dead 3 s, or the game's liberation) and Clearing → Occupied ("Jin rode off before
   it fell"). **No code reads a death.** A death "fails" an attempt only because the respawn puts
   Jin past `leave` (400 m) [static]. The per-site record belongs in the territory book
   (`TsushimaVR Territory\<slot>.txt`, beside the mod's save), not in `fortress_changes.txt`.
4. **Friday-sized first version**: an explicit death verdict, a fortify level 0..3 in the book, a
   ladder of garrison size / alarm / Oni / smoke per level, the camp restore (complete the
   liberation, then Ambient Available), the town restore for Azamo and Komatsu (occupied off,
   cleared on, then shops on), and both on the war table. About 7 tasks of 2 to 4 hours.

## 1. What exists (all on `test/beta` and on GitHub main by content)

`feat/crunch-liberation`, `feat/crunch-raids`, `feat/crunch-wartable` and `research/fortress-trace`
are not ancestors of `test/beta`, but their files are identical there (`Liberation.h`,
`TerritoryGame.cpp`, `Raids.h`, `RaidsGame.cpp`, `WarTable.h`, `WarTableGame.cpp`, `WarUpgrades.h`,
`Camps.h`), and the same files are on `origin/main` (a5055c29). `research/dynamic-events`'s
`DYNAMIC-EVENTS-RESEARCH.md` is not on `test/beta` (its own worktree only).

| System | File(s) | Switch (shipped) | What it decides |
|---|---|---|---|
| Territory book | `src/game/Territory.h` | (with liberation) | Every place's state: occupied, clearing, freed, raided, lost; `timesFreed`, `timesLost`; legal moves (`CanMove`) |
| Liberation (0.2b) | `Liberation.h` `Decide`, `TerritoryGame.cpp` | `liberation.txt` `on` | Occupied/Lost → Clearing (a Mongol falls within 120 m, or the mission turns Active); Clearing → Freed (all seen Mongols down 3 s, or the game completes the liberation); **Clearing → Occupied (Jin past 400 m: the failed attempt)**; a village freed when its region's camps are all free; peds let back within 250 m |
| Fortress loop | `Fortress.h`, `FortressGame.cpp` | `fortress.txt` `probe reoccupy` | Counter-attack after a liberation: HELD (waves down 10 s) or LOST (Jin away 60 s); reoccupy / restore of camps through the task graph, logged in `fortress_changes.txt` |
| Raids (0.2c) | `Raids.h`, `RaidsGame.cpp` | `raids.txt` `on` | Freed → Raided → Freed (held) or Lost (5 min unanswered: retaken through `RetakeForRaid`) |
| Overrun | `Overrun.h`, `OverrunGame.cpp` | `overrun.txt` `camps towns no_friendlies` | Every camp occupied on a mod save; towns/hubs/castles get a garrison of 6 (2 Oni) when Jin is within 200 m, refilled out of view; friendly pools capped to 0; villager kinds refused at MaySpawn; a freed village gets no new garrison |
| War table (0.2d) | `WarTable.h`, `WarUpgrades.h`, `WarTableGame.cpp` | `wartable.txt` `on` | The VR menu page: counts and a dot map by state; upgrades from held villages/fortresses; loadouts unlocked by places ever freed |
| Camps catalogue | `Camps.h` | `fortress.txt` `camps` (probe) | One camp per mission owning rosters (by the `+0xD8` task word), its centre, radius, alarm, members |
| Spawn system | `SpawnSystem.h/.cpp`, `MoreEnemies.cpp` | `more_enemies.txt` `16 8 4` | The one path for every mod-made member (Mongol, Oni, Ally); per-caller policy; rosters' slot and save arrays grown with the game's calls (`SlotsGrowTo`, `SaveArrayGrowTo`) |
| Death | `SpiritGame.h` `spirit::OnDeath(listener)`, `RealHit.h` `JinIsDead()` | `spirit.txt` | Jin's death as an event on the game's thread [static, repo] |

**The owner's "won" and "failed" [live + static].** Today's log (`tsushimavr.log`, 09:18 to 09:29)
shows the book at load: `72 place(s): 70 occupied, 0 clearing, 1 freed, 0 raided, 1 lost`, later
`territory: fortress Castle 0xD940CAA826BCB89D freed (the game's liberation) (lost -> freed)`. The
backup book from this morning (`backup-20261214-092525`) has the castle `lost 1 1` (freed once, lost
once to a raid) and Roadblock `0xB4B18203E4C0BD4B` (`m_rb_izu_komoda_hamlet`) `freed`. The "failed
on death" the owner saw is the abandon rule: a death reloads, `ChooseSource` keeps the book in
memory (`Keep`), the place stays Clearing, and if the checkpoint is past `leave` the next tick says
`occupied (Jin rode off before it fell)`. If the checkpoint is within 400 m, the attempt silently
carries on (the reload revives the garrison; the kill rule then starts over) [static, from
`Liberation.h` `Decide` and `TerritoryGame.cpp` `OnLoad`]. No log of that fight was kept (no
archived log has `territory:` verdicts), so this is the code's reading, not a replay.

**Where per-site state can live [static].** The territory book already saves, per game slot, one line
per place: `id state timesFreed timesLost changedMs` in
`Documents\...\TsushimaVR Territory\<slot>.txt` (and `current.txt`), written atomically when the game
writes that slot (equipment's NxSave hooks). `Book::Load` reads five fields with `>>` and ignores the
rest of a line, so **new fields can be appended** (`fort`, `restore` stage, `fails`) and an old build
reads a new file without harm; bump the header to `territory 2`. `fortress_changes.txt` (game folder,
652 lines today) is an undo log of task-graph writes for `restore`; keep it that, and append the new
restore/fortify task requests to it too so `restore` can still undo them.

## 2. Won → restored: how the game frees a place

### 2.1 Camps [static + live]

A camp is a `CHeroDestination` with two occupation missions (CRUNCH-OCCUPATION-RESEARCH.md):
Occupied-kind = the liberation (`m_wc_*`, `m_fs_*`, `m_rb_*`, MSNK 20/21/22), NotOccupied-kind = the
freed camp's life (`m_am_*`, MSNK 23 Ambient). Joining today's newest occupation dump (168) with the
name table [join]:

| Camps with a freed life (`m_am_<camp>` in the NotOccupied slot) | Count |
|---|---|
| Warcamps: altan, bartu, bultechu, dogar, dogshin, khachi, mengu, okin (and jirandai, unnamed id) | 9 |
| Farmsteads: kashine, kechi, kunehama, kuta, nii, otsuna, takeshiki, tsutsu | 8 |
| Roadblocks: izu_stone_arch, komoda (Komoda hamlet), salt_wind, toy_lonely_forest | 4 |
| Camps with none (most roadblocks; farmsteads kawachi, kushi, tomiguara; the Iki roadblocks) | 30 |

Every camp also has a `_replay` mission (`data+0xA8`): the game's replay of the liberation, read only
in a mode where `[+0x1D865F8] == 2` [static, CRUNCH-OCCUPATION]. Not needed for the beta.

What the game does when a camp is liberated: the liberation mission completes (state 4), so
`OCCUPIED_STATE` turns 0 and the location redraws its marker, swaps `LABEL_OCCUPIED` for its label,
drops the danger icon and moves the fast-travel point (`+0x963930`, `+0x961560`, `+0x9624F0`)
[static, high]. The Ambient mission comes on (Available, then Active when Jin is near) and brings the
freed camp's people [static: FORTRESS.md's reading of the slots; live: kashine's `m_am` is Available
where its liberation is not in play].

**What our "won" leaves out.** Territory frees a camp when its garrison is dead, without completing
the game's liberation mission. The map then still reads occupied and the Ambient mission never comes
on. Closing that gap is the camp restore: request Complete (2) on the liberation's runtime task, then
Available (1) on the Ambient one: exactly what `fortress.txt restore` does per recorded change
(`Fortress.h` "restore"), with the same guards (only MSNK 20/21/22 liberations, only MSNK 23
Ambient, never shared tasks).

### 2.2 Towns: the occupied / cleared / shops triplet [live + join]

Two map towns have an occupation of their own: Azamo (Occupied `m_sp_azamo_clear`, a side tale;
NotOccupied `m_am_azamo_cleared`) and Komatsu (Occupied `m_gp_clear_komatsu`, story; NotOccupied
`m_am_komatsu_cleared`). The owner's task snapshots (`story_tasks_*.csv`, mission states) show the
swap:

| Snapshot | `m_gp_clear_komatsu` | `_occupied` | `_cleared` | `_shops` | `m_sp_azamo_clear` | `_occupied` | `_cleared` | `_shops` |
|---|---|---|---|---|---|---|---|---|
| 1 (a played save) | Complete | Unavailable | Active | Available | Complete | Unavailable | Active | Active |
| 123..128 (Komatsu freed, Azamo not) | Complete | Unavailable | Active | Available | Available | Available | Unavailable | Unavailable |
| 130 (the stamped world) | Unavailable | **Available** | Unavailable | Unavailable | Unavailable | Available | Unavailable | Unavailable |

So **liberation = `_occupied` off, `_cleared` on, `_shops` on** [live, two towns, consistent in 8
snapshots]. Who flips them is the liberation mission's on-complete data [guess: the swap lines up
with the mission's completion exactly; the data itself is in packages not unpacked here]. The game's
own order is cleared and shops together; our design spaces them out (villagers first, then shops).

Ids (task ids of the missions, for a mod table; names are the game's):

| Town | `_occupied` | `_cleared` | `_shops` | its liberation (never completed by us) |
|---|---|---|---|---|
| Azamo | `0x2F5AF36E3B3DE22C` | `0xD7EA0B30325FDD34` | `0x091B1373A15E2251` | `m_sp_azamo_clear` `0x9988E08C5C2AC3FC` |
| Komatsu | `0x6C668A138B615568` | `0x7D4567ED65DC69C0` | `0x35EAE6C3FAD6A7BD` | `m_gp_clear_komatsu` `0x5B56FAB0C49A342C` |
| Akashima | (none; `m_am_akashima_lighthouse_fort` `0xF6DB3908E9EA0279`) | `0xE7B032C40A082107` | `0x18773F12596A2BDC` | none on a map location |
| Hiyoshi | (none) | `0xC5EB6C0B3BF0BB6D` | `0x25630003191FEFB2` | none |

Other hubs have only a base and a shops mission (`m_am_umugi` + `_shops`, `m_am_yarikawa` + `_shops`
(+ `_mongols` `0xF46F13D1E6D914A8`, `_stronghold` `0x437DC283035FEB15`), `m_am_komoda` + the refugee
camp's `_shops`, `m_am_shimura_warcamp` + `_shops`, `m_am_takeshis_camp` + `_shops`), and every
refugee camp has `m_am_<place>_camp_refugee_a` + `_shops` (6 of them are a RefugeeCamp location's
NotOccupied mission in dump 168, so their places are known) [join]. 31 `_shops` missions exist in all.
The `MajorHub` locations have no occupation missions at all (`OCCUPIED_STATE` -1 in dump 168), so a
hub → its `m_am_*` link is not in the engine: it needs a small hand table, keyed by the hub's
location (its place) [static: CRUNCH-OCCUPATION 2 found no camp → village link either].

**Shops [static, medium].** `SHOPLOCK` has `MajorHub`, `MinorHub`, `LiberatedHub`; no native reads it,
so the lock lives in the vendor's data. The `_shops` missions are the practical switch: their state is
what differs between a freed and an occupied town above [live].

**Story stamp interplay [static, repo].** `StoryStamp.h` only touches `m_am_suppress_systemics` and
leaves `m_am_ariake_temple` to the rules; it does not hold the town ambients down. Overrun's `peds`
refuses villager kinds at MaySpawn everywhere except within 250 m of a book-freed village
(`liberation.txt` repopulate), and `pools` caps the friendly systemic pools island-wide (so roadside
villagers stay out even near a freed town: acceptable for the beta). A `_cleared` town's people that
are roster members are let through by that exception [guess: they are PedMale/PedFemale kinds].

### 2.3 The map, label and fast travel for towns

Completing `m_gp_clear_komatsu` or `m_sp_azamo_clear` ourselves is out: they are story and side-tale
missions with their own scripts (FORTRESS.md never touches towns and castles). The map can follow the
book instead: overrun's `map` already hooks the marker refresh (`+0x963930`) to draw garrisoned towns
occupied (draw only; `OVERRUN-MAP.md`). The same hook can draw a book-freed town free (told 0).
`OCCUPIED_STATE` itself (`+0x962080`; the danger icon and the fast-travel point read it) stays the
game's: a full display hook is designed in CRUNCH-OCCUPATION "0.2c" and is after the beta.

### 2.4 The order we use (and why)

1. **Won** (our verdict, unchanged): Clearing → Freed.
2. **Cleared out** (at once): camps: the liberation's runtime task → Complete (2), so the map, label,
   danger icon and fast travel flip, and the game's own rewards run [static]. Towns: `_occupied` →
   Unavailable (0); the marker hook draws it free. Overrun already stops the town's garrison and
   refills for a freed village.
3. **Villagers return** (after `people` seconds, 60 by default, with Jin out of a fight and not
   looking at the centre, so nobody pops in on screen): camps: the Ambient mission → Available (1);
   towns: `_cleared` → Available (1). Peds are already let back within 250 m.
4. **Shops open** (the next load after step 3, or after `shops` minutes, 10 by default): `_shops` →
   Available (1) for towns and refugee camps that have one. A camp with no `_shops` stops at step 3.

Every request is appended to `fortress_changes.txt` (so `restore` can undo it) and is refused on the
original save unless `allow_original_save`, the same rule overrun's `camps` follows. The book records
the stage reached (`restore 0..3`) so a reload resumes, not repeats.

**Unknowns (one test settles):** whether a re-completed liberation hands out its reward again (it
did once already for the camps the owner freed); whether `_cleared` starts a scripted scene (story
NPCs) on a stamped save; whether `_shops` vendors show without their hub's `MajorHub` lock; whether
the Ambient mission spawns its people when requested while Jin stands in the camp (hence the wait
and the "not looking" gate).

## 3. Lost → fortified: making a place more Mongol

### 3.1 When the Mongols "win"

The give and take, from the owner's words and BETA-WEEK-PLAN item 7 ("when the Mongols hold it or
win it back"):

- **They hold it**: an attempt on an occupied place fails (Clearing → Occupied). Today that is "Jin
  rode off"; it should also be **"Jin died in it"** (a death while the place is Clearing, or within
  `clear` of an occupied one with its alarm up). The owner: a death "is fine for now", so a death
  costs exactly what a failed attempt costs, nothing more (the death penalty is after the beta).
- **They win it back**: a raid is lost (Raided → Lost), or a counter-attack is LOST.

Each of these raises the place's **fortify level** by one (0..3). Freeing the place sets it back to 0
and the restore ladder starts; a place freed at a higher level gives more on the war table (the
"take").

### 3.2 The ladder

| Level | Name (player-facing) | Garrison | Alarm | Look and feel | Built from |
|---|---|---|---|---|---|
| 0 | Occupied | the game's | the game's | the game's | nothing |
| 1 | Alerted | +2 members in its own rosters (archer or spear by the roster's kinds) | the game's | a signal-fire smoke column at the centre while Jin is within 800 m | `spawnsys::Spawn` (caller Fortress), `smokeatpoint::Spawn` |
| 2 | Fortified | +4, one of them Oni (a brute leader look) | not alarmed on approach (it can be crept); with `old_alarm`, on sight within 60 m | the place's own Mongol ambient on where one exists (towns: `_occupied`; Yarikawa `_mongols`; Komoda/Yarikawa `_stronghold`...); the MongolTertiary pool's cap raised within 500 m (watchtowers and outposts nearby fill with Mongols) | the above, `+0xA59240`, the task-graph request, the pool cap write (overrun `pools` / battlefield already write pool caps) |
| 3 | Stronghold | +6, two Oni; when three quarters of the garrison is down, one counter wave of 4 from the place's own rosters | Alarmed on **sight** (2026-12-22): once one of its own fighters has known of the onryō (the game's awareness state 3) for a second. Never by distance or a load; held while they know, at most 20 s (`SightAlarm`). Critical (3) once the wave comes | the dead around it (battlefield's dead pool opened near the place: pikes, pyres, `banner_sashimono_legend_a_raided` are in that catalogue); its marker drawn occupied (overrun `map`) | fortress counter (`Counter::StartRaid`-style wave), battlefield pools |

Numbers are switches (`fortify` words, below); the defaults fit the spawn system's tested limits
(burst 6, 4 a second; the fortress caller is event-driven and not refused by the cap).

**Who joins.** The garrison grows inside the camp's own rosters, found by mission (Camps.h: every
roster whose `+0xD8` word resolves to the camp's liberation mission) rather than by distance (the
`+0x2A0` and "place follows Jin" bugs in CAMPS-AND-FORTRESSES.md). Fallback as today: hostile rosters
standing in it, then the nearest hostile group within 300 m. Towns: overrun's garrison `size`/`oni`
per level (6/2 at 0, then 8/2, 10/3, 12/4).

**When it applies.** On approach (Jin within `range`, 200 m), once per visit, out of Jin's view
(overrun's refill rule), never during a fight already under way. Nothing far away is spawned.

**The battlefield dead (built 2026-12-15, untested in the headset).** While a place the Mongols hold
is at level 3, the spawn zones call the game's own `JapaneseDead` encounters (five bodies each) to
spots 30..60 m from its centre: `fortress_react.txt` `dead <n>` bodies (10 by default; 0..25; five a
group, at most five groups: the five `JapaneseDead` proxies, shared with the roadside dead),
`no_dead` for none. Twice as many spots as groups, seeded by the place's id (the same every load;
nothing saved). A spot wakes when the onryō is 15..150 m from it and it is outside 80 degrees of the
head's view; the game's own spot check keeps it on its path mesh (a spot in a wall, water or rock is
refused; three refusals rest it 60 s and the next spot gets its turn). The dead do not count against
`zones.txt`'s `live`. Freed or below level 3: its spots go, no more are called; groups already out
stay until the game takes them away when the onryō is far (no unspawn call of ours: the manager's
`+0x9FDC20` is the game's, called from its own loop; not called by the mod). Code: `SpawnZones.h`
`BattlefieldSpots`, `SpawnZonesGame.cpp` (`battlefield dead:` log lines), `FortressReact.h` `dead`.

### 3.3 Set dressing: what can be placed [static + guess]

- **The game's Mongol ambients** (above) are the only way known to bring the game's own Mongol props
  (tents, banners, cages, fires) to a place: they are prefab sets owned by a mission, brought in by
  its `ADD_OBJECT_ON_AVAILABLE` [static, CRUNCH-START; their contents are a guess from the names].
  Only about nine places have one.
- **Systemic proxies**: the systemic manager places a whole prefab (its encounter, spawn components
  and props) at a transform (`+0x9FA9F0` → `+0x93B990` → instantiate `+0x5A3AB0`), and OniGroups
  already hooks around that instantiate to move where a spawn lands [static, repo]. A MongolOnly or
  MongolTertiary proxy placed at a fortified camp's edge would bring its prefab's props with its
  Mongols [guess: what the prefab holds is not read; battlefield's probe can list it]. After the beta.
- **Loose props** (one banner, one tent) at a point: no path known. The prefab instancer
  (`+0x5A3F9E`, `+0x58C442`) is called with a parent instance; calling it ourselves is unresearched.
- **Effects** we already make: the smoke bomb column (`smokeatpoint`), Chi-Homura's fire psys. A
  fire at the gate per level is cheap and readable from afar.

### 3.4 Re-occupation after "won back"

A lost camp is re-occupied on the map by `RetakeForRaid` (liberation → Available, Ambient →
Unavailable), the inverse of the restore. **Whether its garrison comes back is still untested**
(FORTRESS.md "Unknown until the first run"); the ladder's spawned members cover a camp whose rosters
stay dead. Towns are never retaken on the map; at level ≥ 1 their `_occupied` goes back on and
`_cleared`/`_shops` off (the triplet run backwards), with overrun's garrison at the level's size.

## 4. Friday's first version

### 4.1 Scope

- **In:** the death verdict; the fortify level and its book fields; levels 1 and 2 fully, level 3's
  extra garrison and wave; camp restore (cleared out → villagers); town restore for Azamo and Komatsu
  (all three steps) and the shops step for the refugee camps that have them; the war table showing
  level and restore stage; one switch.
- **Out (after the beta):** loose prop placement; systemic proxies at a camp; the `OCCUPIED_STATE`
  display hook (danger icon, fast travel); a hub table for Hiyoshi, Umugi, Yarikawa, Akashima,
  Shimura (needs one ride-past probe to tie each hub's location to its `m_am_*` set); decay of
  fortify levels over time; the fortress death penalty; resource gathering at restored villages
  (BETA-WEEK-PLAN "after the beta").

### 4.2 The switch: `fortress_react.txt` (ship `on`)

`off`; `probe` (log what would happen, request and spawn nothing); `no_restore`; `no_fortify`;
`no_death` (a death does not fail an attempt); `people <s>` (60); `shops <min>` (10, or `shops load`);
`grow <n1> <n2> <n3>` (2 4 6); `oni <n2> <n3>` (1 2); `alarm <m>` (60); `smoke <m>` / `smoke_far <m>` (800), `smoke_near <m>` (120), `smoke_every <s>` (25), `no_smoke`;
`max <level>` (3); `dead <n>` (10; level 3's battlefield dead), `no_dead`; `allow_original_save`. Listed in the launcher's development list and the
uninstaller, like the other switches.

### 4.3 Build tasks (each a few hours)

1. **The book, version 2** (2 h). `Territory.h`: `Place.fort` (0..3), `Place.restore` (0..3),
   `Place.fails`; `Book::Fortify(id, why)`, `Book::SetRestore(id, stage)`; save as `territory 2`
   with the three fields appended; `Load` reads 5 or 8 fields. Selftest: a v1 file loads into v2, a
   v2 file into a v1 reader (`territory_selftest`).
2. **The death verdict** (2 h). `TerritoryGame.cpp`: `spirit::OnDeath` listener; on a death, every
   place in Clearing with Jin within `leave` → Occupied with why `"Jin died in it"`; also the place Jin
   is within `clear` of, if occupied and its alarm is ≥ 2. Then `Book::Fortify`. Log line
   `territory: camp ... occupied (Jin died in it) (clearing -> occupied), fortify 0 -> 1`. Respect
   `no_death`. Raids: `Raided -> Lost` and the counter's LOST call `Fortify` too.
3. **The ladder's garrison** (4 h). New `src/game/FortressReact.h` (pure: words, level table, what to
   send) + `FortressReactGame.cpp`: on approach to an occupied place with `fort > 0`, find its rosters
   by mission (Camps.h model; fallbacks as FortressGame), `spawnsys::Spawn` `grow[level]` members
   (Oni by `oni[level]`), out of view; a level-3 place alarmed on sight (`SightAlarm`; level 2 only with `old_alarm`); the
   level-3 wave through the fortress counter's code. Towns: pass the level to overrun's garrison size.
   Selftest for the table and the once-per-visit rule.
4. **Signals** (2 h). Level ≥ 1: a far signal at the place's centre (2026-12-15: a column of 3 to 5
   silent smoke bombs, `smokeatpoint::SignalColumn`, every `smoke_every` s while the onryō is between
   `smoke_near` and `smoke` m; never nearer, so no bomb pops beside the player; docs/EFFECTS.md). Level ≥ 2: the place's Mongol ambient on (the town table's `_occupied`
   / `_mongols` / `_stronghold`), and the MongolTertiary pool cap raised while Jin is within 500 m,
   put back when he leaves (overrun's pool-cap writer).
5. **Camp restore** (3 h). On Freed for a camp: request its liberation Complete (2) if it is not;
   after `people` s (no fight, centre not in view) its Ambient Available (1); record each change in
   `fortress_changes.txt`; advance `restore`. Reuses `FortressGame.cpp`'s request and checks (MSNK,
   shared tasks, original save). Log `fortress_react: camp ... restored: villagers (m_am ... Available)`.
6. **Town restore** (3 h). A table in `FortressReact.h` (Azamo, Komatsu: the six ids above, plus the
   refugee camps' `_shops` by their location's NotOccupied id). On a book-freed town: `_occupied` → 0;
   after `people` s `_cleared` → 1; after `shops` `_shops` → 1. On fortify ≥ 1, run it backwards.
   Overrun `map`'s hook draws book-freed towns free. Selftest: the order and the reverse.
7. **War table** (2 h). `WarTable.h` map: a ring per fortify level on occupied dots, a small
   house/shop mark for restore stages 2 and 3, and the counts ("3 fortified, 1 stronghold; 2 villages
   restored, 1 with shops"). Gender-neutral text ("the onryō", "you").

Then one flat run on a throwaway slot (the owner's rules: back up the save folder first): fail an
attempt on a camp (ride off, then die in another), see `fortify 0 -> 1` and the smoke; come back and
see the larger garrison; free it and watch the map flip, the people arrive after a minute; free
Komatsu's book state (`freed` word for testing) and see its shops after the next load.

### 4.4 Risks

- Task requests change the save. Keep them on the mod's save only, logged for `restore`.
- A `_cleared` mission may start a story scene on a stamped save [unknown]: Komatsu first, alone.
- More members near a camp cost frame rate; the spawn system's cap and frame guard apply to the
  background parts, and the event wave is small (4). No frame-rate caps are added.
- The camp's place after a reload is not trusted (CAMPS-AND-FORTRESSES.md): use the book's first
  place, not the live marker.

## Sources

- Repo: `docs/FORTRESS.md`, `docs/LIBERATION.md`, `docs/RAIDS.md`, `docs/WAR-TABLE.md`,
  `docs/CAMPS-AND-FORTRESSES.md`, `docs/CRUNCH-OCCUPATION-RESEARCH.md`, `docs/STORY-STAMP.md`,
  `docs/BATTLEFIELD-DEAD.md`, `src/game/Territory.h`, `Liberation.h`, `TerritoryGame.cpp`,
  `Fortress.h`, `Overrun.h`, `SpawnSystem.h`, `OniGroupsGame.cpp`, `SpiritGame.h`, `StoryStamp.h`;
  `build/housekeeping/captures/FORTRESS-SYSTEMS-2026-12-08.md`, `BETA-WEEK-PLAN.md`;
  `research/dynamic-events` `DYNAMIC-EVENTS-RESEARCH.md` (the systemic spawn path).
- Live, read only (game folder): `tsushimavr.log` (2026-12-14 09:18-09:29), `fortress_changes.txt`,
  `occupation_dump_168.csv`, `story_tasks_1, 123..130.csv`; the territory books in the mod's save
  folder and its 2026-12-14 backup.
- Names: the `(task id, name)` table in the player's own unpacked `game.sprig.xpps` (records of id and
  offset; the name at offset + 632), read offline. No other mod's code or assets; no web sources were
  needed.
