# Grass touch: Jin's body and hands push the grass aside (`grass_touch.txt`)

Built 2026-12-08 for the owner: "It looks unnatural that there's no displacement where Jin is
standing ... one big cylinder for the body and legs, and a few cylinders just for the hands and
arms", then "We probably just need to wire it". **Not tested in the headset yet.** Research:
`build/housekeeping/captures/GRASS-DISPLACEMENT-2026-12-08.md`.

Code: `src/game/GrassTouch.h` (the rules, `tests/grass_touch_selftest.cpp`),
`src/game/GrassTouchGame.cpp` (the game's side), and in `src/game/CameraProbe.cpp` the control
thread's `grass_touch.txt` block, `Install`/`Remove`, and `GameTick` in the steady blend hook.

## How

The game bends grass with particles: emitters of the `Displacement` draw kind are drawn into a
displacement map that every grass kind (the short grass, the flowers, the pampas and silver
grass) reads with its `DISPLACEMENT_BEND_SCALE`, and that meshes with the `InteractiveDeformation`
material flag (bushes, big plants) read too. Trees and rocks do not read it. There is no list of
colliders to add to, so the mod feeds the map the same way the game does: it spawns the game's
displacement effect at points along each of its shapes, attached to Jin's joints. The game moves
them with the joints; the mod draws nothing and patches no shader.

- **Body:** one cylinder from 10 to 130 cm above the ground, radius 30 cm, upright in Jin's frame:
  points along its axis and a ring of four round each.
- **Forearms and hands:** elbow (505/553) to wrist (513/561), and wrist to 2 cm past the middle
  finger's last joint (524/572), radius 6 cm, read from the world palette when spawned.
- Points are no further apart than radius / strength (default 45 points, at most 64 effects).

## `grass_touch.txt`

Words, any order, `#` starts a comment. No file: on, with the defaults.

| Word | Default | Range | What |
|---|---|---|---|
| `off` | | | nothing spawned (`on` turns it back on) |
| `probe` | | | the shapes worked out and logged every 5 s, nothing spawned |
| `body <cm>` / `body off` | 30 | 5 to 60 | the body cylinder's radius |
| `hands <cm>` / `hands off` | 6 | 2 to 20 | the forearms' and hands' radius |
| `strength <x>` | 1 | 0.25 to 4 | points closer together (the map adds them up) |
| `effect <hex>` | none | up to 4 | the game's displacement effect ID(s) |

**Nothing is fed until `effect` names the game's displacement effect**: its ID is game data and
could not be read from the exe. To find it: `chi_homura.txt` with `probe`, then walk Jin into a
pampas field and out onto a road. The log's `Chi-Homura: probe: effect <hex> ON JIN ...` lines
that come as he enters the grass are the candidates; put them in `grass_touch.txt` as
`effect <hex>` (up to four at once) and sweep a hand through the grass.

## Logs

- `grass touch: the game's particle code found ...` at start.
- `grass touch: grass_touch.txt ...: ON; body on (radius 30 cm), hands and forearms on (radius 6
  cm), strength 1.00, N displacement effect(s) named` when the file changes.
- `grass touch: on, but no displacement effect named: nothing fed (0 colliders, 0 pipelines)`.
- `grass touch: fed: 5 collider(s) as 45 point(s): body 25 ..., left forearm 6, left hand 4, ...`
  and one line per collider (its joint and ends), then `grass touch: N emitter(s) of K effect(s)
  [ids] on Jin: L looping (kept), S one-shot (again every 0.15 s), F not spawned; arms placed; no
  pipelines touched`.
- `grass touch: N effect(s) stopped (off | probe | Jin changed | grass_touch.txt changed | ...)`.

## Headset steps

1. `chi_homura.txt` with the word `probe`; walk Jin from a road into tall grass (a pampas or
   silver grass field), stand, crouch, walk out. Note the `probe: effect ... ON JIN` lines that
   come in the grass.
2. `grass_touch.txt`: `effect <hex>` with those IDs. Stand in the grass, sweep each hand low
   through it, then walk: the grass round the legs and the hands should part. The log's `fed`
   line gives the counts.
3. Too weak: `strength 2`, then `body 40` / `hands 10`. Wrong (dust, sound, glow): drop that ID.
4. `off` for the A/B.

## Known limits

- The effect ID is not known yet (above).
- The radius sets the points' spacing, not each particle's size (that is the effect's).
- The arms' points are placed once (when spawned) in the forearm's and wrist's own frames; they
  follow those joints, so the fingers' own bend is not followed.
