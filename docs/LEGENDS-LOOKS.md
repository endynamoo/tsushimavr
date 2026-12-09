# Legends looks on the overworld's enemies (research, 2026-12-08)

The owner (2026-12-08): "Research how we can get the visuals of the Legends enemies overlaid on
the enemies we have in the overworld right now."

Branch `research/legends-looks` (from `test/rolling-19`). Sources: the pinned exe
(`build/gamebuilds/steam-26564530/GhostOfTsushima.exe`, v1053.9.1110.1020) read with pefile and
capstone; the game's own packages, read only, from the unpacked copies in `C:\Apps\_tools`
(`got_misc_c\core_common.sprig.xpps`, `got_bitmaps`, `got_meshes`); the game folder's logs of
2026-12-08 (the owner's phase 2 test). Clean room: no other mod's code or data. Tags:
**[static]** read in code, **[data]** read in the packages, **[live]** in the owner's logs,
**[guess]** not checked. Follows `docs/LEGENDS-ENEMIES.md` (phases 1 and 2) and
`captures/LEGENDS-ENEMIES-PHASE2-2026-12-08.md`.

## Why the masks did not apply

The owner's run (`tsushimavr.log`, 17:35, `chance 1`, `looks_all`, the three `looks` lines):
seven Mongols spawned, and for each `legends: looks: ... (unknown): his prefab carries none of
the looks (1328 flavors | 1332 flavors): the game's own look` [live]. Three causes:

1. **The wrong names.** `oni_mask`, `oni_shieldman_mask` and `oni_archer_mask` are not flavor
   ids. In `core_common` they sit in 0x20-byte records `{u16 type, u16 index, u16 next, u16 0x1A,
   u32, u32, u64 value, u64 name hash}` with types 0x21, 0x2D, 0x02, 0x03, 17 copies of the same
   list [data]: that shape is a script's property list [guess: the Legends scripts' names for
   which mask to put on]. No prefab table carries those names, as the log shows. The masks' real
   flavor ids are the Mongol models' own option ids (1.3): `mongols_melee_oni_mask_01`,
   `mongols_melee_oni_mask_02`, `mongols_ranged_oni_mask_01`, `mongols_ranged_oni_mask_02`,
   `mongols_heavy_oni_mask` (and `mongols_heavy_oni_hair`) [data].
2. **The archetype lines can never match.** When `ApplyFlavors` runs at a spawn the person's
   archetype is not set yet (every line says `(unknown)`) [live]. So `looks OniShieldman ...` and
   `looks OniArcher ...` are skipped for everyone; only lines without an archetype (with
   `looks_all`) can apply.
3. **The two spawns** were refused at the roster step (`spawn: brute_oni not made: no roster with
   an enemy near Jin`) [live]. That reason comes after `MaySpawn`'s check in `MakeOfKind`
   (`src/game/MoreEnemies.cpp`), so **the spawn manager said yes to `brute_oni` and
   `oni_berserker` in a story session**: the genuine Oni kinds are registered (their prefabs
   resolve). The refusal was only that the horde's roster list had no roster with a fighter
   within 80 m at that moment.

## 1. How an overworld enemy's looks are built at his spawn

### 1.1 The model and its table [static]

- `[object+0x28]` is the person's model (prefab) data. `[[data+0x30]]` is its resource table:
  16-byte rows `{name hash, object}` sorted signed, at `[table+0x30]`, count `[table+0x38]`,
  searched by `+0x9D4D70` (returns the row's second word). Mongol prefabs hold 1328 to 1332 rows
  [live]. The same table holds the prefab's flavors and its particle systems (for those the
  second word is a holder, the resource its first word: `fix/chi-homura-fx` 82b8241,
  `src/game/PsysLookupGame`).
- **Groups:** `[data+0x90]` holds the model's groups (0x40 bytes each, count `[data+0x98]`), then
  a sorted index of `{hash, group}` 16-byte rows (`FindGroup +0x58D4E0(object, hash)`; with
  `[object+0x580]` set, another model found by `+0xA11670`). `AddGroup +0x587700(object, hash)` ->
  `+0x5875A0` turns on the group's ranges: render parts (`[object+0x2E8]`, `+0x9D6FA0`, then the
  refresh `+0x9D8C40` and `+0x592DD0`), `+0x300`, child objects (`[object+0x450]`), `+0x468`.
  `RemoveGroup +0x58F150`; `IsGroupRemoved +0x589190` reads the group's bit (u16 `group+0xC`) in
  `[object+0x4F0]`. This is how gear shows on Jin (`HEAD-MASK-HELMET-RESEARCH.md` 2.1, branch
  `research/head-mask-helmet`).

### 1.2 Flavors: the variation [static]

`ApplyFlavors +0x590A40(object, count, ids, out)`, once per person (`[object+0x480]` empty):

1. The ids go on a work list (taken from its end).
2. Each id is looked up in the prefab's table (1.1). Not found: dropped. Found: the flavor is
   noted once, and each of its slots (`+0x50`, 8 bytes `{float chance, i16 options, i8 mode,
   u8 counter}`, count `+0x58`) picks one of its options from the id list `+0x60`: by the random
   generator (`+0x4D3660`), in turn (the counter), or from a table, after the chance roll. The
   picked ids go back on the work list. A second set of choices at `+0xD0` (0x20 bytes each) does
   the same.
3. Every noted flavor is then applied (`+0xA10980`): its parameter lists `+0x70` and `+0x80`
   (`+0x5907C0`, `+0x590900`: 0x30-byte entries written into the render parts, very likely
   material values and tints), a child at `+0x40` (`+0x844150`), values to `[object+0x3F20]` and
   `+0x3F24`, and more (`+0xA107E0`).

Callers: `+0x591680` (one id, `random` -> `default`), the script native `FLAVOR_FAMILY`
(`+0xCEF820`, by difficulty) and the spawn-side flavor objects (`+0x5A30D0`, `+0x5A31A0`). So a
Mongol's face, facial hair, hair and tribe costume are a tree of flavors chosen at random from
`default` at his spawn, and **an id added to the call is applied with its own options**.

### 1.3 The Mongol models' options include the Oni masks [data]

`core_common` holds the models' option-id lists (u64 ids, after a list of pointers 0x270 apart).
Named by hashing the texture names of `gapack_bitmaps` (`h = h*101 + c`, lower case):

- 13 identical copies (one per melee or ranged prefab, very likely), e.g. at file `+0x10EC538`:
  `mongols_facial_hair_v1` .. `v5`, `mongols_head_hair_long`, ..., **`mongols_melee_oni_mask_01`
  (0xEC1B32F005982C3A), `mongols_melee_oni_mask_02`**, ..., **`mongols_ranged_oni_mask_01`
  (0x5CAED1779BF78727), `mongols_ranged_oni_mask_02`**.
- 8 copies of the heavies' list (`+0xEED8A0`): `mongols_heavy_tribe_02_costume`,
  `mongols_heavy_facial_hair_v6`, `mongols_heavy_hair_02`/`03`, **`mongols_heavy_oni_hair`
  (0x6C110FB2F5903FC3), `mongols_heavy_oni_mask` (0x6C110FB2F5DEDEBF)**.

They are the options of slots that the story's `default` never picks (no story Mongol wears an
Oni mask) [guess: a slot with chance 0, or a family only Legends' scripts ask for]. Whether each
is also a row of the prefab's table, so that `ApplyFlavors` finds it when asked, is what
`looks_probe` checks (2.4); it should be, since the game itself looks the picked options up
there.

## 2. How the Legends enemies' visuals are defined

### 2.1 Oni are the story's Mongols, re-dressed [data]

There is no Oni character package: the Oni are the Mongol models with the Oni options. The
masks' textures are in the shared texture archive (`gapack_bitmaps_m`), not in a Legends
package: `mongols_heavy_oni_mask_mtl`, `mongols_heavy_oni_mask_01_mtl`,
`mongols_heavy_oni_mask_hair_mtl`, `mongols_melee_oni_mask_01_hair`,
`mongols_melee_oni_mask_02_mask_mtl`, `mongols_melee_oni_mask_02_01_mask_mtl`,
`mongols_melee_oni_mask_02_hair_mtl`, `mongols_oni_mask_melee_01_mtl`,
`mongols_oni_mask_melee_01_01_mtl`, `mongols_ranged_oni_mask_01_hair`,
`mongols_ranged_oni_mask_02_hair`, `mongols_ranged_oni_mask_02_mask_hat`.

- **The red glow is in the mask's material**: the mask materials have an `.e` map (emissive):
  `mongols_heavy_oni_mask_01_mtl.msac.e`, `mongols_melee_oni_mask_02_mask_mtl.msac.e`,
  `mongols_oni_mask_melee_01_01_mtl.msac.e`, and the Oni dog's `guard_dog_body_oni_01_mtl.msac.e`.
  A mask put on by its flavor brings its glowing eyes with it.
- The masks have their own hair (`..._hair`), so an Oni mask is a flavor that very likely also
  swaps the hair or helmet [guess].
- The meshes are in the shared `gapack_meshes` (only Jin's `hero_*` meshes are unpacked here,
  among them Jin's own Oni masks `hero_oni_mask_01..05`).

### 2.2 Resident or loadable?

- Textures in the gapack archives are streamed on demand [guess], so a mask
  flavor's textures load like any costume's.
- The Mongol prefabs are in `core_common` (always loaded); their option lists name the Oni masks.
- The genuine Legends kinds (`brute_oni`, `oni_berserker`, ...) are spawnables of `core_common`
  and **the spawn manager says yes to two of them in story** [live, above].
- The Legends mission packages (`m_lm_*`) hold the missions' rosters and scripts. They are not
  needed for the looks.

### 2.3 Smoke, aura and other effects [static, guess]

Not found by name in `core_common` (`oni_glow`, `oni_smoke`, `oni_aura`, `oni_mask_glow`,
`legends_oni_aura` all missing). What is known: `OniAura` is a gadget or ammo kind name
(`+0x116C488`); `APPLY_GHOST_PARAMS` (`+0xCEFB20` -> `+0x58F7E0`) and `TRIGGER_PSYS`
(`+0xCEFC60`) are the script natives that would put a look or a particle system on a person.
`looks_probe` lists every particle system in the Mongol prefabs' tables (named where known), to
see whether an Oni effect is among them. Spawn one with the Chi-Homura path (`PsysLookupGame`,
`docs/CHI-HOMURA.md`): the row's holder, then the resource.

### 2.4 The probe: `looks_probe` (built, read only)

A new word in `legends_enemies.txt`. Nothing is written or called; it reads tables:

| When | Log |
|---|---|
| Once a prefab (at a spawn, or for an enemy near Jin) | `legends: looks_probe: prefab <data> (<class>, at its spawn): N rows in its table, G groups in its model; Oni looks carried: K`, then for each Oni name (`LegendsLooks.h kOniLookNames`, 21 names) that is a row or a group: `legends: looks_probe:   mongols_heavy_oni_mask: a flavor row, a group (removed)` and the row's object (`its object ..., kind word ..., slots S, options at ...`) |
| Once a prefab | `legends: looks_probe:   psys <names or hex ...>` and `N particle systems in its table` |
| Once a person near Jin (300 at most) | `legends: looks_probe: <who> (<class>, prefab <data>) wears N flavors: default mongols_head_hair_long mongols_facial_hair_v3 ...` (named where the dictionary knows them) |

## 3. The ways, ranked by how likely and how safe

| | Way | What it needs | Found | Risks |
|---|---|---|---|---|
| **1** | **(a) The Oni mask flavor at the spawn** (built: `looks`) | Only the right names in the file (section 4). The hook adds the id after the game's own ids at `ApplyFlavors`' start when the prefab carries it | `+0x590A40`, `+0x9D4D70`, the hook in `LegendsEnemiesGame.cpp`, every byte checked at start | Low: the game's own path and data; an id not carried changes nothing. Unknown: a mask on top of a tribe helmet (clipping) if the mask flavor does not remove it; only for enemies spawned after the file is there; `looks_replace` drops the tribe costume (untested, could leave a bare body) |
| **2** | **(a') The mask as a group on a living enemy** | Only if `looks_probe` shows the Oni names as groups of the model: `AddGroup +0x587700(object, hash)` (and `RemoveGroup` for the helmet) on the game's thread | 1.1 | Medium: calls the game's model code; the next flavor or gear refresh may undo it; works on enemies already standing (the whole camp at once) |
| **3** | **(c) Genuine Legends kinds** (built: `spawn`) | A roster near Jin: the horde's roster list must hold the camp's roster (it fills from the horde's hooks; the camp's roster was not in it). Then they come with their own masks, moves and Legends behaviour | `MakeOfKind`, `MaySpawn +0xB93120` (yes for `brute_oni`, `oni_berserker`) | Medium-high: Legends-only scripts or sounds; roster members may be saved (throwaway slot); their AI is Legends' (waves), not the camp's |
| **4** | **(d) Tint and effects as an overlay** | Psys from the prefab tables (if `looks_probe` finds an Oni one) spawned on the head joint by the Chi-Homura path; a red tint through a flavor's parameter list (`+0x70`/`+0x80`) | 1.2, `PsysLookupGame` | Medium: the effect names are not known yet; a tint needs the parameter layout (not decoded) |
| **5** | **(b) Our own mask mesh on the head joint** | The mask mesh read from the game's memory at run time (no game file may ship: `no-unshippable-dependencies`), drawn by the gadget renderer | `GADGET-RENDER-PLAN.md` | High effort: our meshes are drawn over the eye image without the game's depth or light, so a mask would show through walls and look pasted on. Last resort |
| **6** | **(e) Load a Legends package on demand** | Not needed: the textures are shared and the Oni kinds may already spawn | | High: package loading from the mod, memory, stability |

## 4. The first prototype: the Oni masks by flavor (way 1, nothing new to build)

The lowest-risk path is already in the build; only the file was wrong. With `looks_probe` the same
run tells whether ways 2 and 4 are open.

`legends_enemies.txt` in the game folder:

```
chance 1
looks_all
looks_probe
looks mongols_heavy_oni_mask
looks mongols_melee_oni_mask_01
looks mongols_ranged_oni_mask_01
looks mongols_melee_oni_mask_02
```

(No archetype on the `looks` lines: the archetype is not known at a spawn. The first a prefab
carries is used, so the heavies get theirs first.)

The owner's steps (flat is enough; VR to see it in the headset):

1. Make the file above (and keep `enemy_census.txt` if wanted). Start the game from the launcher.
2. The log's start: `legends: legends_enemies.txt there: ON, ... looks_probe on`, and
   `legends: phase 2: looks mongols_heavy_oni_mask, mongols_melee_oni_mask_01, ...`.
3. Load a save and ride to a Mongol camp or patrol not met since loading (looks are given only
   at spawn). Start the recording. Look at the enemies before the fight, then fight.
4. Say: do they wear Oni masks, do the eyes glow red, does any helmet sit through a mask, any
   missing head or hair?
5. Quit to the title. The log lines to send (or for the agent to read):
   `legends: looks: ... spawned with the look mongols_...` (the mask was handed in),
   `legends: looks_probe: prefab ...` with its `a flavor row` / `a group` lines, the `psys` lines,
   and the `wears N flavors` lines.

What the answers decide:

- **Masks show:** way 1 works; next, the heavies' `mongols_heavy_oni_hair`, a `looks` line per
  role once the probe shows which prefab carries which, and a default file for the owner.
- **`looks: ... spawned with the look` but no mask in view:** the option is a family whose own
  slot picks nothing in story (chance 0); the probe's `slots S, options at ...` line shows it.
  Next: hand in its child ids, or way 2 if the names are groups.
- **`carries none` again with the new names:** the prefab table does not hold the options under
  these names; the `wears` lines give the real ids worn, and way 2 (groups) or 3 (genuine kinds)
  is next.
- **An Oni psys in the `psys` lines:** way 4's effect is resident; spawn it on the head joint.

## Code

- `src/game/LegendsLooks.h`: `kOniLookNames` (the 21 names, with the evidence) and
  `OniLooksCarried`, and the Mongol option names in the dictionary.
- `src/game/LegendsEnemies.h`: the `looks_probe` word.
- `src/game/LegendsEnemiesGame.cpp`: `GroupOf`, `GroupRemoved`, `LooksPrefab`, `LooksPsys`,
  `LooksPerson` (read only), called from the flavor hook and the tick.
- `tests/legends_enemies_selftest.cpp`: the found hashes, the carried bits, the word.
