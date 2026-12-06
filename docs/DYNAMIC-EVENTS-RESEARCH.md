# Dynamic events while travelling (research spike for Big Crunch 0.2)

The owner (2026-12-06): *"I want to create a network of spawns for the enemies to calculate different
dynamic events that could happen when travelling, we should research this."* And: *"how
overpowered the enemies are, it will let us really buff Jin."*

This spike sits beside [BIG-CRUNCH-0.2.md](BIG-CRUNCH-0.2.md) (the plan, and its "third faction" of
Legends enemies and Legends-class samurai on branch `feat/crunch-occupation`), the occupation spike
`docs/CRUNCH-OCCUPATION-RESEARCH.md` (branch `research/crunch-occupation`: map locations, the task
graph, `OCCUPIED_STATE`), the Legends spike `docs/CRUNCH-LEGENDS-RESEARCH.md` (branch
`research/crunch-legends`), RE-NOTES "Open-world spawns", and the mod's own spawning
(`more_enemies.txt` in `src/game/MoreEnemies.*`, `intro_horde.txt` in `src/game/IntroHorde.h`).

**Everything here is [static]**: read from a copy of the installed `GhostOfTsushima.exe` (build
v1053.9.1110.1020, the one the mod's byte checks target) with pefile and capstone. Nothing ran in the
game. No game data is in this repo: only addresses (image offsets, `+0x...`), names the exe carries,
and method. Confidence per finding: **high** = read in code and consistent from two sides; **medium**
= read in code, the meaning inferred; **low** = a name or a guess.

## The answer in short

1. **The game already has a weighted, rule-driven encounter scheduler: the systemic manager.** Its data
   (written by the game's scripts at load) is a list of **pools**, each with a **spawn kind**
   (`SYSSPAWNK`: RealityBubble, OnRoad, Resource), a live cap, a cooldown range, a search radius and a
   **spot-scoring set**; under each pool, **site kinds** (`SYSSITEK`: Road, Forest, Field, Beach,
   Campsite, the tertiary places, InteractAmbush...) with a weight; under each site kind, **entries**
   (an encounter "proxy" by id, with a weight) gated by **rules**: time of day, a task's state, a rumor,
   and the **prefecture**. Each proxy is configured with its **encounter kind** (`SYSENCK`: Japanese,
   MongolOnly, MongolWithHostage, BanditOnly, RoninOnly, ..., Predator, Prey, GuideAnimal...) and the
   **road kinds** it may use. [static, high on the structure; medium on some field meanings]
2. **How it runs:** a round-robin pool chooser (`+0x9F87E0`) takes the next pool whose cooldown is over;
   the pawn threshold, the pool's live cap and the **reject volumes** around the hero
   (`CSysencRejectVolume`, class 0xBF, mask at `+0x290`) can veto it; then a **placement query** with
   the pool's scoring set finds a spot (RealityBubble) or a road spot (OnRoad), an entry is drawn by
   weight among those whose rules pass, and the proxy is placed and spawned (`+0x9FA9F0`), recorded in
   the pool's live slots and announced with the script event `OnSpawnedBySystemicManager`.
   [static, high on the order; medium on the two query functions' insides]
3. **Spots are scored by the game, "out of view" included.** `CScoringFunctionSet` (class 0x160) has
   `HERO_DISTANCE` (`OPLDIST`, 2 to 90 m), `CAMERA_VIEW` (`OPLVIEW`: FrontInView, **FrontOutOfView**,
   OutOfView, Sides, Behind), `FACING`, `HERO_PATHABLE`, `WALK_KIND` and `SCORE_SYSTEMIC_SITES`
   (`FSYSSITEK`). "A spot ahead, out of sight" is a scoring set the game already knows how to evaluate.
   [static, high on the names and fields; the evaluator: see "Spawn spots"]
4. **The world has a spot network the mod can read.** The **road network** is one global (`[+0x35059C0]`, a graph of roads with `ROADK` and a nearest-road-point function `+0xC04910`); the **spawn sites** the manager scores are a global list (head `[+0x34EEDC8]`) of spot sets on placed props, each tagged with `FSYSSITEK` bits; `CSystemicSite` (0xF9) objects are in the object registry. Nodes and edges for an event graph already exist. [static, high on the globals and layouts; medium on some fields]
5. **What the mod needs is mostly hooks on the game's own pipeline, not a new spawner.** Choose the
   pool (hook `+0x9F87E0`'s result), bias the entry draw, shorten or lengthen the cooldown (already
   hooked at `+0x9FD511`), and learn what spawned from `+0x9FA9F0`. For **our own rosters** (the third
   faction, caravans, the village raids of 0.2c), the horde's roster path (`MaySpawn` `+0xB93120`,
   `MakeMember` `+0xB93BC0`, `AddToList` `+0x5F5970`) is proven code; it needs a spot (the game's
   placement, above) and a behaviour (the weakest link: assigning a route or job to our members is not
   found yet).
6. **Jin buffs:** the damage function `+0x694180` (already hooked by the mod) sees the final number, so one multiply there is damage resistance and heal scaling; Resolve has one gain function (`+0x8E28E0`, hook `+0x8E2A41`); every stat (Defense, heal bonus, meter amounts, most health) goes through one getter (`+0x8EB220`); enemy attack damage has its own multiply (`+0x8596F2`); difficulty is the int `+0x1CF52E4`. Jin has no posture or stamina meter, only block points.

**Recommended:** an **event director** in the mod that sits on top of the systemic manager: it keeps
a small graph of "event sites" (the game's systemic sites and road spots near Jin's route, scored
ahead of him), a weighted table of 10 event types fed by occupation, prefecture, time of day and
Jin's speed, and two ways to make an event: (a) **steer the game's own systemic spawn** to the pool
and entry that matches the event (the game places, spawns, behaves and cleans up), and (b) for
events the game has no proxy for, **add roster members** (the horde's path) at a spot the game's
placement chose. A read-only probe comes first (below).

## 1. The game's own systemic encounters

### The objects

| What | Where | Confidence |
|---|---|---|
| `CSystemicManager` class id / vtable | 0x164 / `+0x12255A8` (class-id getter `+0x815F00`) | high |
| Its constructor | `+0x9F3180` (one caller, the class factory at `+0x82454F`) | high |
| The live instance | qword `[+0x34EEDA0]`, set by vtable `+0x120` (`+0x9F9220`, at `+0x9F9251`), cleared by vtable `+0x128` (`+0x9F9860`) | high |
| The tick | vtable `+0x148` (`+0x9F9F20`, on the interface at `manager+0xF0`): skips while `+0x59A970` (the mode-2 check), runs the live list `+0x9FE740`, picks a pool `+0x9F87E0`, runs the states `+0x9FE990` | high |

### What the game's scripts build (the natives)

The script property registrar gives these natives of the manager (name → native → inner function;
arguments from each native's signature record; the "record before the name" rule of the
occupation spike applies and was checked again here on ADD_POOL, whose native calls the pool
constructor):

| Native | Native / inner | Arguments | Writes |
|---|---|---|---|
| `CONFIGURE_PROXY` | `+0xCF1AF0` / `+0x9F50C0` | proxy (name → 64-bit id), a second id, `SYSENCK` kind (default -1), `FROAD` roads (default 7 = all), float, 3 bools | the proxy table: hash at `manager+0x144` (bucket count) / `+0x150` (buckets; node `+0` id, `+0x30` hash, `+0x38` next); the id is also looked up as a placed object (class range from 0xDD, `CProxySite`, `+0x85EE50`) and in the task graph (`+0x6D0870`) |
| `ADD_POOL` | `+0xCFECC0` / `+0x9F4250` → ctor `+0x9F2070` | name, `SYSSPAWNK` kind, live cap (default no limit), `CScoringFunctionSet`, cooldown range (default 4..5 s), spacing, radius (default 15000 = 150 m), 2 bools | a pool at `manager+0x198` (count `+0x1A0`, 0x10D0 each). A pool with no limit is dropped unless it is a Resource pool; one with no scoring set is dropped unless it is a Resource pool |
| `ADD_POOL_GROUP` | `+0xCF1A80` / `+0x9F4390` → `+0x9F2660` | group name, a pool, weight | groups at `manager+0x1B0` (count `+0x1B8`, 0x28 each); vtable `+0x120` links them to pools by name (pool `+0x24` = its group) |
| `CONFIGURE_SITE` | `+0xCFEE20` / `+0x9F5D60` | `FSYSSITEK` mask, weight (default 1, clamped) | the last pool's site mask `pool+0x34` (OR), each site kind's weight; remembers the mask at `manager+0x1C8` for the next calls |
| `ADD_ENTRY` | `+0xCF1A30` / `+0x9F4060` → `+0x9F4130` | proxy (id), weight (default 1), a second float | an entry (0x28 bytes) under every site kind of the remembered mask |
| `TIME_OF_DAY_RULE` | `+0xCFEEC0` / `+0x9F6120` | `FTODP` (Morning, Day, Sunset, Night) | a rule on the last entries (index at entry `+0x10`) |
| `TASK_RULE` / `NOT_TASK_RULE` | `+0xCF1BE0` → `+0x9F5E10` / `+0xCFEE50` | `TGTS` (Unavailable, Available, Complete), a task | a task rule |
| `RUMOR_AVAILABLE_RULE` / `NO_RUMOR_AVAILABLE_RULE` | `+0xCF1BB0` → `+0x9F5320` / `+0xCFEEA0` | `FCRIERK` (refugee, hostage, traveller, priest; male/female) | a rumor rule (the "crier" side quests) |
| `LOCATION_RULE` | `+0xCF1BA0` / `+0x9F4F20` | `FPREFECTURE` (18 prefectures) | a prefecture rule (index at entry `+0x14`) |
| `SCRAM_SYSTEMIC` | `+0xCF1BC0` → `+0x9F7FC0` | a proxy file, a name | returns whether it scrammed (took the systemic away) |
| `CHECK_REJECT_SYSENC_POS` | `+0xCFED70` | a position, `FSYSENCK` | whether a reject volume covers that kind there |
| Properties | | | `SUPPRESS_NEW_SYSTEMICS_NPC_THRESHOLD` `+0x1D0`, `UNSPAWN_SYSTEMICS_NPC_THRESHOLD` `+0x1D4`, `SYSTEMIC_MIN_SPACING` `+0x1D8`, `SCRAM_MIN_DISTANCE` `+0x1DC` (RE-NOTES) |

### The layouts [static, high unless marked]

**Pool** (0x10D0 bytes, ctor `+0x9F2070`):

| Field | What |
|---|---|
| `+0x00` | its `CScoringFunctionSet` (ref-counted) |
| `+0x08` | name id |
| `+0x10..+0x1C` | cooldown range in seconds (lo, hi; at least 0.1) |
| `+0x20` | `SYSSPAWNK`: 0 RealityBubble, 1 OnRoad, 2 Resource |
| `+0x24` | its pool group (-1 none) |
| `+0x28` | how many may live at once (what `more_enemies.txt`'s `<groups>` raises) |
| `+0x2C` | spacing |
| `+0x30` | search radius (150 m by default; passed to the candidate search `+0x9F54D0`) |
| `+0x34` | `FSYSSITEK` mask of its site kinds (passed to the placement query) |
| `+0x38` | `FSYSENCK` mask of the kinds its entries can make (rebuilt at start, `+0x9F9340`) [medium]; checked against the reject volumes |
| `+0x3C`, `+0x3D` | ADD_POOL's two bools; the chooser compares `+0x3C` with "a list at `[+0x1ED2088]` is empty" [medium; meaning unknown] |
| `+0x40 + k*0x80` | **site-kind slot k** (k = `SYSSITEK`, 0..31): `+0` weight, `+8` entries (ptr, count `+0x10`, 0x28 each), `+0x20` time-of-day rules, `+0x68` prefecture rules, others for tasks and rumors |
| `+0x1040` | site-kind slot count |
| `+0x1048` | live slots (0x50 each; `+8` the spawned instance, 0 when free; capacity `+0x105C`) |
| `+0x1060` / `+0x1068` | indexes of the live slots / how many live |
| `+0x10C0` | clock time when it may spawn again (-14400 at first) |

**Entry** (0x28, `+0x9F4130`): `+0` proxy id, `+8` weight, `+0xC` second float, `+0x10` time-of-day
rule index (u16, -1 none), `+0x12` task rule index, `+0x14` prefecture rule index, `+0x20` 0.

**The manager** (`+0x9F3180`): `+0x144/+0x150` proxies, `+0x198` pools, `+0x1B0` groups, `+0x1C8`
the builder's site mask, `+0x1D0..+0x1DC` the four properties, **`+0x1E0..+0x21F` the chosen spot (a
4x4 transform)**, `+0x220` the chosen site object, `+0x228/+0x22C` its ids, **`+0x230` the state**,
**`+0x234` the pool being worked on**, `+0x238` the last one, `+0x240` the running placement query
(ref-counted; its `+0x1A4` state 9 or 10 is a failure), `+0x248` a list of live systemic objects
(0x28 each: object, state 0..4, a clock time; run by `+0x9FE740`, entries leave through `+0x9F98A0`).

### The enums (the reflection tables; value → name) [static, high]

| Type | Values |
|---|---|
| `SYSENCK` (0x40) | 0 Japanese, 1 JapaneseTertiary, 2 JapaneseDead, 3 MongolOnly, 4 MongolWithHostage, 5 MongolTertiary, 6 MongolDead, 7 BanditOnly, 8 BanditWithHostage, 9 BanditTertiary, 10 BanditDead, 11 RoninOnly, 12 RoninWithHostage, 13 RoninTertiary, 14 RoninDead, 15 Predator, 16 Prey, 17 GuideAnimal, 18 Hallucination, 19 HutBuilder |
| `SYSSITEK` (0x45) | 0 Road, 1 Forest, 2 Field, 3 Beach, 4 Pampas, 5 Campsite, 6..13 Tertiary{Campground, Cemetery, FishingStation, HermitHouse, Outpost, RefugeeCamp, RoadsideInn, Watchtower}, 14 GuideFox, 15 InteractAmbush, 16 CrierRefugee, 17 CrierPriest, 18 GuardedCache, 19 MusicMoment, 20..23 Animal{Deer, Monkey, Cat, Snake}, 24 Hallucination, 25 EagleTribeGathering, 26 HutBuilder, 27..31 resources (StealthGrass, Beach, Field, Forest, MountainSlope) |
| `SYSSPAWNK` (0x49) | 0 RealityBubble, 1 OnRoad, 2 Resource |
| `TERTLOCK` (0x46) / `TERTENCK` (0x47) | Campground, Cemetery, FishingStation, HermitHouse, Outpost, RefugeeCamp, RoadsideInn, Tomb, Watchtower, InteractAmbush / Japanese, Mongol, **Conflict**, Wild |
| `FACTIONK` (0x38) | 0 Japanese, 1 Mongol, 2 BanditDefault, 3 BanditMongolAlly, 4 Predator, 5 Prey |
| `OPLDIST` / `OPLVIEW` / `OPLPATH` (0x4A..0x4C) | 2m, 5m, 10m, 15m, 20m, 30m, 45m, 60m, 90m / FrontInView, FrontOutOfView, OutOfView, Sides, Behind / Walkable, Direct |
| `ROADK` (0x25B) | Primary, Secondary, Hidden (and `FROAD` its flags) |
| `SYSUSRK` (0x18A), why a systemic is taken away | DisabledOrUnloaded, MissingRootXo, TooFarFromHero, DebugUnspawnDisallowed, DebugUnspawnPoolToSpawnSpecific, WarpedHero, ScramUnspawned, CannotScramUnspawned |
| `SYSINTS` (0x18B), a systemic's state with the player | Unapproached, PotentiallySeen, NearMiss, InteractedWith, KilledPlayer, Completed |
| `UNSPAWNRULEK` (0xBB) | Far, Near, AsSoonAsPossible, Scram |
| `TODP` (0x20F) / `WEATHERK` (0x20B) | Morning, Day, Sunset, Night / Clear, Fog, Fog_Heavy, SunBreak, Overcast, Precipitation, Precipitation_Heavy, Thunder |
| `PREFECTURE` (0x258) / `REGIONK` (0x25A) | Akashima, Ariake, Azamo, Hiyoshi, Jogaku, Kashine, Kin, Komatsu, Komoda, Kubara, Kushi, Otsuna, Sago, Tsutsu, Umugi, Yarikawa, Gonoura, Yahata, Legends, NotApplicable / Izuhara, Toyotama, Kamiagata, Iki |
| `HERODESTK` (0x255) | **the 48 map-location kinds** (the occupation spike's unknown 1): 0 Town, 1 Temple, 2 MajorHub, 3 Farmstead, 4 Roadblock, 5 Warcamp, 6 Prefecture, 7 Shrine, 8 GiftShrine, 9 Storyteller, 10 Haiku, 11 FoxShrine, 12 Onsen, 13 BambooGame, 14 SwordKitShrine, 15..23 the shops (Swordsmith ... Ferryman), 24 RefugeeCamp, 25 Castle, 26 Landmark, 27 SashimonoMonk, 28 WindsockMonk, 29 SumiPainting, 30 Duel, 31 DuelReplay, 32 Lighthouse, 33 CosmeticExploration, 34 BokkenDuel, 35 ArcheryGame, 36 Memory, 37..39 FluteGame{Cat, Deer, Monkey}, 40 WindCosmeticShrine, 41 HutBuilder, 42 Quaternary, 43 Mission, 44 SearchArea, 45 DefeatArea, 46 Collectible, 47 GoldPathEnd |

How these were read: the reflection type-name table at `+0x1199080` (16 bytes a type: name, "is
flags") gives the type ids (they match the occupation spike's `SHOPK` 0x1F1), and the value-to-name
switch `+0x8262E0` (712 cases) gives each type's name table. The "48 location kinds" are `data+0x90` of
a `CHeroDestination` (the count matches; that this is the enum is [medium]).

### So, the travelling encounters the owner listed

| Encounter | In the data as | Confidence |
|---|---|---|
| Roaming Mongol patrols, bandits, ronin | pools whose entries' proxies are `MongolOnly`, `BanditOnly`, `RoninOnly`; on roads when the pool is `OnRoad` (state 5, `+0x9F62C0`), with the proxy's `FROAD` | high (kinds), medium (which pools) |
| Mongols harassing peasants | `MongolWithHostage` / `BanditWithHostage` / `RoninWithHostage`; the rescued peasant is a "crier" (`CRIERK` HostageMale/Female) who can hand out a rumor (`RUMOR_AVAILABLE_RULE`) | high (names) |
| Ambushes | site kind `InteractAmbush` (15) and `TERTLOCK` InteractAmbush; the "Tertiary" encounter kinds at tertiary places (camps, inns, watchtowers...) with `TERTENCK` Japanese / Mongol / **Conflict** / Wild | medium |
| Wandering duelists | `RoninOnly` systemics; the named duels are map locations (`HERODESTK` Duel, DuelReplay), not systemics | low (that a duellist is a ronin systemic) |
| Animal encounters | `Predator` / `Prey` (wolves or bears on deer?), `GuideAnimal` (the fox, `GuideFox`), the `Animal*` site kinds (Deer, Monkey, Cat, Snake), `FACTIONK` Predator / Prey | medium |
| Others | `Hallucination`, `HutBuilder`, `EagleTribeGathering`, `MusicMoment`, `GuardedCache`, resources | high (names) |

**What decides it** [static]: the pool's cooldown (a random time between its two numbers, `+0x9FD4C6`,
then `+0x9FD511`); round-robin over the pools whose cooldown is over (`+0x9F87E0`); the world's pawn
count against the suppress threshold (30 in bouts 11-13); the pool's live cap; **reject volumes** around
the hero (story places, missions; `+0x9FEA88..+0x9FEB36`, and map locations of kind 43 Mission at
`+0x9F80D0` for the kinds `0xC9999` = Japanese, MongolOnly, MongolWithHostage, BanditOnly,
BanditWithHostage, RoninOnly, RoninWithHostage, Predator, Hallucination, HutBuilder); the site kinds the
placement finds near the hero within the pool's radius; and, per entry, its weight and its time of day,
task, rumor and **prefecture** rules. **No faction, occupation or weather rule exists in the manager**:
occupation reaches it only through task rules (a liberated area's task state), and weather not at all.

### The state machine (`manager+0x230`, run by `+0x9FE990`, entered by `+0x9FCDE0`) [static, high]

| State | On entry (`+0x9FCDE0`, jump table `+0x9FD728`) | While in it (`+0x9FE990`) |
|---|---|---|
| 0, -1 | reset the pools' live lists (`+0x9FDDC0`) | |
| 2 | | a pool chosen (`+0x234 != -1`) → 3 |
| 3 | **the cooldown**: `pool+0x10C0 = clock + random(lo..hi) * 1440 + 0.5` (`+0x9FD4BC..+0x9FD511`), then `+0x9FDF20` | the pool's live count `+0x1068 < +0x28`, else 2; the hero's place (`+0x93C070`); the reject volumes (class 0xBF, active, hero inside `+0x941010`) OR their `+0x290` masks: if the pool's `+0x38` meets them → 2; else 4 (RealityBubble) or 5 (OnRoad) |
| 4 | start a **placement query**: `+0x600A50(scoring set)` → `+0x240`; candidates `+0x9F54D0(manager, pool, ..., radius pool+0x30)` (it also gathers the reject volumes that cover the pool's kinds); start `+0x5F8550(query, ..., pool+0x34 site mask, 0x10)` | the query done (`[+0x240]+0x30` vcall `+0x10`) → 6 |
| 5 | `+0x9F62C0`: the road placement | same |
| 6 | **spawn**: `+0x9FAC70(pool, manager, ...)` draws the entry (`+0x9FA020`: rules, then the weighted pick) and readies its proxy; `+0x9FA9A0(manager, id)` finds the proxy's config; `+0x9FA9F0(pool, &transform manager+0x1E0, proxy, ...)` places it (`+0x93B990`), takes its root (`+0x5A3AB0`), fills a free live slot (`+0x9F2A60`), adds it to `+0x1060`, and fires event 0xBC (`+0x7E0A60`; very likely `OnSpawnedBySystemicManager`) | |

The cooldown hook that `more_enemies.txt` uses (`+0x9FD511`) is the state-3 entry above, so it runs on
every try, spawned or not (RE-NOTES already says so).

**Correction to RE-NOTES "Open-world spawns":** several of its addresses are from the older build
(the picker "+0x9F82F0", "+0x9F834D", "+0x9FDA30", "+0x9FE4A0", "+0x9FA780"). In this build: the pool
chooser is `+0x9F87E0`, the post-cooldown call is `+0x9FDF20`, the state step is `+0x9FE990`, the
state entry `+0x9FCDE0`. The field offsets and the hook addresses `more_enemies.txt` uses
(`+0x9FD511`, `+0x9FA63F`, `+0x9FF3D1`, `+0x9F2086`) are this build's and stand.


## 2. Spawn spots: the network the world already has

There is a network, in three layers, all readable live. [static; high unless marked]

### The road network (the edges)

- **The live instance: `CRoadNetwork* = [+0x35059C0]`**, stored by its activate (`+0xC04F80`, vtable
  `+0x60`, at `+0xC04F8E`) and cleared by its deactivate (`+0xC04FA0`). Class 0x1C2, 0xF8 bytes.
- **Its data** at `rn+0x28` (`SRoadNetworkData`): roads at `+0x50` (0x50 each, count `+0x58`), graph
  nodes at `+0x60` (0x20 each, count `+0x68`).
  - A road: `+0x00/+0x10` world box min/max, `+0x24` point count, `+0x28` points (0x40 each, first vec4
    the position), `+0x38/+0x3C` start/end node, **`+0x40` `ROADK`** (Primary, Secondary, Hidden; masks
    are `1 << ROADK`).
  - A node: `+0x00` edges, `+0x08` count. An edge (0x10): `+0` cost, `+4` the next node, `+8` the road,
    `+0xC` reversed. A Dijkstra runs over it at `+0xC01D00`.
- **Functions the mod can call** (game thread only: they use the thread's scratch allocator `gs:[0x58]`):

| Function | What | Confidence |
|---|---|---|
| `+0xC04910(rn, &pos, maxDist, roadMask, &outPos, &outTangent?, &outKind?)` → bool | **nearest road point** (the systemic manager calls it at `+0x9FCF78` to face a spawn along the road) | high |
| `+0xC04A20(rn, &pos, maxDist, mask, &result)` → bool | nearest road with details: position `+0`, tangent `+0x10`, distance `+0x20`, road `+0x24`, distance along it `+0x28`, its length `+0x2C`, kind `+0x30` | medium |
| `+0xC04D30(rn, &a, &b, radius, functor)` | calls `functor->vtbl[0](functor, &point)` for every road vertex within radius of the segment a-b | high |
| `+0xC01D00(rn, &from, &to, list, &tFrom, &tTo, mask)` | road route between two points (list of {road, reversed}) | high |
| `+0xC036F0(rn, &from, &to, maxLen, sink, maxPts, ?, mask)` | a road path as points (script `GET_NAV_WAYPOINTS`, native `+0xCFB380`) | medium |
| `+0xC03A70(rn, actor, &pos, dist, mask, &out)` → bool | a wander destination: snapped to the path mesh, never in a reject volume (script `GET_SYSENC_WANDER_DEST`, `+0xCFB420`; used by route AI at `+0xC631ED`) | medium |
| `+0xC054D0(rn, actor, float)` | road distance to a reject volume (`ROAD_DISTANCE_TO_SYSENC_REJECT_VOLUME`) | medium |

- **"The road ahead" is what OnRoad pools already do** (`+0x9F62C0`, state 5): Jin's place and the
  camera's yaw, two points at ±0.5 rad far ahead, the road vertices near that segment (`+0xC04D30`),
  each snapped to the path mesh (`+0x9488D0`), then scored by the spot engine (`+0x5F8450`). The
  constants (15000, 2000) are large; their units and meaning are [medium-low].

### The spawn sites (the nodes)

- **The list the systemic manager scores** (not `CSystemicSite`): a global list, head `[+0x34EEDC8]`,
  tail `[+0x34EEDD0]`, appended by `+0x9F95D0`, removed by `+0x9FBD00`. Nodes (0x38, ctor `+0x9F3380`)
  hang off placed props (`CSo+0x458`), made at `+0x58A705` when the prop's data has a site definition
  (`SSoData+0x2C8`):
  - node `+0x00` the prop (`CSo`), `+0x08` the site definition, `+0x10/+0x18/+0x20` a list of spot
    indexes, **`+0x28` next**, `+0x30` previous;
  - definition `+0x00` the spots (0x20 each, local position at `+0`), `+0x20/+0x30` a local box, **`+0x40`
    the `FSYSSITEK` bits** (tested at `+0x5FBED0`);
  - a spot's world position = the prop's matrix (`+0x150..+0x180`: X, Y, Z, translation) × its local
    position (`+0x9FB290`).
  - The manager registers each node in its pools at start (`+0x9F9406` → `+0x9F9620`).
- **`CSystemicSite`** (class 0xF9, 0x140 bytes, a `CXo`): `+0x130` `SYSTEMIC_SITE_KIND` (`SYSSITEK`),
  `+0x138` a keyword. No C++ walks its registry slot (`+0x1EEC428`), so it is likely script-side only.
  [medium-high]
- **Positions** of any registry object: `+0x93C070(obj, &out)` = `obj+0x120`, or that point through the
  parent joint when `obj+0xF4` is set.
- **The registry** (`+0x1ED1FD0`) holds these classes too (`+0x85EF90(reg, flags, id, ...)` finds the
  first of a class; seen for `CRoadNetwork` from `CRoadPatrolRoute` at `+0xC64376`). Routes
  (`CRoadPatrolRoute` 0xA8, 0x500 bytes; `CSystemicRoute` 0xA7; `CRoadRoute` 0xAB) and the path mesh
  (`[+0x20BB770]`, nearest polygon `+0x5E0C30`) are there for a later look.

### Spot scoring (the game's "where")

- **`CObjectPlacer`** (class 0xFA, 0x1F0 bytes) holds the scoring choices: `+0x170`
  `SCORE_SYSTEMIC_SITES` (`FSYSSITEK`), `+0x174` `ROOT_DISTANCE`, `+0x178` `ROOT_PATHABLE`, `+0x17C`
  `HERO_DISTANCE`, `+0x180` `HERO_PATHABLE`, `+0x184` `PLACERS_DISTANCE`, **`+0x188` `CAMERA_VIEW`**,
  `+0x18C` `FACING` (`OPLFACE`), `+0x190` `WALK_KIND`; the chosen transform at `+0x1B0..+0x1E0`
  (written at `+0x9FC901`).
- **The spot engine** (asynchronous): a context from `+0x600A50(CScoringFunctionSet*)` (ref count at
  `+8`), candidate sources, then the result later (state `ctx+0x1A4`: 9 or 10 = finished or failed;
  the best result's matrix at `ctx+0x1F0`, `+0x10..+0x40`) [medium on the result layout]:

| Candidates | Function (after the context) |
|---|---|
| a list of positions | `+0x5F8450({Vec4*, n}*, max, flag)` |
| XOs / path-mesh samples in a box | `+0x5F84D0(box, list, max, flag)` |
| **systemic sites by `FSYSSITEK` mask** | `+0x5F8550(box, mask, max, flag)` |
| transforms | `+0x5F85D0(box, list, max, flag)` |

- `+0x9F71D0` sets a placer up: finds a scoring set by hash (`+0xAE6500` on `[+0x35034A0]`), makes the
  context, and maps the enums to scoring variables (`SCRVARK`, e.g. Root2m.., Heroes2m.., FrontInView..,
  OutOfView, SpawnVolumes 22, IdealSpawnPos 24) through tables at `+0x18191C0..+0x1819248`.
- **So a mod can ask the game for a spot**: make a context from one of the game's scoring sets, feed it
  road points (`+0x5F8450`) or a site mask (`+0x5F8550`), wait for the state, read the best matrix. The
  open risk is which scoring set to use and what its variables need. [medium]

### Encounter spawn volumes

`CSpawnShape` (0xB0, registry slot `+0x1EEBF98`): world matrix `+0x150`; shape data at `+0x28`:
`+0xC0` kind (1 sphere: centre and radius at `+0xD0`; 3 prisms at `+0x90`, 0xB0 each, count `+0x98`;
else a box `+0xA0/+0xB0`); inside test `+0x941600(obj, &pos, &radius)`. Encounters' `SPAWN_VOLUMES` and
`OVERRIDE_SPAWN_SCORING` (`+0xCF3490` → `+0xA5BE60`: a scoring-set hash at `+0x2B8`, default
`0x4B2F017B21403165`) place members through the same spot engine. [low-medium]

## 3. What a mod needs to run its own events

### Reading Jin's travel [static]

| Input | Where | Confidence |
|---|---|---|
| Jin, his place | hero `[+0x34DBC30]`; place `+0x93C070(hero, &out)` (what the systemic code itself calls); the mod already has the eye | high |
| His speed, on a horse | the place's change per frame; mounted: Jin `+0xAE8` is his horse (RE-NOTES "Animals") | high |
| On a road | nearest road point `+0xC04910(rn, &pos, maxDist, mask, &out, ...)` with `rn = [+0x35059C0]`: a distance under a few metres means on the road, and the road's `ROADK` | high |
| Time of day | `TIME_OF_DAY` = `+0xBFD210` reads the int **`+0x180AF30`** (`TODP`: 0 Morning, 1 Day, 2 Sunset, 3 Night), copied each update by `+0x8625B0` from `+0x14ADA54`; `IS_DAY` (`+0xBF7930`) is `<= 1` | high |
| Weather | not found (`WEATHERK` exists; `CWeatherMaker` 0x1B6 / `CWeatherOverride` 0x1B7 / `CWeatherPocket` 0xCA are objects; Mushin.cpp already notes the weather is not reachable) | unknown |
| Prefecture / region | `CPrefectureVolume` (class 0xC0): its `prefecture` property is `+0x290` (type `PREFECTURE`), `BASE_NPC_LEVEL` `+0x294`, `rank` `+0x298`; walk class 0xC0 in the registry and test Jin's place with `+0x941010(volume, &pos)` (the same test the manager uses on reject volumes) | low-medium (the fields are from the registrar block; that they are this class's and that the walk works are not checked: no C++ walk of class 0xC0 was found) |
| Occupation near him | the occupation spike: walk `CHeroDestination` (0x116/0x117), `OCCUPIED_STATE` `+0x962080`, kind `data+0x90` (`HERODESTK`: Farmstead 3, Roadblock 4, Warcamp 5...), place `+0x93C070` | high (that spike) |
| Reject volumes (where the game forbids systemics) | class 0xBF, active `+0xE2` bit 4, mask `+0x290` (`FSYSENCK`), inside `+0x941010` | high |
| Pawns in the world | `[+0x33C9648]` (RE-NOTES); every live hostile near Jin: `debugtools::AllFoesNear` (src/debug/AllFoes.h) | high |
| Is Jin fighting | the mod's own (`CombatArbiter`, `EnemyScan`); the encounter director's state | high |

### Choosing a spot out of sight ahead

Three ways, from least to most of our own code:

1. **Let the game choose (recommended first).** Steer a RealityBubble or OnRoad pool whose scoring set
   already wants `FrontOutOfView` / `OutOfView` at 30 to 60 m; the spot lands in `manager+0x1E0` (a
   4x4 transform) and the site in `manager+0x220`. Our hook on `+0x9FA9F0` (or reading `+0x1E0` in
   state 6) learns where.
2. **Ask the game's placement for a spot, then use it ourselves.** Make a spot context from one of the game's scoring sets (`+0x600A50`), feed it road points (`+0x5F8450`) or a site mask (`+0x5F8550`), wait for its state, read the best matrix (section 2, "Spot scoring"). Which scoring set to use (they are found by hash, `+0xAE6500`) is open; the pools' own sets (`pool+0x00`) are known-good choices for "systemic spot near Jin".
3. **Our own pick from the site and road network** (section 2): sites within 40 to 120 m whose
   direction from Jin is within 50 degrees of his heading, outside the headset's view cone (the mod has
   the eye and yaw), not in a reject volume, on the road kind the event wants; then the ground ray the
   mod already has (`GroundRay`) for height.

### Spawning a roster

- **The game's encounter, whole:** in state 6 the game spawns a proxy (a prefab with its rosters,
  routes and behaviour). The mod chooses which by steering the pool (`+0x9F87E0` returns an index; a
  mid hook at its two `ret`s, or writing `manager+0x234` while the state is 2, both on the game's
  thread) and the entry (`+0x9FA020` / the weighted pick it calls; or temporarily zero the weights of
  the other entries of that site kind: `pool+0x40+k*0x80`, entries at `+8`, weight at entry `+8`,
  restored afterwards). Cheapest and most robust: the game keeps doing placement, streaming, AI and
  unspawning. [medium: the hooks are clear; the side effects of steering are not tested]
- **Our own roster (the third faction, raids, caravans):** the horde's path, unchanged: find a live
  roster of the right faction as a donor (`CRoster` 0x1AD, vtable `+0x126E580`; members' kinds at
  `+0x40`), then `MaySpawn` / `MakeMember` / `AddToList` with a member copied from it, then move the
  person when it appears (`+0x70` once spawned). What a member becomes (class, gear) comes from its
  entry's first 8 bytes, the kind; **which kinds exist for Legends archetypes is unknown** (the
  Legends spike: Oni are archetypes in the same table, flag 0x8000). Systemic proxies are very likely
  made of rosters too, so a systemic Mongol roster near Jin is a donor. [high on the calls, from
  IntroHorde; medium that systemic proxies hold rosters]
- **Frame rate:** the horde's gate (`<min fps>`) and caps apply; the systemic pawn threshold is the
  game's own cap.

### Giving it a behaviour

| Behaviour | What exists | Confidence |
|---|---|---|
| Patrol along a road | `CRoadPatrolRoute` (0xA8), `CSystemicRoute` (0xA7), `CRoadRoute` (0xAB); AI jobs `AIJOBK` Route; route kinds `RNTK` Direct / FollowRoads; formations `FORMK` Standard / SingleFile / VigilantSingleFile; `GET_SYSENC_WANDER_DEST` | names high; driving one from the mod: unknown |
| Ambush | the `InteractAmbush` site kind and its proxies (the game's own ambush scene); `CAssaultJob` (0xA0) / `CAssaultShape` (0xAD) | names high |
| A fight between factions | `FACTIONK` (Japanese, Mongol, BanditDefault, BanditMongolAlly, Predator, Prey); a person's team `+0xB8` byte `+4` against the hero's `[+0x3496774]` (IntroHorde); `TERTENCK` Conflict proxies already stage Japanese vs Mongol fights | medium |
| Caravan / escort | `CPullCartJob` (0xA3), `CPullCartAnchor`, `CWagon`, `CCart`, `CEscortObjective` | names only |
| Hostage / harassment | the `*WithHostage` proxies, criers | names high |

**The gap:** assigning one of these to *our own* spawned members. The cheap path is to not need it:
spawn our members **into a roster that already has the behaviour** (a systemic proxy's roster: they
follow its job), or as attackers (the encounter director pulls hostiles near Jin into combat by itself).
Finding the job-assignment call (`CAiJob` 0x99, `CRouteBehaviorNode` 0x1C9, the `RNAK` actions
MountHorse / RunScript / UseObject) is the next static target.

### Cleaning up

- The game's own: a systemic is unspawned for `SYSUSRK` reasons (TooFarFromHero, WarpedHero = fast
  travel, Scram...) and the pawn threshold (`UNSPAWN_SYSTEMICS_NPC_THRESHOLD`, 40); `SCRAM_SYSTEMIC`
  (`+0x9F7FC0`) takes one away (out of view, beyond `SCRAM_MIN_DISTANCE`). The live slots
  (`pool+0x1048`, `+0x1060/+0x1068`) say what is still out there.
- Ours: the horde already takes back members whose person never appears (12 s) and evicts rosters; an
  event adds: when Jin is over 200 m away or the event is resolved, `ENSURE_DEAD` / unspawn our members
  out of view; on load, nothing (our members are not saved: the mod's save keeps only the event's
  outcome).

## 4. The design: an event network and a director

### Shape

```
            occupation (0.2b)      third faction (later)     time of day, prefecture
                   \                     |                        /
   Jin's travel --> [ the director: every 2 s on the game's thread ] --> event state (mod save)
   (place, heading,   |  1. refresh the local graph (sites + road spots, 300 m)
    speed, mounted)   |  2. if no event live and the cooldown is over: score the event types
                      |  3. pick a type by weight, then a node ahead (out of view)
                      |  4. make it: steer the game's systemic spawn, or add our rosters
                      |  5. watch it (live slot / roster counts), resolve, clean up
                      v
             the game's systemic manager + the horde's roster path
```

**Nodes** are spawn sites: the game's `CSystemicSite` objects (with their `SYSSITEK` kind), the road
spots the road network gives, and the map locations (camps, villages: `HERODESTK`) as anchors. **Edges**
are road links (the road network; or, without it, straight lines under 150 m between Road sites). The
graph is **local and rebuilt**: only what has streamed in near Jin (the registry holds active objects
only, `+0xE2` bit 4), so it never needs the whole map, and it follows streaming (BIG-CRUNCH hole 5).

**The scheduler** keeps one live event at a time (two at most, one being a background fight), a global
cooldown (90 to 240 s of travel, shorter at night and in occupied land), and per-type cooldowns. Each
type has a base weight times modifiers:

- **Occupation** (0.2b): the share of occupied locations within 500 m (`OCCUPIED_STATE == 1` over the
  locations with an occupation mission). Occupied land weights Mongol patrols, checkpoints and
  harassment up; freed land weights raids-in-progress, refugees and bandits up.
- **Prefecture and region:** a per-prefecture table (Izuhara: Mongols; Toyotama: Mongols and bandits;
  Kamiagata: snow, Mongols' elite; Iki: later) like the game's own `LOCATION_RULE`.
- **Time of day:** `TODP`; night favours ambushes and the third faction's spirits; day favours caravans.
- **Speed:** galloping (over ~8 m/s) favours road events far ahead (60 to 120 m) and blockades; walking
  favours forest and field events closer (30 to 60 m).
- **The third faction** (later): its own types, weighted by a "corruption" value per prefecture that the
  mod keeps, so Legends enemies appear in some places, not everywhere.
- **Fatigue and fairness:** no event within 60 s of the last fight; no event while Jin's health is
  under half; a raid (0.2c) or a camp fight suppresses the director.

### The event types (first set: 10)

| # | Event | Made with | Where | Resolves when |
|---|---|---|---|---|
| 1 | **Mongol patrol on the road** | game pool (OnRoad, `MongolOnly`) steered | road ahead, 60-120 m | killed, or passed and unspawned |
| 2 | **Harassment**: Mongols with a peasant hostage | game entry `MongolWithHostage` | road or field, out of view | hostage freed (the game's crier) or dead |
| 3 | **Road ambush** from both sides | game `InteractAmbush` proxies if near; else ours: 2 rosters at two out-of-view spots 15 m either side of the road, triggered when Jin is within 20 m | road with Forest sites beside it | all down |
| 4 | **Checkpoint / blockade** (occupied land) | ours: a roster standing on a road spot, facing the road, a standoff chance | road, Primary | cleared or bypassed |
| 5 | **Bandits raiding a cart** (caravan) | game `BanditOnly` / `BanditWithHostage` + a cart if the data has one; else bandits vs villagers | road | either side wins |
| 6 | **Faction skirmish**: Mongols vs samurai/ronin, already fighting | game Tertiary `Conflict` proxies; or ours: a Mongol roster and a Japanese roster at the same spot (teams differ) | campsite, field | one side wins; Jin may join |
| 7 | **Wandering ronin duellist** (challenge) | game `RoninOnly` systemic; a standoff (the mod's standoff code) | road, out of view | duel won or lost |
| 8 | **Hunters and prey**: wolves on deer, a bear | game `Predator` / `Prey` entries | forest, field | animals gone |
| 9 | **Reinforcements** (only during a fight): riders arrive from the road | ours: 2-4 mounted Mongols at a road spot 80 m out of view, attackers at once | road | all down |
| 10 | **Night spirits** (the third faction, later) | ours: Oni archetypes (the Legends spike's probe) at a Forest site, fog | forest, night | all down; dawn |

Further candidates: refugees fleeing a raid (points to 0.2c's village defence), an archer nest on a
ridge, a burning farmstead (raid in progress, 0.2c), a messenger rider to chase (escape objective).

### How 0.2b occupation feeds it

- The director reads `OCCUPIED_STATE` of locations near Jin through the occupation dump's walk: no new
  code in the game, one more reader of the same table.
- **Occupied** land raises types 1, 2, 4, 9; **freed** land raises 5, 6, 8 and lowers 1 and 4 to a trickle
  (stragglers), so liberation changes the road, not only the map icon.
- **0.2c raids:** the same director, with a "raid" type tied to a village node, telegraphed (a signal
  fire) and on the raid timer. Events and raids share the cooldowns, so the island never piles them up.
- **The mod's save** keeps the director's per-prefecture values (corruption, last event times) and the
  outcomes that matter (a hostage freed adds a villager to a village, 0.2d).

### How the third faction fits

Two new sides (Legends enemies; Legends-class samurai) are **our rosters** (the game has no proxy for
them in the open world): types 6 and 10 above, and "samurai patrol" (friendly or neutral, fights
Mongols). They need: the kinds (archetypes) that spawn them (the Legends spike's Oni probe), their team
byte (who fights whom), and a behaviour (attack or patrol; see the gap in section 3).

## 5. Jin buffs against strong enemies

The owner: enemies are overpowered against VR play, so Jin gets buffs. Everything below is [static];
the hook points were checked byte by byte on this build. Stats are floats at `person + 0x43A8 +
id*4`, read through the stat getter `+0x8EB220(person, id)` (names from the stat enum at `+0x17C57A0`).

### Where things live

| What | Where | Confidence |
|---|---|---|
| Difficulty (`GDK`: 0 Easy, 1 Medium, 2 Hard, 3 Lethal) | int `+0x1CF52E4` (field `+0x34` of the settings at `+0x1CF52B0`); getter `+0x51F3A0` (76 callers; returns a Legends tier in Legends), setter `+0x52D340` (sends an event) | high |
| Health / most health | `+0x1974` / `+0x1970` (SetHealth `+0x69F4D0`, SetMaxHealth `+0x69F700`) | high |
| Jin's most health | `+0x69C750`: stat MaximumHealth (0x76) + a per-difficulty bonus `table[+0xB08 + diff*0x14]` (table `[+0x33C9650]`); reapplied by `+0x69C710(hero)` (5 callers: stat refresh, spawn, difficulty) | high |
| Guard (block points) | most `+0x197C`, left `+0x1980`; the most from the same table `+0xB0C + diff*0x14`. **Jin has no posture or stamina meter**: a guard break is block damage ≥ what is left (`+0x854E37`) | high |
| Resolve | float hero `+0x43A4`; most = stat 0xA7 SamuraiMeterAmount + 3.0 (`+0x8EB310`); only writer SetResolve `+0x8FB680`; AddResolve `+0x8E28E0` (a gain × (1 + stat 0xD9 UltimateGainScaleAll), kept in 0..most). Scripts call it `ULTIMATE_CHARGES` (`ADJUST_ULTIMATE_CHARGES` `+0xCEABC0`) | high |
| Damage to Jin | the damage step `+0x850CF0` (for Jin, when over 5: CriticalDefenseDR 0x1D under CriticalHealthThreshold 0x20, minus Defense 0x24, × (1 − DefenseScale 0x25), floor 5), then `+0x694180` adds hit `+0x94` to health with **no scaling of its own** | high |
| Enemy attack damage | `+0x8594A0(request, attack)`: the attack's record (0xC0 each at `[[+0x34D81C0]+0x930]`) holds 4 damages, one per difficulty (`+8 + diff*4`), block damage `+0x30`; × a per-attacker multiplier `[[+0x34D81C0] + 0x980 + attacker[+0x3680]*4]` (`+0x8596E8`); then a duel multiplier | high (code), medium (fields) |
| Parry and dodge windows | per-difficulty tables (4 rows × 6 floats) at `+0x126B6D0` / `+0x126B730`, read at `+0xB11A70`; then less by ParryWindowMod 0x85, PerfectParryWindowMod 0x87, PerfectDodgeWindowMod 0x8D. Parry on the first table: 0.683 / 0.483 / 0.283 / 0.183 s | medium (which table the story uses) |
| Heals | positive hit `+0x94` into `+0x694180`; heal records × (1 + HealingBonusScale 0x55) at `+0x85125F`. **The Resolve heal and passive regen are in the game's scripts**: no native reads MeterHealAmount 0x83, HealthRegenScale 0x56, MaximumHealingScale 0x75; scripts read stats through `STAT_VALUE` (`+0xCEB1A0`) → the same getter | high (natives), low-medium (the scripts' use) |

### Hooks for the buffs

| Buff | Hook | How | Confidence |
|---|---|---|---|
| **Damage resistance** (simple) | the start of `+0x694180` (HitLog.cpp already hooks it) | target is the hero and -1e30 < hit `+0x94` < 0: × factor. Covers every source (melee, arrows, fire, falls, script damage). Risk: the step's "will defeat" decision was made on the unscaled number (`+0x85550A..+0x855537`), so a scaled hit may still carry the kill tags | high (place), medium (side effects) |
| **Damage resistance** (consistent) | mid hook `+0x854533` in the damage step (guard `44 38 7C 24 68 0F 85 80 00 00 00 41 0F 2F FD`) | r12 is the hero: × xmm7 (health damage, positive) and xmm9 (block damage). After Jin's Defense, before the lethal checks, so they see the scaled number | medium-high |
| **Guard that holds longer** | the same hook, xmm9 | × factor on block damage (fewer guard breaks) | medium-high |
| **Stat buffs** (cleanest) | mid hook `+0x8EB23E` in the stat getter (guard `48 89 5C 24 08 57 48 83 EC 20 48 63 DA 48 8B F9 E8 ?? ?? ?? ?? F3 0F 10 84 9F A8 43 00 00`; xmm0 value, rdi person, rbx id) | for Jin only: DefenseScale 0x25 → `1-(1-v)*f`; MaximumHealth 0x76 + bonus (takes effect at the next reapply); HealingBonusScale 0x55 +; MeterHealAmount 0x83 + (if the scripts read it here, bigger Resolve heals: **untested**); the meter amounts below. Some stats are read directly and skip it (0xA7, 0xD9, 0x4C) | high (place), medium (each stat's effect) |
| **Faster or bigger heals** | the start of `+0x694180` with hit `+0x94` > 0 | × factor (also scales revives and the hero-swap copy) | high |
| **More Resolve** | mid hook `+0x8E2A41` (`F3 0F 10 93 A4 43 00 00`; xmm6 the delta, rbx the hero) | × factor when xmm6 > 0; or raise the gain stats (DamageMeterAmount 0x23, ParryMeterAmount 0x86, PerfectParryMeterScale 0x89, PerfectDodgeMeterScale 0x8C, ToolMeterAmount 0xCD) in the getter | high (place) |
| **Weaker enemy hits** (instead of, or with, resistance) | mid hook `+0x8596F2` (`mulss xmm6,xmm0`; xmm6 damage, xmm7 block damage, rbx the attacker) | × factor; per archetype if wanted (attacker `+0x3E84`); or force the difficulty read at `+0x8595CD` / `+0x8595F1` to Easy for damage only (AI and parry windows unchanged). Arrows probably skip this path | high (code), medium (coverage) |
| **Wider parry windows** | the window read at `+0xB11A70` (or the stat mods 0x85, 0x87, 0x8D through the getter) | the VR blade's own parries are the mod's (BladeBlock, Clash), so this matters only where the game's timing still decides | medium |

### Suggested first set (`jin_buffs.txt`, launcher Combat tab)

`<resist> <guard> <heal> <resolve> <health>` with defaults like `0.6 0.6 1.5 1.5 0` (Jin takes 60% of
the damage and of the block damage, heals 50% more, gains 50% more Resolve, no extra health), one
mid hook each, Jin only, in the style of `more_enemies.txt` (registers only, no memory writes, a
byte check per hook). It scales with the director: the more events per hour, the more the buffs are
worth. Health bonus is the last to add (it needs the reapply path checked live).

## 6. First probe (design only, not built or run)

**`systemic_dump.txt`: read only, the flat window is enough.** It follows the occupation dump's pattern
(`feat/crunch-occupation`: game thread from the camera hook, SEH on every read, heap-looking pointers
only, byte checks first, files written on the control thread).

- **Guards:** bytes at the manager's vtable getter `+0x815F00` (`mov eax,0x164; ret`), the instance store
  `+0x9F9251` (`mov [+0x34EEDA0], r13`), the pool constructor's stores (`+0x9F20FA mov [rdi+0x20],ebx`,
  `+0x9F2104 mov [rdi+0x28],esi`, `+0x9F216A mov [rdi+0x10C0],...`), the chooser `+0x9F87E0` (its reads of
  `+0x234`, `+0x1A0`, `+0x10C0`), the state step `+0x9FE990` (`mov edx,[rcx+0x230]`) and the spawn
  `+0x9FA9F0` start. One mismatch: no dump.
- **Once per load and on a key (Ctrl+F10 / L3+R3 held 1 s):** the manager `[+0x34EEDA0]`; its state
  `+0x230`, pool `+0x234`, last `+0x238`, the four properties `+0x1D0..+0x1DC`, the pawn count
  `[+0x33C9648]`; **every pool**: index, name id `+8`, kind `+0x20`, cap `+0x28`, live `+0x1068`,
  spacing `+0x2C`, radius `+0x30`, site mask `+0x34`, encounter mask `+0x38`, bools `+0x3C/+0x3D`,
  cooldown `+0x10/+0x14`, next time `+0x10C0` against the clock, its group `+0x24`; **per site kind
  with a weight**: the weight and every entry (proxy id, weight, second float, rule indexes); **every
  proxy** in the hash (id, the stored kind and road flags); **the live slots** (instance pointer and
  vtable as `+offset`, the transform's position).
- **Every 0.5 s while on (a light log):** state changes (`+0x230`), the chosen pool, and on state 6 the
  spot `manager+0x1E0` (position) with Jin's place and heading: so a ride shows **where the game puts
  systemics relative to Jin** (distance, angle, in or out of view).
- **A mid hook at `+0x9FA9F0`'s start (log only):** pool index, proxy id and its `SYSENCK` (from the
  hash), the transform. This is the "what spawned" event the director will use.
- **The world around Jin, once a minute:** counts by class of the active objects within 300 m for 0xF9
  (`CSystemicSite`, with their kind histogram), 0xA7, 0xA8, 0xAB (routes), 0xBF (reject volumes, with
  masks), 0xE1 (`CSystemicProxySite`), 0xC0 (prefecture volumes, with `+0x290`), and `TODP`
  `[+0x180AF30]`.
- **Diff plan:** ride the same road three times (day, night, occupied vs freed area); compare pools
  chosen, entries spawned, distances and angles. That tells which pools are OnRoad, how far ahead the
  game spawns, and whether `FrontOutOfView` really holds in VR (the camera the game scores against is
  the mod's camera: likely, since the mod drives the game's camera).

**Then the first write test (separate switch, throwaway slot):** steer the chooser to one pool for one
ride (`+0x9F87E0` result) and shorten its cooldown; see that only that pool's encounters spawn, and
that nothing breaks when the hook is removed.

## 7. Unknowns

1. **The pool and proxy names.** Pools and proxies are keyed by 64-bit ids of names in the game's data;
   the probe logs ids, kinds and counts. Mapping ids to readable names needs the data (not in the repo)
   or the kinds alone (enough for the director).
2. **What `+0x9FAC70` / `+0x9FA020` do exactly** between the rules and the pick (the per-entry rule
   evaluation was read only in part), and the meaning of ADD_POOL's two bools (`+0x3C`, `+0x3D`).
3. **Assigning a behaviour** (route, patrol, assault, escort) to members the mod adds. Not found.
4. **Whether systemic proxies are made of `CRoster`s** that the horde's hooks see (likely; the probe's
   roster list near a fresh systemic shows it).
5. **Weather** (state and type) for the scheduler: not found.
6. **The prefecture lookup**: the `prefecture` field at `+0x290` is from the registrar block; that it
   belongs to `CPrefectureVolume` and the walk works are [medium/low].
7. **Event 0xBC** being `OnSpawnedBySystemicManager`: the name table index came out 0xB8; [medium].
8. **Spot scoring in VR:** whether `CAMERA_VIEW` uses the render camera the mod drives (then "out of
   view" is right in the headset) or a gameplay camera.
9. **The spot engine's result layout and timing**, and which scoring-set hash means what.
10. **The Resolve heal and passive regen** live in the game's scripts; whether raising stat 0x83
    (MeterHealAmount) in the getter makes the heal bigger is untested.
11. **Arrows** may not pass the enemy-damage multiply (`+0x8596F2`); the resistance hook at
    `+0x694180` covers them anyway.

## 8. Address list (the ones a first build would use)

| What | Address | Confidence |
|---|---|---|
| Systemic manager instance | `[+0x34EEDA0]` (set `+0x9F9251`) | high |
| Pools / count / stride | `manager+0x198` / `+0x1A0` / 0x10D0 | high |
| State / current pool | `manager+0x230` / `+0x234` | high |
| Chosen spot (4x4) / site | `manager+0x1E0` / `+0x220` | high / medium |
| Pool chooser (round-robin, cooldown) | `+0x9F87E0` | high |
| State step / state entry | `+0x9FE990` / `+0x9FCDE0` (jump table `+0x9FD728`) | high |
| Cooldown set (mod hook) | `+0x9FD511` | high |
| Entry draw / spawn and record | `+0x9FAC70` (→ `+0x9FA020`) / `+0x9FA9F0` | medium / high |
| Proxy config lookup | `+0x9FA9A0(manager, id)` | high |
| Reject volumes | class 0xBF, mask `+0x290`, inside `+0x941010` | high |
| Spawn-site list | head `[+0x34EEDC8]`, next `+0x28`, kinds at `[node+8]+0x40` | high |
| Road network | `[+0x35059C0]`; nearest point `+0xC04910`; route `+0xC01D00`; wander `+0xC03A70` | high / high / medium |
| Spot engine | context `+0x600A50`; candidates `+0x5F8450` / `+0x5F8550`; state `ctx+0x1A4` | high / medium |
| Time of day (`TODP`) | int `+0x180AF30` (getter `+0xBFD210`) | high |
| Object registry, positions | `+0x1ED1FD0` (slot `+0x194C8 + id*0x10`, next `+0x70`); `+0x93C070` | high |
| Roster spawn (horde) | `+0xB93120` / `+0xB93BC0` / `+0x5F5970`, manager `[+0x3504A90]` | high (IntroHorde) |
| Damage to anyone (final number) | `+0x694180`, hit `+0x94` | high |
| Damage step, Jin's damage join | `+0x850CF0`, mid `+0x854533` (xmm7, xmm9, r12) | medium-high |
| Stat getter | `+0x8EB220`, mid `+0x8EB23E` | high |
| Resolve / add / gain hook | hero `+0x43A4` / `+0x8E28E0` / `+0x8E2A41` | high |
| Enemy attack damage multiply | `+0x8594A0`, mid `+0x8596F2` | high |
| Difficulty | int `+0x1CF52E4`, getter `+0x51F3A0` | high |

## Method

The exe was copied to a scratch folder and read with pefile and capstone: a mapped image, an index of
every rip-relative displacement in `.text`, `.pdata` for function bounds. The script registrar was
parsed into (name, native, field, signature) records; signatures (`+0x11A6DB0` + 16 × n) gave the
natives' argument types. The reflection type table (`+0x1199080`) and the value-to-name switch
(`+0x8262E0`) gave every enum's names; the class-name table (`+0x17BD4A0`) the class ids. The manager's
vtable (found from its class-id getter) led to its start, tick, chooser and state machine. Two helper
agents read the sites, roads and scoring, and Jin's damage, health and Resolve, the same way; their
key hook points were re-checked byte by byte. Nothing ran in the game; no game data is in the repo.

