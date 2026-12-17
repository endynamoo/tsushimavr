# Grass touch: the body, the hands and the blades push the grass aside (`grass_touch.txt`)

> **Status (2026-12-17):** rebuilt on `fix/grass-touch`. **Not seen in the headset yet.** Until
> 2026-12-17 this feature never moved a blade of grass: every log says `nothing fed`. It now writes
> the game's grass map directly. The log can prove the map was written (`PROOF`), not that it looks
> right: do not call it working before a headset test.

Code: `src/game/GrassTouch.h` (the rules, `tests/grass_touch_selftest.cpp`),
`src/game/GrassTouchGame.cpp` (the game's side), and one call in `src/game/RealHit.cpp` that hands
over the blades (`NoteBlade`).

## Why it never worked

It looked for a particle system (psys) to start on the player's joints, by name. There is none by
those names:

- `grass_displacement`: its hash is in the game's data four times, all in core_common. Each time it
  is the name of a part **inside** another particle system's data [data; the record looks like an
  emitter's, which is inferred]. It is never the name of a system of its own, so neither the prefab
  tables nor the walk over all 744 loaded systems could find it.
- `PsysGrassDisplacement`: an entry of a code list, not a name in the data.
- The other two names were guesses. Neither is anywhere in the game's packages.

Finding the code addresses said nothing about that, and the log's `found` lines were read as
success. What the owner saw on 2026-12-08 and 12-10 was most likely the game's own push away from
the camera (below), which is weak near the body.

**Ibuki's ring** uses the same four names, so it cannot push grass either, whatever its start line
says. No log shows it doing so. Its wind gust is separate.

## How the game bends grass [static, build v1053.9.1110.1020; shaders read from the game's packages]

| What | Where |
|---|---|
| One map, 256x256, R16G16_FLOAT, over 100 m of ground: 39 cm a cell | made at `+0xAB9F50`; two of them, one a tick (`+0xAB9F30`, by the frame counter `+0x1A06750`) |
| Its centre: 40 m ahead of the camera, moved by whole cells | `+0xABA1E0`, kept at `+0x181AF30 + 0xC80` |
| Each render clears it to 0, then draws the `Displacement` particles into it | the pass at `+0x60EF20`, first in the passes' table `+0x1222BE0` |
| The grass reads it at each blade's root | the grass's vertex shaders, through the block of constants at `+0x181BBD0` (bound at `+0x79A9E8`) |
| So do meshes whose material has the flag (bushes, big plants) | `+0xAB2611`, `+0xAB2685` |

A cell holds a push: x and y in the world's own directions. The shader smooths it over 4 x 4 cells
(a cubic B-spline), turns the blade toward it, and leans it by the push's length times the blade's
height in 1.7 m. How much each grass kind listens is in its data: of 44 kinds, 23 in full, 6 stiff
ones by 0.3 or less, 15 not at all. Trees and rocks never read it.

**The game's own push in first person.** The same shader adds a push away from the camera (scale 1.7,
exponent 3, out to 5 m; the first floats of `+0x181AF30`). In VR the camera is the head, so this
already happens, and neither the hidden body nor the mod's camera turns it off. With the head 1.7 m
up it is about 0.2 at 50 cm and 0.4 at most, at 1.8 m: a few degrees in knee-high grass, and nothing
for the hands or the blade.

## What the mod does

1. **Each tick, on the game's thread,** it works out which cells round the player are pushed and how
   far: the body (upright, 30 cm), each forearm and hand (elbow to wrist to fingertip, 6 cm) and each
   blade in a hand (hilt to tip, 3 cm). The push points away from the shape, in full to 10 cm past its
   radius and gone 50 cm past it. Arms and blades push only where they are below `low`.
2. **Grass has weight:** a cell goes down in about 0.04 s and comes back up in about 0.3 s, so a quick
   swing leaves a short wake and nothing snaps.
3. **In each render,** right after the game clears the map and before it draws its own particles, the
   mod writes those cells on the same command list. Each is a `ClearRenderTargetView` of one texel:
   no shader, no pipeline, and no state of the game's is changed.

Cells are fixed in the world, so a push does not shimmer as the map moves. Both eyes' renders of a
tick are given the same cells. The cost is about 15 to 60 one-texel clears a render and one small
loop a tick; the log's `perf` lines name it `GrassTouchGame: the map's cells`.

**Limits.** A cell is 39 cm, so a hand parts a patch about a forearm wide, never single blades. The
map has no height: the grass under a low hand parts down to the root. Where the game draws its own
displacement particles over the same cells, how the two mix depends on that pass's blend, which was
not read (adding is expected).

## `grass_touch.txt`

Words, any order, `#` starts a comment. No file: on, with the defaults. Read live, every half second.

| Word | Default | Range | What |
|---|---|---|---|
| `off` | | | nothing written |
| `body <cm>` / `body off` | 30 | 5 to 60 | the body's radius |
| `hands <cm>` / `hands off` | 6 | 2 to 20 | the forearms' and hands' radius |
| `blade <cm>` / `blade off` | 3 | 1 to 20 | the blades' radius |
| `strength <x>` | 1 | 0.25 to 4 | the push's length: more lean |
| `low <cm>` / `low off` | 110 | 30 to 200 | arms and blades push only below this height above the ground |
| `test` | | | all the grass within 3 m is laid the same way, far past normal: is the path working at all? |
| `probe` | | | the shapes every 5 s, the map read back every 10 s |
| `effect ...` | | | no longer used |

## Logs, in the order they prove something

1. `the code of the game's displacement map found (...); its pass hooked`. The addresses match.
   **This proves nothing about the grass.**
2. `the game's displacement map found, first cells written: 256x256 R16G16_FLOAT, ...`. The texture
   is the right one, and cells were recorded. Also the game's own scale and camera push.
3. `PROOF 1: the game's displacement map read back from the GPU: WRITTEN: 24 of 24 cell(s) hold the
   mod's push ...`. Once, a few seconds in (every 10 s with `probe`). `NOT as written` means the
   write did not reach the map.
4. `last 10 s: 720 tick(s), 1440 map pass(es) (2.00 a tick), 1440 written with 22.4 cell(s) ...;
   pushing: body 100%, ...`. Native stereo must say about `2.00 a tick` with `written` equal to the
   passes: both eyes. Any `NOT written: N (why)` is a fault.
5. The eyes, in the headset.

## Headset steps

1. Stand in knee-high and then in tall grass, with no file. Walk, then sweep a low hand, then the
   blade's tip: the grass should lean away and come back up. Raise the hand above 1.2 m: it stops.
2. Close one eye, then the other: the same grass leans the same way, with no flicker.
3. If nothing moves: put `test` in `grass_touch.txt`. All the grass within 3 m should lie one way.
   - It does: the path works and `strength`, `hands` and `body` need tuning.
   - It does not, and the log has `PROOF ... WRITTEN`: the grass here does not read the map (try
     another kind of grass; 15 of 44 kinds never do), or the shader's block is not this map.
   - `PROOF ... NOT as written` or `NOT written`: the write is at fault; the line says where.
