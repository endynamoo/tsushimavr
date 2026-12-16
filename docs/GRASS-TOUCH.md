# Grass touch: Jin's body and hands push the grass aside (`grass_touch.txt`)

> **Status (2026-12-16):** the mod has fed nothing so far. The 2026-12-10 "confirmed" was the
> game's own bend: every session's log from 12-08 to 12-16 says `grass touch: no displacement psys
> found: nothing fed`. Fixed on `fix/grass-touch` (below, "Why nothing was fed"); untested in the
> headset.

## Why nothing was fed (2026-12-16)

The game's code and the mod's byte checks were fine (every start logs `found` for all seven), and
native stereo plays no part (the search is memory reads on the game's thread, not rendering).
The search looked in the wrong places for names that may not be there:

1. **Where it looked.** Only the prefab tables of Jin, the katana, their parents and Jin's things
   (26 tables), the psys running under Jin, and a scan of the game's memory. The grass's
   displacement is not one of Jin's prefab's psys, and the memory scan is blind: in the 12-16
   log it found `6 psys by their own name (1 distinct)` in 5.6 GB, when the game has hundreds.
2. **`PsysGrassDisplacement` is not a psys name.** It is entry 3 of a code enum of 60 "code
   prefabs" (BloodTrail 0, ..., Rope 7, Arrow 10, SmokeBomb 42, GhostParticleSystem 45, OniAura
   55; names at `+0x17BC610`, enum type 0x1FF in the game's enum-name switch `+0x8262E0`, case
   `+0x828497`). Its resource is held by a reflected array indexed by that enum (type 510:
   `+0x77B6E` builds it, a ref per entry, released by `+0x7E0560`), not by a name in a table.
   Its hash was never going to be found. The code that reads entry 3 was not found statically.
3. **`grass_displacement`** (its hash is in core_common four times) may be a loaded psys, but no
   search could see one that is not in Jin's tables.

**The fix:** every loaded psys is now searched, the way the game walks them itself
(`src/game/PsysKindList.h`). When a package loads, each prefab resource of kind 0x2C8 to 0x488
is linked into a per-kind list of the global scene (`+0x99FE9B` calls `+0x847C20`): the scene is
`exe+0x1ED1FD0`, the list of kind K is {first, last} at `scene + 0x12078 + K*16` (`+0x85F2C0`),
a resource's next at `+0x20`, its kind at `+0x10`, its own name hash at `+0x18`. The game walks
the psys list (kind 0x3C8) at `+0x74DB10`. Each psys keeps its live instances (handles at
`+0x90`, count `+0x98`, `+0x747BB1`). All three places are byte-checked at start.

So `grass_displacement` (or a name in `effect`) is found wherever it was loaded from. If no
name matches, a **census** is logged once (and again a minute later): how many psys are loaded,
how many have live instances, the most-instanced ones (a psys every character and horse carries
would top it), and **every psys running under Jin** (his child, or under one of his things), with
its hash, joint and place. The game's own bend round Jin, if it is a psys, is one of those: put
its hash in `effect <hex>` to feed the hands and arms with it.

### The arms only when low

The map the grass reads is drawn from above, so a raised hand would part the grass under it.
Each forearm and hand pushes only while its lowest end is below `low` (110 cm above the ground
under Jin; it stops again above 125 cm). A raised part's points are moved, not stopped: held on
the body's axis at the knees (where the body pushes anyway) and put back on their joints when the
part comes down. Only counted instances are moved (one without a count is the game's).

### If the game's psys cannot be fed: the mod's own displacement

If neither the name nor the census gives a displacement psys (the bend round characters is not a
psys under them), the alternative is to write the capsules into what the grass reads ourselves:

1. Find the displacement map: the grass draw (`+0x79A028`, which the foliage hooks already use)
   binds three global textures besides its tile (`+0x34CB438`, `+0x34CB8E0`, `+0x34CB8F0`); one is
   the map. Identify it in one frame capture by its format and its top-down content (trails
   behind horses).
2. Learn its mapping: its world rectangle (centred on the camera, from the draw's constants) and
   its encoding (a 2D push vector and a strength, judging by DISPLACEMENT_BEND_SCALE and
   DISPLACEMENT_TWIST_SCALE).
3. Each frame, after the game's displacement particles are drawn and before the grass draws,
   draw the body and the low arms (and the blade) as soft discs into it with our own small
   pipeline on the game's command list, the same way the mod draws its overlays. One map serves
   both eyes, since the grass of both reads it.

That is a render feature of a few days (a capture, a shader, the draw's timing), so it waits on
the census's answer.

Built 2026-12-08 for the owner: "It looks unnatural that there's no displacement where Jin is
standing ... one big cylinder for the body and legs, and a few cylinders just for the hands and
arms", then "We probably just need to wire it". **Not tested in the headset yet.** Research:
`build/housekeeping/captures/GRASS-DISPLACEMENT-2026-12-08.md` (the displacement map) and
`EFFECT-CATALOGUE-2026-12-08.md` (the particle systems); the placement below.

Code: `src/game/GrassTouch.h` (the rules, `tests/grass_touch_selftest.cpp`),
`src/game/GrassTouchGame.cpp` (the game's side), `src/game/EffectCatalogue.h` (the name hash,
from `feat/effect-catalogue`), and in `src/game/CameraProbe.cpp` the control thread's
`grass_touch.txt` block, `Install`/`Remove`, and `GameTick` in the steady blend hook.

## How

The game bends grass with particles: emitters of the `Displacement` draw kind are drawn into a
displacement map that every grass kind (the short grass, the flowers, the pampas and silver
grass) reads with its `DISPLACEMENT_BEND_SCALE`, and that meshes with the `InteractiveDeformation`
material flag (bushes, big plants) read too. Trees and rocks do not read it. There is no list of
colliders to add to, so the mod feeds the map the same way the game does: it starts the game's
displacement **particle system (psys)** once per point along each of its shapes, as a child of
Jin, and puts each instance on one of his joints at its point. The game moves them with the
joints; the mod draws nothing and patches no shader.

The first build spawned through `+0x5B4600`; that is the game's **audio** events
(EFFECT-CATALOGUE-2026-12-08.md), so it could never have bent grass. This one uses the psys path.

- **Body:** one cylinder from 10 to 130 cm above the ground, radius 30 cm, upright in Jin's frame
  (his own matrix, palette entry 0): points along its axis and a ring of four round each.
- **Forearms and hands:** elbow (505/553) to wrist (513/561), and wrist to 2 cm past the middle
  finger's last joint (524/572), radius 6 cm, read from the world palette when started.
- Points are no further apart than radius / strength (default 45 points, at most 64 instances).

### The psys [static and data, build v1053.9.1110.1020]

- A psys is a resource of kind 0x3C8, found by the hash of its name (`h*101 + c`, lower case)
  in an object's prefab table `[[[obj+0x28]+0x30]]` (rows `{hash, resource}` at `+0x30`, count
  `+0x38`), as TRIGGER_PSYS (`+0xCEFC60` → `+0x58DA70`) does. Started with TriggerPsys
  `+0x747E30(psys, entity)`, stopped with `+0x74DC30(psys, 0, 0)`.
- Names tried when the file names none, in order: `grass_displacement` (its hash
  `0x7A8D3E8B2642E9B8` is in `core_common.sprig`, always loaded, four times, in records of one
  kind: the only displacement name of ~9000 tried that is in the data), `PsysGrassDisplacement`
  (the exe's own name: index 3 of a list of code-known prefabs at `+0x17BC610`, beside
  `BloodTrail`, `PointOfInterestGlint`, `Rope`, `Arrow`, `SmokeBomb`, `GhostParticleSystem`;
  its hash is not in the data, and the code that reads that list was not found), then
  `fx_grass_displacement`, `grassdisplacement`.
- Looked for in Jin's prefab table, then his parents' (up to six), then among Jin's own psys
  children (a resource's own name hash is at `+0x18`). **Which table holds it is only known in
  the game**: `probe` lists it.

### Placing an instance (the answer to "can a psys be put per point") [static, high]

Yes. A psys instance (`+0x821F30` makes 0x1F0 bytes, constructor `+0x73D030`, vtable
`+0x1148088`) is a transform node (`+0x939080`):

| Field | What |
|---|---|
| `+0x38` | its parent (TriggerPsys sets the entity) |
| `+0xF0` | the parent's joint it hangs on; -1 the parent's own matrix |
| `+0xF4` | attached (1 from the constructor) |
| `+0x100` | scale (1, 1, 1, 1) |
| `+0x110` | rotation, a quaternion (0, 0, 0, 1) |
| `+0x120` | place, in that joint's frame (w not read) |

The psys's own data fills them when it is made (`+0x93A310`: joint from the data's int16, then
scale, rotation, place). The world place is worked out on each read, not stored
(`+0x93FE50`: `[parent+0x278] + (joint+1)*0x40`, the same palette and numbering the mod uses,
times the local place), so a placed instance follows its joint every frame. After writing them
the mod calls the instance's vtable `+0x160` (`+0x93FD30`), which tells a started system its
place changed (as the game's own re-parenting at `+0x93E8CB` does).

So each point: TriggerPsys on Jin, then `+0xF0` = the joint (-1 for the body), `+0xF4` = 1,
`+0x110` = no turn, `+0x120` = the point, notify. Before writing, the instance's vtable must be
the psys class; the code that reads these fields and the notify are byte-checked at start.

A counted instance (the psys's kind keeps a count, as the native does) is kept, stopped when the
switch changes, and started again (0.15 s apart at least) once its system ends (`+0x150` = 0),
so a one-shot keeps feeding. An instance without a count is the game's: started once, placed,
left alone.

## `grass_touch.txt`

Words, any order, `#` starts a comment. No file: on, with the defaults.

| Word | Default | Range | What |
|---|---|---|---|
| `off` | | | nothing started (`on` turns it back on) |
| `probe` | | | nothing started; the psys of Jin's (and his parents') prefab tables, Jin's psys children, and whether each displacement name is found are logged once; the shapes every 5 s |
| `body <cm>` / `body off` | 30 | 5 to 60 | the body cylinder's radius |
| `hands <cm>` / `hands off` | 6 | 2 to 20 | the forearms' and hands' radius |
| `strength <x>` | 1 | 0.25 to 4 | points closer together (the map adds them up) |
| `low <cm>` / `low off` | 110 | 30 to 200 | the forearms and hands push only below this height above the ground (`off`: at any height) |
| `effect <hex\|name>` | the defaults | up to 4 | the displacement psys, by name hash (hex) or name |

## Logs

- At start: `grass touch: the game's particle systems found: displacement psys can be placed on
  Jin's joints (trigger ... found, ..., place fields +0x93FEDB found, notify +0x93FD30 found)`.
- `grass touch: displacement psys 7A8D3E8B2642E9B8 (grass_displacement): found in Jin's prefab
  table` (or `not found ...`, once; looked for again every 2 s).
- `grass touch: fed: 5 collider(s) as 45 point(s) ...`, one line per collider, then
  `grass touch: N displacement psys instance(s) of 1 psys [...] on Jin, placed on their joints:
  K counted (kept ...), A without a count ...; F not started, U not placed (stopped) ...`.
- `probe`: `probe: psys <hash> (<name>) in Jin's table ...`, `probe: Jin's table (owner ...): R
  row(s), P psys`, `probe: psys child ... of Jin: resource ..., its hash ..., joint J, at (...)`.
- `grass touch: N particle system(s) stopped, M without a count left to the game (why)`.
- At start: `grass touch: the scene's list of loaded psys found: every loaded psys is searched by
  its own name (the game's walk +0x74DB1D found, ...)`.
- Found by the new search: `displacement psys 7A8D3E8B2642E9B8 (grass_displacement): found in the
  scene's list of loaded psys (resource ...)`.
- None found: `no displacement psys found: nothing fed (...); none of the N loaded psys (the
  scene's list, the whole list) has its name`, then the census: `census: psys <hash> (<name>)
  runs under Jin: ...`, `census: most instanced 1: psys ...`, `census (...): N psys loaded ...`.
- Every 10 s: `grass touch: last 10 s: 45.0 point(s) fed on average (body 25.0, forearms 12.0,
  hands 8.0, ...), peak ...; 0.0 arm point(s) held at the body while raised; 2 arm part(s)
  raised or lowered; ...` or `last 10 s: nothing fed: no displacement psys found by name ...`.

## Headset steps

1. No `grass_touch.txt`. Load a save with Jin in tall grass (a pampas or silver grass field).
   The log says whether `grass_displacement` (or another default) was found and how many
   instances were placed. Stand, sweep each hand low through the grass, walk, crouch: the grass
   round the legs and the hands should part. Raise a hand above the grass: it stops pushing.
2. If `not found`: the census follows in the log. Each `census: psys <hash> ... runs under Jin`
   line is a candidate (the most-instanced ones too). Put one hash in as `effect <hex>` (up to
   four) and repeat 1. `probe` also lists Jin's tables, his psys children and the census.
3. Too weak: `strength 2`, then `body 40` / `hands 10`. Wrong (dust, glow, a sound): that hash
   is not the displacement; drop it.
4. `off` for the A/B. Watch for a hang or a crash when it starts or stops (the first live
   TriggerPsys and the first written placement).

## Known limits

- The psys's name is not confirmed in the game (above). `PsysGrassDisplacement` is a code-prefab
  enum entry, not a name; the code that reads entry 3 of that array was not found statically.
- The blade does not push yet: the psys path puts points on Jin's joints, and the katana's own
  frame (which axis is the blade) is not known to the mod; with the game's psys found, a blade
  capsule on the katana's matrix (joint -1, as the game places its own blade effects) is next.
- The radius sets the points' spacing, not each particle's size (that is the psys's). The
  instance's scale (`+0x100`) is left at 1: whether it scales a displacement emitter is untried.
- The arms' points are placed once (when started) in the forearm's and wrist's own frames; they
  follow those joints, so the fingers' own bend is not followed.
- The first frame of each instance is at the psys's own place (TriggerPsys starts it before it
  is placed); the next read is at the point.
