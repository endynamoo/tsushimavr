# Grass touch: Jin's body and hands push the grass aside (`grass_touch.txt`)

> **Status (2026-12-10):** ✅ confirmed in the headset (README: grass that bends away from Jin's body and hands).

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

## Headset steps

1. No `grass_touch.txt`. Load a save with Jin in tall grass (a pampas or silver grass field).
   The log says whether `grass_displacement` (or another default) was found and how many
   instances were placed. Stand, sweep each hand low through the grass, walk, crouch: the grass
   round the legs and the hands should part.
2. If `not found`: `grass_touch.txt` with `probe`; the log lists every psys Jin's tables hold
   and the psys children under Jin. Walk from a road into the grass with `probe` on: a psys
   child that appears is a candidate. Put its hash in as `effect <hex>` (up to four) and repeat 1.
3. Too weak: `strength 2`, then `body 40` / `hands 10`. Wrong (dust, glow, a sound): that hash
   is not the displacement; drop it.
4. `off` for the A/B. Watch for a hang or a crash when it starts or stops (the first live
   TriggerPsys and the first written placement).

## Known limits

- The psys's name and table are not confirmed in the game (above). `PsysGrassDisplacement`'s
  own resource comes from a code-known list whose reader was not found; if the game keeps that
  one outside every prefab table, the way in is the code that reads index 3 of that list.
- The radius sets the points' spacing, not each particle's size (that is the psys's). The
  instance's scale (`+0x100`) is left at 1: whether it scales a displacement emitter is untried.
- The arms' points are placed once (when started) in the forearm's and wrist's own frames; they
  follow those joints, so the fingers' own bend is not followed.
- The first frame of each instance is at the psys's own place (TriggerPsys starts it before it
  is placed); the next read is at the point.
