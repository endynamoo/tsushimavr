# The Legends bridge: single player using Legends data without switching modes (research, 2026-12-15)

The owner (2026-12-15): "We need to bridge their Legends code so single player knows where it's at
for the certain things we want to use. Can we do that?" Later the same day: "Online code we bypass,
we don't need it." and "I want to pull the Legends inventory in and use it in lieu of ours for the
same purpose."

Research first, on branch `research/legends-bridge`. Sources: a read-only copy of the exe
(v1053.9.1110.1020, pefile and capstone, the scratch disassembly), the unpacked package copies in
`C:\Apps\_tools` (read only; only counts and name hashes are used here), the game folder's
`tsushimavr*.log` of 2026-12-14/15 (read only), and the earlier research: `LEGENDS-ENEMIES.md`
(Phase 4), `LEGENDS-GEAR.md`, `LEGENDS-LOOKS.md`, `LEGENDS-WORLD.md`, `MAIN-MENU.md` (the warps),
`VR-INVENTORY-RESEARCH.md`, `EQUIPMENT-LOOT.md`, and the captures `LEGENDS-ENEMIES-RESEARCH-2026-12-07.md`
and `LEGENDS-ENEMIES-PHASE2-2026-12-08.md`. Clean room: no other mod's code or data; public facts
about Legends are cited in `LEGENDS-GEAR.md` section 1.

Tags: **[static]** read in code, **[data]** counted in the packages, **[live]** in the logs, **[guess]**.

## Short answer

**Yes, for most of it, and without the mode byte.** The game has a general runtime pack request
(the code behind the script function `ENSURE_DEFAULT_CHARACTERS`) that loads any listed package by
its name hash while the island is up, and the Legends mission packages are in the pack table.
Much of what we want is not even in those packages: the Legends item definitions and the augment
manager live in `core_common` and are **already populated in story** [live]. What is truly
Legends-only is (1) what the `m_lm_*` packages hold (rosters, spawners, mission scripts, set
dressing) and (2) code that tests the mode (354 calls to IsLegends, 41 to the third-mode test, 19
direct reads). The bridge is therefore two tools: **load the data** (a pack request of our own) and
**answer "Legends" at chosen call sites only** (a hook at the call's return address), never the
mode byte itself. Online code stays out: its call sites are left as story.

| # | What | Where it lives | Feasible? | How | Risk |
|---|---|---|---|---|---|
| 1 | Load one Legends package at runtime in story | the pack table lists all 34 `m_lm_*` [data]; the request API is in the exe [static] | **Yes, likely** | our own request: NewPackReq, AddPackToReq(hash of `m_lm_x.sprig`, category), RegisterReq; drop it to unload | Medium: whether a mission pack spawns its content on load (scripts!) is unknown; memory per pack 0.5 to 4 MB on disk [data] |
| 2a | Oni charge / teleport dash / back dash on our Oni | AI action bits named in the exe; the moves' data not located | **Unknown** | probe: load `m_lm_soul_link` (the Oni roadblocks) and see if our Oni's move sets change; else per-call-site answer where the AI tests IsLegends | Medium |
| 2b | Oni ammo templates (mortar, molotov) | 60 factory slots, filled by a script native (`+0x659130`, 60 calls in `core_common` [data]) | **Likely already there or one package away** | the probe reads slots 15, 16 and 46 live; if empty, load the package that registers them | Low |
| 2c | Legends kinds with "no person" | rosters in `m_lm_*`; character packs by category 8 | **Maybe** | load `m_lm_soul_link` with category 29 (missions) and retry `genuine` | Medium |
| 2d | Legends gear, looks, aura | gear: `core_common` (live, populated); looks: shared meshes (done); aura: no particle system of that name; effects can be gated by the psys condition `IsLegends` [static] | **Gear yes; aura maybe** | gear: section 4; aura: answer IsLegends at the effect condition's call site | Low / medium |
| 3 | Mode checks | 354 + 41 + 19 call sites, all listed (appendix) | **Yes, per call site** | hook at the return address for the gameplay/data sites; online sites stay story | Medium: one site at a time |
| 4 | The Legends inventory instead of ours | the inventory object `+0x1CF52B0` (augment list `+0x2D50`, gear bank `+0x3160`), the augment manager (core_common) | **Yes in stages** | read first (done: `gear probe`), then equip one augment in a throwaway save; our own file for persistence | Medium: the story save holds the augment list |

**Recommended first step (built, find-only):** oni.txt's development word `bridge_probe`. It logs
where the request API, the pack table, the mode field and the factory slots are, which Legends
packages are listed and which are asked for now, and whether the Oni ammo templates are filled. It
writes nothing. The second step (built, untested: `bridge_load m_lm_soul_link`): load the package
through our own request in a throwaway save, flat, and log what resolves (section 6).

## 1. How the game loads packages [static]

### 1.1 The pieces

- **The pack table** (`packs`, `+0x149BB60`): `[packs + 8]` is a table whose `+0x10` is the count
  and `+0x18` the sorted pack name hashes (signed 64-bit order). `FindPack +0x4ECBE0(packs, hash)`
  is a binary search and returns the pack's index, `0xFFFF` if not listed. The hash is the game's
  name hash (`h = h*101 + c`) of `"<name>.sprig"` for the sprig packages (`m_lm_soul_link.sprig`,
  `legends_mode_sound.sprig`) and of the plain name for the others (`hero`, `heroine`). The
  table is `game.sprig.packman`: `m_lm_soul_link.sprig`, `core_common.sprig`, `hero` and
  `m_lm_training.sprig` were each found there [data].
- **The pack requests** (`requests`, `+0x180BE70`): every package anyone wants is an entry in a
  **request**. A request (pool `CPackReq`, 0x60 bytes, 32 of them, `+0x34E8630`) is made by
  `NewPackReq +0x91DF40(requests, priority, float)` (refcount at `+0x08`), registered (sorted by
  priority) by `RegisterReq +0x91C5D0(requests, req)`, and holds entries at `+0x38` (count
  `+0x40`), 0x10 bytes each: the pack hash, a **category** (0..35) and a state (6 when added).
  `AddPackToReq +0x91CC90(requests, req, hash, category)` appends (19 callers); `+0x91CD10` is the
  same with a duplicate check (ENSURE's). `+0x91E690(requests, req, index, state)` sets an entry's
  state (3 or 6). `Resolve +0x91E6C0` (`+0x91CE00`, 1119 instructions) works out from all requests
  which packages to load and unload; the warp calls it in its pack states. Releasing a request is
  its refcount (`+0x08`) going to 0 (`+0x7E0560` frees it); the resolver then unloads what no one
  wants.
- **Categories are bits** in `requests +0x78` / `+0x80` (64-bit masks; refcounts per category at
  `+0x90` and `+0x120`). The warp waits on them: LoadRequiredPacks (state 26) waits on bits
  `0x800100` (categories 8 and 23), the region on `0x1000` (12), **SpawnMissionWorld (27) on bit 29
  (`0x20000000`), the mission packages**. Category 8 is the characters' (ENSURE_DEFAULT_CHARACTERS),
  `0xF` / `0xA` / `0x23` the sound packages', `0x1D` (29) the missions'.

### 1.2 How a mission's package is requested

- The warp (`RequestWarp +0x918350`, states named at `+0x180BD00`: `... LoadWorld, SpawnHero,
  LoadRequiredPacks, SpawnMissionWorld, SpawnMission ...`) asks the mission manager (`+0x33C9CF0`,
  `+0x6CD480` / `+0x6CD430`: the two current missions' records), interns each mission's package
  name (`+0x561850`: the name's hash) and adds it to the session's request (`[+0x1EF09B8]`) with
  **category 29** (`+0x91A9DA`, `+0x91AA2D`), then waits for bit 29 (`+0x91AA4E`).
- A mission path in the warp (`AddMissionPath +0x923B70`, MAIN-MENU.md) is how Legends' menu gets
  `m_lm_menu`. That route needs a warp (a load screen) and starts the mission's scripts: the
  research of 2026-12-07 (way c) and LEGENDS-WORLD.md option 6 found it too heavy. **The bridge
  does not need it**: the request API takes a package directly, mid-game.

### 1.3 The runtime request the game already uses: ENSURE_DEFAULT_CHARACTERS

The script function `ENSURE_DEFAULT_CHARACTERS` (id `0x872F8907120EF077`; its native `+0xCF2B10`
is stored with `NIGHT_HOUR`, the registrar's usual shift by one) calls `+0x657EA0(ctx, list of
pack hashes)`:

1. returns at once unless the game's flow state is 3 or 0x16 (`+0x59A9F0`);
2. keeps one request of its own at `[+0x33C8B28]`: made with `NewPackReq(requests, 1, 0.0)` and
   registered with `RegisterReq` (when `[+0x1EF0958] + 4` is set);
3. for each hash: skips it if already in the request (`+0x91CDC0`), skips it if `FindPack` says not
   listed, and adds it with **category 8** while the request has fewer than 7 entries.

That is exactly the bridge's loader, already in the game, already used mid-game in story. Our
bridge does the same with **our own request** (never ENSURE's, so the game's scripts and ours do
not fight over one list), the category the game uses for that kind of package (29 for a mission
package, 8 for characters), and drops it to unload.

### 1.4 What is not known yet [guess]

- **Does a loaded mission package spawn anything by itself?** The names `PackSpawned`,
  `PackUnspawning`, `CPackDependSnapshotComp`, `CPackWantedSnapshotComp` suggest packages have a
  spawn step and that pack wants are replicated in co-op. In the warp, the mission's *spawn* is a
  separate state (SpawnMission, `+0x91AA73`) after the pack is in, so loading may only make the data
  resident [guess, medium]. The second step's probe answers it.
- **Dependencies** (`PackDepend`): whether a mission package pulls other packages (its cells, its
  sounds) is not read. The probe logs every request's entries, so the resolver's additions show.
- **Memory:** the `m_lm_*` packages are 0.6 to 4.2 MB each on disk (`m_lm_soul_link` 3.7 MB,
  `m_lm_tengu` 4.2 MB, `m_lm_menu` 0.6 MB) [data]; what they stream (textures, meshes) is extra.

## 2. The things we want, one by one

### (a) The Legends Oni's move data (OniCharge, OniChargeBackDash, OniTeleportDash)

- The names are bits 0x20000, 0x10000 and 0x4 of an AI action mask (`+0x82EC00`; LEGENDS-ENEMIES.md
  Phase 4) [static]. No name hash of `OniCharge` / `OniTeleportDash` is in `core_common` or any
  `m_lm_*` package [data], so the moves are referenced by bit or by an action-list id, not by name.
- Where the Oni's move lists live is **not found**. Two possibilities: (1) in the `m_lm_*`
  packages' archetype or roster data, which a loaded package would bring [guess]; (2) in
  `core_common` behind a mode test in the AI (the AI band has 57 IsLegends calls, appendix) [guess].
- **Bridge:** first load `m_lm_soul_link` (its tasks are the Oni roadblocks:
  `t_roadblock_x1_oni_brutes`, `t_fort_x2_oni_lord`, `t_caravan_x3_oni_dogs`) and watch our Oni
  (the existing `oni:` lines plus a new "action mask" line). If nothing changes, find the AI's
  IsLegends sites that pick action lists and answer them per call site.

### (b) The Oni ammo templates (arrow mortar, shield molotov)

- The ammo spawn makes a projectile from **60 global factory slots** (`+0x33C88E0`, weak refs),
  read by `+0x659010`, written by `+0x659130` (`slot < 60`, and only objects of kind 4). That native
  is stored with `ADD_STANDOFF_APPROACH_CAMERA`, so by the shift it is **`REGISTER_FACTORY`**; its
  record's id `0x617435078DD1EE68` occurs **60 times in `core_common`** [data], once per slot. So
  `core_common`, always loaded, very likely registers all 60, the Oni ones included [guess, medium].
- Ammo kind 5 (OniArrowMortar) is slot 15, kind 6 (its fragment) slot 16, kind 26
  (OniShieldMolotov) slot 46 (`+0x1274C00`). The `bridge_probe` reads the three slots and lists the
  empty ones. If they are filled, the abilities use the Legends ammo today (OniAbilities' "Legends
  ammo" path). If they are empty, the object they point to belongs to a package that is not
  loaded; the next step is to find which (load candidates one at a time and watch the slots).
- The live logs so far never reached the abilities' first use, so `TemplateLoaded` has not been
  logged yet [live].

### (c) Legends enemy kinds with "no person"

- The 592 Legends spawnables are in `core_common`, `MaySpawn` passes some, yet no member ever got a
  person [live]. The encounter asks for its characters' assets by the members' kinds (`+0x8AD420`).
- Two bridges to try, in order: **load `m_lm_soul_link` with category 29** (its rosters and their
  character data come in; then retry oni.txt `genuine`), and if the kinds wait on a character pack,
  **ask for the kinds' character packs with category 8** (what ENSURE_DEFAULT_CHARACTERS does for
  the game's scripts). The probe's request lines show which packs the game itself asks for when a
  Legends kind spawns.

### (d) Anything else useful

- **Legends gear and items:** already resident in story (section 4) [live].
- **Looks:** the masks and armour sets are shared meshes, done (LEGENDS-LOOKS.md).
- **The Oni aura:** no particle system named `OniAura` is resident [live, LEGENDS-ENEMIES.md]. The
  effect system has its own conditions `Clip, Animation, IsLegends, IsNotLegends, IsOni, IsNotOni,
  IsSpiritBow, IsNotSpiritBow` (`+0x17C56E8`) [static]: an effect can carry Legends-only parts. If the
  Oni's red glow is such a part, answering IsLegends at the effect condition's call site (only) shows
  it in story. The condition's evaluator was not located yet; the appendix's effects band holds it.
- **Sound:** the Legends sound package is just a pack request (`+0x5B7480`: `legends_mode_sound` or
  `single_player_sound` by the mode, categories 0xF, 0xA and 0x23). The bridge can request
  `legends_mode_sound.sprig` **beside** the story's, so Oni cues have their banks, without the mode.
  **Correction (2026-12-18, SAMURAI-CREATOR-RESEARCH.md 11):** only if the runtime per-category limit
  (`+0x1CF3E82`) leaves a second category-0x23 slot, and only from a request with a priority above the
  audio manager's 3: the resolver is all-or-nothing per request and counts the lowest priority first,
  so a priority-1 request could starve the audio manager's (init, common and story sound packages).
  **The sound bridge without the pack system (2026-12-18, SAMURAI-CREATOR-RESEARCH.md 11.5-11.9):** a
  Wwise bank goes in through the exe's own export `AK::SoundEngine::LoadBankMemoryView` (`+0xF1FFB0`,
  what the bank handler `+0x5B3A60` calls), whatever the mode. The bytes come from the player's own
  `cache_pc/psarc/gapack_misc_l.psarc` (DSAR with LZ4 chunks > PSARC entry by MD5, stored raw > KCAP
  package, resource records `{u64 name hash, u32 offset from the data start +0x28, u32 0, u32 size}` >
  v135 banks). `classsounds on` builds a 290 KB bank of the class effort's 58 objects and 22 media from
  them and loads only that: no package request, no mode byte, no object id shared with story.
- **`m_lm_hwacha`, `m_lm_tengu`, `m_lm_spirit_arrow`, `m_lm_radial_boon`, `m_lm_shieldman`** are
  small feature missions (hwacha, the tengu, the spirit arrow; `m_lm_shieldman` holds the
  `s_lm_shieldman_intro` scene) [data]. Good later candidates (the hwacha as a siege piece).

## 3. Every mode check, and which to answer "Legends"

### 3.1 What the mode is [static]

- **The mode byte `+0x1D865F8` is a field of the inventory object**: inventory `+0x1CF52B0` +
  `0x91348` = `{u8 mode, u32 slot}`, with the pending mode at `+0x91350`. It is written only through
  the inventory: `SetMode +0x52CCC0(inventory, {mode, slot})` and `ApplyPendingMode +0x51F270`;
  `+0x52F3C0` sets the pending mode (from RequestWarp, `+0x91891E`). No code writes the byte by its
  address, which is why the earlier searches found no writer.
- Values: 0 single player, 1 Legends, 2 a third mode (IsMode2 `+0x59A970`; the exe's enum
  `SinglePlayer, LegendsMode, Replay` suggests the replay or rivals path) [guess on 2]. The
  inventory has three banks for the three modes (LEGENDS-GEAR.md 2.1).
- **Setting the mode is a whole switch, not a flag**: SetMode also calls `+0x523C50(inventory+0xD0)`
  (the inventory's save record for that slot), `+0x706860(session +0x3496160)` (drops the net
  session's objects of the other mode), `+0x523DD0`, sends event 0x3E, and `+0x6FEEE0(session)`.
  RequestWarp sets warp flag `0x80000` when the mode changes and maps the mode to a session kind
  (`{1, 2, 5}[mode]`, compared with `+0x33C9F24`). This is why the byte must never be set.

### 3.2 The readers

- **IsLegends `+0x59A960`** (`cmp byte [mode], 1; sete al; ret`): **355 calls in 280 functions**.
- **IsMode2 `+0x59A970`**: 41 calls in 33 functions.
- **Direct reads of the byte:** 19, in `+0x510990` (a reset when not story), `+0x59A7A8`,
  `+0x59AA20` (a game option forced off in Legends), `+0x59B7C0` (the game object's mode state
  `+0x80F50`), `+0x59C180` (the world's unload: SetMode with the current mode), `+0x6D5D20`,
  `+0x701E60`, `+0x706860` (the net session: the mode and slot as one qword), `+0x915180`,
  `+0x918620` (RequestWarp, four reads) and `+0x98A570` (a Legends world check).
- **Script side:** the native table has no plain IS_LEGENDS; scripts use `LEGENDS_ARENA`,
  `LEGENDS_MODE_ARCHETYPE`, `REQUEST_ENTER_LEGENDS_MODE`, `IS_ONLINE` and friends. `IsLegends` /
  `IsNotLegends` are also **data conditions** (effects, above).

The full list, banded by subsystem, is the appendix.

### 3.3 Answering "Legends" at one call site only

Like the mod's `crouch_direct`: hook the instruction **after** the `call +0x59A960` at the chosen
site (a mid hook at the return address) and set `al = 1` there, or hook the caller's `test al, al`.
The byte stays 0, every other caller still sees story. Each site is a single decision we can log.

| Answer "Legends" here (candidates) | Why | Leave as story |
|---|---|---|
| Inventory bank selectors (46 functions in `+0x519F10..+0x535FFF`), only on the gear/equip/augment paths | the Legends gear bank `+0x3160` (section 4) | the craft-count banks (arrows, bombs: story's), the save record |
| The effect condition `IsLegends` (effects band) | Legends-only effect parts (an aura) | |
| AI action-list choices (AI band), if the Oni moves are gated there | OniCharge / TeleportDash | the director, the death handling |
| | | `+0x69072A` death handling (Legends skips the story's), saves, rewards, trophies |
| | | **Everything online** (3.4) |

### 3.4 Online: bypassed, never run (the owner: "Online code we bypass, we don't need it")

The bridge never answers "Legends" at these, and never calls them. They are where a Legends path
reaches the network:

- **The net session `+0x3496160`** (`CLegendsManagerSnapshotComp`, `UpdateConnection +0x709850`,
  `+0x6FEEE0`, `+0x706860`; the 0x6C..0x72 band): matchmaking, clients, migration, kicks
  (`KickFromGame +0x703A30`, `IdleKick +0x867E30`, `ConnectionLost +0x8671E0`).
- **The Legends session natives** (`WARP_TO_LOBBY +0xCFA340 -> +0x86C6E0`,
  `REQUEST_ENTER_LEGENDS_MODE +0xCFA250 -> +0x86B9E0`): never called.
- **Net packs:** the warp's `WaitForNetConnection`, `SyncPackManifest`, `WaitForNetworkPacks`,
  `LoadNetworkPacks`, `WaitForNetPack` (`+0x91C010`), and the replicated pack wants
  (`CPackWantedSnapshotComp`, `CPackAuthoritySnapshotComp`). Our request is local: it is made and
  registered in this process only; with no co-op session nothing replicates it [guess, medium].
- **Telemetry and services:** `LegendsHeartbeat` (`+0x552660`), `LegendsTUSSave`, `LegendsScoreSubmit`,
  the HTTP client (`+0x572F30`), the invite websocket (`+0x7D3530`), `LobbyActivity` (`+0x984900`),
  `LegendsClientRemove` (`+0x933040`).
- **How they stay off:** the mode byte stays 0, so every one of these still takes its story branch;
  the bridge's hooks are per call site and none is on this list. To build with the first hook: the
  hook list is a table of return addresses, and the bands above are its deny list (a site in them
  is refused at start with a log line).

## 4. The Legends inventory in lieu of ours (the owner's addition)

### 4.1 What the game has [static unless marked]

- **One inventory object** (`+0x1CF52B0`, about 0x91330 bytes, saved whole). Inside it:
  - **The gear bank** (story `+0xE70`, Legends `+0x3160`, chosen by IsLegends in each setter): the
    gear kind worn per slot (25 slots, `+0x00 + 4*slot`), an acquired byte per gear kind (`+0x64`),
    a tier per kind (`+0x1190`) (GameInventory.h, VR-INVENTORY-RESEARCH.md 1.2). The kinds are one
    enum for both modes (`GEARK`, 336), the Legends ones included (`MediumbowMp`, `LongbowMp`,
    `BlowdartMP`, `ThrowMp`, `LegendaryCharm01..05`, the class abilities and ultimates).
  - **The craft banks** (`+0xC50`, `+0x2F40`, `+0x4AE0`, one per mode): arrows, bombs, materials.
  - **The augment list** (`+0x2D50` pointer, `+0x2D58` count; 0x50 bytes per item): **Legends
    items, NOT banked**, the same list in every mode. Every setter marks the save changed
    (LEGENDS-GEAR.md 2.1).
- **The item definitions** are the augment manager's (`CAugmentManager`, an entity whose data
  `SAugmentManagerData` comes from `core_common`, which names `augment_manager` 3 times [data]),
  `[+0x34EA180] + 0x28`: the item info table (`+0x50`, 51 of 0xF0 bytes, one per `AUGMENTK` kind)
  and the passives (`+0x60`, 120 of 0xC0 bytes). **Populated in story** [live: `gear probe: the
  mode byte 0 ... the item info table ... x 51 ... the second ... x 120: POPULATED`, 2026-12-15
  12:43].
- **The story save already holds 51 augment records** [live: `augments read: 51`], ids 0.., each with
  an info index (2, 10, 19, 37, ...) and its other fields at -1 / 0 (not rolled). Likely the starter
  set (`AUGMENTID_STARTER`) [guess].
- **The code that creates, rolls, equips and destroys items is script code in `core_common`**
  (`CREATE_AUGMENT`, `RAND_AUGMENT_KIND`, `SET_RARITY`, `EQUIP_AUGMENT` `+0x95B910`,
  `DESTROY_AUGMENT` ...; LEGENDS-GEAR.md 2.3), and **the augment manager's own code
  (`+0x95A000..+0x961000`) has no mode test** (no IsLegends call in that range; the appendix's
  `+0x951A20..+0x9586F0` are its neighbours) [static]. The missions only *grant* gear
  (`GRANT_GEAR`, 18 to 200 per `m_lm_*`) [data].
- **Loot:** Legends gives items as rewards (chests, wave rewards, the Oni treasure enemies'), not
  as pick-ups in the world [public, LEGENDS-GEAR.md 1]. The story's body loot is craft items only.
- **Stats:** the Legends perks and the story charms end in one stat array (hero `+0x43A8`, 276
  named stats) [static]. What turns *equipped augments* into those stats was not found; in story the
  stats read 0 with nothing equipped [live: `Jin's stats: MeleeDamageScale 0.000 ...`].
- **The save:** the augment list and the gear banks are in the story's own save (the inventory blob).
  The mode field's slot (`+0x9134C`) and `+0x523C50(inventory + 0xD0)` pick a save record per mode;
  `Failed to load legends savedata %d` (`+0x7963B0`) is a local load. `LegendsTUSSave` is PSN cloud
  storage (title user storage), online, bypassed [static, names].

### 4.2 Can the Legends bank be used in story without the mode byte?

- **The augment list: yes, nothing to answer.** It is not banked and its manager has no mode test.
  Equipping one (`EQUIP_AUGMENT`'s `+0x95B910`) works on the list as is. What is unknown is whether
  anything *applies* an equipped augment's stats in story (the stat path, above).
- **The Legends gear bank `+0x3160`:** only by answering IsLegends at the bank selectors' call
  sites (46 functions; `+0x52D770` the slot setter and `+0x52CE50` the tier setter are two of them).
  Their pattern is one shape (GameInventory.h `kSetterPattern`), so the sites are easy to list. But
  the story's own gear (Jin's armour) lives in `+0xE70`; switching the bank switches the outfit.
  For "in lieu of ours" we do not need the Legends *gear* bank, only the *augment list* (the Legends
  items) and the shared GEARK kinds.

### 4.3 The proposal: the game's augments as the item model

| Ours today (`gear::Item`, EQUIPMENT-LOOT.md) | The game's (augment record + info) | Mapping |
|---|---|---|
| `kind` (katana, kunai pouch, smoke pouch, armour, taken weapon, charm) | the info's slot kind (katana, ranged, charm, ghost 1, ghost 2) and `AUGMENTK` (51) | katana -> `MeleeWater/Moon/Stone/Wind` (by stance); kunai pouch -> `Kunai`; smoke pouch -> `SmokeBomb`; charm -> `Charm*`; armour stays a GEARK piece (not an augment); taken weapon stays ours |
| `augment` (already the AUGMENTK name) | info index | the info whose kind is that name |
| `rarity` (Common..Legendary) | `SET_RARITY` (Common, Uncommon, Rare, Epic, Legendary, Cursed, Purified) | same names |
| `level` (Ki 1..120) | `POWER_LEVEL` | same |
| `stat`, `value` (one perk) | `Stat1`, `Stat2`, `Trait` (passives, 120 defs) | our perk -> the passive of the same stat name |
| `fresh` | the "new" flag `inv + 0x2CD8 + kind` (`HAS_NEW_AUGMENT`) | same idea |
| the 24-piece satchel, Back and charm slots | the augment list (no cap seen) and 5 equip slots | the satchel = the unequipped augments; Back slot stays ours |
| `<key>.gear.json` per save | the story save's inventory | see persistence |

**Persistence, never corrupting the story save:** keep **our file as the truth** (`<key>.gear.json`,
as now) and mirror into the game's augment list only while playing: at load, write our items into
the list (through the game's own add and setters, so the records are the game's shape); before each
game save, put the list back to what the save had (the 51 starter records) so the story save never
holds a record it did not make; after the save, put ours back. If the mirror fails, the game's list
is untouched and our page still works from the file. A backup of the save folder before the first
run (the project rule).

**The VR Inventory page** (`InGameMenuInventory.h`) would show the game's item names and
descriptions (`PASSIVE_DESCRIPTION`, the info's name), its rarity and Ki, its two stats and trait,
and equip through `EQUIP_AUGMENT` (which also swaps the old one out of the slot). The game's own
Legends menus are never opened (they are the Legends session's).

### 4.4 Feasibility, risks, first step

- **Feasible in stages.** Reading is done (`gear probe`). Equipping and applying stats are unknown.
- **Risks:** (1) the story save gets records it never made (mitigated by the mirror above); (2) a
  record pointing past the info table crashes the equip (`+0x95B966` reads `[0]`; LEGENDS-GEAR.md
  2.5) - check the index first; (3) the stat path may be gated by the mode; (4) the story's own
  gear menu lists GEARK gear, not augments, so it ignores them [guess].
- **Smallest first step:** in a throwaway save (save folder backed up), call `EQUIP_AUGMENT`'s
  native on one of the 51 starter records and log the hero stat array before and after (the gear
  probe already prints six stats). If the stats move, the game applies Legends perks in story and
  our own perk code can retire; if not, keep our perk code and use the game's items as the
  definitions and names only.

## 5. Risks

| Risk | Where | How we keep it small |
|---|---|---|
| Crash in the pack resolver from a request it does not expect | `+0x91CE00` | use the game's own API exactly as ENSURE does; one package; flat; a throwaway save |
| A loaded mission package starts its scripts or spawns its world | the pack spawn step (unknown) | first load logs only; if anything spawns, unload (drop the request) and note it |
| Memory and streaming | 0.6 to 4 MB per package plus its streamed assets | one package at a time; the probe logs the request list |
| The story save changed | augment list, task requests | no task requests; augments mirrored and restored before each save; save folder backed up |
| Online / session code runs | 3.4 | the mode byte is never set; no hook on an online site; our request is local |
| Achievements and Legends stats | kill counters share an enum with trophies (`KillOni*`) | nothing here changes kills; the Oni rules already give the archetype back before a killing blow |
| A build update moves the code | every address | every piece found by its bytes first, at its place or by a unique pattern, logged |

## 6. The first step and the probe (built: oni.txt `bridge_probe`)

**Built (find-only, commit on `research/legends-bridge`):** `src/game/LegendsBridge.h` (pure; the
patterns, the hash, the pack table's search; `tests/legends_bridge_selftest.cpp`, 41 checks) and
`src/game/LegendsBridgeGame.cpp` (reads only). It finds, at start, by bytes (at their place, else
their only place), and logs:

```
legends bridge: the runtime pack request found (ENSURE_DEFAULT_CHARACTERS' body +0x657EA0, at its place): requests +0x180BE70, NewPackReq +0x91DF40, RegisterReq +0x91C5D0, the pack table +0x149BB60, FindPack +0x4ECBE0, AddPackToReq +0x91CD10, its own request +0x33C8B28
legends bridge: the factory slots found (+0x659130, at its place): 60 slots at +0x33C88E0
legends bridge: the mode found (+0x59C1BB, at its place): the mode byte +0x1D865F8, the inventory +0x1CF52B0, SetMode +0x52CCC0, its field +0x91348
legends bridge: IsLegends found (+0x59A960, at its place): it reads +0x1D865F8 (the mode byte)
```

With `bridge_probe` in oni.txt, every 10 s while the samurai is played:

```
legends bridge: probe ON (oni.txt `bridge_probe`, development): ...
legends bridge: the mode byte 0 (single player); the inventory's mode field +0x91348: mode 0, slot N, pending 255 (the byte IS the field: ...)
legends bridge: the pack table: 3621 packs; the Legends packs listed 37 of 37; listed: m_lm_4p_survival_01 #..., ...; NOT listed: none
legends bridge: pack requests: R registered, E entries; category masks ... / ...; Legends packs asked for now: none
legends bridge: the requests changed: [req 1 prio 1: core_common c.. s.. ...] ...
legends bridge: the factory slots: F of 60 filled; OniArrowMortar (slot 15) FILLED|empty, its fragment (slot 16) ..., OniShieldMolotov (slot 46) ...; empty: ...
```

**What it answers:** whether all the Legends packages are loadable by hash (listed), what the game
itself asks for (and with which categories) in story, whether the Oni ammo templates are already
filled, and that the mode byte is the inventory's field.

**The next step (built 2026-12-15 on `feat/legends-bridge-load`, the owner's go; untested):**
oni.txt `bridge_load <package>` (development), `bridge_unload`, `oni_moves`.

- **The guard:** refused unless every piece was found by its bytes at start (ENSURE and every
  callee the loader calls: NewPackReq, RegisterReq, the deduplicating AddPackToReq, Release
  `+0x7E0560`, ENSURE's flow test `+0x59A9F0`; the factory slots; the mode byte = the inventory's
  field; IsLegends reads it). Logged once at start: `legends bridge: bridge_load's guard: PASSED|FAILED`.
- **Only `m_lm_*` mission packages**, category 29, never `m_lm_menu` (the lobby's). Only while the
  mode byte reads 0; the byte is never written. No task is requested; nothing online is called.
- **The save folder is backed up first** (`SaveBackup.h`, the shared job); a failed backup refuses.
- **The request** is ENSURE's sequence on the game's thread: `NewPackReq(requests, 1, 0.0)`, our
  reference (`+0x08`), `RegisterReq`, `AddPackToReq(..., hash, 29)` (dedup), after ENSURE's own
  flow test and its registration flag (`[+0x1EF0958] + 4`).
- **The log:** `REQUEST SENT`, then a status line every second for 30 s and every 10 s after: our
  entry's state, category 29's phase (bit 29 in `+0x78` / `+0x80`: what the warp waits on), the
  masks, the mode byte, the pack table's count, the factory slots and what changed since the
  request (slots 15, 16, 46 named), the roster starts since the request (a spawn started by the
  load), and the whole request list whenever it changes (dependencies, or a script asking for
  packs). Once bit 29 settles: `category 29 settled N s after the request`.
- **The drop:** removing the word or `bridge_unload`: our reference is given back; at 0 the game's
  destructor (its bytes checked first) unlinks the request and marks the requests for the resolver.
  Also dropped (for good, until the word is written again) if the mode byte changes or play stops.
  After the drop, the status every second for 30 s (the unload).
- **`oni_moves`:** the move data of OniCharge / OniChargeBackDash / OniTeleportDash is not located
  (no per-fighter reader of the AI action mask `+0x82EC00` names is known), so the word only
  reports; once a load settles it says to watch whether the Oni now use them on their own.

Owner's test (flat, about 5 minutes): a THROWAWAY save; oni.txt gets `bridge_probe` and
`bridge_load m_lm_soul_link` (and `oni_moves`); start from the launcher, load the throwaway save,
walk near Oni for 2 minutes, then remove `bridge_load` (or add `bridge_unload`), wait 30 s, quit
WITHOUT saving.

**The hub (2026-12-15, `bridge_hub`):** the Legends lobby as the VR main menu, and why a pack
request cannot bring it at the title (ENSURE's rule: only worlds of kind 3 or 22), is in
[LEGENDS-HUB-MENU.md](LEGENDS-HUB-MENU.md). Note from there: ENSURE's "registration flag" above
(`[+0x1EF0958] + 4`) is the loaded world's name (the game object's world record), i.e. "a world
is named", not a registration switch.

**Headset/flat test of the probe (about 3 minutes):** add the word `bridge_probe` to `oni.txt` in the
game folder, start from the launcher, load any save, walk for a minute, quit. In `tsushimavr.log`
look for the four `legends bridge: ... found` lines at start and the `legends bridge:` lines every
10 s (mode, pack table, requests, factory slots). Then remove the word.

## Appendix: every IsLegends caller by subsystem [static]

Function starts (`xN`: N calls in that function; `(=2)`: the third-mode test `+0x59A970`).

- **Game core, telemetry events** (5): `+0x4DB1A0`, `+0x4E4650`, `+0x4E56E0`, `+0x4E6540`x2, `+0x4E7650`
- **Inventory and save (+0x1CF52B0): the bank selectors** (46): `+0x519F10`, `+0x51B0C0`, `+0x51BAE0`x2, `+0x51BD50`, `+0x51BF70`, `+0x51C1B0`, `+0x51C580`, `+0x51CA10`, `+0x51F160`, `+0x51F3A0`, `+0x51F430`, `+0x5226D0`, `+0x5233B0`, `+0x523490`, `+0x523B70`, `+0x525D90`x4, `+0x52B7D0`x2, `+0x52C780`x2, `+0x52C840`, `+0x52C970`x3, `+0x52CB00`x3, `+0x52CD70`x4, `+0x52D5D0`x2, `+0x52D770`x3, `+0x52D8C0`x2, `+0x52DB80`x2, `+0x52DEC0`x2, `+0x52E690`, `+0x52EA00`x2, `+0x52EDC0`, `+0x52EE30`, `+0x52EF00`, `+0x52FA40`, `+0x52FAB0`, `+0x52FDB0`x2, `+0x52FE70`, `+0x5306A0`, `+0x51B600`(=2), `+0x51F120`(=2), `+0x523B70`(=2), `+0x525D90`x4(=2), `+0x52C970`x2(=2), `+0x52CB00`x2(=2), `+0x52DEC0`x2(=2), `+0x52FDB0`x2(=2), `+0x5306A0`(=2)
- **Menus, settings, telemetry heartbeat** (7): `+0x538C50`x4, `+0x53E100`, `+0x550100`x3, `+0x552660`x2, `+0x558EF0`, `+0x55BB20`x2, `+0x55F540`
- **Game object, packs, sound packs** (6): `+0x560F40`, `+0x572F30`, `+0x5B3FC0`, `+0x5B7480`, `+0x5B77A0`, `+0x5B7910`
- **World and gameplay** (3): `+0x637590`, `+0x66E380`, `+0x68DE80`
- **Characters: death (+0x690550), archetype, hero** (16): `+0x690550`, `+0x6912B0`, `+0x691850`, `+0x691BD0`, `+0x691E90`x2, `+0x692F60`x3, `+0x694180`x4, `+0x69C750`, `+0x69EE10`, `+0x6A3880`, `+0x6A4280`, `+0x6ADB90`x2, `+0x6AFDE0`, `+0x6B15E0`, `+0x6B84A0`, `+0x69EE10`(=2)
- **Progress, rewards and the net session (+0x3496160)** (15): `+0x6C2B50`, `+0x6C44C0`, `+0x6CAC90`, `+0x6CAE40`, `+0x6D0770`, `+0x6D4680`, `+0x6DBB60`, `+0x6E7260`, `+0x6FBAB0`, `+0x703A30`, `+0x704810`, `+0x7112A0`, `+0x6C4B50`(=2), `+0x6CCE40`(=2), `+0x6D34A0`(=2)
- **UI, save UI** (18): `+0x725B50`, `+0x7543D0`, `+0x75FAE0`, `+0x77D330`, `+0x7800B0`, `+0x795C80`, `+0x79C140`, `+0x79C820`, `+0x79F310`, `+0x79FB80`x2, `+0x7A6000`, `+0x7A9560`, `+0x7A9E80`, `+0x7D3530`, `+0x7FEC20`, `+0x7569E0`(=2), `+0x75A140`(=2), `+0x75B430`(=2)
- **Combat, AI, the Legends session natives (+0x86xxxx)** (38): `+0x84E860`, `+0x84EFA0`, `+0x850CF0`x14, `+0x857BE0`, `+0x8594A0`x3, `+0x85A210`, `+0x8625B0`, `+0x8647E0`, `+0x864B10`, `+0x865670`, `+0x865730`, `+0x8671E0`, `+0x867630`, `+0x867B10`, `+0x867E30`, `+0x868EF0`, `+0x869830`, `+0x86B9E0`, `+0x86BA30`, `+0x87C510`, `+0x884290`, `+0x885EB0`x2, `+0x888C60`x2, `+0x898440`, `+0x89A880`, `+0x89C5F0`, `+0x8A2120`, `+0x8A6B90`, `+0x8A96D0`, `+0x8AAC20`, `+0x8AD420`, `+0x8B8FB0`, `+0x8B9750`, `+0x8BA0E0`x2, `+0x8C35F0`x2, `+0x8CB3D0`, `+0x8CCAC0`, `+0x8CD730`
- **Hero equipment, craft items** (20): `+0x8D9080`, `+0x8D9490`, `+0x8D9530`, `+0x8D9B90`, `+0x8DBDB0`, `+0x8DC600`x2, `+0x8DCA90`, `+0x8DCEC0`, `+0x8DDD00`, `+0x8E20F0`, `+0x8E2590`, `+0x8E28E0`, `+0x8E2C10`, `+0x8E3E10`, `+0x8E75F0`, `+0x8E86D0`, `+0x8E9CA0`, `+0x8EB550`, `+0x8EDC90`, `+0x8EF090`
- **Warp and packs** (32): `+0x8F0A50`x2, `+0x8F14E0`x2, `+0x8F59A0`x2, `+0x8F6C50`, `+0x8F9C60`, `+0x8FA7A0`, `+0x8FB890`, `+0x8FB990`, `+0x8FBAB0`, `+0x8FC060`x2, `+0x8FD000`, `+0x8FE720`, `+0x901610`, `+0x905BE0`, `+0x906210`, `+0x906450`, `+0x906E20`, `+0x906F20`x2, `+0x907200`, `+0x913660`, `+0x9149D0`, `+0x914E60`, `+0x916760`, `+0x9172C0`, `+0x918430`, `+0x918620`, `+0x91B6B0`x2, `+0x91C010`, `+0x91CE00`, `+0x9149D0`(=2), `+0x915180`(=2), `+0x9172C0`(=2)
- **Net clients, augments, lobby activity** (44): `+0x933040`, `+0x941F70`, `+0x942870`, `+0x944A20`, `+0x945020`, `+0x94E580`, `+0x94E790`, `+0x951A20`, `+0x953D10`, `+0x956050`, `+0x9560D0`, `+0x9562F0`x2, `+0x9586F0`, `+0x958B10`, `+0x962410`, `+0x963E40`x5, `+0x966160`, `+0x968960`, `+0x96A040`, `+0x96AE00`, `+0x96B500`, `+0x96C5B0`, `+0x96CC40`, `+0x96E3A0`, `+0x972030`, `+0x9726C0`, `+0x97EC80`, `+0x984900`, `+0x989E00`, `+0x989E20`, `+0x98A150`, `+0x98A980`, `+0x98C040`, `+0x993360`, `+0x995ED0`, `+0x996640`, `+0x996730`, `+0x996790`, `+0x961900`(=2), `+0x9630E0`(=2), `+0x963760`(=2), `+0x968960`(=2), `+0x971EC0`(=2), `+0x989E30`(=2)
- **AI, encounters, loot** (26): `+0x9AA7A0`x2, `+0x9EC9C0`, `+0x9F9620`, `+0x9F9F20`, `+0x9FDCE0`, `+0xA425E0`, `+0xA45790`, `+0xA46130`, `+0xA49CE0`, `+0xA741A0`, `+0xA75100`, `+0xA8E110`, `+0xA93AD0`, `+0xA93B50`, `+0xA961A0`, `+0xAA12B0`, `+0xAA9050`, `+0xAA95B0`, `+0xAE6100`, `+0xAE6130`, `+0x9F9170`(=2), `+0x9F9F20`(=2), `+0x9FDCE0`(=2), `+0xAA8270`(=2), `+0xAA8860`(=2), `+0xAA9710`x2(=2)
- **Spawning, AI actions, effects, natives** (37): `+0xB0C490`, `+0xB1C710`x2, `+0xB22530`, `+0xB26230`, `+0xB4A890`, `+0xB5BFB0`, `+0xB5C000`, `+0xB5D7C0`, `+0xB5E010`, `+0xB5E280`, `+0xB5E930`, `+0xB5F440`, `+0xB5FAC0`, `+0xB60F90`, `+0xB61450`x2, `+0xB6EA90`, `+0xB733D0`x2, `+0xB82E80`, `+0xB83DA0`, `+0xB84F30`, `+0xBAC400`, `+0xBBFF10`, `+0xBC0A00`, `+0xBC0E90`x3, `+0xBC1090`, `+0xBC1930`, `+0xBDAA80`, `+0xBE0620`, `+0xBE9500`, `+0xC6BCA0`, `+0xCC8480`x2, `+0xCC93B0`, `+0xCCBC70`, `+0xCD21B0`, `+0xD14B80`, `+0xB61450`(=2), `+0xB93480`(=2)

## Sources

- The exe (v1053.9.1110.1020), read-only copy, pefile/capstone; the unpacked packages in
  `C:\Apps\_tools` (counts and name hashes only); the game folder's logs of 2026-12-14/15.
- Public facts about Legends gear: as cited in `LEGENDS-GEAR.md` section 1 (gamepressure.com,
  thesixthaxis.com, twinfinite.net, blog.playstation.com, laggygaming.com, fextralife wiki).
- The repo's own research: `LEGENDS-ENEMIES.md`, `LEGENDS-GEAR.md`, `LEGENDS-LOOKS.md`,
  `LEGENDS-WORLD.md`, `MAIN-MENU.md`, `VR-INVENTORY-RESEARCH.md`, `EQUIPMENT-LOOT.md`, `RE-NOTES.md`.
