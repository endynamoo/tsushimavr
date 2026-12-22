# Camps and fortresses: where the game keeps its enemy encampments

Research branch `research/fortress-trace` (2026-12-10), from the owner's request during the
playtest of `test/combined-2026-12-10`: *"I'm in a fortress right now. Get its memory address and
trace it back to where the game puts all of these kinds of enemy encampments, so we can rebuild
the code to start building the fortress systems."*

Tags: **[live]** seen in today's logs and dumps; **[static]** read from the installed
`GhostOfTsushima.exe` (v1053.9.1110.1020) with pefile and capstone; **[join]** two live outputs
joined offline (explained where used); **[hypothesis]** not settled. The read-only probe below
(`camps` in fortress.txt) settles every open point in one run.

## The answer in short

1. **The game has no "camp table".** An encampment is a **mission** in the task graph. Every
   object the mission places in the world (its `CRoster`s, `CEncounter`s, interacts, props) carries
   that mission's **task word at `object+0xD8`** (a 16-bit index into the graph's task array). So
   "all the encampments" = group every live roster and encounter by the mission its `+0xD8` word
   resolves to. [static, high; live-confirmed for the Roadblock below]
2. **Three families of encampment**, all found that way:
   - **Marked camps**: a map location (`CHeroDestination`, kind Farmstead 3, Roadblock 4, Warcamp 5)
     registers the mission as its Occupied-kind mission (`data+0xA0`, `dest+0x1C8`); its mission
     kind (MSNK, node `+0x40`) is Farmstead 21 / Roadblock 22 / Warcamp 20. Towns (0), MajorHubs
     (2) and Castles (25) the same, with story or side-tale missions (Gold, Silver). **This is the
     only family our fortress code reads (61 locations).**
   - **Unmarked systemic camps**: the systemic manager's pools place a "proxy" (a prefab with an
     encounter, spawn components and props) at a spawn site. Pool 1 puts **MongolOnly /
     MongolWithHostage** groups on Forest/Field sites; pool 8 fills the **Tertiary** sites
     (Campground, FishingStation, HermitHouse, **Outpost**, RefugeeCamp, RoadsideInn,
     **Watchtower**, Cemetery) with **MongolTertiary** groups in occupied prefectures and
     JapaneseTertiary ones elsewhere. Each proxy's rosters belong to a mission **whose id is the
     proxy id** (task word 740 → mission `0x6DFC05D6A8F43988`, the MongolOnly proxy). No map
     location, no liberation mission. [live + join]
   - **Story and side-tale groups**: rosters owned by a story/side mission whose location is a
     kind 43 "Mission" marker (or none). [live + join]
3. **Today's "fortress" was not kind 14.** Kind 14 is `SwordKitShrine` (HERODESTK), and that entry's
   mission (`0xE9D9645787EEEF40`, MSNK 0x1D = 29 **Environment**) is an activity, not a camp. The
   evidence points at two encampments near Jin at 13:33 (see "The live trace"): a **systemic
   MongolOnly camp 34 m away** (proxy `0x6DFC05D6A8F43988`) and the **Roadblock
   `0xB4B18203E4C0BD4B`'s garrison** (task word 7491), whose liberation mission the game turned
   **Active at 13:36:33**. The probe names the one Jin stands in.
4. **Why the fortress code misses it, and three bugs that matter more:**
   - It only looks at map locations of the five fortress kinds (`Fortress.h DefaultFortKind`), so
     unmarked camps (systemic, tertiary, story) are invisible.
   - **A location's place is not fixed.** The place call (`+0x93C070`) transforms the location's
     local point by its parent's bone (`obj+0x38`, `+0xF0`, `+0x120`). The Roadblock read at its
     marker point until 13:28 (mission already Active), but after each reload during the fight
     (loads 4, 5, 6) every reading put it **0 to 9 m from Jin**, at places up to 96 m apart (5
     readings, 13:37-13:49). "Within 300 m" and "the garrison within 80 m" cannot be trusted while
     a camp is being fought. [live, high on the symptom; the cause is open]
   - **`encounter+0x2A0` is not a roster list.** `ENSURE_ALARMED` (`+0xA41EE0`) passes each entry
     to `+0x9456A0`, which reads `entry+0x40` (the archetype hash the **member** constructor
     `+0x945020` writes) and is otherwise called with `person+0x3E90` (a person's roster member).
     So the list holds roster **members**; the fortress reader's roster vtable check rejects every
     one: **"0 live rosters", always** (every reading today). [static, high; live symptom]
   - The occupation dump's roster section resolves each roster's mission wrongly (all 908 rosters
     show the same `mission=0x00007FF765709458`, an image address): treat that column as noise.
     The systemic dump's task CSV resolves missions correctly. [live]
5. **The minimal change** (for the build task, not done here): the garrison of a camp = the
   rosters whose `+0xD8` word resolves to the camp's mission (no distance at all); the camp's
   place = its marker point as first read (kept), or the median of its rosters' members; and a
   second source of camps, the rosters of systemic proxy missions.

## What each location kind is (HERODESTK, `data+0x90`)

The names are the game's (enum at `+0x17C7070`, `Fortress.h KindName`), checked against the
owner's dumps (49 fox shrines, 19 haiku, 10 lighthouses). Of today's 683 locations:

| Kind | Name | Enemy camp? |
|---|---|---|
| 0 | Town | an occupied village: story (Gold) or side-tale (Silver) liberation |
| 2 | MajorHub | a village hub (Territory's villages) |
| 3, 4, 5 | Farmstead, Roadblock, Warcamp | **the marked camps**: MSNK 21, 22, 20; 55 of them (4 on Iki) |
| 25 | Castle | story fortresses (Gold, GoldNoXp, SilverTenzo) |
| 6 | Prefecture | a region marker (many at (0,0,0): no place) |
| 14 | SwordKitShrine | an activity (Environment mission, MSNK 29), **not a camp** |
| 32 | Lighthouse | an activity |
| 42 | HutBuilder | an activity |
| 43 | Mission | a story or side mission's marker; its NotOccupied slot is the mission itself |
| 44, 45 | SearchArea, DefeatArea | objective areas (DefeatArea markers own rosters: a fight area) |
| others | shrines, haiku, onsen, vendors, duels, ... | activities |

**The fields** (CRUNCH-OCCUPATION-RESEARCH.md has the full table): `occupied` is OCCUPIED_STATE
(1/0/-1), `active` is the byte at `dest+0xE2` (bit 4 registered/streamed), `discovery` is
`dest+0x248`, `state` is the raw task state of the Occupied-kind mission (0 Unavailable .. 4
Complete), `w8` the node's type word, `cat`/`lock` the request's gate bytes.

**The "slot tree" in the dump is a mislabel** [static + live]: in a task node, `+0x0A` is the state
slot, and the dump's `parent=` (`+0x34`) and `children=[+0x36,+0x38)` are not a tree: for kind 14,
`slot=571 parent=7860 children=[7860,7861)` is the node's **runtime task word 7860** (`+0x32`,
the same value; the head bytes `B41E B41E B41E B51E` at `+0x32..+0x39`) and the word range of its
tasks. The real parent link is the 16-bit **`node+0x0C`** (the walk `+0x6D0820`/`+0x6CD560` use),
and the type byte is `node+0x08` (0 = a mission). The systemic task CSV from 2026-12-09 has word
7860 at slot 571 too, so **task words are stable across loads and days** (same game data).

## Where the game holds every encampment

### The link every placed object has [static, high]

- `+0x846910(obj, word, word2)` is the only writer: `mov [rcx+0xD8],dx; mov [rcx+0xDA],r8w`. It is
  called by the prefab instancer (`+0x5A3F9E`, `+0x58C442`, `+0xBC27F7`, `+0x75B329`) for every
  child object of an instance, with the parent's `+0xD8/+0xDA`. So the **owning task word is
  inherited by everything a mission (or a systemic proxy) spawns**.
- Readers: the roster's mission (`+0xB4AF70`: `movzx edx,[rcx+0xD8]` then `+0x6CD560`), a
  location's fallback owner (`+0x962A10`), and an object lookup by (class, data hash
  `[obj+0x28]+0x18`, word) at `+0x96B31F..+0x96B362`.
- Word → mission: `task = [graph+0x28][word]` (graph `+0x33C9CF0`, so `[+0x33C9D18]`); `slot =
  task+0x0A`; `node = [graph+0x38][slot]` (`[+0x33C9D28]`); walk `node = nodes[node+0x0C]` until
  `byte [node+8] == 0`; the mission's id is `[node]`, its kind (MSNK) the int at `node+0x40`, its
  state `[graph+0x40] + slot*0x90 + 0x54`.

### The registries [static, high]

The object registry `+0x1ED1FD0` (slot `+0x194C8 + class*0x10`, next at `+0x70`) holds every live
`CRoster` (0x1AD), `CEncounter` (0xB2), `CDefendEncounter` (0xB3), `CHeroDestination` (0x116),
`CSystemicProxySite` (0xE1), `CSpawnNpcsComponent` (0x81), `CDefeatNpcsComponent` (0x7E) and the
rest (the class names: the table at `+0x17BD510 - 8*0xE`). Only **streamed-in** camps have live
rosters and encounters: at 13:24, 908 rosters belonged to 62 missions, and none of the 55 marked
camps' missions had a roster (they were not streamed in); the Roadblock's appeared when Jin rode
near.

### Camp → its parts

| Link | Where | Confidence |
|---|---|---|
| camp mission → its rosters | every `CRoster` whose `+0xD8` word resolves to it | static high; live (7491) |
| roster → members, counts | `+0x220` list, `+0x228` total, `+0x238` undefeated, `+0x244` dead; member `+0x70` person | high (IntroHorde) |
| camp mission → its encounters | every `CEncounter`/`CDefendEncounter` with that `+0xD8` | static high (inherited word); live in the probe |
| encounter → rosters | **`ALL_ROSTERS` = `+0x740` (count `+0x748`)**, `RELEVANT_ROSTERS` = `+0x758` (`+0x760`): the natives `+0x8B3AB0`, `+0x8B3A70`; `ARE_ROSTERS_SPAWNED_AND_READY` `+0x89C540` walks `+0x758`'s rosters' members (`+0xC6` spawned) | static, medium: the registrar block (`+0x26D102..+0x2708E7`) is the encounter's (SPAWN_VOLUMES, TRIGGER_LOCUS, EXTRA_ROSTERS, DEFER_UNSPAWN...) but the class id is not tied to it; the probe checks the entries' vtables |
| encounter → members | `+0x2A0` (count `+0x2A8`): roster members, not rosters | static high; the probe checks |
| encounter → alarm | `+0x2D8` (-1 never updated, 0 inactive, 1 normal, 2 alarmed, 3 critical) | high (FortressGame); -1 static (both constructors) |
| what moves the alarm | its update `+0xA631E0`: -1 → 0; 0 ↔ 1 by whether anybody of it is in the world; 2 → 1 unless a living fighter of it has `member+0x78 & 6`; 3 is never put back. So a written 2 holds only while somebody there knows of an enemy (AlarmHold.h) | static high; live (bouts 405, 407) |
| person → who he knows of | awareness `person+0x39B0`: 4 records from `+0x50`, 0xB0 apart: target `+0x70`, state `+0x80` (3 = he knows: `+0x9506E0`), meter `+0xA8`; state 3 sets the member's `+0x78` bit 1 (`+0x945AA0`) | static high; not yet seen live |
| camp → marker | `CHeroDestination` with `data+0xA0` (Occupied) = the mission id | high |
| camp → liberated | its Occupied-kind mission's state = 4 (Complete) | high (Fortress.h) |
| camp → place | the marker's point, **not trusted after a reload in the fight**; else the median of its members | live |
| systemic camp → proxy, site, pool | mission id = proxy id; the proxy's pool and site kind in systemic_dump (`manager+0x198` pools, site entries) | live + join |
| spawn points | `SPAWN_VOLUMES` (encounter), the systemic site; `FAST_TRAVEL_SPAWN*` (marker `+0x1F0/+0x1F8`) | static, names only |

## The live trace (13:33, Jin at (-149495, -272949, 3366))

- **The kind 14 entry 176 m away** is a SwordKitShrine whose mission is MSNK 29 (Environment, from
  the head bytes: `+0x40 = 1D000000`). Not a camp; correctly ignored.
- **battlefield_probe_20.log pass 4** (Ctrl+F9 at 13:33:37), with the class names from the
  table: within 60 m, **3 `CEncounter`s at 34-37 m** (`ACF43AACA998AA1E`, `44894DDD75EA076D`,
  `0F57D3BA5F8CF36B`), 2 `CSpawnNpcsComponent`, 1 `CDefeatNpcsComponent`, 1 `CSystemicProxySite`
  (`6DFC05D6A8F43988`), 2 `CObjectPlacer`, a `CLocus`, 3 `CRoute`, 10 `CTertiaryRoute`, and a
  cluster at 35 m with 2 people (1 dead), a horse, gadgets, item containers and 15 interacts.
  The proxy site's "prefab" in this probe is the proxy id (the dead pool's slots show the same:
  `A2438357551AF3AA` is the JapaneseDead proxy). `0x6DFC05D6A8F43988` is, in every systemic dump
  since 12-08, a **MongolOnly** proxy of pool 1 (Forest and Field sites, prefectures 0 and 1) whose
  mission is task word 740. **So 34 m from Jin stood a systemic Mongol camp.** [live + join]
- **The Roadblock's garrison**: from 13:29:45 the groups code logged about 20 "garrison group"
  rosters (Archer, Spearman, Skirmisher, Brute, Halberdman, Shieldman) with **task word 7491**,
  140-200 m from Jin. In systemic_tasks_28.csv, word 7491's mission is **`0xB4B18203E4C0BD4B`**,
  the Roadblock's Occupied-kind id. [join: the CSV is from 12-09; the words are stable, see above]
  At 13:36:33 territory logged `camp Roadblock 0xB4B18203E4C0BD4B clearing (its liberation mission
  is active)`; at 13:37:35 its members were 51-111 m from Jin.
- **The Roadblock's place follows Jin after a reload** [live]: (-139509, -293696) at 13:18
  (mission Unavailable, 286 m) and 13:28 (mission Active, 300 m); then, after loads 4-6,
  (-146082, -298201) 9 m from Jin, (-147448, -288589) 8 m, (-147427, -288705) 0 m,
  (-147343, -288261) 9 m. Jin moved; the marker moved with him.
- **The fortress reader** said `0 encounter(s), 0 hostile roster(s)` for the Roadblock in every
  reading, and `0 live rosters` overall from 156-159 encounters (71 "odd"): the `+0x2A0` bug.

## Why 61, and the minimal change to read all camps

`fortress::Take` keeps a location only if it is a `CHeroDestination` of a fortress kind (0, 3, 4,
5, 25) with a readable Occupied-kind task and a place: 55 camps + 3 towns + 3 castles = 61. Kind
14, 43 and the systemic camps are filtered out by design, and the systemic camps have no location
to filter.

Minimal change, in order:

1. **Garrison by mission, not by distance**: walk `CRoster` (0x1AD), resolve each `+0xD8` word to
   its mission id, and a fortress's garrison is every roster of its Occupied-kind mission id. Drop
   the `+0x2A0` read (or read it as members). This alone gives the Roadblock its 20 rosters.
2. **Fix the place**: keep the first place read after a load before the fight (Territory's book
   already stores x/y/z at its first read), or use the median of the garrison's members.
3. **Add unmarked camps**: every mission that owns hostile rosters (MSNK Systemic*, or the id of a
   Mongol* systemic proxy) and has no marker is a camp too, with its place from its members.

## The rebuild: one Camp model for the fortress systems

`src/game/Camps.h` (built here, pure, `camps_selftest`) is the catalogue: one `Camp` per mission
that owns rosters or encounters, with its class, mission kind and state, its marker (kind, slot,
point), its rosters/encounters/members/undefeated/enemies, its alarm, its centre and radius, and
`JinIn()` (the camp Jin stands in). The game side fills it (today only the probe).

How the systems would use it (the build task after the probe):

| System | Uses |
|---|---|
| **Fortress** (counter-attack, hold, re-occupy) | the camp's garrison = its rosters (exact); waves into those rosters; held/lost by `JinIn` and the camp's radius, not the marker point |
| **Territory** (the book) | one place per camp mission id: marked camps as today, plus unmarked ones with a mod-made id (the mission id is stable: words and ids survived 12-09 to 12-10); the centre from the catalogue |
| **Liberation** | Clearing when Jin is `JinIn` an occupied camp and its alarm or kills start; Freed when the mission completes (marked) or the camp's enemies reach 0 (unmarked: the systemic group dies) |
| **Raids** | raid a freed camp at its catalogue centre, with its radius as the hold area; donors = rosters of the nearest occupied camp |
| **Overrun** | its 55 camps become the catalogue's marked camps; `garrisons` re-arm a camp through its own rosters (the horde hooks) instead of the nearest group |
| **War table** | shows unmarked camps once seen (their centre), alongside the map's |

## The probe: `camps` in fortress.txt (read only, built, NOT run)

Add the word `camps` to `fortress.txt` (today's file reads `probe reoccupy`; make it
`probe reoccupy camps`). The word is not in the shipped defaults: it is a research probe. After
each load (with the fortress list) and on **Ctrl+F11**, `tsushimavr.log` gets:

```
camps: <why>: 912 rosters (12 not rosters), 160 encounters, 683 locations read; 64 camps (... by class); Jin at (x, y, z)
camps: lists: ALL_ROSTERS (+0x740) entries that are rosters: N of M; +0x2A0 entries: R rosters, K roster members, U unknown of T
camps:   <class> <mission id> (MSNK <name>, <state>) word <w>: <r> rosters, <e> encounters, <u> of <t> undefeated (<enemies> enemies, <allies> allies), alarm <a>; centre (x, y, z) radius <m> m, <d> m from Jin; marker <kind> [Occupied|NotOccupied] at (x, y, z) (<occupied>)
...  (the 40 nearest, then a count of the rest)
camps: Jin is IN <class> <mission id> (...), <d> m from its centre (radius <m>)   | Jin is in no camp; the nearest: ...
```

What one run settles: the camp the owner stood in (by its mission id, class and MSNK); whether the
systemic camp's rosters really carry the proxy's mission; MSNK of systemic and tertiary missions;
whether encounters carry the mission word; whether `+0x740` is the encounter's roster list; what
`+0x2A0` holds; how far camps spread (the radius to use).

To run it: add `camps` to fortress.txt (the word is live: no restart), stand in a camp, press
**Ctrl+F11** (the game's window in front), and send `tsushimavr.log`. Nothing is written to the
game; the walk is a few thousand guarded reads on the game's thread, once per press.

## Open questions (the probe answers 1-5)

1. Which encampment the owner meant at 13:33 (the systemic MongolOnly camp at 34 m, or the
   Roadblock's garrison).
2. MSNK of systemic and tertiary proxy missions (expected SystemicCompletable 26 or
   SystemicRepeatable 27).
3. Encounters' `+0xD8` word (expected: their mission, as for rosters).
4. `+0x740` as the encounter's roster list; `+0x2A0` as its members.
5. Each camp's spread (the radius for "in the camp").
6. Not settled by the probe: why the location's place follows Jin after a reload (the marker's follow
   object `+0x1E0`, or the objective waypoint); whether a systemic camp can be "liberated" (its
   `CDefeatNpcsComponent` completes its proxy mission when its rosters fall: the obvious reading).
