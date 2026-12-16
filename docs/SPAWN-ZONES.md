# Spawn zones: an overrun overworld (research + design, 2026-12-14)

Branch `research/spawn-zones` (from `test/beta` 7dcc47fb). Research and design, plus one read-only
probe word (`systemic_dump.txt` `zones`) and one root-cause fix that the probe needed (section 6).

The owner (2026-12-14): *"Research spawn zones so we can make new ones and place enemies where we
want. I want it to be overrun. It should reflect in the overworld with more enemy zones and littered
corpses scattered around."*

Tags: **[static]** read from a read-only copy of the player's `GhostOfTsushima.exe`
(v1053.9.1110.1020) with pefile/capstone; **[live]** from the owner's logs and dumps in the game
folder (`systemic_dump_28.log`, `battlefield_probe_1..34.log`, `occupation_dump_172.csv`,
`tsushimavr.log` of 2026-12-14); **[guess]** inferred, not checked. Builds on
DYNAMIC-EVENTS-RESEARCH.md (branch `research/dynamic-events`, the systemic manager), FORTRESS-REACT-
RESEARCH.md, BATTLEFIELD-DEAD.md, SPAWN-NEVER-APPEARS.md, OVERRUN-MAP.md, CRUNCH-OCCUPATION-
RESEARCH.md. No game data is in the repo; ids, addresses and counts only. No other mod was read.

## The answer in short

1. **The game's world groups are proxies.** Every systemic group (patrols, hostage scenes, outposts,
   the roadside dead) is one of **190 `CSystemicProxySite` objects** (class 0xE1), all loaded
   island-wide [live: 190 of 190 have their object]. A spawn moves the proxy site to a 4x4 transform
   (`+0x93B990`) and instantiates its prefab (`+0x5A3AB0` → vtable `+0x1C0` = `+0x5A40A0`): the
   whole group with its encounter, rosters, jobs, loot and props comes out at that point. The
   game's own "spawn a group at a point" is exactly this, inside the manager's state 6
   (`+0x9FD62A..+0x9FD6D8`) [static, high].
2. **We can create a zone at any point, with no living donor.** The spot the manager spawns at is
   just 64 bytes it wrote a moment before (`manager+0x1E0`); the proxy it uses is what `+0x9FAC70`
   returns. Writing our point there at state-6 entry, and (optionally) swapping the returned proxy
   for a free one of the kind we want, places the game's own group where we want, with the game's
   AI, streaming, loot and clean-up. The game still validates our point (path mesh, spacing) and
   refuses a busy proxy itself. **No roster donor, no `MakeMember`, no save-array growth**: these
   are the game's own encounters, made the game's way [static, high on the code path; untested].
3. **One limit is new and explains the battlefield dead:** a proxy gives **one live group at a
   time** (`+0x5A40A0`: when data `+0xB8` is 1..3 and `+0x138` already holds an instance, it returns
   0). The dead pool lists only 2 proxies, so it never had more than 2 live, cap 16 or not [live: 67
   probe samples, never 3]. So the ceiling per kind is its number of proxies: MongolOnly 53,
   MongolTertiary 28, MongolWithHostage 22, JapaneseDead 5, BanditOnly 7, RoninOnly 3. For Mongols
   that is ~100 groups: far more than the frame budget allows near Jin. For the dead it is 5.
4. **Groups live only near Jin.** Systemic groups are spawned 110..165 m out and taken away by the
   game when far (`TooFarFromHero`); they are not saved. So a zone is "a place that fills when you
   come near", and the mod keeps the zone's state (cleared, respawn time) itself.
5. **Friday-sized:** yes, a first version fits: `zones.txt` (hand-placed and auto zones), the
   state-6 redirect + proxy swap, the dead's 5 proxies opened, zone state per save, a "mark a zone
   here" key, and fixed caps. About 6 tasks of 2 to 4 h (section 5). Corpse *props* (cheap, no AI)
   wait for the beta+1.

Found on the way, fixed here (section 6): with `more_enemies.txt` on, the systemic dump's pawn-count
piece was never found, which switched off the dump, **overrun's `pools`** and **fortress_react's
pool cap** [live: `systemic dump: the pawn count NOT found (+0x9FA639 on the pinned build)`, then
`overrun: pools: the systemic manager's code NOT found: no pool is capped`, 10:20:46].

---

## 1. How the game places its world enemies

### 1.1 The pools today [live, `systemic_dump_28.log`]

16 pools, 1 pool group, 190 proxies configured. The ones that matter here:

| Pool | Spawn kind | Cap (shipped x) | Spacing | Sites | Encounters |
|---|---|---|---|---|---|
| 0 | RealityBubble | 16 (battlefield) | 30 m (battlefield) | Road, Forest, Field, Beach | JapaneseDead (2 proxies listed) |
| 1 | RealityBubble, group 0 | 8 | 150 m | Forest, Field, Beach, Pampas | Japanese, MongolOnly, MongolWithHostage, BanditOnly, RoninOnly (entries per **prefecture**, 44..48 per site) |
| 2 | OnRoad, group 0 | 8 | 150 m | Road | as pool 1, plus Prey |
| 7 | RealityBubble | 4 | 0.1 m | the 8 Tertiary sites | JapaneseTertiary |
| 8 | RealityBubble | 24 | 0.1 m | the 8 Tertiary sites (campground, cemetery, fishing station, hermit house, outpost, refugee camp, roadside inn, watchtower) | JapaneseTertiary, **MongolTertiary** |
| 13 | RealityBubble, group 0 | 8 | 0.1 m | InteractAmbush, Crier*, GuardedCache, EagleTribeGathering | Japanese, MongolOnly, BanditOnly |

Proxies by kind: JapaneseTertiary 42, **MongolOnly 53**, **MongolTertiary 28**, **MongolWithHostage
22**, Japanese 8, BanditOnly 7, JapaneseDead 5, Prey 6, RoninOnly 3, HutBuilder 3, Predator 2,
GuideAnimal 1, Hallucination 1, unknown kind 9 [live].

Pool 1's entries are gated by `LOCATION_RULE` (prefecture 0..14): in one prefecture only 3..5
MongolOnly proxies are drawable. The rule is checked when the entry is drawn (`+0x9FA020`), not when
the proxy is instanced, so a swapped proxy (section 2) is free of it [static].

"MongolTertiary" is the outposts: small Mongol camps at the tertiary sites (watchtowers, inns,
fishing stations...), cap 24, no spacing: the closest thing the game has to "enemy zones" in the
open world.

### 1.2 The spawn, step by step [static, high]

State 6 entry (`+0x9FCDE0` case 6, `+0x9FD62A`):

```
rbx = pools + [mgr+0x234] * 0x10D0          ; the pool chosen in state 2
r14 = mgr + 0x1E0                            ; THE SPOT: a 4x4, row 3 (+0x210) the place
proxy = +0x9FAC70(pool, mgr, siteKind [mgr+0x22C], ..., &spot)   ; draw + validate
  -> +0x9FA020: rules (time, task, rumour, prefecture), then the weighted pick
  -> the proxy's config by id (mgr+0x150 hash, node+0x18 = the proxy site object; 0 = refuse)
  -> the spot: path mesh present (+0x5D62B0), nearest polygon (+0x5E0C30), walk kind;
     spacing to every live slot of the pools of the same group (pool+0x2C);
     same proxy again only past the entry's +0xC distance (0 in every entry)
cfg = +0x9FA9A0(mgr, [[proxy+0x28]+0x18])   ; the proxy's config
+0x9FA9F0(pool, &spot, proxy, cfg+0x18, [mgr+0x220] site, [mgr+0x228] ids)
  -> +0x93B990(proxy, &spot)                 ; the proxy site moved to the spot
  -> +0x5A3AB0(proxy, 0) = vtable+0x1C0 (+0x5A40A0)
       if data+0xB8 in 1..3 and [proxy+0x138] != 0: return 0 (busy: no spawn)
       else +0x5A4110(proxy, [data+0xB0] prefab, [data+0xB9] flags, 0, ...)
  -> the first free live slot (slot+8 == 0) gets the instance (+0x9F2A60), the live index list
     +0x1060 grows, event 0xBC (OnSpawnedBySystemicManager)
```

Then the state step goes 6 → 2. Caveat: `+0x9FA9F0` takes slot **-1** if no slot is free
(`+0x9FAA9C..+0x9FAACF`); the game never gets there because state 3 checks live < cap first. Any
caller of ours must check a free slot itself.

### 1.3 What a group is [live, battlefield probe 20]

Objects within 12 m of a JapaneseDead live slot: `CEncounter` (0xB2), `CSpawnNpcsComponent` (0x81),
**5 `CDeadJob` (0xA1)** per encounter (one per body), `CInteract` (0xCE) and `CItemContainer`
(0x19) (their loot), `CPromptSite` (0xCD), `CObjectPlacer` (0xFA), the `CSystemicProxySite` (0xE1)
itself. No person (CStep 0xE) yet at 130 m: the people are spawned by the encounter's spawn
component when Jin is nearer [guess, consistent with the Oni group logs: "0 person(s) so far" at
139 m]. Mongol groups are the same shape with rosters (`more_enemies` sees them: "a systemic group
(roster ..., near a live systemic slot, the first Spearman): 5 of the game's members, 140 m").

### 1.4 Other spawners, and why they are not the way

- **Encounters with spawn volumes** (`CSpawnShape` 0xB0, `SPAWN_VOLUMES`, `OVERRIDE_SPAWN_SCORING`):
  camps', missions' and towns' own encounters. They belong to mission prefabs streamed with their
  place; cloning one means a prefab instance with a mission owner: no path known [static, low].
- **`CDefendEncounter`, patrol routes** (`CRoadPatrolRoute` 0xA8: 1 within 300 m in dump 28;
  `CSystemicRoute` 0xA7: none loaded): routes are data of placed prefabs; giving one to our group
  is the "behaviour gap" of DYNAMIC-EVENTS 3 (not found). A systemic MongolOnly group already
  patrols/wanders on its own (`GET_SYSENC_WANDER_DEST`, the road network); an OnRoad proxy walks
  the road.
- **The mod's spawn system** (`spawnsys::Spawn`): adds members to a *living* roster of the game's
  (the 300 m donor rule), one by one, with the save-array and person-ownership work of
  SPAWN-NEVER-APPEARS. It stays the way to grow a group (more_enemies x3, garrisons, fortify
  levels), not to start one where nothing lives.
- **Prefabs by name or hash:** `+0x5A3760` / `+0x5A4110` instance a prefab resource held by an
  object; a lookup by hash needs the resource table that holds it (BATTLEFIELD-DEAD 6). Not needed
  for groups: the proxies already hold their prefabs.

## 2. Making a zone at any point

### 2.1 The options

| Option | How | Confidence | Effort |
|---|---|---|---|
| **A. Redirect the game's spawn** | mid hook at state-6 entry (`+0x9FD649`, after `rbx` = pool): when a zone is due and the pool can make its kind, write the zone's 4x4 into `mgr+0x1E0`; the game validates and spawns there | high (path), medium (that every pool's draw accepts any point) | 3 h |
| **B. Pick the proxy (with A)** | mid hook after `+0x9FAC70` returns (`+0x9FD696`): if it returned a proxy (the spot passed), swap `rax` for a free proxy (`+0x138` == 0) of the zone's kind; `+0x9FA9A0` then finds the swapped one's config | high (path), medium (a proxy of another pool's list in this pool's slot) | 2 h |
| C. Drive the manager ourselves | at the tick, state 2: write `+0x234` pool, `+0x22C` site kind, the spot, then `+0x9FCDE0(mgr, 6)` | medium: re-entering the state machine from a hook; nothing waits for the game's cadence | 4 h |
| D. Call `+0x9FA9F0` directly | pool, our 4x4, a free proxy, its config's `+0x18`, site 0, ids -1; check a free slot first | medium-high (one function, clear args) but **no validation**: we must check the path mesh and spacing ourselves | 3 h |
| E. Clone an encounter definition | a camp's/mission's encounter moved elsewhere | low: mission-owned prefabs | - |
| F. More members only (today) | `spawnsys::Spawn` into a donor | proven, needs a living donor within 300 m | built |

**Recommended: A + B.** No game function is called by us; two writes at the moment the game reads
them, on its thread. The game's cadence is fast enough (pools cool down 4..5 s, more_enemies runs
them x16: one try every 0.3 s) and its placement usually succeeds (the dumps show steady spawns).
C or D are the fallback if A's redirects wait too long (the zone log will say how long).

### 2.2 What a zone spawn obeys

- **Distance:** the game spawns at 110..165 m and takes groups away when far [live]; the exact
  unspawn distance is what the probe measures (section 6). A zone wakes when Jin is between `near`
  (60 m) and `far` (150 m) and **out of the headset's view** (the zone's point outside the eye's
  60 degree cone, as overrun's refill rule): no pop-in.
- **Reject volumes** (class 0xBF): story places and missions. State 3 refuses the whole pool while
  Jin stands in one; zones inside one wait. Towns and camps are mostly covered (5 within 300 m in
  dump 28) [live].
- **Spacing:** pool 1/2/13 are group 0 with 150 m spacing: a zone within 150 m of another group-0
  live group fails the check. The zone code lowers the redirected pool's spacing to the zone's own
  (the battlefield pattern: write `pool+0x2C`, put back), or uses pool 8 (0.1 m) for outpost kinds.
- **Slots:** the redirected pool's live count must be under its cap (state 3 ensures it) and its
  zone groups count against it. more_enemies already makes up to 192 slots a pool.
- **Pawns:** `SUPPRESS_NEW_SYSTEMICS_NPC_THRESHOLD` (30, x8 by more_enemies) gates state 3 too.
- **Busy proxies:** at most one live group per proxy; B picks a free one.

### 2.3 Persistence and the save

Systemic groups are not saved: the manager resets its live lists at state 0 (a load), and a far
group is taken away. So:

- **Zone definitions** live in `zones.txt` (game folder; the owner's data, shipped as a default file).
- **Zone state** (cleared at, times cleared, the next respawn) lives in the mod's per-slot book,
  beside the territory book (`Documents\...\TsushimaVR Zones\<slot>.txt`, written when the game
  writes that slot, as `Territory.h` does). Nothing goes into the game's save.
- **Save-size risk:** none new. The roster save component (SPAWN-NEVER-APPEARS "heap corruption")
  grows only when the *mod* adds members to a game roster; zone groups are made whole by the game,
  so their arrays are sized by the game's own start. more_enemies' x3 then adds to them as it adds
  to every systemic group today (the nets and `SaveArrayGrowTo` cover it).
- Oni zones: OniGroups already converts a systemic roster at its start (`oni.txt`); a zone of kind
  `oni` asks OniGroups to claim the instance it spawned (OniGroups keys on the spawn's instance
  record, `+0x38`).

## 3. An overrun overworld: the design

### 3.1 Zones from data, two sources

1. **Hand-placed** (`zones.txt`, section 4): the owner's spots.
2. **Auto zones**, made at load from what the game already has [live: 682 map locations in the
   occupation walk; the road network `[+0x35059C0]`]; deterministic by place (a seed from the
   anchor's id), so the same world every load:

| Anchor (HERODESTK, count) | Zones | Kind |
|---|---|---|
| Primary road, every 400 m (road network) | 1 at 25..40 m off the road | `patrol` (MongolOnly; OnRoad proxies prefer the road) |
| Farmstead (11), Roadblock (35), Warcamp (9) occupied | 1..2 at 120..200 m around the camp | `outpost` (MongolTertiary) + `dead` |
| Town (11), MajorHub (3), Castle (3) | 2 at its edge (overrun's garrison is inside) | `patrol`, `hostage` |
| Shrine (17), FoxShrine (49), SwordKitShrine (26), Haiku (19), Onsen (20) | 1 within 40 m, chance 1/3 | `outpost` or `hostage` |
| Quaternary (152), Landmark (26) | 1, chance 1/4 | `patrol` |
| Field / Forest systemic sites (the spot network) | the game's own ambient pools, raised by more_enemies | as today |

That is roughly 300 auto zones on Tsushima (about 3.5 by 14 km in the dump's coordinates): one
every 300..400 m along the roads, more around towns and camps.

### 3.2 Who holds what

- **Occupied** places (territory book `occupied`/`lost`): their zones at full count; `fortify` level
  1..3 (fortress_react) adds +1 group per level within 500 m and makes one of them Oni at level 2+.
- **Freed** places: zones within 500 m are dormant; one `dead` zone stays (the battle happened).
  A raid on a freed place wakes its zones for the raid.
- **Patrols between zones:** first version, none of ours: MongolOnly groups already wander
  (`GET_SYSENC_WANDER_DEST`) and OnRoad proxies move along roads. A real route between two zones
  needs the behaviour call (not found); after the beta.

### 3.3 The frame-rate budget (fixed numbers, never a back-off)

- `live <n>`: zone groups alive at once, fixed (default 3). The game's own ambient groups are
  separate. Each group is 3..6 people, x3 with more_enemies: up to ~50 people from zones. The
  owner's log already shows the PC at its limit with x3 groups ("the frame rate is under the
  guard", 10:21); so 3 is the start, measured in the headset, raised only if it holds.
- Only zones between 60 and 150 m wake; nothing far is spawned; the game takes groups away when
  far. No zone wakes in view.
- The headset rate is never touched; no dynamic caps (rules).

### 3.4 What the player sees

Riding a road: a patrol every few hundred metres; an outpost at every shrine of the occupied
south; burned farms with the dead around them; hostage scenes near towns. Freeing a region empties
its roads (dormant zones), leaving the dead.

## 4. The owner's placement tool

**`zones.txt`** (game folder, one zone a line, `#` comments, metres, case-blind):

```
# name        x        y       z     radius  kind     count  respawn
zone komoda_1 -762.9  -6035.4  30.4  40      patrol   1      20
zone shrine_a -1732.0 -2902.3  19.3  25      outpost  1      30
zone beach_1  -1688.5 -2838.7  39.9  30      dead     1      0
auto on                     # the auto zones of 3.1
live 3                      # zone groups alive at once
near 60  far 150            # the wake ring (m)
```

Kinds: `patrol` (MongolOnly), `hostage` (MongolWithHostage), `outpost` (MongolTertiary), `oni`
(MongolOnly made Oni by OniGroups), `dead` (JapaneseDead), `bandit`, `ronin`. `count` is how many
groups the zone holds (each its own proxy); `respawn` minutes of play after it is cleared (0: next
load).

**Marking a zone in the headset:** "mark a zone here" writes a line with Jin's place, a default
radius 30, kind `patrol`, and a name `mark_<n>`, and logs it (`zones: marked mark_3 at (...),
patrol, 30 m`). Triggers: **Ctrl+F7** on the desktop (free: F8..F11 are taken), and a "Mark a zone
here" item on the VR menu's dev page once the in-game menu's current work (jutsu loadout) is merged
(InGameMenu files are being changed by another agent today). A second press within 3 s cycles the
kind of the last mark (patrol → outpost → hostage → oni → dead). The file is re-read when it
changes, as every switch file is: edit it on the desktop, the zones move without a restart.

## 5. Feasibility, and the Friday version

### 5.1 Table

| Option | How | Confidence | Effort |
|---|---|---|---|
| Zone groups at any point | A + B: redirect state 6's spot, swap in a free proxy of the kind | high (static path), untested | 5 h |
| Zone state per save | a book like `Territory.h` (`zones 1`, id, cleared at, times) | high | 2 h |
| Auto zones from anchors and roads | occupation walk (682 locations) + road network points; pure, seeded | high | 3 h |
| Tie to territory and fortify | read the book's place state and fort level | high | 1 h |
| `zones.txt` + Ctrl+F7 marking | pure parser + selftest; key in the game thread | high | 2 h |
| VR menu "mark a zone" | in-game menu item | high, after the menu work merges | 1 h |
| More dead now (2 → 5 groups, ~25 bodies) | B for pool 0: swap in any free JapaneseDead proxy (5 exist, the pool lists 2) | high | 1 h (with B) |
| Dead where we want (farms, roadsides) | `dead` zones through A + B | high, untested | (with A) |
| Patrols between zones | assign a route to a group | low (call not found) | after the beta |
| Corpse props (cheap, no AI, any number) | instance `corpse_*` prefabs (`CSo` class 0xB, e.g. `corpse_ped_female_a_face_down_a` seen live at 6 spots) through `+0x5A4110` or a `CProxySite` (0xDD) holding one | low-medium | after the beta |
| Mongol / bandit corpses | no MongolDead/BanditDead proxies exist [live]: props only | - | after the beta |

### 5.2 Friday's first version: `zones.txt` (ship on)

1. **The pure part** `src/game/SpawnZones.h` + `spawn_zones_selftest` (3 h): the file, the kinds →
   SYSENCK masks and pools, the auto-zone generator (anchors in, zones out, seeded), the wake rule
   (ring, view cone, live cap, respawn), the book format.
2. **The redirect and the swap** `SpawnZonesGame.cpp` (5 h): byte checks at `+0x9FD62A..+0x9FD6D8`
   and `+0x5A40A0`; the mid hooks at `+0x9FD649` (spot) and `+0x9FD696` (proxy); a free-proxy index
   by kind (refreshed every 2 s from the proxy hash, `+0x138`); the zone's ground height from the
   mod's ground ray; the pool's spacing lowered while a zone is due. Logs:
   `zones: komoda_1 (patrol) woke: Jin 124 m, out of view; waiting for pool 1`,
   `zones: komoda_1 spawned: pool 1, proxy 0x6DFC05D6A8F43988 (MongolOnly), instance ..., 2.1 s
   after it woke`, `zones: komoda_1 cleared (5 down), respawn in 20 min`, and every 10 s
   `zones: 312 zones (288 auto), 2 live of 3, 1 waiting; cleared 4; refusals: in view 3, reject
   volume 1, spot refused by the game 2`.
3. **The dead, opened** (1 h): pool 0's draws swapped to any free JapaneseDead proxy, so up to 5 dead
   groups at once (battlefield.txt keeps its cap and spacing; a word `dead_proxies` there).
4. **The book and territory** (2 h): cleared state per save slot; freed places' zones dormant;
   fortify level adds groups.
5. **Marking** (1 h): Ctrl+F7 appends to `zones.txt`; the menu item after the merge.
6. **Registration** (1 h): `zones.txt` in ShippedDefaults, the launcher's list, the uninstaller,
   MOD-SETTINGS.md.

Test: a throwaway slot (save folder backed up), `zones.txt` with `live 3`, ride one road past three
shrines; look for the `woke` / `spawned` lines and the groups in the headset; mark two zones with
Ctrl+F7 and come back to them.

### 5.3 What waits

Patrol routes between zones; corpse props and the beach look; Mongol corpses; burned-farm set
dressing (only the game's own ambients bring props: FORTRESS-REACT 3.3); a zone editor on the
war-table map; zones that grow over time.

## 6. The probe and the fix (built on this branch)

### 6.1 The fix: the pawn count piece

`SystemicDump.h` looked for the pawn count in the systemic suppress check at `+0x9FA639`. more_
enemies hooks `+0x9FA63F` (its threshold hook, "enemies: ... threshold hooks ready" at 10:20:45.048)
before the dump looks (10:20:46.460), so the bytes no longer match and the whole piece set fails:
`systemic dump: OFF`, and every reader of the manager through `systemicdump::ManagerNow()` gets 0:
**overrun `pools` (no friendly pool capped), fortress_react's tertiary cap**. The piece now reads the
same global from the only place that adds to it, `+0x6984C1` (`inc [+0x33C9648]` in "add to the
world"); DebugTools' hook at `+0x6984B0` moves only its first 9..17 bytes, not this one. Selftest:
the piece is not at `+0x9FA639` and still names `+0x33C9648`.

### 6.2 The probe: `systemic_dump.txt` `zones`

Read only. With the word, every second: each pool's live slots and their distance from Jin; every
10 s one line in `tsushimavr.log`:

```
systemic zones: proxies by kind: JapaneseDead 3 free of 5 (2 live, 5 one at a time); MongolOnly
51 free of 53 (2 live, 53 one at a time); ...; groups gone in the last 10 s (1): pool 1 at 187 m
after 96 s
```

and in each dump (`systemic_dump_N.log`) a `zones: proxies by kind: ...` line. It settles:

- **the one-at-a-time rule** for each kind ("N one at a time" = N proxies whose data `+0xB8` is
  1..3): if MongolOnly says 53 of 53, the swap's ceiling is the proxy count;
- **the unspawn distance**: "gone at D m" for groups that were not killed (ride away from one);
- **how many proxies are free** at a time, per kind (the swap's pool).

Its code is checked first (`+0x5A40A0`, `+0x5A3320`, 37 and 29 bytes): `systemic zones: the proxy
site's instantiate (+0x5A40A0) found, its one-at-a-time test (+0x5A3320) found: the proxies' live
instances are read`.

**Steps (VR or flat):** `systemic_dump.txt` in the game folder with one line `zones no_tasks`. Start
the game, load the overrun save, ride a road for five minutes; then ride hard away from a group
you saw spawn (the light log's `systemic: SPAWN` line gives its distance) until it goes. Send
`tsushimavr.log` and the newest `systemic_dump_N.log`.

## 7. Built: the Friday version (`feat/spawn-zones`, 2026-12-14, untested in the headset)

- **Pure part** `src/game/SpawnZones.h` + `spawn_zones_selftest`: `zones.txt` (section 4's format,
  plus `spacing <m>` and `dead_proxies on|off`; the ring is held inside 60..150 m, `live` 1..6),
  the kinds and the pools that take them (a pool whose encounter mask has the kind; any pool of
  people after 20 s of waiting), the auto zones (3.1's table, seeded by place, 120 m apart, at most
  400), the territory's say, the wake rule and each zone's states (idle, waiting, live, resting,
  paused, dormant), the zone book's text, the marks and the 10 s summary.
- **Game side** `src/game/SpawnZonesGame.cpp`: byte checks of `+0x9FD649` (the spot),
  `+0x9FD691` (the draw's call and what follows), `+0x5A40A0` and `+0x5A3320`; mid hooks at
  `+0x9FD649` (the zone's 4x4 into `manager+0x1E0`; the pool's spacing `pool+0x2C` and its
  group's (`[manager+0x1B0] + group*0x28 + 0x20`) lowered to `spacing`) and `+0x9FD696` (the
  spacing put back; a refusal read from the draw's status word `[rsp+0x74]`; else the proxy swapped
  for a free one of the zone's kind: `+0x138` empty, one at a time, its data's hash its id so
  `+0x9FA9A0` finds its config). Installed only when `zones.txt` is there at the game's start.
  Static note: `+0x9FAC70` reads the spot's row 3 as its input and writes the path-snapped point
  back; its refusals are 1 no entry, 2 not configured, 4 no polygon, 5 no path mesh, 6 pool
  spacing, 7 group spacing (the group table, not `pool+0x2C`), 8 the same proxy.
- **Dead proxies:** with no zone in flight, a draw of the dead-only pool whose proxy already has
  its group out is swapped for a free JapaneseDead proxy (all 5, not the 2 it lists).
- **Book and territory:** `<save folder>\TsushimaVR Zones\<slot>.txt` (and `current.txt`),
  written when the game writes the slot, read at a load (the territory book's rules). Zones within
  500 m of a freed place are dormant (a raid wakes them); each freed place keeps a `dead` zone 80 m
  out; a Mongol-held place with fortify level L (fortress_react, read from the book) gets L
  patrols 150..250 m out, the first Oni from level 2 (`onigroups::ZoneWants`: the first roster of
  that spawn is adopted as an Oni group). Its garrison growth stays fortress_react's.
- **Marking:** Ctrl+F7, or the war table's map page row "Mark" (a zone here): a line
  `zone mark_<n> x y z 30 patrol 1 20 <head yaw>` appended to `zones.txt`; a second press
  within 3 s cycles the kind. A new zone wakes once you are 60..150 m from it, looking away.
- **Budget:** `live 3`, fixed; one zone waits at a time; nothing wakes in view or outside the ring.
- **Registration:** ShippedDefaults (`kShippedText`), the launcher's list, the uninstaller,
  MOD-SETTINGS.md.

Known limits: the auto zones' heights are their anchors' (a hillside zone may be refused with
"no path polygon" and paused); a cleared group is "met" when you came within `near` of the
zone's point while it lived (not a count of the dead); patrol routes wait.

## Sources

- Static: the exe copy (pefile, capstone): `+0x9FD62A..+0x9FD6E2` (state 6), `+0x9FA9F0`,
  `+0x9FAC70` (`+0x9FAD01..+0x9FB016`), `+0x9FA9A0`, `+0x5A3AB0`, `+0x5A40A0`, `+0x5A3320`,
  `+0x9FCDE0`, `+0x9FE990`, `+0x9F9F60..+0x9FA00D` (the tick); class names from the class table
  `+0x17BD4A0`; every reader of `+0x33C9648` (`+0x6984C1`, `+0x69893F`, `+0x9FA63F`, `+0x9FF3D1`).
- Live (game folder, read only): `systemic_dump_28.log`; `battlefield_probe_1..34.log` (dead pool
  live counts; the dead encounter's objects in probe 20; the corpse prop in one pass);
  `occupation_dump_172.csv` (682 locations by kind); `tsushimavr.log` 2026-12-14 10:20..10:23.
- Repo: docs listed at the top; `src/game/SystemicDump*.{h,cpp}`, `MoreEnemies.cpp`,
  `OniGroupsGame.cpp`, `BattlefieldDead*.{h,cpp}`, `Overrun.h`, `SpawnSystem.h`, `AllFoes.h`.
