# Battlefield dead: Tsushima after the battle is lost

> **Status (2026-12-10):** 🧪 experimental (README): more of the dead along the roads (`battlefield.txt`). Not confirmed in the headset.

The owner (2026-12-09): "Research how we can litter the overworld map with the corpses of
soldiers and samurai and people, spread around so it looks like the battle's already lost."
Later the same day, on the prologue beach (flat run, bout 247): the beach covered in corpses is
the look he wants, pulled into the open world.

The world this is for: Jin died on the bridge, Tsushima is overrun, every place is held by the
enemy (docs/STORY-STAMP.md, `overrun.txt`). This page is research and a plan. The only code is a
read-only probe (`battlefield.txt` `probe`, below).

Tags: **[static]** read from the exe or the game's data files, not seen in the game;
**[live]** read from the game's own logs (`systemic_dump_*.log`, 28 dumps of 2026-12-08/09);
**[guess]** reasoned, not checked.

Clean room: only the game's own exe and data were read (names and hashes, as the rest of the mod
does). No asset of the game's is in the repo.

---

## 1. What the game already has

### 1.1 Corpse props: 117 of them, most always loaded [static]

The game has a whole family of corpse props. Each is a prefab named `corpse_<who>_<pose>`, with a
mesh of the same name plus `_geom` (a baked pose: lying, sitting, impaled, bound) or `_anim` (a
hanging body that sways). From the mesh pack (`gapack_meshes.psarc`, file names) and the
texture/mesh manager (`game.sprig.texmeshman`):

| Who | Prefabs | Poses |
|---|---|---|
| Villagers (`ped_male_a/b`, `ped_female_a/b`) | 63 | face down/up, sitting (knees, prone, slouched, bound), hanging (neck, hands, feet), standing bound; **burned** variants (24 of the 63), **poisoned** (8), **decapitated** (2) |
| Samurai (`samurai_a`, `samurai_b`) | 22 | face down/up, sitting, hanging, **impaled** (`impaled_b`, `impaled_c`), bound |
| Mongols (`mongol_melee`, `mongol_range`) | 14 | face down/up, sitting |
| Bandits (`bandit_a`, `bandit_b`) | 15 | face down/up, sitting, hanging, impaled |
| Ronin | 3 | sitting, hanging, standing bound |

Other battlefield dressing: `dead_samurai_pike_05` (a head or body on a pike), `dead_samurai_sitting`,
`corpse_crucifixion_a_ll`, `custom_corpse_skeleton_whole_a_ap`, `pyre_funeral_a_jv`,
`bonfire_dead_c_ja`, `grave_mound_*`, `banner_sashimono_legend_a_raided`, the raided/burned
set dressing (`building_farm_burned_*`, `debris_burned_*`, `grass_burned_*`,
`*_raided_*`), crows (`crow`, a bird with its own body and feather materials) and blood-pool
decals (`decal_blood_pool_large/small/smear`, `decal_pj_bloodpoollarge_001`,
`decal_ap_dried_blood_pool_*`).

**Where they are loaded.** The game names everything by its string hash (`h = h*101 + c`, lower
case; `EffectCatalogue.h` `NameHash`). Searching the packages for the hashes of these names
(2026-12-09, `C:\Apps\_tools` extractions):

- `core_common.sprig` (always loaded, the whole game) names **84 of the 117** corpse kinds (70 by
  the prefab's own name, so the prefab itself is in it), plus `dead_samurai_pike_05`,
  `dead_samurai_sitting`, `crow`, `pyre_funeral_a_jv`, `bonfire_dead_c_ja`, `grave_mound_a_ap`,
  `banner_sashimono_legend_a_raided`. Every faction is there: samurai, villagers (plain, burned,
  impaled), Mongols, bandits, ronin.
- `core_tsu.sprig` (Tsushima) adds more villager poses and the blood pool
  `decal_pj_bloodpoollarge_001`: **92 of 117** with both.
- The rest are only in their places' packages: castles (`castle_izu_kaneda*`,
  `castle_toy_shimura*`), farmsteads (`farmstead_izu_tsutsu`, `farmstead_kam_kawachi`, ...), Iki's
  tiles (`iki_0_*`, the burned village has 296 hits).

So **a corpse prop never has to be streamed in**: what is needed is a way to place one.

### 1.2 How the game places its dead today

1. **Set dressing in level packages** [static]: castles, farmsteads and Iki's tiles carry corpse
   prefab references by hash (above). These are fixed, authored scenes (massacres, burned
   farmsteads). The mod cannot add entries to a level package (no game files written, no game
   assets shipped), so this is a source of names, not a way.
2. **The systemic pool `JapaneseDead`** [live, 28 of 28 dumps]: pool 0 of the systemic manager,
   `RealityBubble`, sites `Road|Forest|Field|Beach`, encounters `JapaneseDead` only, **cap 8,
   spacing 150 m, radius 150 m**, cooldown 4 to 5 s. Its entries are two proxies
   (`0xA2438357551AF3AA`, `0xA2438357551BBE7E`, weight 2 on each site kind); three more
   `JapaneseDead` proxies are configured (`0xAA98B4587E84B728`, `...E834AF5`, `...E830528`) but in
   no pool. **Live: 0, 1 or 2 at a time, never more, and always 123 to 145 m from Jin** (41 live
   slots read). The spacing (150 m between two of the pool's encounters) equals the radius, so
   two is about the most that fits, whatever the cap. That is why the game's roadside dead are
   rare and far: the system exists, its numbers hide it.
   `MongolDead`, `BanditDead` and `RoninDead` are encounter kinds of the game's enum
   (`SystemicDump.h`) with **no proxy configured**: no content behind them.
3. **Rosters and the story**: the prologue beach (Komoda) is a mission scene. Its corpses are
   either set-dressing props of the mission's package or people spawned dead. The exe has the
   script words for the second: `SNAP_TO_DEAD`, `SNAP_TO_DEAD_IMMEDIATELY`, `ENSURE_DEAD`,
   `DEAD_JOB`, `FallDownDead`, `DeadInWater` [static]. Which it is is what the probe answers
   (section 4).
4. **Bodies of the fallen**: a killed person stays as a body until the game unspawns him
   (`DEFER_UNSPAWN_DEAD_TIMEOUT`, `FORCE_UNSPAWN_DEAD_TIMEOUT`, `PRUNE_DEAD_ROSTERS` [static];
   dismembered pieces go after 10 to 20 s, docs/DISMEMBER.md).
5. **The AI notices bodies**: `CCorpseMarker`, `SCorpseMarkerData`, `CORPSEK`, `AllyCorpse`,
   `InvestigateCorpse` / `CInvestigateCorpseJob` [static]. Mongols investigate a dead ally. A
   Mongol corpse prop near a camp may pull guards off their posts (to test; a Japanese corpse
   is not their ally) [guess].
6. **Effects**: particle systems ("psys", resource kind 0x3C8) are started from an object's prefab
   table by `TRIGGER_PSYS` (`+0xCEFC60` -> `+0x58DA70`, docs/CHI-HOMURA.md, `PsysLookupGame`).
   Decals have their own words: `FX_TERRAIN_DECAL`, `FX_DEFERRED_DECAL_META`,
   `ADD_FOOTSTEP_DAMAGE_DECAL` [static]. Crows are a prop/bird (`crow`, classes `CBird` 0x12 and
   `CBoid` 0x1A exist), not a psys [guess].

### 1.3 What is in the way already

- **`overrun.txt` `pools` caps `JapaneseDead` to 0** (`Overrun.h` `FriendlyMask` has bit 2): the
  overrun world currently has *fewer* dead than the game. Done (step A): the dead kinds are out
  of that mask for good.
- `more_enemies.txt` multiplies every pool's cap at its constructor (x12, at most 32, when this was
  written; x24, at most 192 since the war scale of 2026-12-09), the dead pool's too, but its spacing still keeps it at two.

---

## 2. Ways to spread them, ranked

| # | Way | What it takes | Visible | Risk | Cost |
|---|---|---|---|---|---|
| **A** | **Open up the `JapaneseDead` pool** | Write pool 0's spacing (`pool+0x2C`, float, read at each place pick; no slots made from it) down to 20..40 m; keep its cap from the constructor (more_enemies already raises it; a battlefield word `dead_cap` would raise only this pool's in the same hook); stop overrun capping it | Medium: more roadside dead, but still 120..150 m out | **Low**: one float of the game's own system, written back when off; the game places, streams and unspawns them | Each is one systemic encounter: counts against the pawn thresholds only if it is made of people [guess] |
| **B** | **Place corpse props ourselves** | The game's own "make an entity from a prefab" (`+0x5A3760(prefab, 0x102, 0)`) and "place it" (`+0x93BA70(entity, place, rotation)`), the path a bomb uses for its smoke (RE-NOTES "Where the effect appears") [static]; the prefab is a resident corpse prefab (1.1) found by hash; ground height from the game's own ray (the sword's three-ray landing) | **High**: exactly where we want, the beach look, any faction mix | Medium-high: making entities off the game's paths; who frees them; the prefab lookup by hash outside an object's table is not found yet | A static mesh each; a few hundred around Jin is cheap to draw [guess]; must be removed when far |
| **C** | **Spawn people and kill them on arrival** | The mod's spawn system (`SpawnSystem.h`, host rosters) and a kill (the damage function, or `ENSURE_DEAD`/`SNAP_TO_DEAD_IMMEDIATELY`) | High, and real bodies (loot, ragdoll) | Medium: proven spawn path, but each is a full person while alive; the AI reacts (corpse investigation) | **High**: pawns count against the 30/40 thresholds and crowd out real enemies; bodies unspawn on a timer |
| **D** | **Decals and effects** | Blood pools under the bodies, crows on them: psys/decals from a prefab table (the Chi-Homura path) | Low on its own; sells A..C | Low (proven psys path) if a table holds them; decal placement not found | Small |

**How to keep them out of the player's way:** corpse props from B are dressing (no collision
needed; if they have it, place them off roads and paths: the road network
[`+0x35059C0`, SystemicDump] gives the roads to avoid). Never inside a reject volume (class
0xBF, they already keep the systemic encounters out of camps and towns). No loot prompts on
props (an `_geom` prop is not a person; people from C would carry `CInteract` loot). A minimum
distance from Jin when placed (out of view, 25 m+), and never in the head's view as they appear.
Removal: past a far radius (200 m), and at a load.

---

## 3. The recommended first prototype

**A first (lowest risk), then B for the beach look.**

### Step 1 (A): the game's own dead, opened up (BUILT, `battlefield.txt`, shipped on)

- `dead_spacing <m>` (default 30; 10..150): each pool whose encounters are all dead gets this
  spacing (pool+0x2C, cm) instead of 150 m. Written on the game's thread every 2 s (a new world's
  pools too), put back when the file or the word goes (`nodead`, `off`).
- `dead_cap <n>` (default 16; 1..32): the dead pool's cap (pool+0x28), never past the slots its
  constructor made (pool+0x105C). The constructor runs before the pool's kinds are written
  (`+0x9F2107 mov [rdi+0x34], r15` with r15 = 0 zeroes the site and encounter masks: the doc's
  first guess was wrong) [static], so the constructor hook (`+0x9F2086`, MoreEnemies.cpp) knows
  the JapaneseDead pool by its name (rdx there, kept at pool+0x8: `0x357716F7A827ED1D` in all 28
  dumps) and gives it `dead_cap` slots, with more_enemies.txt on or off (its groups multiplier is for the
  fighting pools). The game's own count is 2 (the log's "8 groups may live at once, not 2 (kind
  0)" under more_enemies "16 8 4"): the dumps' "cap 8" was more_enemies'.
- **overrun's `peds` emptied every dead encounter from 2026-12-09 15:00 to 2026-12-28**: their bodies are
  villagers' kinds, refused at their rosters' start ([LIBERATION.md](LIBERATION.md) "Its people"). Whatever was judged of the
  roadside dead between those days was judged without them.
- overrun: `pools` never caps a dead encounter (`Overrun.h` `kDeadKinds`: JapaneseDead,
  MongolDead, BanditDead, RoninDead are neither friendly nor other; a pool of them is "the dead:
  left").
- Log, every 10 s in play: `battlefield: dead pool 0: live 3 of 16, spacing 30 m: 128 m, 135 m,
  141 m`. Expected: 8..16 roadside dead within 150 m instead of 2 [to test].

### Step 2 (B): the beach, everywhere

- `density <n>` corpse props per 100 m x 100 m around Jin (default 6; 0..40), `radius <m>` the
  ring they are kept in (120), `kinds samurai villager mongol burned impaled hanging` (default
  samurai villager mongol), `near <m>` none nearer Jin when placed (25).
- Deterministic by place: a grid of 50 m cells, each cell's bodies seeded by its coordinates, so
  walking away and back shows the same dead (no save needed).
- Kinds from the 84 always-loaded prefabs (1.1), lying poses first; impaled and hanging only
  near camps and roads (the occupation's message), burned in villages.
- Made on the game's thread, a few a frame, out of view; removed beyond `radius + 50`.
- First the probe must show how the beach's corpses are made (section 4): if they are props,
  their prefab data and class are the model to copy (B); if they are dead people, `SNAP_TO_DEAD`
  is the way (C).

---

## 4. The probe (built): `battlefield.txt` `probe`

Read only, on a thread of its own, **in VR and in the flat run** (`flat_mode.txt`; the mod is off
there except the read-only probes, as `story.txt`'s). No game code is called but the object's
place (`+0x93C070`, a leaf that only reads; the story probe already calls it off the game's
thread). Each pass appends to `battlefield_probe_N.log` (game folder):

- the dead pools: cap, live, spacing, radius, sites, each live slot's place and its instance;
- every object of the game's registry within `radius` of Jin (and within 12 m of a dead pool's
  live slot): its class id and name, its prefab data's name hash (`[[object+0x28]+0x18]`
  [guess, the resource's name hash as a psys's is]), its place, a person's life state (3 dead),
  and `IS corpse_...` / `holds corpse_...` when the prefab's hash or a row of its resource table
  is in the catalogue (`BattlefieldDead.h`: the 117 corpses x prefab/geom/anim, and the
  dressing);
- the same objects grouped by prefab with a count ("12 x class 0x.. CSo, prefab H: corpse_...").

Passes: once the world stands (5 s after Jin is there), every `every` seconds, and **Ctrl+F9**.

Words: `probe`, `off`, `radius <m>` (40; 5..300), `every <s>` (15; 0 = only the first and
Ctrl+F9; 2..600), `lines <n>` (150; 10..2000); step A's `nodead`, `dead_spacing <m>`,
`dead_cap <n>` (section 3). The mod ships `dead_spacing 30` / `dead_cap 16` (no probe).

### What the owner runs

**The beach (reference set), flat:**

1. In the game folder, `battlefield.txt` with one line: `probe radius 60 every 0`.
2. Start the flat run (flat_mode.txt, as bout 247), replay the prologue to the beach after the
   sword fight.
3. Stand among the corpses; press **Ctrl+F9**. Walk 30 m along the beach; Ctrl+F9 again. Two or
   three spots are enough.
4. Send `battlefield_probe_N.log` (the newest) and `tsushimavr.log`.

**The overworld's own dead, VR or flat:** `probe` alone (every 15 s), ride a road for five
minutes. The dead pool's lines say how many live and where; walking to one slot (the bearing
and distance in the log) and pressing Ctrl+F9 there lists what a `JapaneseDead` encounter is
made of.

What the answers decide:

- Beach corpses grouped as `IS corpse_samurai_...` props: **B** is the way, and their class and
  prefab data are what B makes.
- Beach corpses as `DEAD person` lines (class 0xE CStep, life 3): the beach uses dead people;
  **C** with `SNAP_TO_DEAD` becomes the way for the beach look, B stays for the cheap far dead.
- Neither (no catalogue hit, no dead person): the corpses are static geometry of the mission's
  package, out of the registry; then B is the only way, using the prefab names of 1.1.

---

## 5. Costs and open questions

- **Performance** [guess]: corpse props are static skinned or rigid meshes; the beach shows the
  game draws dozens at once. VR draws twice; keep B to about 40 near Jin to start, and measure
  with the frame-rate guard (`fps` in more_enemies). People (C) cost far more (AI, animation,
  pawn thresholds 30/40).
- **Memory**: none extra for the 84 resident prefabs; others would need their packages streamed
  (not planned).
- **Despawn**: pool encounters follow the game's rules (out of the bubble); B's props are the
  mod's to remove; C's bodies follow the dead-unspawn timers.
- **Saves**: none of this is saved. B is deterministic by place, so it looks persistent.
- **Open**: the prefab lookup by hash outside an object's own table (for B without a live
  example); whether `+0x5A3760` entities need a world/streaming owner to be freed; whether a
  Mongol corpse prop triggers `InvestigateCorpse`.

---

## 6. Step B's groundwork (research notes, nothing built) [static, 2026-12-09]

**What `+0x5A3760(prefab, 0x102, 0)` is.** It does not take a name hash: `rcx` is an object with
a vtable, and the first thing it does is `call [vtable+0x1C0](prefab, r8)` (instance it). The
result goes through `+0x9D4D00` (the instance's first entity: `[[x+0x50]]`, its class's range from
`[[e+0x38]+0x18]+0x10`), and the entity's class (`vtable+0x20`) is checked against the range row
of the wanted kind (`0x102`, rows of 0xA0 bytes at `.data +0x17CC3C0` [the rip target]). A wrong
class: `+0x9D5FD0(instance)` and 0. So the bomb hands it a *proxy site* object it already holds
(`+0x6C0` etc., set by its script), not a resource name. For B, the "prefab" must be such an
object: the corpse prop's prefab resource itself (if its vtable `+0x1C0` instances) or a proxy
site that names it.

**Looking a resource up by hash.** `+0x9D4D70(table, hash)` is a binary search over a sorted
table (`[table+0x30]` rows of 16 bytes `{hash, holder}`, `[table+0x38]` count; the resource is
`[holder]`); `+0x58DA70` wraps it for psys (kind `+0x10` == 0x3C8). Any resource table works the
same way; what is missing is a table that holds the corpse prefabs. Candidates, in order:
1. The table of the package that names them (`core_common.sprig`, always loaded: 70 corpse
   prefabs by their own name). Its loaded form would be one big sorted table; the global psys scan
   (`PsysIndex.h`) already walks memory for "a word equal to a wanted hash, the next a holder
   whose first word is a resource": the same scan with the 70 prefab hashes and no kind filter
   finds the rows, then the table around them (rows are 16 bytes, sorted: walk back to the start).
2. A live corpse prop (the probe's `IS corpse_...` lines at the beach or near a JapaneseDead
   slot): its `[object+0x28]` is its prefab data; its vtable `+0x1C0` is the instance call to try.
3. The JapaneseDead proxies (`0xA2438357551AF3AA`, `...1BBE7E`): what a pool spawns is a proxy
   site, the exact kind of object `+0x5A3760` takes. The probe's dead-slot lines give the
   instance; its data's hash says whether a corpse proxy can be re-instanced by us (the lowest-
   risk B: the game's own corpse proxy, placed where we want).

**Who frees objects.** `+0x9D5FD0` is the release `+0x5A3760` uses on a wrong class (it bumps a
count at `[rcx]` first, then takes the world's lock `+0x9D4530`, an allocator `+0x4BE630` /
`+0x4BEBD0`, and per-thread state at `gs:[0x58]` (+0x160): a queued release, not an immediate
free [guess]). The bomb's smoke is never released by the bomb: the effect entity ends itself.
A corpse prop has no end of its own, so B must keep what it made and call the release (or the
game's unspawn) when far; doing that off the game's thread or after a load is the risk to test
first (bout 241: the AI keeps weak pointers; props are not AI targets, but `CCorpseMarker` may
be). Next step for B: a read-only probe line for a live corpse prop's vtable `+0x1C0` target and
its proxy site, then one prop made at Ctrl+F9 and released at Ctrl+F9 again, in a test build.
