# Placing Jin (`place.txt`, and the story stamp's shore; 2026-12-09)

Branch `feat/place-jin`, from `test/rolling-25`. **Run in the game** by the spirit start (headset
bouts 253 to 262, 2026-12-09: Jin placed on the shore under the black; STORY-STAMP.md). It answers
[STORY-STAMP.md](STORY-STAMP.md) unknown 8: the mod had no way to set Jin's place.

Tags: **[static]** read from the player's own exe (build v1053.9.1110.1020), read only.
**[guess]** inferred. Nothing here is from another mod.

## Short answer

- **The game places the hero in one step of its warp.** Every warp (a load, fast travel, a
  respawn) runs the warp object's states. State 31, `SetTransforms`, is entered at
  `+0x916BC0` from the state setter `+0x91A3A0` [static]. It places the hero (and his horse,
  and the camera) with a short list of the entity's own calls.
- **The mod makes the same calls, in the same order, on the game's thread.** It holds Jin at the
  spot while the world streams in around him. When the game's own ground ray finds the ground
  there, it puts him on it and lets go.
- **Confidence:** high that these are the calls the game uses to place the hero (the warp's code
  reads plainly). Medium that they are enough outside a warp: the warp also hides the screen
  and waits for the region, terrain and textures. The mod's hold stands in for that. The
  headset test settles it.
- **Not used:** a whole warp of our own (`RequestWarp` `+0x918350`). The warps that carry a
  hero matrix (for example `+0x8EF4B7..+0x8EF5F9`, flags `0x11`) reload the world. A warp's
  states include `UnloadHero`, `LoadStory` and `LoadWorld`. That could reload the story and undo
  the stamp. It is too heavy for a test word.

## What the game does [static]

The warp's states are named in a table at `+0x180BD00`: `Pending`, `Start`, `HideScreen`, ...,
`LoadWorld`, `SpawnHero`, ..., `LoadRegion` (30), **`SetTransforms` (31)**, `StartMission`,
`WaitForTerrainDraw`, ..., `Settle`, `Release`, `Done`. The update `+0x9186F6` dispatches on
the state at warp `+0x208`. The setter `+0x91A3A0` runs a second table on entry
(`+0x91B2B8`, state - 1): 30 calls `+0x915180`, 31 calls **`+0x916BC0`**, 32 calls `+0x917550`.

`+0x916BC0` (SetTransforms):

1. Reads the hero's matrix from the request (`+0x8846D0(warp + 0x30)`) and the camera's
   (`+0x41CDE0`).
2. Takes the hero from a global (`[[+0x149C808]]`; the mod reads the same Jin at
   `+0x34DBC30`). His vtable `+0x20` must give class 15 (`CHero`).
3. **`SetWorldMatrix(hero, matrix)` `+0x93F2E0`.** The matrix is 16 floats, row by row: the x,
   y and z axes, then the place (cm, Z up). Under a parent (`[e+0x38]` and the byte `e+0xF4`)
   it works in the parent joint's space. It writes the local place `+0x120` and turn `+0x110`,
   then calls the entity's vtable `+0x160`.
4. **vtable `+0x178` and `+0x180` with a zero vector:** the velocity (`+0x591F50`, writes
   `+0x1E0`) and the spin (`+0x591F80`, writes `+0x1F0`). Both wake the physics body.
5. The horse, if he rides (`[hero + 0x1668]`): placed beside him, the same three calls, then
   `+0x8465D0` and its own `+0x168`.
6. **If the hero is in the world (`+0xE2` bit 4): vtable `+0x168`.** For `CHero` that is
   `+0x8F05E0`: his reset after a warp. It sets his locomotion's timers back
   (`0xFFFFC7C0`) and clears his move history.
7. The camera: `SetPose(+0x8072C0)` with the camera matrix (the mod's `WarpCameraReturn`
   `+0x9170CC` is this call's return). Then the next state.

The entity's vtable `+0x160` is `TransformChanged` `+0x5930B0`, the same one the mod already
calls for taken weapons (ForeignWeapon.h). With the world flag it rebuilds `+0x150` (the world
matrix), the joints, the physics body at `+0x300`, and the render proxy `[e+0x2E8]`.

`CHero`'s vtable is `+0x1214EF0` (AnimalKind.h). Its slots are `+0x160` = `+0x5930B0`,
`+0x168` = `+0x8F05E0`, `+0x178` = `+0x591F50` and `+0x180` = `+0x591F80`.

Other names seen while looking (not used): `SET_TRANSFORM` (a script native `+0xCFA880` →
`+0x7FB6F0`, a camera-like attachment, not the hero), `TELEPORT_TO_SAFE_SPOT` (a bool field),
`HeroTeleportedToSafeSpot` / `OnTeleportToSafeSpot` (event and message names),
`CWarpToDestinationComponent` (class 0x6F, a mission component). The fast-travel natives
`TRY_FAST_TRAVEL` / `CAN_FAST_TRAVEL` only answer yes or no (STORY-STAMP.md).

## What the mod does

Code: `src/game/PlaceJin.h` (pure: the spot, the matrix, the steps, the file watch;
`place_jin_selftest`) and `src/game/PlaceJinGame.cpp` (the game's thread, through the camera
hook; the control thread for the file and the log).

1. **A request** (`placejin::Request(x, y, z, yaw, hasYaw, who)`, any thread) waits until Jin
   is ready and in play for 1 s. Ready means all of these:
   - Jin is there, his vtable is `CHero`'s, and its class getter says 15;
   - the four slots above are the functions found;
   - he is in the world;
   - he is not under a parent (riding: get down first);
   - it is not the title;
   - it is the gameplay camera (not a cutscene or a menu).
   It waits at most 3 min.
2. **The move:** the warp's calls (3, 4 and 6 above) at the spot. He keeps the way he faces
   unless a yaw is given (his heading, stood upright).
3. **The hold:** at every image he is placed again at the spot with no velocity (3 and 4, no
   reset). The game's ground ray (`GroundRay.h CastSolid`, the ground filter `0x1|0x4`, leaving
   him out) is cast from 2 m above the spot to 30 m below.
4. **Let go:** when the ray finds the same ground three images in a row (within 30 cm), he is
   placed 2 cm above it, with the reset. If no ground is found in 20 s (6 s if no ray could be
   cast at all), he is let go at the spot's height.
5. **Stops:** a new Jin during the hold (a load), or Jin not ready for the whole hold. A fault
   in a call drops the request. A missing piece of code means he is never moved.

The code is found as the story probe finds its pieces (`GamePieces.h`: at its place, else by
its pattern). The patterns are in `src/core/Signatures.h`: `SetWorldMatrix` (a longer pattern
by hand; the generator's wildcards also match its twin `+0x93D060`, which sets the turn only),
`EntityTransformChanged`, `FragmentVelocity`, `EntitySetSpin`, `HeroTeleportReset`, and
`WarpSetTransforms` for the record.

### The story stamp (`story.txt`, word `shore`, on with `stamp`)

After the read-back, the stamp asks for the shore spawn `(60334, -266742, -453)`, facing as he
does (the facing is still unread). `noshore` leaves him where the game put him. The log:
`story stamp: Jin at (...), N m from the shore spawn (...): moving him there`, then the
`place jin:` lines.

### The test word (`place.txt`, dev, off with no file)

`x y z` or `x y z yaw` (cm, degrees about +Z: 0 faces +X, 90 faces +Y). Commas, `;` and new
lines also part the numbers; `#` starts a comment. **It acts each time the file's text changes
while the game runs.** The text already there at launch is only remembered, so an old file never
moves Jin at the next load. To go to the same spot again, change anything (add a space).

## Test it (VR)

1. In play, on foot. Write `60334 -266742 -453` in `place.txt` in the game folder (the shore
   after the bridge), and save the file.
2. Within about 1.5 s Jin moves. `tsushimavr.log` shows:
   - `place jin: place.txt changed: moving Jin to (...)` and `place.txt asks for ...`;
   - `the game's code: ... found`;
   - `moved to the spot; holding him there ...`, then `placed at (...) facing N deg (was at
     (...), N m away); he reads (...) now`;
   - then `the ground is there: put on it and let go` (or a timeout line), `placed at ...`, and
     `done: Jin stands at (...)`.
3. Note: does the world draw around him, does he stand, walk and fight, does the minimap agree,
   and does the horse come to the whistle?
4. Then a short hop: his own place plus 2000 in x (20 m), and a yaw: `... 90`.
5. The stamp: `story.txt` = `probe stamp` with `save.txt` `fresh`, New Game (STORY-STAMP.md
   "Test it in one run"). After the read-back, the `place jin:` lines and Jin on the shore.
6. Send `tsushimavr.log`.

## Risks

- **Outside a warp.** The warp hides the screen and waits for the region, the terrain draw, the
  path manager, the character packs, the pipelines and the textures before it lets go. The mod
  only waits for the ground's collision. The first frames there may show low detail or pop-in,
  and NPCs and the path manager may lag. The world streams around the camera and Jin. In VR
  the view moves with him; there is no black screen yet.
- **Falling through.** If the collision streams in later than the ray sees it (or the ray finds
  something else first, such as a rock edge or a roof within 2 m above), he may land oddly. The
  ray starts only 2 m above the spot, so it does not land him on a tree's crown.
- **Riding** (bout 256, `fix/spirit-start-finish`): Jin in the saddle is not "attached", so he
  was placed, and the next frames put him back on his horse where it stood (257 m away). Now at
  the last place (he is let go on the ground) the horse he rides (`[Jin + 0xAE8]`) is put at the
  same spot, facing as it does, with the same `SetWorldMatrix` (and no velocity or spin when its
  vtable's slots are the entity's own setters): `place jin: he rides: his horse moved to the spot
  with him (...)`. The warp's own horse step (`+0x9CA320`, `+0x8465D0`, beside him) is still not
  done. Jin under a parent (attached) is still refused. Since bout 260 the request says whether
  the horse goes too (`Request(..., withMount)`): the spirit start takes Jin off the horse first
  (the game's dismount button under the black) and asks with `withMount` false, so the horse stays
  where it is (`place jin: he still rides horse ...: the horse NOT moved`); `place.txt` keeps the
  default (the horse moved with him).
- **The game's own scripts** may move him back (a mission's warp, a cutscene). The stamp asks
  only after the read-back. The fast-forward then still runs, and the request waits for the
  gameplay camera.
- **Mission bounds and fog:** a spot outside a mission's area may fail the mission or warn.
  The shore is inside the story's own path.
- **The reset (`+0x168`)** is called twice per move (at the start and when let go), as one warp
  calls it once. It only sets timers and his move history back [static].
- **Another game build:** every piece is byte-checked; any surprise means no move and one log
  line.
- **Saving:** the game saves his new place as ordinary progress at its next save.
